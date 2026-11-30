#!/usr/bin/env python3
"""Этап 4: комнаты, вход, готовность, хост, лимиты и удаление пустой комнаты."""

from __future__ import annotations

import argparse
import sys
import time

import proto


def room_update(sock) -> dict:
    message = proto.expect(sock, "ROOM_UPDATE")
    proto.check(message.get("id") == 0, "ROOM_UPDATE — broadcast с id=0")
    return message["room"]


def find_player(room: dict, player_id: int) -> dict:
    for player in room.get("players", []):
        if player.get("id") == player_id:
            return player
    return {}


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
        vera = proto.connect(port)
        sockets.append(vera)
        vera_id = int(proto.hello(vera, "вера")["playerId"])
        proto.check(len({anna_id, boris_id, vera_id}) == 3, "playerId уникальны")

        proto.send_frame(anna, {"t": "CREATE_ROOM", "id": 2, "name": "Комната 1",
                                "maxPlayers": 2, "orderTimeoutSec": 90})
        room = room_update(anna)
        room1 = str(room["id"])
        proto.check(len(room1) == 6, "id комнаты — 6 символов")
        proto.check(room.get("phase") == "LOBBY", "комната создана в фазе LOBBY")
        proto.check(room.get("hostId") == anna_id, "хост — создатель")
        proto.check(len(room.get("players", [])) == 1, "в комнате один игрок")
        proto.check(room.get("name") == "Комната 1", "имя комнаты сохранено")

        proto.send_frame(boris, {"t": "LIST_ROOMS", "id": 2})
        listing = proto.expect(boris, "ROOM_LIST")
        entry = next((r for r in listing.get("rooms", []) if r.get("id") == room1), None)
        proto.check(entry is not None, "комната видна в ROOM_LIST")
        proto.check(entry["players"] == 1 and entry["maxPlayers"] == 2,
                    "ROOM_LIST: 1/2 игроков")
        proto.check(entry["hostId"] == anna_id, "ROOM_LIST: верный hostId")
        proto.check(entry["phase"] == "LOBBY", "ROOM_LIST: фаза LOBBY")

        proto.send_frame(boris, {"t": "JOIN_ROOM", "id": 3, "roomId": room1})
        boris_view = room_update(boris)
        anna_view = room_update(anna)
        proto.check(len(boris_view["players"]) == 2 and len(anna_view["players"]) == 2,
                    "оба видят двух игроков")
        proto.check(find_player(anna_view, boris_id).get("nickname") == "борис",
                    "ник нового игрока виден хосту")

        proto.send_frame(boris, {"t": "SET_READY", "id": 4, "ready": True})
        room_update(boris)
        anna_view = room_update(anna)
        proto.check(find_player(anna_view, boris_id).get("ready") is True,
                    "готовность бориса видна хосту")
        proto.check(find_player(anna_view, anna_id).get("ready") is False,
                    "хост ещё не готов")

        proto.send_frame(boris, {"t": "START_GAME", "id": 5})
        proto.expect_error(boris, "NOT_HOST", 5)

        proto.send_frame(anna, {"t": "START_GAME", "id": 5})
        proto.expect_error(anna, "WRONG_PHASE", 5)

        proto.send_frame(anna, {"t": "SET_READY", "id": 6, "ready": True})
        room_update(anna)
        boris_view = room_update(boris)
        proto.check(find_player(boris_view, anna_id).get("ready") is True, "хост готов")

        proto.send_frame(anna, {"t": "LEAVE_ROOM", "id": 8})
        boris_view = room_update(boris)
        proto.check(len(boris_view["players"]) == 1, "после выхода хоста остался один игрок")
        proto.check(boris_view.get("hostId") == boris_id, "хост перешёл к борису")

        proto.send_frame(anna, {"t": "SET_READY", "id": 9, "ready": True})
        proto.expect_error(anna, "NOT_IN_ROOM", 9)

        proto.send_frame(boris, {"t": "LEAVE_ROOM", "id": 10})
        time.sleep(0.1)
        proto.send_frame(vera, {"t": "LIST_ROOMS", "id": 4})
        listing = proto.expect(vera, "ROOM_LIST")
        proto.check(not any(r.get("id") == room1 for r in listing.get("rooms", [])),
                    "пустая комната удалена из списка")

        proto.send_frame(vera, {"t": "CREATE_ROOM", "id": 5, "name": "Полная",
                                "maxPlayers": 2, "orderTimeoutSec": 60})
        room = room_update(vera)
        room2 = str(room["id"])
        proto.send_frame(anna, {"t": "JOIN_ROOM", "id": 11, "roomId": room2})
        room_update(anna)
        vera_view = room_update(vera)
        proto.check(len(vera_view["players"]) == 2, "вторая комната заполнена до двух")

        proto.send_frame(boris, {"t": "JOIN_ROOM", "id": 12, "roomId": room2})
        proto.expect_error(boris, "ROOM_FULL", 12)

        proto.send_frame(anna, {"t": "CREATE_ROOM", "id": 13, "name": "Ещё",
                                "maxPlayers": 2, "orderTimeoutSec": 90})
        proto.expect_error(anna, "BAD_PROTOCOL", 13)

        proto.send_frame(boris, {"t": "JOIN_ROOM", "id": 14, "roomId": "ZZZZZZ"})
        proto.expect_error(boris, "ROOM_NOT_FOUND", 14)

        proto.send_frame(boris, {"t": "CREATE_ROOM", "id": 15, "name": "Передача",
                                 "maxPlayers": 2, "orderTimeoutSec": 90})
        room = room_update(boris)
        room3 = str(room["id"])

        dmitry = proto.connect(port)
        sockets.append(dmitry)
        dmitry_id = int(proto.hello(dmitry, "дмитрий")["playerId"])
        proto.send_frame(dmitry, {"t": "JOIN_ROOM", "id": 6, "roomId": room3})
        dmitry_view = room_update(dmitry)
        room_update(boris)
        proto.check(len(dmitry_view["players"]) == 2, "дмитрий вошёл в третью комнату")

        proto.send_frame(boris, {"t": "LEAVE_ROOM", "id": 16})
        dmitry_view = room_update(dmitry)
        proto.check(dmitry_view.get("hostId") == dmitry_id, "хост перешёл к дмитрию")

        proto.send_frame(dmitry, {"t": "LEAVE_ROOM", "id": 7})
        time.sleep(0.1)
        proto.send_frame(boris, {"t": "SET_READY", "id": 17, "ready": True})
        proto.expect_error(boris, "NOT_IN_ROOM", 17)

        proto.send_frame(boris, {"t": "LIST_ROOMS", "id": 18})
        listing = proto.expect(boris, "ROOM_LIST")
        ids = [r.get("id") for r in listing.get("rooms", [])]
        proto.check(ids == [room2], "в списке осталась только вторая комната")

        print("этап 4: все проверки пройдены")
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
