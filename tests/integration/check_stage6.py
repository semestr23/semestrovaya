#!/usr/bin/env python3
"""Этап 6: чат, лимиты, RESUME со снапшотом, освобождение места и удаление комнаты."""

from __future__ import annotations

import argparse
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

import proto


def new_client(port: int, nickname: str) -> dict:
    sock = proto.connect(port)
    welcome = proto.hello(sock, nickname)
    return {
        "sock": sock,
        "id": int(welcome["playerId"]),
        "session": str(welcome["sessionId"]),
        "nick": nickname,
    }


def room_update(sock, timeout: float = 3.0) -> dict:
    sock.settimeout(timeout)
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
    proto.check(started["state"].get("round") == 1
                and started["state"].get("phase") == "ORDERS",
                "GAME_STARTED: раунд 1, ORDERS")
    proto.check(len(started["state"].get("territories") or []) == 16,
                "GAME_STARTED: 16 территорий")

    phase = proto.expect(sock, "PHASE_CHANGE")
    proto.check(phase.get("phase") == "ORDERS" and phase.get("round") == 1,
                "PHASE_CHANGE: раунд 1")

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
    handle = tempfile.NamedTemporaryFile(prefix="risk_stage6_", suffix=".log",
                                         delete=False)
    log_path = handle.name
    handle.close()
    process = subprocess.Popen(
        [str(path), "--port", str(port), "--log", log_path,
         "--session-grace", "8", "--room-idle", "3"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )
    sockets = []
    try:
        proto.wait_server(port)

        anna = new_client(port, "анна")
        boris = new_client(port, "борис")
        vera = new_client(port, "вера")
        sockets += [anna["sock"], boris["sock"], vera["sock"]]

        proto.send_frame(anna["sock"], {"t": "CHAT", "id": 5, "scope": "global",
                                        "text": "привет всем"})
        for viewer in (anna, boris, vera):
            message = proto.expect(viewer["sock"], "CHAT")
            proto.check(message.get("from") == anna["id"]
                        and message.get("scope") == "global",
                        "global chat у " + viewer["nick"])
            proto.check(message.get("text") == "привет всем",
                        "текст global chat совпадает")

        proto.send_frame(anna["sock"], {"t": "CHAT", "id": 6, "scope": "player",
                                        "to": boris["id"], "text": "только тебе"})
        message = proto.expect(boris["sock"], "CHAT")
        proto.check(message.get("from") == anna["id"]
                    and message.get("scope") == "player", "PM дошёл до бориса")
        proto.check(message.get("text") == "только тебе", "текст PM совпадает")
        message = proto.expect(anna["sock"], "CHAT")
        proto.check(message.get("from") == anna["id"], "PM вернулся отправителю")

        vera["sock"].settimeout(0.4)
        got_third = True
        try:
            proto.recv_frame(vera["sock"])
        except (socket.timeout, AssertionError):
            got_third = False
        proto.check(not got_third, "третьему игроку личное сообщение не ушло")
        vera["sock"].settimeout(3.0)

        proto.send_frame(anna["sock"], {"t": "CHAT", "id": 7, "scope": "room",
                                        "text": "x"})
        proto.expect_error(anna["sock"], "BAD_PROTOCOL", 7)
        proto.send_frame(anna["sock"], {"t": "CHAT", "id": 8, "scope": "global",
                                        "text": ""})
        proto.expect_error(anna["sock"], "BAD_PROTOCOL", 8)
        proto.send_frame(anna["sock"], {"t": "CHAT", "id": 9, "scope": "player",
                                        "to": 99999, "text": "x"})
        proto.expect_error(anna["sock"], "BAD_PROTOCOL", 9)

        dmitry = new_client(port, "дмитрий")
        sockets.append(dmitry["sock"])
        for index in range(45):
            proto.send_frame(dmitry["sock"], {"t": "PING", "id": 100 + index,
                                              "ts": index})
        limited = False
        pongs = 0
        for _ in range(45):
            message = proto.recv_frame(dmitry["sock"])
            if message.get("t") == "PONG":
                pongs += 1
            elif message.get("t") == "ERROR" and message.get("code") == "RATE_LIMITED":
                limited = True
        proto.check(limited, "RATE_LIMITED сработал")
        proto.check(pongs >= 10, "часть сообщений прошла до лимита (%d PONG)" % pongs)

        proto.send_frame(anna["sock"], {"t": "CREATE_ROOM", "id": 10,
                                        "name": "Реванш", "maxPlayers": 2,
                                        "orderTimeoutSec": 120})
        room = room_update(anna["sock"])
        room_id = str(room["id"])
        proto.send_frame(boris["sock"], {"t": "JOIN_ROOM", "id": 10,
                                         "roomId": room_id})
        room_update(boris["sock"])
        room_update(anna["sock"])

        proto.send_frame(anna["sock"], {"t": "SET_READY", "id": 11, "ready": True})
        room_update(anna["sock"])
        room_update(boris["sock"])
        proto.send_frame(boris["sock"], {"t": "SET_READY", "id": 11, "ready": True})
        room_update(boris["sock"])
        room_update(anna["sock"])

        proto.send_frame(anna["sock"], {"t": "START_GAME", "id": 12})
        read_game_start(anna["sock"], anna["id"], 2)
        read_game_start(boris["sock"], boris["id"], 2)

        orders(anna["sock"], 13, 1, [])
        read_ready(anna["sock"], 1)
        read_ready(boris["sock"], 1)

        anna["sock"].close()
        connection = proto.expect(boris["sock"], "CONNECTION")
        proto.check(connection.get("playerId") == anna["id"], "CONNECTION про анну")
        proto.check(connection.get("connected") is False, "CONNECTION: connected=false")

        resumed = proto.connect(port)
        sockets.append(resumed)
        proto.send_frame(resumed, {"t": "RESUME", "id": 1, "sessionId": anna["session"]})
        welcome = proto.expect(resumed, "WELCOME")
        proto.check(welcome.get("playerId") == anna["id"],
                    "RESUME вернул тот же playerId")
        proto.check(welcome.get("sessionId") == anna["session"],
                    "RESUME вернул тот же sessionId")

        snapshot = proto.expect(resumed, "SNAPSHOT")
        proto.check(snapshot["state"].get("round") == 1
                    and snapshot["state"].get("phase") == "ORDERS",
                    "SNAPSHOT: раунд 1, ORDERS")
        proto.check(snapshot.get("submitted") is True, "SNAPSHOT: приказы уже сданы")
        proto.check(len(snapshot.get("yourDraft") or []) == 0, "SNAPSHOT: черновик пуст")
        self_player = next((p for p in snapshot["state"]["players"]
                            if p["id"] == anna["id"]), None)
        proto.check(self_player is not None and self_player.get("connected") is True,
                    "SNAPSHOT: connected=true после возврата")

        phase = proto.expect(resumed, "PHASE_CHANGE")
        proto.check(phase.get("round") == 1, "PHASE_CHANGE после RESUME")
        read_ready(resumed, 1)

        connection = proto.expect(boris["sock"], "CONNECTION")
        proto.check(connection.get("playerId") == anna["id"],
                    "CONNECTION про анну после возврата")
        proto.check(connection.get("connected") is True, "CONNECTION: connected=true")

        orders(boris["sock"], 14, 1, [])
        read_ready(resumed, 2)
        read_ready(boris["sock"], 2)
        resolution = proto.expect(resumed, "RESOLUTION")
        proto.check(resolution.get("round") == 1, "RESOLUTION раунда 1 после реконнекта")
        proto.expect(boris["sock"], "RESOLUTION")
        phase = proto.expect(resumed, "PHASE_CHANGE")
        proto.check(phase.get("round") == 2, "раунд 2 после реконнекта")
        proto.expect(boris["sock"], "PHASE_CHANGE")
        read_ready(resumed, 0)
        read_ready(boris["sock"], 0)

        elena = new_client(port, "елена")
        fedor = new_client(port, "фёдор")
        sockets += [elena["sock"], fedor["sock"]]

        proto.send_frame(elena["sock"], {"t": "CREATE_ROOM", "id": 10,
                                         "name": "Ожидание", "maxPlayers": 2,
                                         "orderTimeoutSec": 90})
        room = room_update(elena["sock"])
        room_wait = str(room["id"])
        proto.send_frame(fedor["sock"], {"t": "JOIN_ROOM", "id": 10,
                                         "roomId": room_wait})
        room_update(fedor["sock"])
        room_update(elena["sock"])

        elena["sock"].close()
        connection = proto.expect(fedor["sock"], "CONNECTION")
        proto.check(connection.get("playerId") == elena["id"]
                    and connection.get("connected") is False,
                    "лобби: CONNECTION false")
        view = room_update(fedor["sock"])
        proto.check(len(view["players"]) == 2, "лобби: место сохранено")
        elena_in_room = next((p for p in view["players"] if p["id"] == elena["id"]), None)
        proto.check(elena_in_room is not None and elena_in_room.get("connected") is False,
                    "лобби: connected=false")

        view = room_update(fedor["sock"], timeout=12.0)
        proto.check(len(view["players"]) == 1, "через 8 с место освобождено")
        proto.check(not any(p["id"] == elena["id"] for p in view["players"]),
                    "елены больше нет в комнате")

        expired = proto.connect(port)
        sockets.append(expired)
        proto.send_frame(expired, {"t": "RESUME", "id": 1, "sessionId": elena["session"]})
        proto.expect_error(expired, "SESSION_EXPIRED", 1)

        proto.send_frame(fedor["sock"], {"t": "LEAVE_ROOM", "id": 12})
        time.sleep(0.1)

        galina = new_client(port, "галина")
        igor = new_client(port, "игорь")
        sockets += [galina["sock"], igor["sock"]]

        proto.send_frame(galina["sock"], {"t": "CREATE_ROOM", "id": 10,
                                          "name": "Пустая", "maxPlayers": 2,
                                          "orderTimeoutSec": 90})
        room = room_update(galina["sock"])
        room_idle = str(room["id"])
        proto.send_frame(igor["sock"], {"t": "JOIN_ROOM", "id": 10,
                                        "roomId": room_idle})
        room_update(igor["sock"])
        room_update(galina["sock"])

        galina["sock"].close()
        igor["sock"].close()
        time.sleep(5)

        checker = new_client(port, "проверка")
        sockets.append(checker["sock"])
        proto.send_frame(checker["sock"], {"t": "LIST_ROOMS", "id": 2})
        listing = proto.expect(checker["sock"], "ROOM_LIST")
        proto.check(not any(r["id"] == room_idle for r in listing.get("rooms", [])),
                    "комната удалена после 3 с простоя")

        print("этап 6: все проверки пройдены")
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
