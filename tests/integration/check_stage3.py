#!/usr/bin/env python3
"""Этап 3: рукопожатие, PING, ошибки транспорта и HELLO-таймаут."""

from __future__ import annotations

import argparse
import sys
import time

import proto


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
    try:
        proto.wait_server(port)

        sock = proto.connect(port)
        try:
            welcome = proto.hello(sock, "анна")
            proto.check(welcome.get("protocol") == 1, "WELCOME protocol=1")
            session = str(welcome.get("sessionId", ""))
            proto.check(len(session) == 32 and all(c in "0123456789abcdef" for c in session),
                        "sessionId — 32 hex-символа")
            proto.check(isinstance(welcome.get("playerId"), int),
                        "WELCOME содержит playerId")

            proto.send_frame(sock, {"t": "PING", "id": 7, "ts": 1234567890})
            pong = proto.expect(sock, "PONG")
            proto.check(pong.get("ts") == 1234567890, "PONG вернул тот же ts")
            proto.check(pong.get("id") == 7, "PONG вернул тот же id")

            bad = b"{oops}"
            proto.send_raw(sock, len(bad).to_bytes(4, "big") + bad)
            proto.expect_error(sock, "BAD_JSON")

            proto.send_frame(sock, {"t": "PING", "id": 8, "ts": 5})
            proto.expect(sock, "PONG")
            print("[ok] соединение живо после BAD_JSON")

            proto.send_frame(sock, {"t": "NO_SUCH_TYPE", "id": 9})
            proto.expect_error(sock, "UNKNOWN_TYPE")

            proto.send_frame(sock, {"t": "HELLO", "id": 10, "protocol": 1,
                                    "nickname": "снова"})
            proto.expect_error(sock, "BAD_PROTOCOL")
        finally:
            sock.close()

        sock = proto.connect(port)
        try:
            proto.send_frame(sock, {"t": "HELLO", "id": 1, "protocol": 2,
                                    "nickname": "old"})
            proto.expect_error(sock, "BAD_PROTOCOL")
        finally:
            sock.close()

        sock = proto.connect(port)
        try:
            proto.hello(sock, "bom")
            proto.send_raw(sock, bytes((0, 1, 0, 1)))
            proto.expect_error(sock, "FRAME_TOO_LARGE")
            sock.settimeout(3.0)
            proto.check(proto.is_closed(sock),
                        "соединение закрыто после FRAME_TOO_LARGE")
        finally:
            sock.close()

        sock = proto.connect(port)
        try:
            sock.settimeout(8.0)
            started = time.monotonic()
            closed = proto.is_closed(sock)
            elapsed = time.monotonic() - started
            proto.check(closed, "сервер закрыл соединение без HELLO")
            proto.check(4.5 <= elapsed <= 7.5,
                        "HELLO-таймаут сработал за %.1f с" % elapsed)
        finally:
            sock.close()

        print("этап 3: все проверки пройдены")
        return 0
    except (AssertionError, OSError) as error:
        print("[FAIL] %s" % error)
        return 1
    finally:
        proto.stop_server(process, log_path)


if __name__ == "__main__":
    sys.exit(main())
