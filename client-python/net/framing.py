"""Фрейминг протокола: 4 байта длины big-endian + JSON UTF-8."""

from __future__ import annotations

import json
import socket
import struct
from typing import Any, Dict

MAX_FRAME_SIZE = 64 * 1024


class FrameError(Exception):
    """Некорректный кадр или JSON."""


class FrameTooLarge(FrameError):
    """Кадр превышает 64 КиБ."""


def send_frame(sock: socket.socket, message: Dict[str, Any]) -> None:
    payload = json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    if len(payload) > MAX_FRAME_SIZE:
        raise FrameTooLarge(f"кадр {len(payload)} байт больше {MAX_FRAME_SIZE}")
    sock.sendall(struct.pack(">I", len(payload)) + payload)


def _recv_exact(sock: socket.socket, count: int) -> bytes:
    chunks = []
    remaining = count
    while remaining > 0:
        chunk = sock.recv(remaining)
        if not chunk:
            raise ConnectionError("соединение закрыто")
        chunks.append(chunk)
        remaining -= len(chunk)
    return b"".join(chunks)


def recv_frame(sock: socket.socket) -> Dict[str, Any]:
    header = _recv_exact(sock, 4)
    length = struct.unpack(">I", header)[0]
    if length > MAX_FRAME_SIZE:
        raise FrameTooLarge(f"кадр {length} байт больше {MAX_FRAME_SIZE}")
    payload = _recv_exact(sock, length)
    try:
        message = json.loads(payload.decode("utf-8"))
    except (UnicodeDecodeError, json.JSONDecodeError) as exc:
        raise FrameError("некорректный JSON от сервера") from exc
    if not isinstance(message, dict):
        raise FrameError("ожидался JSON-объект")
    return message
