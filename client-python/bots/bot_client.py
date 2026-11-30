"""Боты для нагрузочного теста: N клиентов и случайные валидные приказы."""

from __future__ import annotations

import argparse
import os
import random
import sys
import threading
import time
from typing import Any, Dict, List, Optional

sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

from game.map import neighbors  # noqa: E402
from game.state import GameState  # noqa: E402
from net.client import (  # noqa: E402
    ClientError,
    ConnectionLost,
    GameClient,
    SessionExpired,
)


class BotStats:
    def __init__(self) -> None:
        self.messages = 0
        self.orders = 0
        self.rounds = 0
        self.games_over = 0
        self.errors = 0


class Bot(threading.Thread):
    def __init__(self, host: str, port: int, nickname: str, seed: int,
                 stop_event: threading.Event, quiet: bool):
        super().__init__(name="bot-" + nickname, daemon=True)
        self.client = GameClient(host, port, nickname)
        self.nickname = nickname
        self.state = GameState()
        self.stats = BotStats()
        self.room_id = ""
        self.is_host = False
        self.stop_event = stop_event
        self.quiet = quiet
        self.rng = random.Random(seed)

    # ------------------------------------------------------------------ setup

    def connect(self) -> "Bot":
        welcome = self.client.connect()
        self.state.my_id = int(welcome["playerId"])
        return self

    def create_room(self, max_players: int) -> str:
        self.client.send("CREATE_ROOM", name="bots-" + self.nickname,
                         maxPlayers=max_players, orderTimeoutSec=60)
        message = self.client.wait_for("ROOM_UPDATE", 5)
        self.room_id = str(message["room"]["id"])
        self.is_host = True
        return self.room_id

    def join_room(self, room_id: str) -> None:
        self.client.send("JOIN_ROOM", roomId=room_id)
        self.client.wait_for("ROOM_UPDATE", 5)
        self.room_id = room_id

    def set_ready(self) -> None:
        self.client.send("SET_READY", ready=True)

    def wait_all_ready(self, timeout: float = 15.0) -> None:
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            remaining = max(0.1, deadline - time.monotonic())
            message = self.client.wait_for("ROOM_UPDATE", remaining)
            players = message["room"].get("players", [])
            if len(players) >= 2 and all(player.get("ready") for player in players):
                return
        raise TimeoutError("боты не собрались в комнате " + self.room_id)

    def start_game(self) -> None:
        self.client.send("START_GAME")

    # ----------------------------------------------------------------- thread

    def run(self) -> None:
        while not self.stop_event.is_set():
            try:
                message = self.client.poll(0.1)
            except ConnectionLost:
                if self.stop_event.is_set() or not self.resume():
                    return
                continue
            if message is None:
                continue
            self.stats.messages += 1
            self.handle(message)
        self.client.close()

    def resume(self) -> bool:
        for _ in range(3):
            if self.stop_event.is_set():
                return False
            try:
                self.client.resume()
                self.state.my_id = self.client.player_id
                return True
            except SessionExpired:
                return False
            except (ClientError, OSError):
                time.sleep(1.0)
        return False

    def handle(self, message: Dict[str, Any]) -> None:
        message_type = message.get("t")
        if message_type == "GAME_STARTED":
            self.state.load(message.get("state", {}), message.get("playerId"))
        elif message_type == "SNAPSHOT":
            self.state.load_snapshot(message)
        elif message_type == "PHASE_CHANGE":
            if message.get("phase") == "ORDERS":
                self.state.begin_round(int(message["round"]),
                                       int(message.get("deadlineMs", 0)))
                self.submit_orders()
        elif message_type == "RESOLUTION":
            self.state.apply_resolution(message.get("events", []))
            self.stats.rounds += 1
        elif message_type == "GAME_OVER":
            self.state.phase = "FINISHED"
            self.stats.games_over += 1
            if not self.quiet:
                print(f"[{self.nickname}] игра окончена: {message.get('reason')}")
        elif message_type == "ERROR":
            self.stats.errors += 1
            if not self.quiet:
                print(f"[{self.nickname}] ERROR {message.get('code')}: {message.get('msg')}")

    # ----------------------------------------------------------------- orders

    def is_eliminated(self) -> bool:
        player_id = self.state.my_id if self.state.my_id is not None else -1
        player = self.state.players.get(player_id)
        return bool(player and player.get("eliminated"))

    def submit_orders(self) -> None:
        if self.is_eliminated():
            return
        orders = self.choose_orders()
        self.client.send("SUBMIT_ORDERS", round=self.state.round, orders=orders)
        self.stats.orders += len(orders)

    def choose_orders(self) -> List[Dict[str, Any]]:
        orders: List[Dict[str, Any]] = []
        for territory in self.state.own_territories():
            army = self.state.army_of(territory)
            if army < 1:
                continue

            adjacent = list(neighbors(territory))
            roll = self.rng.random()
            if roll < 0.60 and adjacent:
                target = self.rng.choice(adjacent)
                force = self.rng.randint(1, army)
                orders.append({"from": territory, "type": "ATTACK",
                               "to": target, "force": force})
            elif roll < 0.85 and adjacent:
                target = self.rng.choice(adjacent)
                orders.append({"from": territory, "type": "SUPPORT", "to": target})
            else:
                orders.append({"from": territory, "type": "HOLD"})
        return orders


