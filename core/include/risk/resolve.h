#pragma once

#include <array>
#include <vector>

#include "risk/types.h"

namespace risk {

using OrdersByPlayer = std::array<std::vector<Order>, kMaxPlayers>;

struct ResolutionResult {
    GameState state;
    std::vector<Event> events;
};

ResolutionResult resolve(const GameState& state, const OrdersByPlayer& orders);

}  // namespace risk
