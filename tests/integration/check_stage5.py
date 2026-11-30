#!/usr/bin/env python3
"""Этап 5: игровой цикл — приказы, ошибки валидации, разрешение, таймер, финал."""

from __future__ import annotations

import argparse
import sys
import time

import proto


def room_update(sock) -> dict:
    message = proto.expect(sock, "ROOM_UPDATE")
    proto.check(message.get("id") == 0, "ROOM_UPDATE — broadcast с id=0")
    return message["room"]


def read_ready(sock, count: int) -> dict:
    ready = proto.expect(sock, "READY_STATE")
    proto.check(len(ready.get("mask") or []) == count,
                "READY_STATE: маска из %d игроков" % count)
    return ready


def read_game_start(sock, player_id: int, total: int) -> dict:
    started = proto.expect(sock, "GAME_STARTED")
    proto.check(started.get("playerId") == player_id,
                "GAME_STARTED.playerId=%d" % player_id)
    state = started["state"]
    proto.check(state.get("round") == 1, "стартовый раунд 1")
    proto.check(state.get("phase") == "ORDERS", "стартовая фаза ORDERS")
    proto.check(len(state.get("territories") or []) == 16, "16 территорий в состоянии")

    phase = proto.expect(sock, "PHASE_CHANGE")
    proto.check(phase.get("phase") == "ORDERS" and phase.get("round") == 1,
                "PHASE_CHANGE: ORDERS, раунд 1")
    proto.check(int(phase.get("deadlineMs", 0)) > 0, "PHASE_CHANGE: deadlineMs задан")

    ready = proto.expect(sock, "READY_STATE")
    proto.check(len(ready.get("mask") or []) == 0, "READY_STATE: пустая маска")
    proto.check(ready.get("total") == total, "READY_STATE: total=%d" % total)
    return started