def build_groups(bots: List[Bot], rooms: int) -> List[List[Bot]]:
    groups: List[List[Bot]] = [[] for _ in range(rooms)]
    for index, bot in enumerate(bots):
        groups[index % rooms].append(bot)
    return groups


def setup_group(group: List[Bot], room_id: Optional[str]) -> None:
    host = group[0]
    if room_id:
        for bot in group:
            bot.join_room(room_id)
    else:
        host.create_room(min(4, len(group)))
        for bot in group[1:]:
            bot.join_room(host.room_id)

    for bot in group:
        bot.set_ready()
    host.wait_all_ready()
    host.start_game()


def parse_args(argv=None):
    parser = argparse.ArgumentParser(description="Боты Risk-lite для нагрузочного теста")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=5555)
    parser.add_argument("--bots", type=int, default=8)
    parser.add_argument("--rooms", type=int, default=0,
                        help="0 — разложить по 4 бота в комнату")
    parser.add_argument("--room", default=None, help="id готовой комнаты")
    parser.add_argument("--duration", type=float, default=15.0)
    parser.add_argument("--seed", type=int, default=1)
    parser.add_argument("--quiet", action="store_true")
    return parser.parse_args(argv)


def main(argv=None) -> int:
    args = parse_args(argv)

    if args.bots < 2:
        print("нужно минимум 2 бота")
        return 2

    if args.room:
        rooms = 1
        if args.bots > 4:
            print("в комнату помещается максимум 4 бота")
            return 2
    else:
        rooms = args.rooms if args.rooms > 0 else max(1, (args.bots + 3) // 4)
        if args.bots > rooms * 4:
            print("ботов больше, чем мест: увеличьте --rooms")
            return 2
        if args.bots < rooms * 2:
            print("в каждой комнате нужно минимум 2 бота")
            return 2

    stop_event = threading.Event()
    bots = [
        Bot(args.host, args.port, "bot%d" % (index + 1), args.seed + index,
            stop_event, args.quiet)
        for index in range(args.bots)
    ]

    started: List[Bot] = []
    try:
        for bot in bots:
            bot.connect()

        groups = build_groups(bots, rooms)
        for group in groups:
            if len(group) < 2:
                raise ValueError("в каждой комнате нужно минимум 2 бота")
            setup_group(group, args.room)

        for bot in bots:
            bot.start()
            started.append(bot)

        time.sleep(max(0.1, args.duration))
    except (ClientError, OSError, TimeoutError, ValueError) as error:
        print("Ошибка ботов: %s" % error)
        return 1
    finally:
        stop_event.set()
        for bot in bots:
            bot.client.close()
        for bot in started:
            bot.join(timeout=2)

    total_rounds = sum(bot.stats.rounds for bot in bots)
    total_orders = sum(bot.stats.orders for bot in bots)
    total_games = sum(bot.stats.games_over for bot in bots)
    total_errors = sum(bot.stats.errors for bot in bots)

    print("BOTS_SUMMARY bots=%d rooms=%d games_over=%d rounds=%d orders=%d errors=%d"
          % (len(bots), rooms, total_games, total_rounds, total_orders, total_errors))
    return 0 if total_errors == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
