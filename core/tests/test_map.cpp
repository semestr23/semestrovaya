#include <doctest/doctest.h>

#include <set>
#include <vector>

#include "risk/map.h"
#include "risk/rules.h"

using namespace risk;

TEST_CASE("map: 16 territories, symmetric adjacency, degrees 2..5") {
    const AdjacencyMatrix& matrix = adjacency();
    int edgeCount = 0;

    for (int from = 0; from < kTerritoryCount; ++from) {
        int degree = 0;
        for (int to = 0; to < kTerritoryCount; ++to) {
            CHECK(matrix[static_cast<size_t>(from)][static_cast<size_t>(to)] ==
                  matrix[static_cast<size_t>(to)][static_cast<size_t>(from)]);
            if (matrix[static_cast<size_t>(from)][static_cast<size_t>(to)] != 0) {
                ++degree;
                ++edgeCount;
            }
        }
        CHECK(matrix[static_cast<size_t>(from)][static_cast<size_t>(from)] == 0);
        CHECK(degree >= 2);
        CHECK(degree <= 5);
    }

    CHECK(edgeCount / 2 == 28);
}

TEST_CASE("map: graph is connected") {
    std::array<bool, kTerritoryCount> visited{};
    std::vector<int> stack{0};
    visited[0] = true;
    int reached = 1;

    while (!stack.empty()) {
        const int current = stack.back();
        stack.pop_back();
        for (int next : neighbors(current)) {
            if (!visited[static_cast<size_t>(next)]) {
                visited[static_cast<size_t>(next)] = true;
                ++reached;
                stack.push_back(next);
            }
        }
    }

    CHECK(reached == kTerritoryCount);
}

TEST_CASE("map: adjacency queries handle invalid input") {
    CHECK(areAdjacent(0, 1));
    CHECK(areAdjacent(1, 0));
    CHECK(areAdjacent(0, 5));
    CHECK_FALSE(areAdjacent(0, 15));
    CHECK_FALSE(areAdjacent(0, 0));
    CHECK_FALSE(areAdjacent(-1, 0));
    CHECK_FALSE(areAdjacent(0, kTerritoryCount));
    CHECK(neighbors(-1).empty());
    CHECK(neighbors(kTerritoryCount).empty());
}

TEST_CASE("map: start order is unique and has 12 entries") {
    std::set<int> unique;
    for (int id : startOrder()) {
        CHECK(id >= 0);
        CHECK(id < kTerritoryCount);
        unique.insert(id);
    }
    CHECK(startOrder().size() == 12);
    CHECK(unique.size() == 12);
}

TEST_CASE("map: initial state for 2..4 players") {
    for (int players = kMinPlayers; players <= kMaxPlayers; ++players) {
        const GameState state = makeInitialState(players);

        CHECK(state.round == 1);
        for (int player = 0; player < kMaxPlayers; ++player) {
            CHECK_FALSE(state.eliminated[static_cast<size_t>(player)]);
        }

        int owned = 0;
        int neutral = 0;
        for (const Territory& territory : state.territories) {
            if (territory.owner == kNeutralOwner) {
                ++neutral;
                CHECK(territory.army == kNeutralGarrison);
            } else {
                ++owned;
                CHECK(territory.owner >= 0);
                CHECK(territory.owner < players);
                CHECK(territory.army == kStartArmy);
            }
        }

        CHECK(owned == 3 * players);
        CHECK(neutral == kTerritoryCount - 3 * players);
        for (int player = 0; player < players; ++player) {
            CHECK(territoryCount(state, player) == 3);
        }
    }
}

TEST_CASE("map: initial state clamps player count") {
    const GameState tooFew = makeInitialState(1);
    CHECK(territoryCount(tooFew, 0) == 3);
    CHECK(territoryCount(tooFew, 1) == 3);

    const GameState tooMany = makeInitialState(9);
    CHECK(territoryCount(tooMany, 3) == 3);
    CHECK(territoryCount(tooMany, 4) == 0);
}
