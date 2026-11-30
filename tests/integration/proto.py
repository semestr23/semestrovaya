"""Общие помощники интеграционных проверок: сырые кадры поверх TCP."""

from __future__ import annotations

import json
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def server_path(explicit: str = "") -> Path:
    if explicit:
        return Path(explicit).resolve()
    name = "risk_server.exe" if sys.platform == "win32" else "risk_server"
    return ROOT / "build" / "server" / name


def free_port() -> int:
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as probe:
        probe.bind(("127.0.0.1", 0))
        return probe.getsockname()[1]


def wait_server(port: int, timeout: float = 6.0) -> None:
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return
        except OSError:
            time.sleep(0.1)
    raise AssertionError("сервер не поднялся на порту %d" % port)


def start_server(path: Path, port: int) -> "tuple[subprocess.Popen, str]":
    handle = tempfile.NamedTemporaryFile(prefix="risk_check_", suffix=".log", delete=False)
    log_path = handle.name
    handle.close()
    process = subprocess.Popen(
        [str(path), "--port", str(port), "--log", log_path],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.STDOUT,
    )
    return process, log_path


def stop_server(process: "subprocess.Popen | None", log_path: str = "") -> None:
    if process is not None:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
    if log_path:
        try:
            Path(log_path).unlink()
        except OSError:
            pass


def check(condition, message: str) -> None:
    if not condition:
        raise AssertionError(message)
    print("[ok] " + message)


def connect(port: int, timeout: float = 3.0) -> socket.socket:
    sock = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    sock.settimeout(timeout)
    return sock


def send_raw(sock: socket.socket, data: bytes) -> None:
    sock.sendall(data)


def send_frame(sock: socket.socket, payload: dict) -> None:
    body = json.dumps(payload, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    sock.sendall(struct.pack(">I", len(body)) + body)


def recv_exact(sock: socket.socket, count: int) -> bytes:
    chunks = bytearray()
    while len(chunks) < count:
        chunk = sock.recv(count - len(chunks))
        if not chunk:
            raise AssertionError("соединение закрыто")
        chunks.extend(chunk)
    return bytes(chunks)


def recv_frame(sock: socket.socket) -> dict:
    header = recv_exact(sock, 4)
    length = struct.unpack(">I", header)[0]
    return json.loads(recv_exact(sock, length).decode("utf-8"))


def expect(sock: socket.socket, message_type: str) -> dict:
    message = recv_frame(sock)
    check(message.get("t") == message_type,
          "получено %s (ожидалось %s)" % (message.get("t"), message_type))
    return message


def expect_error(sock: socket.socket, code: str, request_id: "int | None" = None) -> dict:
    message = expect(sock, "ERROR")
    check(message.get("code") == code,
          "код %s (ожидалось %s)" % (message.get("code"), code))
    if request_id is not None:
        check(message.get("id") == request_id,
              "ERROR id=%s совпадает с запросом %s" % (message.get("id"), request_id))
    return message


def hello(sock: socket.socket, nickname: str = "tester", protocol: int = 1) -> dict:
    send_frame(sock, {"t": "HELLO", "id": 1, "protocol": protocol, "nickname": nickname})
    return expect(sock, "WELCOME")


def is_closed(sock: socket.socket) -> bool:
    try:
        return sock.recv(1) == b""
    except socket.timeout:
        return False
    except OSError:
        return True
