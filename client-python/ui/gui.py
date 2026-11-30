"""Оконный клиент Risk-lite на tkinter.

Только стандартная библиотека. Сеть работает в фоновых потоках,
интерфейс живёт в главном потоке и опрашивает очередь сообщений.
"""

from __future__ import annotations

import threading
import time
import tkinter as tk
from tkinter import messagebox
from typing import Any, Dict, List, Optional

from game.map import GRID_ROWS
from game.state import GameState
from net.client import ClientError, ConnectionLost, GameClient, SessionExpired
from ui.console import format_chat, format_error, format_event

BG = "#1b1e24"
PANEL = "#242931"
PANEL_LIGHT = "#2e343f"
TEXT = "#eef2f6"
MUTED = "#9aa4b2"
ACCENT = "#6cc349"
DANGER = "#e05a4f"
BORDER = "#3a414d"

PLAYER_COLORS = ("#6cc349", "#f2c14e", "#4fc3e8", "#b981ff")
NEUTRAL = "#7d8794"

CELL = 112
GAP = 8
BOARD_SIZE = CELL * 4 + GAP * 3

FONT = "Segoe UI"
MONO = "Consolas"


class RiskWindow(tk.Tk):
    """Главное окно: подключение, лобби, комната и игровая доска."""

    def __init__(self, host: str, port: int, nickname: str):
        super().__init__()
        self.client = GameClient(host, port, nickname)
        self.state = GameState()
        self.player_id: Optional[int] = None
        self.room: Optional[Dict[str, Any]] = None
        self.in_game = False
        self.my_ready = False
        self.connected = False
        self.selected: Optional[int] = None
        self._reconnecting = False
        self._chat_targets: Dict[str, int] = {}

        self.title("Risk-lite")
        self.configure(bg=BG)
        self.geometry("1040x900")
        self.minsize(980, 820)

        self.host_var = tk.StringVar(value=host)
        self.port_var = tk.StringVar(value=str(port))
        self.nick_var = tk.StringVar(value=nickname)
        self.status_var = tk.StringVar(value="не подключено")
        self.round_var = tk.StringVar(value="")
        self.render_var = tk.StringVar(value="")
        self.timer_var = tk.StringVar(value="")
        self.mode_var = tk.StringVar(value="Атака")
        self.force_var = tk.StringVar(value="1")
        self.chat_scope_var = tk.StringVar(value="Общий чат")
        self.chat_target_var = tk.StringVar(value="")

        self._build()
        self._show("connect")
        self.after(80, self._pump)
        self.protocol("WM_DELETE_WINDOW", self._on_close)
        self._connect_async()

    # ------------------------------------------------------------------ разметка

    def _build(self) -> None:
        header = tk.Frame(self, bg=PANEL, height=64)
        header.pack(fill="x")
        header.pack_propagate(False)

        tk.Label(header, text="RISK-LITE", font=(FONT, 18, "bold"),
                 bg=PANEL, fg=ACCENT).pack(side="left", padx=16)

        self.room_label = tk.Label(header, text="", font=(FONT, 12),
                                   bg=PANEL, fg=TEXT)
        self.room_label.pack(side="left", padx=12)

        tk.Label(header, textvariable=self.timer_var, font=(FONT, 12, "bold"),
                 bg=PANEL, fg="#f2c14e").pack(side="right", padx=16)
        tk.Label(header, textvariable=self.status_var, font=(FONT, 10),
                 bg=PANEL, fg=MUTED).pack(side="right", padx=8)

        self.body = tk.Frame(self, bg=BG)
        self.body.pack(fill="both", expand=True)

        self.views: Dict[str, tk.Frame] = {}
        self._build_connect()
        self._build_lobby()
        self._build_room()
        self._build_game()

    def _build_connect(self) -> None:
        view = tk.Frame(self.body, bg=BG)
        self.views["connect"] = view

        card = tk.Frame(view, bg=PANEL, padx=28, pady=24)
        card.place(relx=0.5, rely=0.45, anchor="center")

        tk.Label(card, text="Подключение к серверу", font=(FONT, 16, "bold"),
                 bg=PANEL, fg=TEXT).grid(row=0, column=0, columnspan=2,
                                         sticky="w", pady=(0, 16))

        rows = (("Адрес сервера", self.host_var), ("Порт", self.port_var),
                ("Ваш ник", self.nick_var))
        self.connect_entries: List[tk.Entry] = []
        for index, (label, variable) in enumerate(rows, start=1):
            tk.Label(card, text=label, font=(FONT, 11), bg=PANEL,
                     fg=MUTED).grid(row=index, column=0, sticky="w", pady=6)
            entry = tk.Entry(card, textvariable=variable, font=(FONT, 12),
                             width=24, bg=PANEL_LIGHT, fg=TEXT,
                             insertbackground=TEXT, relief="flat")
            entry.grid(row=index, column=1, sticky="we", padx=(16, 0), pady=6,
                       ipady=4)
            self.connect_entries.append(entry)

        self.connect_button = self._button(card, "Подключиться",
                                           self._connect_async, accent=True)
        self.connect_button.grid(row=4, column=0, columnspan=2, sticky="we",
                                 pady=(20, 0))

        self.connect_hint = tk.Label(card, text="", font=(FONT, 10), bg=PANEL,
                                     fg=DANGER, wraplength=340, justify="left")
        self.connect_hint.grid(row=5, column=0, columnspan=2, sticky="w",
                               pady=(12, 0))

        tk.Label(view, text="Сервер запускается отдельно: risk_server --port 5555",
                 font=(FONT, 10), bg=BG, fg=MUTED).pack(side="bottom", pady=12)

    def _build_lobby(self) -> None:
        view = tk.Frame(self.body, bg=BG)
        self.views["lobby"] = view

        left = tk.Frame(view, bg=BG)
        left.pack(side="left", fill="both", expand=True, padx=(16, 8), pady=16)

        tk.Label(left, text="Комнаты", font=(FONT, 13, "bold"), bg=BG,
                 fg=TEXT).pack(anchor="w")

        self.rooms_list = tk.Listbox(left, font=(MONO, 11), bg=PANEL, fg=TEXT,
                                     selectbackground=ACCENT,
                                     selectforeground="#10240c",
                                     relief="flat", height=14,
                                     activestyle="none")
        self.rooms_list.pack(fill="both", expand=True, pady=(8, 8))
        self.rooms_list.bind("<Double-Button-1>", lambda event: self._join_selected())

        row = tk.Frame(left, bg=BG)
        row.pack(fill="x")
        self._button(row, "Обновить", self._refresh_rooms).pack(side="left")
        self._button(row, "Войти в комнату", self._join_selected,
                     accent=True).pack(side="left", padx=8)

        right = tk.Frame(view, bg=PANEL, padx=20, pady=18, width=340)
        right.pack(side="left", fill="y", padx=(8, 16), pady=16)
        right.pack_propagate(False)

        tk.Label(right, text="Новая комната", font=(FONT, 13, "bold"), bg=PANEL,
                 fg=TEXT).pack(anchor="w", pady=(0, 12))

        tk.Label(right, text="Название", font=(FONT, 10), bg=PANEL,
                 fg=MUTED).pack(anchor="w")
        self.room_name_var = tk.StringVar(value="demo")
        tk.Entry(right, textvariable=self.room_name_var, font=(FONT, 12),
                 bg=PANEL_LIGHT, fg=TEXT, relief="flat",
                 insertbackground=TEXT).pack(fill="x", pady=(4, 10), ipady=4)

        tk.Label(right, text="Игроков", font=(FONT, 10), bg=PANEL,
                 fg=MUTED).pack(anchor="w")
        self.max_players_var = tk.StringVar(value="2")
        tk.OptionMenu(right, self.max_players_var, "2", "3", "4").pack(
            fill="x", pady=(4, 10))

        tk.Label(right, text="Секунд на приказы", font=(FONT, 10), bg=PANEL,
                 fg=MUTED).pack(anchor="w")
        self.timeout_var = tk.StringVar(value="90")
        tk.Spinbox(right, from_=30, to=300, increment=10,
                   textvariable=self.timeout_var, font=(FONT, 12),
                   bg=PANEL_LIGHT, fg=TEXT, relief="flat",
                   buttonbackground=PANEL_LIGHT).pack(fill="x", pady=(4, 16))

        self._button(right, "Создать", self._create_room, accent=True).pack(
            fill="x")

        self.lobby_hint = tk.Label(right, text="", font=(FONT, 10), bg=PANEL,
                                   fg=MUTED, wraplength=290, justify="left")
        self.lobby_hint.pack(anchor="w", pady=(16, 0))

    def _build_room(self) -> None:
        view = tk.Frame(self.body, bg=BG)
        self.views["room"] = view

        card = tk.Frame(view, bg=PANEL, padx=24, pady=20)
        card.place(relx=0.5, rely=0.42, anchor="center")

        self.room_title = tk.Label(card, text="", font=(FONT, 15, "bold"),
                                   bg=PANEL, fg=TEXT)
        self.room_title.pack(anchor="w")

        self.room_subtitle = tk.Label(card, text="", font=(FONT, 10), bg=PANEL,
                                      fg=MUTED)
        self.room_subtitle.pack(anchor="w", pady=(4, 14))

        self.players_box = tk.Listbox(card, font=(MONO, 11), bg=PANEL_LIGHT,
                                      fg=TEXT, relief="flat", height=4, width=46,
                                      selectbackground=PANEL_LIGHT,
                                      activestyle="none")
        self.players_box.pack(fill="x")

        buttons = tk.Frame(card, bg=PANEL)
        buttons.pack(fill="x", pady=(16, 0))
        self.ready_button = self._button(buttons, "Готов", self._toggle_ready,
                                         accent=True)
        self.ready_button.pack(side="left")
        self.start_button = self._button(buttons, "Начать игру", self._start_game)
        self.start_button.pack(side="left", padx=8)
        self._button(buttons, "Выйти", self._leave_room).pack(side="right")

        self.room_hint = tk.Label(card, text="", font=(FONT, 10), bg=PANEL,
                                  fg=MUTED, wraplength=420, justify="left")
        self.room_hint.pack(anchor="w", pady=(14, 0))

    def _build_game(self) -> None:
        view = tk.Frame(self.body, bg=BG)
        self.views["game"] = view

        left = tk.Frame(view, bg=BG)
        left.pack(side="left", fill="y", padx=(16, 8), pady=12)

        self.board = tk.Canvas(left, width=BOARD_SIZE, height=BOARD_SIZE,
                               bg=BG, highlightthickness=0, cursor="hand2")
        self.board.pack()
        self.board.bind("<Button-1>", self._on_board_click)

        self.board_hint = tk.Label(left, text="Выберите свою территорию",
                                   font=(FONT, 10), bg=BG, fg=MUTED,
                                   wraplength=BOARD_SIZE, justify="left")
        self.board_hint.pack(anchor="w", pady=(10, 0))

        right = tk.Frame(view, bg=BG)
        right.pack(side="left", fill="both", expand=True, padx=(8, 16), pady=12)

        controls = tk.Frame(right, bg=PANEL, padx=16, pady=14)
        controls.pack(fill="x")

        tk.Label(controls, textvariable=self.render_var, font=(FONT, 11, "bold"),
                 bg=PANEL, fg=TEXT).pack(anchor="w")
        tk.Label(controls, textvariable=self.round_var, font=(FONT, 10),
                 bg=PANEL, fg=MUTED).pack(anchor="w", pady=(2, 10))

        mode_row = tk.Frame(controls, bg=PANEL)
        mode_row.pack(fill="x")
        for label in ("Атака", "Поддержка", "Держать"):
            tk.Radiobutton(mode_row, text=label, value=label,
                           variable=self.mode_var, command=self._on_mode_change,
                           font=(FONT, 10), bg=PANEL, fg=TEXT,
                           selectcolor=PANEL_LIGHT, activebackground=PANEL,
                           activeforeground=ACCENT,
                           highlightthickness=0).pack(side="left", padx=(0, 10))

        force_row = tk.Frame(controls, bg=PANEL)
        force_row.pack(fill="x", pady=(8, 0))
        tk.Label(force_row, text="Сила атаки:", font=(FONT, 10), bg=PANEL,
                 fg=MUTED).pack(side="left")
        tk.Spinbox(force_row, from_=1, to=20, textvariable=self.force_var,
                   width=4, font=(FONT, 11), bg=PANEL_LIGHT, fg=TEXT,
                   relief="flat", buttonbackground=PANEL_LIGHT).pack(
            side="left", padx=8)

        orders_frame = tk.Frame(controls, bg=PANEL)
        orders_frame.pack(fill="x", pady=(10, 0))
        tk.Label(orders_frame, text="Черновик приказов", font=(FONT, 10),
                 bg=PANEL, fg=MUTED).pack(anchor="w")
        self.orders_list = tk.Listbox(orders_frame, font=(MONO, 10), bg=PANEL_LIGHT,
                                      fg=TEXT, relief="flat", height=4,
                                      selectbackground=ACCENT,
                                      selectforeground="#10240c",
                                      activestyle="none")
        self.orders_list.pack(fill="x", pady=(4, 0))

        order_buttons = tk.Frame(controls, bg=PANEL)
        order_buttons.pack(fill="x", pady=(8, 0))
        self.submit_button = self._button(order_buttons, "Отправить приказы",
                                          self._submit_orders, accent=True)
        self.submit_button.pack(side="left")
        self._button(order_buttons, "Убрать", self._remove_order).pack(
            side="left", padx=6)
        self._button(order_buttons, "Очистить", self._clear_draft).pack(
            side="left")
        self._button(order_buttons, "В лобби", self._leave_room).pack(
            side="right")

        journal_frame = tk.Frame(right, bg=PANEL, padx=16, pady=12)
        journal_frame.pack(fill="both", expand=True, pady=(12, 0))

        tk.Label(journal_frame, text="Ход партии и чат", font=(FONT, 10),
                 bg=PANEL, fg=MUTED).pack(anchor="w")

        text_wrap = tk.Frame(journal_frame, bg=PANEL)
        text_wrap.pack(fill="both", expand=True, pady=(6, 8))
        scrollbar = tk.Scrollbar(text_wrap)
        scrollbar.pack(side="right", fill="y")
        self.journal = tk.Text(text_wrap, font=(FONT, 10), bg=PANEL_LIGHT,
                               fg=TEXT, relief="flat", wrap="word", height=10,
                               yscrollcommand=scrollbar.set,
                               insertbackground=TEXT)
        self.journal.pack(side="left", fill="both", expand=True)
        scrollbar.config(command=self.journal.yview)
        self.journal.config(state="disabled")

        chat_row = tk.Frame(journal_frame, bg=PANEL)
        chat_row.pack(fill="x")
        self.chat_entry = tk.Entry(chat_row, font=(FONT, 11), bg=PANEL_LIGHT,
                                   fg=TEXT, relief="flat", insertbackground=TEXT)
        self.chat_entry.pack(side="left", fill="x", expand=True, ipady=4)
        self.chat_entry.bind("<Return>", lambda event: self._send_chat())

        tk.OptionMenu(chat_row, self.chat_scope_var, "Общий чат", "Личное",
                      command=lambda value: self._refresh_chat_targets()).pack(
            side="left", padx=6)
        self.chat_target_menu = tk.OptionMenu(chat_row, self.chat_target_var, "")
        self.chat_target_menu.pack(side="left")
        self._button(chat_row, "Отправить", self._send_chat).pack(side="left",
                                                                  padx=(6, 0))

    # ------------------------------------------------------------------ утилиты

    def _button(self, parent: tk.Misc, text: str, command, accent: bool = False) -> tk.Button:
        return tk.Button(parent, text=text, command=command, font=(FONT, 10),
                         bg=ACCENT if accent else PANEL_LIGHT,
                         fg="#10240c" if accent else TEXT,
                         activebackground="#7fd657" if accent else BORDER,
                         activeforeground="#10240c" if accent else TEXT,
                         relief="flat", bd=0, padx=14, pady=6,
                         cursor="hand2")

    def _show(self, name: str) -> None:
        for view in self.views.values():
            view.pack_forget()
        self.views[name].pack(fill="both", expand=True)

    def _set_status(self, text: str) -> None:
        self.status_var.set(text)

    def _log(self, text: str) -> None:
        self.journal.config(state="normal")
        self.journal.insert("end", text + "\n")
        self.journal.see("end")
        self.journal.config(state="disabled")

    def _letters(self) -> Dict[int, str]:
        return {player_id: "ABCD"[index] if index < 4 else "?"
                for index, player_id in enumerate(sorted(self.state.players))}

    def _color_of(self, owner: int) -> str:
        if owner < 0:
            return NEUTRAL
        order = sorted(self.state.players)
        if owner in order:
            return PLAYER_COLORS[order.index(owner) % len(PLAYER_COLORS)]
        return NEUTRAL

    # -------------------------------------------------------------- подключение

    def _connect_async(self) -> None:
        host = self.host_var.get().strip() or "127.0.0.1"
        nickname = self.nick_var.get().strip() or "игрок"
        try:
            port = int(self.port_var.get())
        except ValueError:
            self.connect_hint.config(text="Порт должен быть числом.")
            return

        self.connect_button.config(state="disabled")
        self.connect_hint.config(text="")
        self._set_status("подключаюсь…")

        def work() -> None:
            try:
                self.client.host = host
                self.client.port = port
                self.client.nickname = nickname
                welcome = self.client.connect()
            except (ClientError, OSError) as exc:
                self.after(0, lambda: self._connect_failed(str(exc)))
                return
            self.after(0, lambda: self._connected(welcome))

        threading.Thread(target=work, name="risk-connect", daemon=True).start()

    def _connected(self, welcome: Dict[str, Any]) -> None:
        self.connected = True
        self.player_id = int(welcome.get("playerId", -1))
        self.state.my_id = self.player_id
        self.connect_button.config(state="normal")
        self._set_status(f"на связи · playerId {self.player_id}")
        self._log(f"Подключено к {self.client.host}:{self.client.port}, "
                  f"playerId {self.player_id}.")
        self._show("lobby")
        self._refresh_rooms()

    def _connect_failed(self, error: str) -> None:
        self.connected = False
        self.connect_button.config(state="normal")
        self._set_status("нет связи")
        self.connect_hint.config(text=f"Не удалось подключиться: {error}")

    # ----------------------------------------------------------------- цикл UI

    def _pump(self) -> None:
        if self.connected:
            try:
                while True:
                    message = self.client.poll(0)
                    if message is None:
                        break
                    self._handle(message)
            except ConnectionLost:
                self._connection_lost()
            except ClientError as exc:
                self._log(f"[сеть] {exc}")
        self._update_timer()
        self.after(80, self._pump)

    def _update_timer(self) -> None:
        if not self.in_game:
            self.timer_var.set("")
            return
        if self.state.phase == "FINISHED":
            self.timer_var.set("партия окончена")
            return
        remaining = self.state.deadline_remaining()
        if remaining is None:
            self.timer_var.set(f"Раунд {self.state.round}")
            return
        self.timer_var.set(f"Раунд {self.state.round} · до приказов {int(remaining)} с")

    def _connection_lost(self) -> None:
        if not self.connected:
            return
        self.connected = False
        self._set_status("связь потеряна")
        self._log("Соединение потеряно, восстанавливаю…")
        if not self._reconnecting and self.client.session_id:
            self._reconnecting = True
            threading.Thread(target=self._reconnect_worker,
                             name="risk-resume", daemon=True).start()

    def _reconnect_worker(self) -> None:
        for attempt in range(1, 11):
            try:
                self.client.resume()
            except SessionExpired:
                self.after(0, self._session_expired)
                return
            except (ClientError, OSError) as exc:
                self.after(0, lambda a=attempt, e=exc: self._log(
                    f"  попытка {a}/10: {e}"))
                time.sleep(1.0)
                continue
            self.after(0, self._resumed)
            return
        self.after(0, lambda: self._set_status("связь не восстановлена"))

    def _resumed(self) -> None:
        self._reconnecting = False
        self.connected = True
        self.player_id = self.client.player_id
        self.state.my_id = self.player_id
        self._set_status(f"на связи · playerId {self.player_id}")
        self._log("Соединение восстановлено, жду состояние.")

    def _session_expired(self) -> None:
        self._reconnecting = False
        self.connected = False
        self._set_status("сессия истекла")
        self._log("Сессия истекла. Перезапустите клиент.")
        messagebox.showwarning("Risk-lite", "Сессия истекла. Перезапустите клиент.")

    # -------------------------------------------------------------- обработчики

    def _handle(self, message: Dict[str, Any]) -> None:
        message_type = message.get("t")

        if message_type == "WELCOME":
            self.player_id = int(message.get("playerId", self.player_id or -1))
            self.state.my_id = self.player_id
            self._set_status(f"на связи · playerId {self.player_id}")
        elif message_type == "ROOM_LIST":
            self._fill_rooms(message.get("rooms", []) or [])
        elif message_type == "ROOM_UPDATE":
            self._on_room_update(message.get("room", {}) or {})
        elif message_type == "GAME_STARTED":
            self._on_game_started(message)
        elif message_type == "SNAPSHOT":
            self.in_game = True
            self.state.load_snapshot(message)
            self._show("game")
            self._refresh_game()
            self._log("Состояние восстановлено из SNAPSHOT.")
        elif message_type == "PHASE_CHANGE":
            self.in_game = True
            self.state.begin_round(int(message.get("round", 0)),
                                   int(message.get("deadlineMs", 0)))
            self.selected = None
            self._show("game")
            self._refresh_game()
            self._log(f"--- Раунд {self.state.round}: приём приказов ---")
        elif message_type == "READY_STATE":
            mask = [int(value) for value in (message.get("mask") or [])]
            total = int(message.get("total", 0))
            self.state.submitted = self.player_id in mask
            self._refresh_game()
            names = ", ".join(self.state.player_nickname(pid)
                              for pid in mask if pid in self.state.players)
            self._log(f"Сдали {len(mask)}/{total}: {names or 'никто'}")
        elif message_type == "RESOLUTION":
            self._on_resolution(message)
        elif message_type == "GAME_OVER":
            self._on_game_over(message)
        elif message_type == "CONNECTION":
            player_id = int(message.get("playerId", -1))
            connected = bool(message.get("connected"))
            self.state.set_connection(player_id, connected)
            nickname = self.state.player_nickname(player_id)
            self._log(f"{nickname} {'вернулся' if connected else 'отключился'}")
            self._refresh_game()
        elif message_type == "CHAT":
            self._log(format_chat(message, self.state))
        elif message_type == "ERROR":
            self._log(format_error(message))
            if message.get("code") == "SESSION_EXPIRED":
                self._session_expired()
        elif message_type == "PONG":
            pass
        else:
            self._log(f"[сервер] {message_type}: {message}")

    def _on_room_update(self, room: Dict[str, Any]) -> None:
        self.room = room
        self.my_ready = False
        for player in room.get("players", []) or []:
            if player.get("id") == self.player_id:
                self.my_ready = bool(player.get("ready"))
        if str(room.get("phase")) == "LOBBY" and not self.in_game:
            self._show("room")
        self._fill_room()

    def _on_game_started(self, message: Dict[str, Any]) -> None:
        self.in_game = True
        self.state.load(message.get("state", {}) or {}, message.get("playerId"))
        self.selected = None
        self._show("game")
        self._refresh_game()
        self._log("Игра началась.")

    def _on_resolution(self, message: Dict[str, Any]) -> None:
        events = message.get("events", []) or []
        self.state.apply_resolution(events)
        self._refresh_game()
        self._log(f"--- Раунд {int(message.get('round', self.state.round))}: итоги ---")
        if not events:
            self._log("  событий нет")
        for event in events:
            self._log("  " + format_event(event, self.state))

    def _on_game_over(self, message: Dict[str, Any]) -> None:
        self.state.phase = "FINISHED"
        winner = message.get("winner")
        reason = str(message.get("reason", ""))
        reason_text = {
            "territories": "больше половины территорий",
            "last_player": "остался единственный игрок",
            "round_limit": "лимит 20 раундов",
        }.get(reason, reason)
        if winner is None:
            self._log(f"Игра окончена: ничья ({reason_text}).")
        else:
            self._log("Игра окончена: победил "
                      f"{self.state.player_nickname(int(winner))} ({reason_text}).")
        for score in message.get("scores", []) or []:
            player_id = int(score.get("playerId", -1))
            self._log(f"  {self.state.player_nickname(player_id)}: "
                      f"{score.get('territories', 0)} терр., "
                      f"{score.get('armies', 0)} арм.")
        self._refresh_game()

    # ------------------------------------------------------------------- лобби

    def _refresh_rooms(self) -> None:
        if not self.connected:
            return
        try:
            self.client.send("LIST_ROOMS")
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")

    def _fill_rooms(self, rooms: List[Dict[str, Any]]) -> None:
        self.rooms_list.delete(0, "end")
        if not rooms:
            self.rooms_list.insert("end", "  комнат нет — создайте свою")
            self.lobby_hint.config(text="Введите название, число игроков и секунды.")
            return
        for room in rooms:
            self.rooms_list.insert(
                "end",
                "  {id:<6} {name:<16} {players}/{max}  {phase:<6} хост {host}".format(
                    id=str(room.get("id", "?")),
                    name=str(room.get("name", ""))[:16],
                    players=room.get("players", 0),
                    max=room.get("maxPlayers", 0),
                    phase=str(room.get("phase", ""))[:6],
                    host=room.get("hostId", "?"),
                ),
            )
        self.lobby_hint.config(text="Двойной щелчок по строке тоже входит в комнату.")

    def _selected_room_id(self) -> Optional[str]:
        selection = self.rooms_list.curselection()
        if not selection:
            return None
        text = self.rooms_list.get(selection[0]).strip()
        if not text or "комнат нет" in text:
            return None
        return text.split()[0]

    def _join_selected(self) -> None:
        room_id = self._selected_room_id()
        if not room_id:
            self.lobby_hint.config(text="Выберите комнату в списке.")
            return
        try:
            self.client.send("JOIN_ROOM", roomId=room_id)
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")

    def _create_room(self) -> None:
        name = self.room_name_var.get().strip() or "demo"
        try:
            max_players = int(self.max_players_var.get())
            timeout = int(self.timeout_var.get())
        except ValueError:
            self.lobby_hint.config(text="Число игроков и секунды должны быть числами.")
            return
        try:
            self.client.send("CREATE_ROOM", name=name, maxPlayers=max_players,
                             orderTimeoutSec=timeout)
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")

    # ------------------------------------------------------------------ комната

    def _fill_room(self) -> None:
        room = self.room or {}
        self.room_title.config(
            text=f"Комната {room.get('id', '?')} «{room.get('name', '')}»")
        self.room_subtitle.config(
            text=f"фаза {room.get('phase', '?')} · хост playerId "
                 f"{room.get('hostId', '?')} · вы playerId {self.player_id}")
        self.room_label.config(text=f"{room.get('id', '')} «{room.get('name', '')}»")

        self.players_box.delete(0, "end")
        ready_count = 0
        for player in room.get("players", []) or []:
            marks = []
            if player.get("id") == self.player_id:
                marks.append("вы")
            if player.get("ready"):
                marks.append("готов")
                ready_count += 1
            if not player.get("connected", True):
                marks.append("offline")
            suffix = " [" + ", ".join(marks) + "]" if marks else ""
            self.players_box.insert(
                "end", f"  {player.get('id')}: {player.get('nickname', '?')}{suffix}")

        is_host = room.get("hostId") == self.player_id
        self.ready_button.config(
            text="Не готов" if self.my_ready else "Готов",
            state="normal" if str(room.get("phase")) == "LOBBY" else "disabled")
        self.start_button.config(state="normal" if is_host else "disabled")

        if self.my_ready:
            hint = "Ждём остальных. Готовность видна в списке."
        elif not is_host:
            hint = "Нажмите «Готов», затем хост запустит игру."
        else:
            hint = ("Вы хост: дождитесь готовности всех и нажмите «Начать игру»."
                    if ready_count < len(room.get("players", []) or [])
                    else "Все готовы — можно начинать.")

        self.room_hint.config(text=hint)
        self._refresh_chat_targets(room.get("players", []) or [])

    def _toggle_ready(self) -> None:
        try:
            self.client.send("SET_READY", ready=not self.my_ready)
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")

    def _start_game(self) -> None:
        try:
            self.client.send("START_GAME")
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")

    def _leave_room(self) -> None:
        if not self.in_game and self.room is None:
            return
        if self.in_game and self.state.phase not in ("FINISHED", ""):
            messagebox.showinfo("Risk-lite", "Игра ещё идёт — доиграйте раунд.")
            return
        try:
            self.client.send("LEAVE_ROOM")
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")
            return
        self.in_game = False
        self.room = None
        self.my_ready = False
        self.selected = None
        self.state = GameState()
        self.state.my_id = self.player_id
        self.room_label.config(text="")
        self._show("lobby")
        self._refresh_rooms()

    # --------------------------------------------------------------------- игра

    def _refresh_game(self) -> None:
        self.render_var.set(f"Раунд {self.state.round} · {self.state.phase or '—'}")
        if self.state.phase == "ORDERS":
            self.round_var.set("Кликните свою территорию, затем цель или «Держать»")
        elif self.state.phase == "FINISHED":
            self.round_var.set("Партия окончена — можно вернуться в лобби")
        else:
            self.round_var.set("Ожидание сервера")
        self._draw_board()
        self._refresh_orders()
        if self.room:
            self.room_label.config(
                text=f"{self.room.get('id', '')} «{self.room.get('name', '')}»")
        self._refresh_chat_targets()

    def _draw_board(self) -> None:
        self.board.delete("all")
        letters = self._letters()
        for row_index, row in enumerate(GRID_ROWS):
            for column_index, territory in enumerate(row):
                x0 = column_index * (CELL + GAP)
                y0 = row_index * (CELL + GAP)
                owner = self.state.owner_of(territory)
                army = self.state.army_of(territory)
                color = self._color_of(owner)
                letter = letters.get(owner, "-") if owner >= 0 else "-"
                mine = self.state.is_mine(territory)

                self.board.create_rectangle(
                    x0, y0, x0 + CELL, y0 + CELL,
                    fill="#26382a" if mine else PANEL,
                    outline=color, width=3 if mine else 1)
                self.board.create_text(
                    x0 + CELL / 2, y0 + 26, text=f"{territory:02d}",
                    fill=MUTED, font=(MONO, 11))
                self.board.create_text(
                    x0 + CELL / 2, y0 + 66, text=f"{letter}{army}",
                    fill=color, font=(FONT, 24, "bold"))

                if territory == self.selected:
                    self.board.create_rectangle(
                        x0 + 4, y0 + 4, x0 + CELL - 4, y0 + CELL - 4,
                        outline=TEXT, width=3)

    def _refresh_orders(self) -> None:
        self.orders_list.delete(0, "end")
        if not self.state.draft:
            self.orders_list.insert("end", "  пусто — все армии держат позиции")
            return
        for territory in self.state.ordered_territories():
            order = self.state.draft[territory]
            if order.get("type") == "ATTACK":
                text = f"  A {territory:02d} → {int(order['to']):02d} сила {int(order['force'])}"
            elif order.get("type") == "SUPPORT":
                text = f"  S {territory:02d} → {int(order['to']):02d}"
            else:
                text = f"  H {territory:02d}"
            self.orders_list.insert("end", text)

    def _on_mode_change(self) -> None:
        self.selected = None
        if self.mode_var.get() == "Держать":
            self.board_hint.config(
                text="Выберите свою территорию — она будет держать позиции")
        else:
            self.board_hint.config(text="Выберите свою территорию")
        self._draw_board()

    def _cell_at(self, x: int, y: int) -> Optional[int]:
        step = CELL + GAP
        column, offset_x = divmod(int(x), step)
        row, offset_y = divmod(int(y), step)
        if column > 3 or row > 3 or offset_x > CELL or offset_y > CELL:
            return None
        return int(GRID_ROWS[row][column])

    def _on_board_click(self, event: tk.Event) -> None:
        territory = self._cell_at(event.x, event.y)
        if territory is None:
            return
        if self.state.phase != "ORDERS":
            self.board_hint.config(text="Приказы принимаются в фазе ORDERS.")
            return

        mode = self.mode_var.get()
        if mode == "Держать":
            problem = self.state.validate_hold(territory)
            if problem:
                self.board_hint.config(text=f"Нельзя: {problem}")
                return
            self.state.set_order({"from": territory, "type": "HOLD"})
            self.board_hint.config(text=f"HOLD {territory:02d} добавлен в черновик")
            self._refresh_orders()
            return

        if self.selected is None:
            if not self.state.is_mine(territory):
                self.board_hint.config(
                    text="Сначала выберите свою территорию (обведена рамкой).")
                return
            self.selected = territory
            self.board_hint.config(
                text=f"Источник {territory:02d}. Теперь кликните цель.")
            self._draw_board()
            return

        source = self.selected
        if source == territory:
            self.selected = None
            self.board_hint.config(text="Выбор отменён.")
            self._draw_board()
            return

        if mode == "Атака":
            try:
                force = int(self.force_var.get())
            except ValueError:
                self.board_hint.config(text="Сила должна быть числом от 1 до 20.")
                return
            problem = self.state.validate_attack(source, territory, force)
            if problem:
                self.board_hint.config(text=f"Нельзя: {problem}")
                return
            self.state.set_order({"from": source, "type": "ATTACK",
                                  "to": territory, "force": force})
            self.board_hint.config(
                text=f"A {source:02d} → {territory:02d} сила {force}")
        else:
            problem = self.state.validate_support(source, territory)
            if problem:
                self.board_hint.config(text=f"Нельзя: {problem}")
                return
            self.state.set_order({"from": source, "type": "SUPPORT",
                                  "to": territory})
            self.board_hint.config(text=f"S {source:02d} → {territory:02d}")

        self.selected = None
        self._draw_board()
        self._refresh_orders()

    def _remove_order(self) -> None:
        selection = self.orders_list.curselection()
        territories = self.state.ordered_territories()
        if not selection or not territories:
            return
        index = selection[0]
        if index >= len(territories):
            return
        self.state.remove_order(territories[index])
        self._refresh_orders()

    def _clear_draft(self) -> None:
        self.state.clear_draft()
        self.selected = None
        self._refresh_orders()
        self._draw_board()

    def _submit_orders(self) -> None:
        if self.state.phase != "ORDERS":
            self.board_hint.config(text="Приказы принимаются только в фазе ORDERS.")
            return
        orders = self.state.orders_payload()
        try:
            self.client.send("SUBMIT_ORDERS", round=self.state.round, orders=orders)
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")
            return
        self.state.submitted = True
        self._log(f"Отправлено приказов: {len(orders)} (раунд {self.state.round}).")

    # --------------------------------------------------------------------- чат

    def _refresh_chat_targets(self, players: Optional[List[Dict[str, Any]]] = None) -> None:
        if players is None:
            players = []
            if self.room:
                players = self.room.get("players", []) or []
            elif self.state.players:
                players = [{"id": pid, "nickname": data.get("nickname", "?")}
                           for pid, data in sorted(self.state.players.items())]

        labels = {}
        for player in players:
            player_id = player.get("id")
            if player_id is None or player_id == self.player_id:
                continue
            labels[f"{player_id} · {player.get('nickname', '?')}"] = int(player_id)
        self._chat_targets = labels

        menu = self.chat_target_menu["menu"]
        menu.delete(0, "end")
        if not labels:
            menu.add_command(label="—", command=lambda: self.chat_target_var.set(""))
            self.chat_target_var.set("")
            return
        first = next(iter(labels))
        if self.chat_target_var.get() not in labels:
            self.chat_target_var.set(first)
        for label in labels:
            menu.add_command(label=label,
                             command=lambda value=label: self.chat_target_var.set(value))

    def _send_chat(self) -> None:
        text = self.chat_entry.get().strip()
        if not text:
            return
        if len(text.encode("utf-8")) > 300:
            self._log("Слишком длинное сообщение (максимум 300 байт).")
            return
        scope = "player" if self.chat_scope_var.get() == "Личное" else "global"
        try:
            if scope == "player":
                target = self._chat_targets.get(self.chat_target_var.get())
                if target is None:
                    self._log("Выберите получателя личного сообщения.")
                    return
                self.client.send("CHAT", scope="player", to=target, text=text)
            else:
                self.client.send("CHAT", scope="global", text=text)
        except (ClientError, OSError) as exc:
            self._log(f"[сеть] {exc}")
            return
        self.chat_entry.delete(0, "end")

    # ------------------------------------------------------------------- выход

    def _on_close(self) -> None:
        try:
            self.client.close()
        finally:
            self.destroy()


def run_window(host: str, port: int, nickname: str) -> int:
    window = RiskWindow(host, port, nickname)
    window.mainloop()
    return 0
