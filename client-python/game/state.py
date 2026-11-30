"""Локальная копия состояния партии и черновик приказов."""

from __future__ import annotations

import time
from typing import Any, Dict, List, Optional

from game.map import in_bounds, is_adjacent


class GameState:
    def __init__(self) -> None:
        self.round = 0
        self.phase = ""
        self.territories: Dict[int, Dict[str, int]] = {}
        self.players: Dict[int, Dict[str, Any]] = {}
        self.my_id: Optional[int] = None
        self.deadline_ms = 0
        self.draft: Dict[int, Dict[str, Any]] = {}
        self.submitted = False

    # ------------------------------------------------------------------ loading

    def load(self, state: Dict[str, Any], my_id: Optional[int] = None) -> None:
        self.round = int(state.get("round", 0) or 0)
        self.phase = str(state.get("phase", ""))

        territories: Dict[int, Dict[str, int]] = {}
        for item in state.get("territories", []) or []:
            territory_id = int(item["id"])
            territories[territory_id] = {
                "owner": int(item["owner"]),
                "army": int(item["army"]),
            }
        self.territories = territories

        players: Dict[int, Dict[str, Any]] = {}
        for item in state.get("players", []) or []:
            player_id = int(item["id"])
            players[player_id] = {
                "id": player_id,
                "nickname": str(item.get("nickname", "")),
                "connected": bool(item.get("connected", False)),
                "eliminated": bool(item.get("eliminated", False)),
                "alive": bool(item.get("alive", True)),
            }
        self.players = players

        if my_id is not None:
            self.my_id = int(my_id)

    def load_snapshot(self, message: Dict[str, Any], my_id: Optional[int] = None) -> None:
        self.load(message.get("state", {}) or {}, my_id)
        self.draft = {}
        for raw in message.get("yourDraft", []) or []:
            order = self._normalize_order(raw)
            if order is not None:
                self.draft[int(order["from"])] = order
        self.submitted = bool(message.get("submitted", False))

    def begin_round(self, round_number: int, deadline_ms: int) -> None:
        self.round = int(round_number)
        self.phase = "ORDERS"
        self.deadline_ms = int(deadline_ms)
        self.draft.clear()
        self.submitted = False

    # ------------------------------------------------------------------- events

    def apply_resolution(self, events: List[Dict[str, Any]]) -> None:
        for event in events:
            event_type = event.get("type")
            if event_type in ("CAPTURED", "REPELLED"):
                territory_id = int(event["territory"])
                self.territories[territory_id] = {
                    "owner": int(event["owner"]),
                    "army": int(event["army"]),
                }
            elif event_type == "DEVASTATED":
                territory_id = int(event["territory"])
                self.territories[territory_id] = {"owner": -1, "army": 0}
            elif event_type == "INCOME":
                territory_id = int(event["territory"])
                if territory_id in self.territories:
                    self.territories[territory_id]["army"] = int(event["army"])
            elif event_type == "ELIMINATED":
                player_id = int(event["playerId"])
                player = self.players.get(player_id)
                if player is not None:
                    player["eliminated"] = True
                    player["alive"] = False

    def set_connection(self, player_id: int, connected: bool) -> None:
        player = self.players.get(int(player_id))
        if player is not None:
            player["connected"] = bool(connected)

    # ------------------------------------------------------------------ queries

    def owner_of(self, territory: int) -> int:
        return int(self.territories.get(territory, {}).get("owner", -1))

    def army_of(self, territory: int) -> int:
        return int(self.territories.get(territory, {}).get("army", 0))

    def is_mine(self, territory: int) -> bool:
        return self.my_id is not None and self.owner_of(territory) == self.my_id

    def own_territories(self) -> List[int]:
        return sorted(tid for tid in self.territories if self.is_mine(tid))

    def territory_count(self, player_id: int) -> int:
        return sum(1 for tid in self.territories if self.owner_of(tid) == player_id)

    def army_count(self, player_id: int) -> int:
        return sum(self.army_of(tid) for tid in self.territories
                   if self.owner_of(tid) == player_id)

    def player_nickname(self, player_id: int) -> str:
        player = self.players.get(int(player_id))
        return str(player["nickname"]) if player else "?"

    def deadline_remaining(self) -> Optional[float]:
        if not self.deadline_ms:
            return None
        return max(0.0, self.deadline_ms / 1000.0 - time.time())

    # ------------------------------------------------------------------- draft

    def set_order(self, order: Dict[str, Any]) -> Optional[str]:
        normalized = self._normalize_order(order)
        if normalized is None:
            return "некорректный приказ"
        self.draft[int(normalized["from"])] = normalized
        self.submitted = False
        return None

    def remove_order(self, territory: int) -> None:
        self.draft.pop(int(territory), None)
        self.submitted = False

    def clear_draft(self) -> None:
        self.draft.clear()
        self.submitted = False

    def ordered_territories(self) -> List[int]:
        return sorted(self.draft)

    def orders_payload(self) -> List[Dict[str, Any]]:
        return [dict(self.draft[tid]) for tid in sorted(self.draft)]

    # --------------------------------------------------------------- validation

    def validate_attack(self, source: int, target: int, force: int) -> Optional[str]:
        problem = self._validate_source(source)
        if problem:
            return problem
        if not in_bounds(target):
            return "нет такой территории"
        if not is_adjacent(source, target):
            return "территории не соседние"
        army = self.army_of(source)
        if force < 1:
            return "сила атаки должна быть не меньше 1"
        if force > army:
            return f"в гарнизоне только {army}"
        return None

    def validate_support(self, source: int, target: int) -> Optional[str]:
        problem = self._validate_source(source)
        if problem:
            return problem
        if not in_bounds(target):
            return "нет такой территории"
        if not is_adjacent(source, target):
            return "территории не соседние"
        return None

    def validate_hold(self, source: int) -> Optional[str]:
        return self._validate_source(source)

    def _validate_source(self, source: int) -> Optional[str]:
        if not in_bounds(source):
            return "нет такой территории"
        if not self.is_mine(source):
            return "это не ваша территория"
        if self.army_of(source) < 1:
            return "на территории нет армии"
        return None

    @staticmethod
    def _normalize_order(order: Dict[str, Any]) -> Optional[Dict[str, Any]]:
        try:
            source = int(order["from"])
            order_type = str(order["type"]).upper()
        except (KeyError, TypeError, ValueError):
            return None

        normalized: Dict[str, Any] = {"from": source, "type": order_type}
        if order_type == "ATTACK":
            if "to" not in order or "force" not in order:
                return None
            normalized["to"] = int(order["to"])
            normalized["force"] = int(order["force"])
        elif order_type == "SUPPORT":
            if "to" not in order:
                return None
            normalized["to"] = int(order["to"])
        elif order_type != "HOLD":
            return None
        return normalized
