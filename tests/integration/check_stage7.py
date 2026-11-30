#!/usr/bin/env python3
"""Интеграционная проверка Python-клиента: лобби, партия, чат, реконнект.

Запускает собранный сервер и работает с ним через client-python.
Только стандартная библиотека; путь к серверу можно задать через --server.
"""

from __future__ import annotations

import argparse
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "client-python"))

from game.state import GameState  # noqa: E402
from net.client import GameClient  # noqa: E402
from ui.console import (  # noqa: E402
    format_chat,
    format_error,
    format_event,
    render_map,
    render_players,
)


def check(condition, message):
    if not condition:
        raise AssertionError(message)
    print("[ok] " + message)


def free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def wait_server(port, deadline=6.0):
    started = time.time()
    while time.time() - started < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return
        except OSError:
            time.sleep(0.1)
    raise AssertionError("сервер не поднялся на порту %d" % port)


def expect(client, message_type, timeout=5.0):
    message = client.wait_for(message_type, timeout)
    check(message.get("t") == message_type, "получено " + str(message.get("t")))
    return message


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default=None, help="путь к risk_server")
    args = parser.parse_args()

    server_name = "risk_server.exe" if sys.platform == "win32" else "risk_server"
    server_path = Path(args.server) if args.server else ROOT / "build" / "server" / server_name
    if not server_path.exists():
        print("не найден сервер:", server_path)
        return 2

    port = free_port()
    log_file = tempfile.NamedTemporaryFile(prefix="risk_stage7_", suffix=".log", delete=False)
    log_path = log_file.name
    log_file.close()

    server = subprocess.Popen(
        [str(server_path), "--port", str(port), "--log", log_path],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )

    anna = None
    boris = None
    resumed = None
    try:
        wait_server(port)

        anna = GameClient("127.0.0.1", port, "анна")
        welcome = anna.connect()
        check(welcome.get("playerId", -1) >= 0, "анна подключилась")
        boris = GameClient("127.0.0.1", port, "борис")
        boris.connect()
        check(boris.player_id != anna.player_id, "playerId уникальны")

        anna.send("CREATE_ROOM", name="Клиент", maxPlayers=2, orderTimeoutSec=60)
        room = expect(anna, "ROOM_UPDATE")["room"]
        check(room["hostId"] == anna.player_id, "комната создана хостом")
        room_id = room["id"]

        boris.send("JOIN_ROOM", roomId=room_id)
        expect(boris, "ROOM_UPDATE")
        expect(anna, "ROOM_UPDATE")

        boris.send("SET_READY", ready=True)
        expect(boris, "ROOM_UPDATE")
        expect(anna, "ROOM_UPDATE")
        anna.send("SET_READY", ready=True)
        expect(anna, "ROOM_UPDATE")
        expect(boris, "ROOM_UPDATE")

        anna.send("START_GAME")
        started = expect(anna, "GAME_STARTED")
        expect(anna, "PHASE_CHANGE")
        expect(anna, "READY_STATE")
        expect(boris, "GAME_STARTED")
        expect(boris, "PHASE_CHANGE")
        expect(boris, "READY_STATE")

        state = GameState()
        state.load(started["state"], started["playerId"])
        check(len(state.territories) == 16, "в состоянии 16 территорий")
        check(len(state.own_territories()) == 3, "у анны 3 территории")
        check(state.is_mine(0), "территория 0 принадлежит анне")
        check(render_map(state).count("\n") == 3, "карта рисуется в 4 строки")
        check("[00:A=3]" in render_map(state), "клетка карты в формате [07:a=5]")
        check("анна" in render_players(state), "список игроков содержит ник")

        check(state.validate_attack(0, 1, 1) is None, "клиентская валидация атаки")
        check(state.validate_attack(0, 15, 1) is not None, "несмежная цель отклонена")
        check(state.validate_attack(1, 0, 1) is not None, "чужая территория отклонена")
        problem = state.validate_attack(0, 1, 9)
        check(problem is not None and "гарнизон" in problem, "превышение гарнизона отклонено")

        state.set_order({"from": 0, "type": "ATTACK", "to": 1, "force": 3})
        check(state.orders_payload() == [{"from": 0, "type": "ATTACK", "to": 1, "force": 3}],
              "черновик приказа собирается")
        state.clear_draft()

        anna.send("SUBMIT_ORDERS", round=1, orders=[])
        ready_a = expect(anna, "READY_STATE")
        ready_b = expect(boris, "READY_STATE")
        check(ready_a["mask"] == [anna.player_id] and ready_b["mask"] == [anna.player_id],
              "READY_STATE содержит playerId сдавшего")

        boris.send("SUBMIT_ORDERS", round=1, orders=[])
        expect(anna, "READY_STATE")
        expect(boris, "READY_STATE")
        resolution = expect(anna, "RESOLUTION")
        expect(boris, "RESOLUTION")
        phase = expect(anna, "PHASE_CHANGE")
        expect(boris, "PHASE_CHANGE")
        expect(anna, "READY_STATE")
        expect(boris, "READY_STATE")

        check(resolution["round"] == 1, "RESOLUTION раунда 1")
        income = [event for event in resolution["events"] if event["type"] == "INCOME"]
        check(len(income) == 6, "6 событий дохода")
        state.apply_resolution(resolution["events"])
        state.begin_round(phase["round"], phase["deadlineMs"])
        check(state.round == 2, "клиент перешёл в раунд 2")
        check(state.army_of(0) == 4, "доход применён к карте")

        event_text = format_event(
            {"type": "CAPTURED", "territory": 1, "owner": anna.player_id, "army": 2},
            state,
        )
        check("01" in event_text and "захвачена" in event_text, "событие форматируется")
        check("заполнена" in format_error({"code": "ROOM_FULL"}), "ошибка переводится")

        anna.send("CHAT", scope="global", text="привет")
        chat_a = expect(anna, "CHAT")
        chat_b = expect(boris, "CHAT")
        check(chat_a["text"] == "привет" and chat_b["text"] == "привет",
              "global chat доставлен обоим")
        check("анна" in format_chat(chat_b, state), "чат форматируется с ником")

        anna.send("CHAT", scope="player", to=boris.player_id, text="лично")
        private_b = expect(boris, "CHAT")
        private_a = expect(anna, "CHAT")
        check(private_b["text"] == "лично" and private_a["text"] == "лично",
              "личное сообщение и эхо")

        anna.close()
        connection = expect(boris, "CONNECTION")
        check(connection["playerId"] == anna.player_id and connection["connected"] is False,
              "CONNECTION false после обрыва")

        resumed = GameClient("127.0.0.1", port, "анна")
        resumed.session_id = anna.session_id
        welcome_resume = resumed.resume()
        check(welcome_resume["playerId"] == anna.player_id, "RESUME вернул тот же playerId")
        snapshot = expect(resumed, "SNAPSHOT")
        check(snapshot["state"]["round"] == 2, "SNAPSHOT на раунде 2")
        check(snapshot["submitted"] is False, "SNAPSHOT: приказы не сданы")
        expect(resumed, "PHASE_CHANGE")
        expect(resumed, "READY_STATE")
        connection = expect(boris, "CONNECTION")
        check(connection["connected"] is True, "CONNECTION true после возврата")

        resumed_state = GameState()
        resumed_state.load_snapshot(snapshot, resumed.player_id)
        check(len(resumed_state.own_territories()) == 3, "состояние восстановлено из SNAPSHOT")

        resumed.send("SUBMIT_ORDERS", round=2, orders=[])
        expect(resumed, "READY_STATE")
        expect(boris, "READY_STATE")
        boris.send("SUBMIT_ORDERS", round=2, orders=[])
        expect(resumed, "READY_STATE")
        expect(boris, "READY_STATE")
        resolution2 = expect(resumed, "RESOLUTION")
        expect(boris, "RESOLUTION")
        check(resolution2["round"] == 2, "RESOLUTION раунда 2 после реконнекта")
        expect(resumed, "PHASE_CHANGE")
        expect(boris, "PHASE_CHANGE")
        expect(resumed, "READY_STATE")
        expect(boris, "READY_STATE")

        resumed.send("LEAVE_ROOM")
        error = expect(resumed, "ERROR")
        check(error["code"] == "WRONG_PHASE", "выход из идущей игры запрещён")

        env = dict(os.environ, PYTHONIOENCODING="utf-8")
        entry = subprocess.run(
            [sys.executable, str(ROOT / "client-python" / "main.py"), "--console",
             "--port", str(port), "--nick", "смоук"],
            input="quit\n",
            text=True,
            capture_output=True,
            timeout=20,
            encoding="utf-8",
            env=env,
        )
        check(entry.returncode == 0, "main.py завершился с кодом 0")
        check("Подключено" in entry.stdout, "main.py подключился к серверу")

        print("этап 7: все проверки пройдены")
        return 0
    except (AssertionError, OSError, RuntimeError, subprocess.SubprocessError) as error:
        print("[FAIL] %s" % error)
        return 1
    finally:
        for client in (anna, boris, resumed):
            if client is not None:
                client.close()
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
        try:
            Path(log_path).unlink()
        except OSError:
            pass


if __name__ == "__main__":
    sys.exit(main())