def orders(sock, request_id: int, round_number: int, payload: list) -> None:
    proto.send_frame(sock, {"t": "SUBMIT_ORDERS", "id": request_id,
                            "round": round_number, "orders": payload})


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default="")
    args = parser.parse_args()

    path = proto.server_path(args.server)
    if not path.exists():
        print("не найден сервер:", path)
        return 2

    port = proto.free_port()
    process, log_path = proto.start_server(path, port)
    sockets = []
    try:
        proto.wait_server(port)

        anna = proto.connect(port)
        sockets.append(anna)
        anna_id = int(proto.hello(anna, "анна")["playerId"])
        boris = proto.connect(port)
        sockets.append(boris)
        boris_id = int(proto.hello(boris, "борис")["playerId"])

        proto.send_frame(anna, {"t": "CREATE_ROOM", "id": 2, "name": "Дуэль",
                                "maxPlayers": 2, "orderTimeoutSec": 120})
        room = room_update(anna)
        room_id = str(room["id"])
        proto.check(room.get("phase") == "LOBBY", "комната создана")

        proto.send_frame(boris, {"t": "JOIN_ROOM", "id": 2, "roomId": room_id})
        room_update(boris)
        room_update(anna)

        proto.send_frame(anna, {"t": "SET_READY", "id": 3, "ready": True})
        room_update(anna)
        room_update(boris)
        proto.send_frame(boris, {"t": "SET_READY", "id": 3, "ready": True})
        room_update(boris)
        room_update(anna)

        proto.send_frame(anna, {"t": "START_GAME", "id": 4})
        state_a = read_game_start(anna, anna_id, 2)
        state_b = read_game_start(boris, boris_id, 2)

        territories = state_a["state"]["territories"]
        proto.check(len(territories) == 16, "в снапшоте 16 территорий")
        proto.check(sum(1 for t in territories if t["owner"] == -1) == 10,
                    "10 нейтральных территорий")
        proto.check(sum(1 for t in territories if t["owner"] == anna_id) == 3,
                    "у анны 3 территории")
        proto.check(sum(1 for t in territories if t["owner"] == boris_id) == 3,
                    "у бориса 3 территории")
        home = next(t for t in territories if t["id"] == 0)
        proto.check(home["owner"] == anna_id and home["army"] == 3,
                    "территория 0 у анны, 3 армии")
        proto.check(state_b.get("playerId") == boris_id,
                    "личный playerId во втором GAME_STARTED")

        orders(anna, 5, 99, [])
        proto.expect_error(anna, "STALE_ROUND", 5)

        orders(anna, 6, 1, [{"from": 3, "type": "ATTACK", "to": 2, "force": 1}])
        proto.expect_error(anna, "NOT_YOUR_TERRITORY", 6)

        orders(anna, 7, 1, [{"from": 0, "type": "ATTACK", "to": 15, "force": 1}])
        proto.expect_error(anna, "NOT_ADJACENT", 7)

        orders(anna, 8, 1, [{"from": 0, "type": "ATTACK", "to": 1, "force": 0}])
        proto.expect_error(anna, "INVALID_ORDER", 8)

        orders(anna, 9, 1, [{"from": 0, "type": "HOLD"},
                            {"from": 0, "type": "SUPPORT", "to": 1}])
        proto.expect_error(anna, "INVALID_ORDER", 9)

        orders(anna, 10, 1, [])
        read_ready(anna, 1)
        read_ready(boris, 1)

        orders(boris, 5, 1, [])
        read_ready(anna, 2)
        read_ready(boris, 2)

        resolution = proto.expect(anna, "RESOLUTION")
        proto.expect(boris, "RESOLUTION")
        proto.check(resolution.get("round") == 1, "RESOLUTION раунда 1")
        events = resolution.get("events") or []
        proto.check(len(events) == 6, "6 событий дохода")
        proto.check(all(e["type"] == "INCOME" for e in events),
                    "в раунде 1 только INCOME")

        phase2 = proto.expect(anna, "PHASE_CHANGE")
        proto.check(phase2.get("round") == 2, "начался раунд 2")
        proto.expect(boris, "PHASE_CHANGE")
        read_ready(anna, 0)
        read_ready(boris, 0)

        proto.send_frame(anna, {"t": "LEAVE_ROOM", "id": 55})
        proto.expect_error(anna, "WRONG_PHASE", 55)

        orders(anna, 11, 2, [{"from": 5, "type": "ATTACK", "to": 1, "force": 4}])
        read_ready(anna, 1)
        read_ready(boris, 1)

        orders(boris, 6, 2, [])
        read_ready(anna, 2)
        read_ready(boris, 2)

        resolution2 = proto.expect(anna, "RESOLUTION")
        proto.expect(boris, "RESOLUTION")
        proto.check(resolution2.get("round") == 2, "RESOLUTION раунда 2")

        events2 = resolution2.get("events") or []
        attack = next((e for e in events2 if e["type"] == "ATTACK"), None)
        proto.check(attack is not None and attack["from"] == 5 and attack["to"] == 1
                    and attack["force"] == 4 and attack["owner"] == anna_id,
                    "ATTACK 5->1 force 4")

        captured = next((e for e in events2 if e["type"] == "CAPTURED"), None)
        proto.check(captured is not None and captured["territory"] == 1
                    and captured["owner"] == anna_id and captured["army"] == 1,
                    "CAPTURED территории 1")

        phase3 = proto.expect(anna, "PHASE_CHANGE")
        proto.check(phase3.get("round") == 3, "начался раунд 3")
        proto.expect(boris, "PHASE_CHANGE")
        read_ready(anna, 0)
        read_ready(boris, 0)

        game_over = None
        for round_number in range(3, 21):
            orders(anna, 100 + round_number, round_number, [])
            read_ready(anna, 1)
            read_ready(boris, 1)

            orders(boris, 200 + round_number, round_number, [])
            read_ready(anna, 2)
            read_ready(boris, 2)

            round_resolution = proto.expect(anna, "RESOLUTION")
            proto.check(round_resolution.get("round") == round_number,
                        "RESOLUTION раунда %d" % round_number)
            proto.expect(boris, "RESOLUTION")

            if round_number < 20:
                nxt = proto.expect(anna, "PHASE_CHANGE")
                proto.check(nxt.get("round") == round_number + 1,
                            "PHASE_CHANGE раунда %d" % (round_number + 1))
                proto.expect(boris, "PHASE_CHANGE")
                read_ready(anna, 0)
                read_ready(boris, 0)
            else:
                game_over = proto.expect(anna, "GAME_OVER")
                proto.expect(boris, "GAME_OVER")

        proto.check(game_over is not None, "GAME_OVER получен на 20-м раунде")
        proto.check(game_over.get("reason") == "round_limit", "причина: round_limit")
        proto.check(game_over.get("winner") == anna_id, "победа по территориям у анны")
        scores = game_over.get("scores") or []
        proto.check(len(scores) == 2, "в GAME_OVER два счёта")
        anna_score = next(s for s in scores if s["playerId"] == anna_id)
        proto.check(anna_score["territories"] == 4, "у анны 4 территории")

        time.sleep(1.6)
        proto.send_frame(anna, {"t": "LEAVE_ROOM", "id": 90})
        proto.send_frame(anna, {"t": "PING", "id": 91, "ts": 7})
        pong = proto.expect(anna, "PONG")
        proto.check(pong.get("id") == 91,
                    "выход из комнаты после финала принят без ошибки (Д-42)")

        elena = proto.connect(port)
        sockets.append(elena)
        elena_id = int(proto.hello(elena, "елена")["playerId"])
        fedor = proto.connect(port)
        sockets.append(fedor)
        fedor_id = int(proto.hello(fedor, "фёдор")["playerId"])

        proto.send_frame(elena, {"t": "CREATE_ROOM", "id": 2, "name": "Таймер",
                                 "maxPlayers": 2, "orderTimeoutSec": 30})
        timer_room = room_update(elena)
        timer_room_id = str(timer_room["id"])

        proto.send_frame(fedor, {"t": "JOIN_ROOM", "id": 2, "roomId": timer_room_id})
        room_update(fedor)
        room_update(elena)

        proto.send_frame(elena, {"t": "SET_READY", "id": 3, "ready": True})
        room_update(elena)
        room_update(fedor)
        proto.send_frame(fedor, {"t": "SET_READY", "id": 3, "ready": True})
        room_update(fedor)
        room_update(elena)

        proto.send_frame(elena, {"t": "START_GAME", "id": 4})
        read_game_start(elena, elena_id, 2)
        read_game_start(fedor, fedor_id, 2)

        elena.settimeout(35.0)
        fedor.settimeout(35.0)
        started = time.monotonic()
        timer_resolution = proto.expect(elena, "RESOLUTION")
        elapsed = time.monotonic() - started
        proto.check(timer_resolution.get("round") == 1,
                    "авторазрешение раунда 1 по таймеру")
        proto.check(28.0 <= elapsed <= 36.0,
                    "таймер ORDERS сработал за %.1f с" % elapsed)
        proto.expect(fedor, "RESOLUTION")

        timer_phase = proto.expect(elena, "PHASE_CHANGE")
        proto.check(timer_phase.get("round") == 2, "после таймера начался раунд 2")

        print("этап 5: все проверки пройдены")
        return 0
    except (AssertionError, OSError) as error:
        print("[FAIL] %s" % error)
        return 1
    finally:
        for sock in sockets:
            try:
                sock.close()
            except OSError:
                pass
        proto.stop_server(process, log_path)


if __name__ == "__main__":
    sys.exit(main())
