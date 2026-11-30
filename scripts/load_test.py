#!/usr/bin/env python3
"""Нагрузочный тест: сервер, 8 ботов и 2 комнаты по умолчанию."""

from __future__ import annotations

import argparse
import os
import re
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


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
    parser = argparse.ArgumentParser(description="Нагрузочный тест Risk-lite")
    parser.add_argument("--server", default=None, help="путь к risk_server")
    parser.add_argument("--bots", type=int, default=8)
    parser.add_argument("--rooms", type=int, default=2)
    parser.add_argument("--duration", type=float, default=8.0)
    parser.add_argument("--keep-log", action="store_true")
    parser.add_argument("--log", default=None)
    args = parser.parse_args()

    server_name = "risk_server.exe" if sys.platform == "win32" else "risk_server"
    server_path = Path(args.server) if args.server else ROOT / "build" / "server" / server_name
    if not server_path.exists():
        print("не найден сервер:", server_path)
        return 2

    port = free_port()
    if args.log:
        log_path = Path(args.log)
    else:
        handle, name = tempfile.mkstemp(prefix="risk_load_", suffix=".log")
        os.close(handle)
        log_path = Path(name)

    server = subprocess.Popen(
        [str(server_path), "--port", str(port), "--log", str(log_path)],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )

    try:
        wait_server(port)

        bot_script = ROOT / "client-python" / "bots" / "bot_client.py"
        env = dict(os.environ, PYTHONIOENCODING="utf-8")
        started = time.time()
        result = subprocess.run(
            [sys.executable, str(bot_script),
             "--port", str(port),
             "--bots", str(args.bots),
             "--rooms", str(args.rooms),
             "--duration", str(args.duration),
             "--quiet"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            env=env,
            timeout=args.duration + 40,
        )
        elapsed = time.time() - started
        output = (result.stdout or "").strip()
        if output:
            print(output)

        check(result.returncode == 0, "боты завершились с кодом 0")

        summary = None
        for line in output.splitlines():
            if line.startswith("BOTS_SUMMARY"):
                summary = line
        check(summary is not None, "боты напечатали BOTS_SUMMARY")

        fields = {key: int(value) for key, value in re.findall(r"(\w+)=(\d+)", summary)}
        check(fields.get("bots") == args.bots, "подключено %d ботов" % args.bots)
        check(fields.get("rooms") == args.rooms, "использовано %d комнат" % args.rooms)
        check(fields.get("errors") == 0, "боты не получили ошибок от сервера")
        check(fields.get("games_over", 0) >= args.rooms, "комнаты доиграли до GAME_OVER")
        check(fields.get("rounds", 0) >= args.rooms, "раунды разрешались")
        check(fields.get("orders", 0) > 0, "боты отправляли приказы")

        check(elapsed >= args.duration * 0.8, "нагрузка шла %.1f с" % elapsed)
        check(server.poll() is None, "сервер жив после нагрузки")

        log_text = log_path.read_text(encoding="utf-8", errors="replace")
        check(log_text.count("round 1 resolved") >= args.rooms,
              "в логе есть разрешение раунда 1 в каждой комнате")
        check(log_text.count("game over") >= args.rooms,
              "в логе есть GAME_OVER в каждой комнате")

        print("нагрузочный тест пройден: %d ботов, %d комнаты, %.1f с"
              % (args.bots, args.rooms, elapsed))
        return 0
    except (AssertionError, OSError, subprocess.SubprocessError) as error:
        print("[FAIL] %s" % error)
        return 1
    finally:
        if server.poll() is None:
            server.terminate()
            try:
                server.wait(timeout=5)
            except subprocess.TimeoutExpired:
                server.kill()
        if args.keep_log or args.log:
            print("лог сервера:", log_path)
        else:
            try:
                log_path.unlink()
            except OSError:
                pass


if __name__ == "__main__":
    sys.exit(main())
