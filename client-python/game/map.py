"""Карта 4x4 и список смежности — зеркало core/src/map.cpp."""

from __future__ import annotations

from typing import Tuple

TERRITORY_COUNT = 16

GRID_ROWS: Tuple[Tuple[int, ...], ...] = (
    (0, 1, 2, 3),
    (4, 5, 6, 7),
    (8, 9, 10, 11),
    (12, 13, 14, 15),
)

ADJACENCY = {
    0: (1, 4, 5),
    1: (0, 2, 5),
    2: (1, 3, 6),
    3: (2, 6, 7),
    4: (0, 5, 8),
    5: (0, 1, 4, 6, 9),
    6: (2, 3, 5, 7, 10),
    7: (3, 6, 11),
    8: (4, 9, 12, 13),
    9: (5, 8, 10, 13),
    10: (6, 9, 11, 14),
    11: (7, 10, 14, 15),
    12: (8, 13),
    13: (8, 9, 12, 14),
    14: (10, 11, 13, 15),
    15: (11, 14),
}

assert len(ADJACENCY) == TERRITORY_COUNT
assert all(2 <= len(neighbors) <= 5 for neighbors in ADJACENCY.values())
assert all(source in ADJACENCY[target]
           for source, neighbors in ADJACENCY.items()
           for target in neighbors)


def in_bounds(territory: int) -> bool:
    return 0 <= territory < TERRITORY_COUNT


def neighbors(territory: int) -> Tuple[int, ...]:
    return ADJACENCY.get(territory, ())


def is_adjacent(source: int, target: int) -> bool:
    return target in ADJACENCY.get(source, ())
