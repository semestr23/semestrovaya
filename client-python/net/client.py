"""TCP-клиент: фоновый поток чтения, очередь сообщений, синхронный API."""

from __future__ import annotations

import queue
import socket
import threading
import time
from typing import Any, Dict, Iterable, List, Optional, Set

from net.framing import FrameError, FrameTooLarge, recv_frame, send_frame


class ClientError(Exception):
    """Ошибка клиента или отказ сервера."""

    def __init__(self, message: str, code: Optional[str] = None):
        super().__init__(message)
        self.code = code


class ConnectionLost(ClientError):
    """Соединение разорвано."""


class SessionExpired(ClientError):
    """Сервер больше не помнит сессию."""


class GameClient:
    def __init__(self, host: str, port: int, nickname: str):
        self.host = host
        self.port = port
        self.nickname = nickname
        self.session_id: Optional[str] = None
        self.player_id: Optional[int] = None

        self._sock: Optional[socket.socket] = None
        self._reader: Optional[threading.Thread] = None
        self._incoming: "queue.Queue[Optional[Dict[str, Any]]]" = queue.Queue()
        self._pending: List[Dict[str, Any]] = []
        self._send_lock = threading.Lock()
        self._reader_stop = threading.Event()
        self._closed = threading.Event()
        self._next_id = 1

    # ------------------------------------------------------------------ connect

    def connect(self, timeout: float = 5.0) -> Dict[str, Any]:
        self._open_socket(timeout)
        self._start_reader()
        try:
            self.send("HELLO", protocol=1, nickname=self.nickname)
            message = self._wait_message({"WELCOME", "ERROR"}, timeout)
            if message.get("t") == "ERROR":
                raise ClientError(message.get("msg", "сервер отклонил HELLO"),
                                  message.get("code"))
            self.session_id = message.get("sessionId")
            self.player_id = int(message.get("playerId", -1))
            return message
        except Exception:
            self.close()
            raise

    def resume(self, timeout: float = 5.0) -> Dict[str, Any]:
        if not self.session_id:
            raise ClientError("нет сохранённой сессии")
        self._open_socket(timeout)
        self._start_reader()
        try:
            self.send("RESUME", sessionId=self.session_id)
            message = self._wait_message({"WELCOME", "ERROR"}, timeout)
            if message.get("t") == "ERROR":
                code = message.get("code")
                text = message.get("msg", "не удалось восстановить сессию")
                if code == "SESSION_EXPIRED":
                    raise SessionExpired(text, code)
                raise ClientError(text, code)
            self.player_id = int(message.get("playerId", self.player_id or -1))
            return message
        except Exception:
            self.close()
            raise

    def _open_socket(self, timeout: float) -> None:
        self.close()
        sock = socket.create_connection((self.host, self.port), timeout=timeout)
        sock.settimeout(None)
        self._sock = sock
        self._incoming = queue.Queue()
        self._pending = []
        self._closed.clear()
        self._reader_stop.clear()

    def _start_reader(self) -> None:
        self._reader = threading.Thread(target=self._read_loop, name="risk-reader", daemon=True)
        self._reader.start()

    def _read_loop(self) -> None:
        sock = self._sock
        incoming = self._incoming
        try:
            while not self._reader_stop.is_set():
                message = recv_frame(sock)
                if message.get("t") == "PING":
                    self._send_safe({"t": "PONG", "id": 0, "ts": message.get("ts", 0)})
                    continue
                incoming.put(message)
        except (OSError, ConnectionError, FrameError, FrameTooLarge):
            pass
        finally:
            self._closed.set()
            incoming.put(None)

    # --------------------------------------------------------------------- send

    def send(self, message_type: str, **fields: Any) -> int:
        with self._send_lock:
            if self._sock is None or self._closed.is_set():
                raise ConnectionLost("соединение закрыто")
            request_id = self._next_id
            self._next_id += 1
            payload = {"t": message_type, "id": request_id}
            payload.update(fields)
            try:
                send_frame(self._sock, payload)
            except OSError as exc:
                raise ConnectionLost(str(exc)) from exc
            return request_id

    def _send_safe(self, payload: Dict[str, Any]) -> None:
        with self._send_lock:
            sock = self._sock
            if sock is None or self._closed.is_set():
                return
            try:
                send_frame(sock, payload)
            except OSError:
                pass

    # -------------------------------------------------------------------- receive

    def _take_pending(self, wanted: Set[str]) -> Optional[Dict[str, Any]]:
        for index, message in enumerate(self._pending):
            if message.get("t") in wanted:
                return self._pending.pop(index)
        return None

    def _wait_message(self, wanted: Set[str], timeout: float) -> Dict[str, Any]:
        message = self._take_pending(wanted)
        if message is not None:
            return message

        deadline = time.monotonic() + timeout
        while True:
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise ClientError("сервер не ответил за %.1f с" % timeout)
            try:
                message = self._incoming.get(timeout=remaining)
            except queue.Empty:
                raise ClientError("сервер не ответил за %.1f с" % timeout)
            if message is None:
                raise ConnectionLost("соединение потеряно")
            if message.get("t") in wanted:
                return message
            self._pending.append(message)

    def wait_for(self, message_type: str, timeout: float = 5.0) -> Dict[str, Any]:
        return self._wait_message({message_type}, timeout)

    def poll(self, timeout: float = 0.0) -> Optional[Dict[str, Any]]:
        if self._pending:
            return self._pending.pop(0)
        try:
            message = self._incoming.get(timeout=timeout)
        except queue.Empty:
            return None
        if message is None:
            raise ConnectionLost("соединение потеряно")
        return message

    def is_connected(self) -> bool:
        return self._sock is not None and not self._closed.is_set()

    # ---------------------------------------------------------------------- close

    def close(self) -> None:
        self._reader_stop.set()
        sock, self._sock = self._sock, None
        if sock is not None:
            try:
                sock.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass
            try:
                sock.close()
            except OSError:
                pass
        self._closed.set()


def filter_messages(messages: Iterable[Dict[str, Any]], message_type: str) -> List[Dict[str, Any]]:
    return [message for message in messages if message.get("t") == message_type]
