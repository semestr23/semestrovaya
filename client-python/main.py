"""Точка входа клиента Risk-lite: окно по умолчанию, консоль по флагу --console."""

from __future__ import annotations

import argparse
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description="Risk-lite: клиент игры")
    parser.add_argument("--host", default="127.0.0.1", help="адрес сервера")
    parser.add_argument("--port", type=int, default=5555, help="порт сервера")
    parser.add_argument("--nick", default="игрок", help="ник в игре")
    parser.add_argument("--console", action="store_true",
                        help="запустить консольный клиент вместо окна")
    return parser.parse_args(argv)


def main(argv=None) -> int:
    args = parse_args(argv)
    if args.console:
        from client.app import RiskApp
        from game.state import GameState
        from net.client import GameClient
        from ui.console import enable_ansi

        enable_ansi()
        client = GameClient(args.host, args.port, args.nick)
        return RiskApp(client, GameState()).run()

    from ui.gui import run_window

    return run_window(args.host, args.port, args.nick)


if __name__ == "__main__":
    sys.exit(main())
