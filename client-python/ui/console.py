"""ANSI-отрисовка карты, лобби и событий раунда."""

from __future__ import annotations

import os
import sys
from typing import Any, Dict, List

from game.map import GRID_ROWS
from game.state import GameState

RESET = "\x1b[0m"
BOLD = "\x1b[1m"
DIM = "\x1b[2m"

PALETTE = ("\x1b[32m", "\x1b[33m", "\x1b[36m", "\x1b[35m")
NEUTRAL_COLOR = "\x1b[90m"

_color_enabled = False


def enable_ansi() -> None:
    """Включает VT-последовательности в консоли Windows и проверяет tty."""
    global _color_enabled
    if os.name == "nt":
        os.system("")
    _color_enabled = sys.stdout.isatty() and not os.environ.get("NO_COLOR")


def _paint(text: str, color: str) -> str:
    if not _color_enabled or not color:
        return text
    return color + text + RESET


def _letters(state: GameState) -> Dict[int, str]:
    alphabet = "ABCD"
    return {
        player_id: alphabet[index] if index < len(alphabet) else "?"
        for index, player_id in enumerate(sorted(state.players))
    }


def _colors(state: GameState) -> Dict[int, str]:
    return {
        player_id: PALETTE[index % len(PALETTE)]
        for index, player_id in enumerate(sorted(state.players))
    }


def _territory(value: Any) -> str:
    return f"{int(value):02d}"


def owner_letter(state: GameState, owner: int) -> str:
    if owner < 0:
        return "-"
    return _letters(state).get(owner, "?")


def render_map(state: GameState) -> str:
    letters = _letters(state)
    colors = _colors(state)
    lines: List[str] = []
    for row in GRID_ROWS:
        cells: List[str] = []
        for territory in row:
            owner = state.owner_of(territory)
            army = state.army_of(territory)
            letter = letters.get(owner, "-") if owner >= 0 else "-"
            cell = f"[{territory:02d}:{letter}={army}]"
            color = colors.get(owner, NEUTRAL_COLOR)
            if state.is_mine(territory):
                cell = _paint(cell, BOLD + color)
            else:
                cell = _paint(cell, color)
            cells.append(cell)
        lines.append(" ".join(cells))
    return "\n".join(lines)


def render_players(state: GameState) -> str:
    letters = _letters(state)
    lines: List[str] = []
    for player_id in sorted(state.players):
        player = state.players[player_id]
        letter = letters.get(player_id, "?")
        marks: List[str] = []
        if player_id == state.my_id:
            marks.append("вы")
        if player.get("eliminated"):
            marks.append("выбыл")
        elif player.get("connected"):
            marks.append("online")
        else:
            marks.append("offline")
        suffix = " [" + ", ".join(marks) + "]" if marks else ""
        lines.append(
            f"  {letter} {player.get('nickname', '?')}{suffix}: "
            f"{state.territory_count(player_id)} терр., "
            f"{state.army_count(player_id)} арм."
        )
    return "\n".join(lines)


def render_draft(state: GameState) -> str:
    if not state.draft:
        return "  (пусто)"
    lines: List[str] = []
    for territory in state.ordered_territories():
        order = state.draft[territory]
        order_type = order.get("type")
        if order_type == "ATTACK":
            text = f"A {_territory(territory)} -> {_territory(order['to'])} сила {order['force']}"
        elif order_type == "SUPPORT":
            text = f"S {_territory(territory)} -> {_territory(order['to'])}"
        else:
            text = f"H {_territory(territory)}"
        lines.append("  " + text)
    return "\n".join(lines)


def render_header(state: GameState) -> str:
    parts = [f"Раунд {state.round}", f"фаза {state.phase or '?'}"]
    remaining = state.deadline_remaining()
    if remaining is not None:
        parts.append(f"до дедлайна {int(remaining)} с")
    if state.submitted:
        parts.append("приказы сданы")
    return " | ".join(parts)


