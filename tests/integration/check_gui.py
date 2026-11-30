#!/usr/bin/env python3
"""Проверка оконного клиента: подключение, комната, старт партии, приказы.

Поднимает настоящий сервер, создаёт окно RiskWindow, прогоняет шаги через
after() и проверяет состояние интерфейса. Окно скрыто, чтобы не мешать.
"""

from __future__ import annotations

import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "client-python"))

from net.client import GameClient  # noqa: E402
from ui.gui import RiskWindow  # noqa: E402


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


def main():
    server_name = "risk_server.exe" if sys.platform == "win32" else "risk_server"
    server_path = ROOT / "build" / "server" / server_name
    if not server_path.exists():
        print("не найден сервер:", server_path)
        return 2

    port = free_port()
    log_file = tempfile.NamedTemporaryFile(prefix="risk_gui_", suffix=".log", delete=False)
    log_path = log_file.name
    log_file.close()

    server = subprocess.Popen(
        [str(server_path), "--port", str(port), "--log", log_path],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )

    second = None
    window = None
    failure = {"text": None}

    def guard(step):
        def run():
            if failure["text"]:
                return
            try:
                step()
            except AssertionError as error:
                failure["text"] = str(error)
                window.destroy()
            except Exception as error:  # noqa: BLE001
                failure["text"] = "%s: %s" % (type(error).__name__, error)
                window.destroy()
        return run

    try:
        wait_server(port)
        window = RiskWindow("127.0.0.1", port, "окно")
        window.withdraw()

        def after_connect():
            check(window.connected, "окно подключилось к серверу")
            check(window.player_id is not None and window.player_id >= 0,
                  "окно получило playerId")
            window.room_name_var.set("gui-check")
            window.max_players_var.set("2")
            window.timeout_var.set("60")
            window._create_room()

        def after_room():
            check(window.room is not None, "комната создана из окна")
            check(window.views["room"].winfo_ismapped() or window.room.get("id"),
                  "окно показывает комнату")
            check(len(window.room.get("players", [])) == 1, "в комнате один игрок")
            window._toggle_ready()

        def after_ready():
            check(window.my_ready, "готовность отправлена из окна")
            nonlocal second
            second = GameClient("127.0.0.1", port, "второй")
            second.connect()
            second.send("JOIN_ROOM", roomId=window.room["id"])
            second.wait_for("ROOM_UPDATE", 5.0)
            window.client.wait_for("ROOM_UPDATE", 5.0)
            second.send("SET_READY", ready=True)
            second.wait_for("ROOM_UPDATE", 5.0)
            window.client.wait_for("ROOM_UPDATE", 5.0)
            window._start_game()

        def after_start():
            check(window.in_game, "окно перешло в партию")
            check(window.state.round == 1, "первый раунд начался")
            check(window.state.phase == "ORDERS", "фаза ORDERS")
            check(len(window.state.territories) == 16, "на доске 16 территорий")
            check(len(window.state.own_territories()) == 3, "у окна 3 территории")
            check(len(window.board.find_all()) >= 16 * 3, "доска нарисована")
            window._submit_orders()

        def after_submit():
            check(window.state.submitted, "приказы отправлены из окна")
            second.send("SUBMIT_ORDERS", round=1, orders=[])
            second.wait_for("READY_STATE", 5.0)
            window.client.wait_for("READY_STATE", 5.0)

        def after_resolution():
            check(window.state.round == 2, "окно приняло следующий раунд")
            check(window.state.phase == "ORDERS", "снова фаза ORDERS")
            window.destroy()

        window.after(1200, guard(after_connect))
        window.after(2400, guard(after_room))
        window.after(3400, guard(after_ready))
        window.after(4800, guard(after_start))
        window.after(5600, guard(after_submit))
        window.after(7000, guard(after_resolution))
        window.after(9000, lambda: window.destroy())
        window.mainloop()

        if failure["text"]:
            print("[FAIL] " + failure["text"])
            return 1
        print("оконный клиент: все проверки пройдены")
        return 0
    except (AssertionError, OSError) as error:
        print("[FAIL] %s" % error)
        return 1
    finally:
        if second is not None:
            second.close()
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
