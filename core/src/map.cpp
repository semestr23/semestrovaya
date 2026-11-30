#include "risk/map.h"

#include <algorithm>

namespace risk {
namespace {

struct Edge {
    uint8_t a;
    uint8_t b;
};

// 4x4 grid (24 edges) + 4 diagonals. Every vertex keeps degree 2..5.
constexpr std::array<Edge, 28> kEdges{{
    {0, 1}, {1, 2}, {2, 3},
    {4, 5}, {5, 6}, {6, 7},
    {8, 9}, {9, 10}, {10, 11},
    {12, 13}, {13, 14}, {14, 15},
    {0, 4}, {1, 5}, {2, 6}, {3, 7},
    {4, 8}, {5, 9}, {6, 10}, {7, 11},
    {8, 12}, {9, 13}, {10, 14}, {11, 15},
    {0, 5}, {3, 6}, {8, 13}, {11, 14},
}};

constexpr AdjacencyMatrix buildAdjacency() {
    AdjacencyMatrix matrix{};
    for (const Edge& edge : kEdges) {
        matrix[edge.a][edge.b] = 1;
        matrix[edge.b][edge.a] = 1;
    }
    return matrix;
}

constexpr AdjacencyMatrix kAdjacency = buildAdjacency();

constexpr std::array<int, 12> kStartOrder{{
    0, 5, 10,
    3, 12, 7,
    15, 4, 11,
    8, 2, 13,
}};

}  // namespace

const AdjacencyMatrix& adjacency() {
    return kAdjacency;
}

bool areAdjacent(int from, int to) {
    if (from < 0 || from >= kTerritoryCount || to < 0 || to >= kTerritoryCount) {
        return false;
    }
    return kAdjacency[static_cast<size_t>(from)][static_cast<size_t>(to)] != 0;
}

std::vector<int> neighbors(int id) {
    std::vector<int> result;
    if (id < 0 || id >= kTerritoryCount) {
        return result;
    }
    for (int other = 0; other < kTerritoryCount; ++other) {
        if (kAdjacency[static_cast<size_t>(id)][static_cast<size_t>(other)] != 0) {
            result.push_back(other);
        }
    }
    return result;
}

const std::array<int, 12>& startOrder() {
    return kStartOrder;
}

GameState makeInitialState(int playerCount) {
    playerCount = std::max(kMinPlayers, std::min(kMaxPlayers, playerCount));

    GameState state;
    for (int id = 0; id < kTerritoryCount; ++id) {
        state.territories[static_cast<size_t>(id)] = Territory{id, kNeutralOwner, kNeutralGarrison};
    }

    for (int player = 0; player < playerCount; ++player) {
        for (int slot = 0; slot < 3; ++slot) {
            const int id = kStartOrder[static_cast<size_t>(player * 3 + slot)];
            state.territories[static_cast<size_t>(id)].owner = player;
            state.territories[static_cast<size_t>(id)].army = kStartArmy;
        }
    }

    state.round = 1;
    state.eliminated.fill(false);
    return state;
}

}  // namespace risk