def render_room_list(rooms: List[Dict[str, Any]]) -> str:
    if not rooms:
        return "  (комнат нет)"
    lines = ["  ID     название             игроки  фаза      хост"]
    for room in rooms:
        name = str(room.get("name", ""))[:20]
        lines.append(
            f"  {room.get('id', '?'):<6} {name:<20} "
            f"{room.get('players', 0)}/{room.get('maxPlayers', 0):<5} "
            f"{str(room.get('phase', '')):<9} {room.get('hostId', '?')}"
        )
    return "\n".join(lines)


def render_lobby(room: Dict[str, Any], my_id: int) -> str:
    lines = [
        f"Комната {room.get('id')} «{room.get('name')}», "
        f"фаза {room.get('phase')}, хост {room.get('hostId')}"
    ]
    for player in room.get("players", []):
        marks: List[str] = []
        if player.get("id") == my_id:
            marks.append("вы")
        if player.get("ready"):
            marks.append("готов")
        if not player.get("connected", True):
            marks.append("offline")
        suffix = " [" + ", ".join(marks) + "]" if marks else ""
        lines.append(f"  {player.get('id')}: {player.get('nickname', '?')}{suffix}")
    return "\n".join(lines)


EVENT_TEXT = {
    "CAPTURED": "захвачена игроком {owner} (армия {army})",
    "REPELLED": "отбита (армия {army})",
    "DEVASTATED": "опустошена",
}


def format_event(event: Dict[str, Any], state: GameState) -> str:
    event_type = event.get("type")
    letters = _letters(state)

    def owner_letter(owner: int) -> str:
        return letters.get(int(owner), "?") if int(owner) >= 0 else "-"

    if event_type == "ATTACK":
        return (f"{owner_letter(event['owner'])}: атака {_territory(event['from'])} -> "
                f"{_territory(event['to'])}, сила {event['force']}")
    if event_type == "SUPPORT":
        return (f"{owner_letter(event['owner'])}: поддержка "
                f"{_territory(event['from'])} -> {_territory(event['to'])}")
    if event_type == "SUPPORT_CUT":
        return f"поддержка {_territory(event['from'])} -> {_territory(event['to'])} сорвана"
    if event_type == "CAPTURED":
        return (f"{_territory(event['territory'])} захвачена игроком "
                f"{owner_letter(event['owner'])} (армия {event['army']})")
    if event_type == "REPELLED":
        return f"{_territory(event['territory'])} отбита (армия {event['army']})"
    if event_type == "DEVASTATED":
        return f"{_territory(event['territory'])} опустошена"
    if event_type == "INCOME":
        return (f"{owner_letter(event['owner'])}: +1 в {_territory(event['territory'])} "
                f"(теперь {event['army']})")
    if event_type == "ELIMINATED":
        return f"игрок {owner_letter(event['playerId'])} выбыл"
    return str(event)


ERRORS = {
    "BAD_JSON": "сервер не понял сообщение",
    "UNKNOWN_TYPE": "неизвестный тип сообщения",
    "FRAME_TOO_LARGE": "слишком большой кадр",
    "BAD_PROTOCOL": "нарушение протокола",
    "NOT_IN_ROOM": "вы не в комнате",
    "ROOM_NOT_FOUND": "комната не найдена",
    "ROOM_FULL": "комната заполнена",
    "NOT_HOST": "это может сделать только хост",
    "GAME_ALREADY_STARTED": "игра уже началась",
    "WRONG_PHASE": "действие недоступно в текущей фазе",
    "STALE_ROUND": "устаревший номер раунда",
    "INVALID_ORDER": "некорректный приказ",
    "NOT_YOUR_TERRITORY": "это не ваша территория",
    "NOT_ADJACENT": "территории не соседние",
    "SESSION_EXPIRED": "сессия истекла",
    "RATE_LIMITED": "слишком много сообщений, подождите",
}


def format_error(message: Dict[str, Any]) -> str:
    code = str(message.get("code", ""))
    text = ERRORS.get(code, str(message.get("msg") or "неизвестная ошибка"))
    return f"[ошибка] {text} ({code})"


def format_chat(message: Dict[str, Any], state: GameState) -> str:
    sender_id = int(message.get("from", -1))
    nickname = state.player_nickname(sender_id) if sender_id in state.players else f"игрок {sender_id}"
    scope = "лично" if message.get("scope") == "player" else "чат"
    return f"[{scope}] {nickname}: {message.get('text', '')}"
