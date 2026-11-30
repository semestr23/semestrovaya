#!/usr/bin/env python3
"""Интеграционная проверка этапа 3: фрейминг, HELLO/WELCOME, PING, ошибки.

Запускает собранный сервер, подключается обычным сокетом и проверяет
поведение протокола. Скрипт автономный, использует только стандартную библиотеку.

Пример:
    python tests/integration/smoke_stage3.py --server build/server/risk_server.exe
"""

import argparse
import json
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time

MAX_FRAME = 64 * 1024


class CheckFailure(AssertionError):
    pass


def check(condition, message):
    if not condition:
        raise CheckFailure(message)
    print("[ok] " + message)


def free_port():
    sock = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]
    sock.close()
    return port


def send_frame(sock, obj):
    payload = json.dumps(obj, ensure_ascii=False).encode("utf-8")
    sock.sendall(struct.pack(">I", len(payload)) + payload)


def send_raw(sock, data):
    sock.sendall(data)


def recv_exact(sock, count):
    chunks = b""
    while len(chunks) < count:
        chunk = sock.recv(count - len(chunks))
        if not chunk:
            raise EOFError("connection closed")
        chunks += chunk
    return chunks


def recv_frame(sock, timeout=3.0):
    sock.settimeout(timeout)
    length = struct.unpack(">I", recv_exact(sock, 4))[0]
    payload = recv_exact(sock, length)
    return json.loads(payload.decode("utf-8"))


def expect_type(sock, expected, timeout=3.0):
    message = recv_frame(sock, timeout)
    check(message.get("t") == expected,
          "получено %s (ожидалось %s)" % (message.get("t"), expected))
    return message


def expect_error(sock, code, timeout=3.0):
    message = expect_type(sock, "ERROR", timeout)
    check(message.get("code") == code,
          "код ошибки %s (ожидалось %s)" % (message.get("code"), code))
    return message


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), timeout=3.0)
    sock.settimeout(3.0)
    return sock


def hello(sock, nickname="tester", protocol=1, request_id=1):
    send_frame(sock, {"t": "HELLO", "id": request_id, "protocol": protocol, "nickname": nickname})
    return expect_type(sock, "WELCOME")


def wait_for_server(port, deadline=5.0):
    started = time.time()
    while time.time() - started < deadline:
        try:
            probe = connect(port)
            probe.close()
            return
        except OSError:
            time.sleep(0.1)
    raise CheckFailure("сервер не поднялся на порту %d" % port)


def expect_closed(sock, timeout=3.0):
    sock.settimeout(timeout)
    try:
        data = sock.recv(1)
    except socket.timeout:
        raise CheckFailure("соединение не закрыто за %.1f с" % timeout)
    except ConnectionResetError:
        return
    check(data == b"", "соединение закрыто")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--server", default=None, help="путь к собранному risk_server")
    parser.add_argument("--keep-log", action="store_true")
    args = parser.parse_args()

    if args.server is None:
        candidate = "build/server/risk_server.exe" if os.name == "nt" else "build/server/risk_server"
        args.server = candidate

    if not os.path.exists(args.server):
        print("не найден сервер: %s (соберите проект)" % args.server)
        return 2

    port = free_port()
    log_file = tempfile.NamedTemporaryFile(prefix="risk_stage3_", suffix=".log", delete=False)
    log_path = log_file.name
    log_file.close()

    server = subprocess.Popen(
        [args.server, "--port", str(port), "--log", log_path],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )

    failed = False
    try:
        wait_for_server(port)

        with connect(port) as sock:
            welcome = hello(sock, "анна")
            check(welcome.get("protocol") == 1, "WELCOME protocol=1")
            session_id = welcome.get("sessionId", "")
            check(len(session_id) == 32 and all(c in "0123456789abcdef" for c in session_id),
                  "sessionId — 32 hex-символа")
            check(isinstance(welcome.get("playerId"), int), "WELCOME содержит playerId")

            send_frame(sock, {"t": "PING", "id": 7, "ts": 1234567890})
            pong = expect_type(sock, "PONG")
            check(pong.get("ts") == 1234567890, "PONG вернул тот же ts")
            check(pong.get("id") == 7, "PONG вернул тот же id")

            send_raw(sock, struct.pack(">I", 6) + b"{oops}")
            expect_error(sock, "BAD_JSON")

            send_frame(sock, {"t": "PING", "id": 8, "ts": 5})
            expect_type(sock, "PONG")
            print("[ok] соединение живо после BAD_JSON")

            send_frame(sock, {"t": "NO_SUCH_TYPE", "id": 9})
            expect_error(sock, "UNKNOWN_TYPE")

            send_frame(sock, {"t": "HELLO", "id": 10, "protocol": 1, "nickname": "снова"})
            expect_error(sock, "BAD_PROTOCOL")

        with connect(port) as sock:
            send_frame(sock, {"t": "HELLO", "id": 1, "protocol": 2, "nickname": "old"})
            expect_error(sock, "BAD_PROTOCOL")

        with connect(port) as sock:
            hello(sock, "bom")
            send_raw(sock, struct.pack(">I", MAX_FRAME + 1))
            expect_error(sock, "FRAME_TOO_LARGE")
            expect_closed(sock)

        with connect(port) as sock:
            started = time.time()
            expect_closed(sock, timeout=7.0)
            elapsed = time.time() - started
            check(4.5 <= elapsed <= 7.5, "HELLO-таймаут сработал за %.1f с" % elapsed)

        print("этап 3: все проверки пройдены")
    except (CheckFailure, EOFError, OSError, ValueError) as error:
        failed = True
        print("[FAIL] %s" % error)
    finally:
        server.terminate()
        try:
            server.wait(timeout=5)
        except subprocess.TimeoutExpired:
            server.kill()
        if not args.keep_log and os.path.exists(log_path):
            os.remove(log_path)

    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
