#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "risk/types.h"

namespace risk {

using AdjacencyMatrix = std::array<std::array<uint8_t, kTerritoryCount>, kTerritoryCount>;

const AdjacencyMatrix& adjacency();
bool areAdjacent(int from, int to);
std::vector<int> neighbors(int id);

const std::array<int, 12>& startOrder();

GameState makeInitialState(int playerCount);

}  // namespace risk
