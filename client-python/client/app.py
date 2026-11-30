"""Консольное приложение: лобби, приказы, события раунда."""

from __future__ import annotations

import queue
import sys
import threading
import time
from typing import Any, Dict, List, Optional

from game.state import GameState
from net.client import ClientError, ConnectionLost, GameClient, SessionExpired
from ui import console


class CommandReader(threading.Thread):
    """Читает строки из stdin в отдельном потоке, чтобы UI не блокировался."""

    def __init__(self) -> None:
        super().__init__(name="risk-input", daemon=True)
        self.commands: "queue.Queue[str]" = queue.Queue()
        self._stop_event = threading.Event()

    def run(self) -> None:
        while not self._stop_event.is_set():
            line = sys.stdin.readline()
            if not line:
                return
            self.commands.put(line.strip())

    def stop(self) -> None:
        self._stop_event.set()


class RiskApp:
    def __init__(self, client: GameClient, state: GameState):
        self.client = client
        self.state = state
        self.player_id: Optional[int] = None
        self.room: Optional[Dict[str, Any]] = None
        self.in_game = False
        self.my_ready = False
        self.running = True
        self.exit_code = 0
        self._input = CommandReader()
        self._last_bucket: Optional[int] = None

    # -------------------------------------------------------------------- run

    def run(self) -> int:
        print(f"Risk-lite: {self.client.host}:{self.client.port}, ник «{self.client.nickname}»")
        try:
            welcome = self.client.connect()
        except (ClientError, OSError) as exc:
            print(f"Не удалось подключиться: {exc}")
            return 1

        self.player_id = int(welcome.get("playerId", -1))
        self.state.my_id = self.player_id
        print(f"Подключено: playerId={self.player_id}.")
        print("Введите help для списка команд.")

        self._input.start()
        try:
            while self.running:
                try:
                    message = self.client.poll(0.1)
                except ConnectionLost:
                    if not self._reconnect():
                        break
                    continue
                if message is not None:
                    self._handle_message(message)
                self._drain_commands()
                self._tick_deadline()
        except KeyboardInterrupt:
            print("\nВыход.")
        finally:
            self._input.stop()
            self.client.close()
        return self.exit_code

    # ----------------------------------------------------------- reconnection

    def _reconnect(self) -> bool:
        if not self.client.session_id:
            print("Соединение потеряно, сохранённой сессии нет.")
            self.exit_code = 1
            return False

        print("Соединение потеряно, переподключение...")
        for attempt in range(1, 11):
            try:
                self.client.resume()
                self.state.my_id = self.client.player_id
                print("Соединение восстановлено, сервер пришлёт состояние.")
                return True
            except SessionExpired:
                print("Сессия истекла. Перезапустите клиент, чтобы начать заново.")
                self.exit_code = 1
                return False
            except (ClientError, OSError) as exc:
                print(f"  попытка {attempt}/10 не удалась: {exc}")
                time.sleep(1.0)

        print("Не удалось восстановить соединение.")
        self.exit_code = 1
        return False

    # --------------------------------------------------------------- messages

    def _handle_message(self, message: Dict[str, Any]) -> None:
        message_type = message.get("t")

        if message_type == "WELCOME":
            self.player_id = int(message.get("playerId", self.player_id or -1))
            self.state.my_id = self.player_id
            print(f"Сессия подтверждена: playerId={self.player_id}.")

        elif message_type == "ROOM_LIST":
            print(console.render_room_list(message.get("rooms", [])))

        elif message_type == "ROOM_UPDATE":
            self.room = message.get("room", {})
            self._refresh_ready()
            print(console.render_lobby(self.room, self.player_id or -1))

        elif message_type == "GAME_STARTED":
            self.in_game = True
            self._last_bucket = None
            self.state.load(message.get("state", {}), message.get("playerId"))
            print("Игра началась.")
            print(console.render_header(self.state))
            print(console.render_map(self.state))
            print(console.render_players(self.state))
            print("Приказы: A <от> <куда> <сила>, S <от> <куда>, H <территория>, done.")

        elif message_type == "SNAPSHOT":
            self.in_game = True
            self.state.load_snapshot(message)
            print("Состояние восстановлено.")
            print(console.render_header(self.state))
            print(console.render_map(self.state))
            print(console.render_players(self.state))
            if self.state.draft:
                print("Ваш черновик:")
                print(console.render_draft(self.state))

        elif message_type == "PHASE_CHANGE":
            self.in_game = True
            round_number = int(message.get("round", 0))
            deadline = int(message.get("deadlineMs", 0))
            self.state.begin_round(round_number, deadline)
            self._last_bucket = None
            print(f"--- Раунд {round_number}, фаза ORDERS ---")
            print(console.render_header(self.state))
            print("Сдайте приказы и введите done. Пустой список означает HOLD для всех.")

        elif message_type == "READY_STATE":
            self._handle_ready_state(message)

        elif message_type == "RESOLUTION":
            self._handle_resolution(message)

        elif message_type == "GAME_OVER":
            self._handle_game_over(message)

        elif message_type == "CONNECTION":
            player_id = int(message.get("playerId", -1))
            connected = bool(message.get("connected"))
            self.state.set_connection(player_id, connected)
            nickname = (self.state.player_nickname(player_id)
                        if player_id in self.state.players else f"игрок {player_id}")
            print(f"{nickname} {'вернулся' if connected else 'отключился'}.")

        elif message_type == "CHAT":
            print(console.format_chat(message, self.state))

        elif message_type == "ERROR":
            print(console.format_error(message))
            if message.get("code") == "SESSION_EXPIRED":
                self.exit_code = 1
                self.running = False

        elif message_type == "PONG":
            pass

        else:
            print(f"[server] {message_type}: {message}")

    def _handle_ready_state(self, message: Dict[str, Any]) -> None:
        mask = [int(player_id) for player_id in (message.get("mask") or [])]
        total = int(message.get("total", 0))
        names = [
            self.state.player_nickname(player_id) if player_id in self.state.players
            else f"игрок {player_id}"
            for player_id in mask
        ]
        self.state.submitted = self.player_id in mask
        submitted = ", ".join(names) if names else "никто"
        print(f"Сдали приказы ({len(mask)}/{total}): {submitted}")

    def _handle_resolution(self, message: Dict[str, Any]) -> None:
        round_number = int(message.get("round", self.state.round))
        events = message.get("events", []) or []
        self.state.apply_resolution(events)
        print(f"--- Раунд {round_number}: итоги ---")
        if events:
            for event in events:
                print("  " + console.format_event(event, self.state))
        else:
            print("  (событий нет)")
        print(console.render_map(self.state))
        print(console.render_players(self.state))

    def _handle_game_over(self, message: Dict[str, Any]) -> None:
        self.state.phase = "FINISHED"
        winner = message.get("winner")
        reason = str(message.get("reason", ""))
        reason_text = {
            "territories": "больше половины территорий",
            "last_player": "остался единственный игрок",
            "round_limit": "лимит 20 раундов",
        }.get(reason, reason)

        if winner is None:
            print(f"Игра окончена: ничья ({reason_text}).")
        else:
            print(f"Игра окончена: победил "
                  f"{self.state.player_nickname(int(winner))} ({reason_text}).")

        print("  счёт:")
        for score in message.get("scores", []) or []:
            player_id = int(score.get("playerId", -1))
            nickname = (self.state.player_nickname(player_id)
                        if player_id in self.state.players else f"игрок {player_id}")
            print(f"    {nickname}: {score.get('territories', 0)} терр., "
                  f"{score.get('armies', 0)} арм.")
        print("leave — выйти в лобби, map — карта.")

    # --------------------------------------------------------------- commands

    def _drain_commands(self) -> None:
        while True:
            try:
                line = self._input.commands.get_nowait()
            except queue.Empty:
                return
            if line:
                self._handle_command(line)

    def _handle_command(self, line: str) -> None:
        parts = line.split()
        command = parts[0].lower()

        if command in ("quit", "exit", "выход"):
            self.running = False
            return
        if command in ("help", "?"):
            self._print_help()
            return
        if command == "chat":
            self._send_chat(parts[1:], "global")
            return
        if command == "pm":
            self._send_pm(parts[1:])
            return
        if command == "leave":
            self._leave_room()
            return

        if self.in_game:
            self._game_command(command, parts)
        else:
            self._lobby_command(command, parts)

    def _lobby_command(self, command: str, parts: List[str]) -> None:
        if command == "rooms":
            self.client.send("LIST_ROOMS")
        elif command == "create":
            self._create_room(parts)
        elif command == "join":
            if len(parts) != 2:
                print("usage: join <roomId>")
                return
            self.client.send("JOIN_ROOM", roomId=parts[1])
        elif command == "ready":
            if self.room is None:
                print("Сначала войдите в комнату.")
                return
            value = not self.my_ready
            if len(parts) > 1:
                value = parts[1].lower() in ("on", "1", "true", "да")
            self.client.send("SET_READY", ready=value)
        elif command == "start":
            self.client.send("START_GAME")
        elif command == "status":
            self._status()
        elif command == "map":
            print("Карта доступна в игре.")
        else:
            print("Неизвестная команда. help — список.")

    def _game_command(self, command: str, parts: List[str]) -> None:
        if command == "a":
            if len(parts) != 4:
                print("usage: A <откуда> <куда> <сила>")
                return
            try:
                source, target, force = int(parts[1]), int(parts[2]), int(parts[3])
            except ValueError:
                print("Нужны числа: A <откуда> <куда> <сила>")
                return
            problem = self.state.validate_attack(source, target, force)
            if problem:
                print(f"Нельзя: {problem}.")
                return
            self.state.set_order({"from": source, "type": "ATTACK",
                                  "to": target, "force": force})
            print(f"ATTACK {source:02d} -> {target:02d}, сила {force}. "
                  "done — отправить.")
        elif command == "s":
            if len(parts) != 3:
                print("usage: S <откуда> <куда>")
                return
            try:
                source, target = int(parts[1]), int(parts[2])
            except ValueError:
                print("Нужны числа: S <откуда> <куда>")
                return
            problem = self.state.validate_support(source, target)
            if problem:
                print(f"Нельзя: {problem}.")
                return
            self.state.set_order({"from": source, "type": "SUPPORT", "to": target})
            print(f"SUPPORT {source:02d} -> {target:02d}. done — отправить.")
        elif command == "h":
            if len(parts) != 2:
                print("usage: H <территория>")
                return
            try:
                source = int(parts[1])
            except ValueError:
                print("Нужно число: H <территория>")
                return
            problem = self.state.validate_hold(source)
            if problem:
                print(f"Нельзя: {problem}.")
                return
            self.state.set_order({"from": source, "type": "HOLD"})
            print(f"HOLD {source:02d}. done — отправить.")
        elif command == "done":
            self._submit_orders()
        elif command == "clear":
            self.state.clear_draft()
            print("Черновик очищен.")
        elif command == "map":
            print(console.render_map(self.state))
        elif command == "status":
            self._status()
        else:
            print("Неизвестная команда. help — список.")

    def _create_room(self, parts: List[str]) -> None:
        if len(parts) < 3 or len(parts) > 4:
            print("usage: create <имя> <2..4> [30..300]")
            return
        name = parts[1]
        try:
            max_players = int(parts[2])
            timeout = int(parts[3]) if len(parts) == 4 else 90
        except ValueError:
            print("maxPlayers и таймаут должны быть числами.")
            return
        if not 2 <= max_players <= 4:
            print("maxPlayers должен быть 2..4.")
            return
        self.client.send("CREATE_ROOM", name=name, maxPlayers=max_players,
                         orderTimeoutSec=timeout)

    def _submit_orders(self) -> None:
        if self.state.phase != "ORDERS":
            print("Приказы принимаются только в фазе ORDERS.")
            return
        if self.state.round <= 0:
            print("Раунд ещё не начался.")
            return
        orders = self.state.orders_payload()
        self.client.send("SUBMIT_ORDERS", round=self.state.round, orders=orders)
        self.state.submitted = True
        print(f"Отправлено приказов: {len(orders)} (раунд {self.state.round}).")

    def _leave_room(self) -> None:
        if not self.in_game and self.room is None:
            print("Вы не в комнате.")
            return
        if self.in_game and self.state.phase != "FINISHED":
            print("Нельзя выйти из идущей игры.")
            return

        self.client.send("LEAVE_ROOM")
        self.in_game = False
        self.room = None
        self.my_ready = False
        self.state = GameState()
        self.state.my_id = self.player_id
        print("Вы вышли из комнаты. rooms — список комнат.")

    def _send_chat(self, words: List[str], scope: str) -> None:
        text = " ".join(words).strip()
        if not text:
            print("usage: chat <текст>")
            return
        if len(text.encode("utf-8")) > 300:
            print("Слишком длинное сообщение (максимум 300 байт).")
            return
        self.client.send("CHAT", scope=scope, text=text)

    def _send_pm(self, words: List[str]) -> None:
        if len(words) < 2:
            print("usage: pm <playerId> <текст>")
            return
        try:
            target = int(words[0])
        except ValueError:
            print("playerId должен быть числом.")
            return
        text = " ".join(words[1:]).strip()
        if not text:
            print("usage: pm <playerId> <текст>")
            return
        if len(text.encode("utf-8")) > 300:
            print("Слишком длинное сообщение (максимум 300 байт).")
            return
        self.client.send("CHAT", scope="player", to=target, text=text)

    def _refresh_ready(self) -> None:
        self.my_ready = False
        if not self.room:
            return
        for player in self.room.get("players", []):
            if player.get("id") == self.player_id:
                self.my_ready = bool(player.get("ready"))
                return

    def _status(self) -> None:
        if self.in_game:
            print(console.render_header(self.state))
            print(console.render_players(self.state))
            print("Черновик:")
            print(console.render_draft(self.state))
        elif self.room is not None:
            print(console.render_lobby(self.room, self.player_id or -1))
        else:
            print("Вы не в комнате.")

    def _tick_deadline(self) -> None:
        if not self.in_game or self.state.phase != "ORDERS":
            return
        remaining = self.state.deadline_remaining()
        if remaining is None:
            return
        bucket = int(remaining)
        if bucket in (60, 30, 10, 5) and bucket != self._last_bucket:
            print(f"До дедлайна {bucket} с.")
        self._last_bucket = bucket

    def _print_help(self) -> None:
        print("Общие команды:")
        print("  chat <текст>            общий чат")
        print("  pm <playerId> <текст>   личное сообщение")
        print("  leave                   выйти из комнаты")
        print("  help                    эта справка")
        print("  quit                    выход")
        if self.in_game:
            print("Игра:")
            print("  A <от> <куда> <сила>    атака")
            print("  S <от> <куда>           поддержка")
            print("  H <территория>          держать")
            print("  done                    отправить приказы")
            print("  clear                   очистить черновик")
            print("  map                     карта")
            print("  status                  раунд, игроки, черновик")
        else:
            print("Лобби:")
            print("  rooms                   список комнат")
            print("  create <имя> <2..4> [сек]")
            print("  join <id>               войти в комнату")
            print("  ready [on|off]          готовность")
            print("  start                   начать игру (хост)")
            print("  status                  состояние комнаты")
