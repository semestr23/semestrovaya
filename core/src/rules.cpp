#include "risk/rules.h"

#include <array>
#include <cstdio>

#include "risk/map.h"

namespace risk {
namespace {

ValidationResult makeError(const char* code, const char* message, int index = -1) {
    ValidationResult result;
    result.ok = false;
    result.code = code;
    result.message = message;
    result.index = index;
    return result;
}

}  // namespace

ValidationResult validateOrder(const GameState& state, int player, const Order& order) {
    if (player < 0 || player >= kMaxPlayers) {
        return makeError("INVALID_ORDER", "unknown player");
    }
    if (order.from < 0 || order.from >= kTerritoryCount) {
        return makeError("INVALID_ORDER", "territory index out of range");
    }

    const Territory& source = state.territories[static_cast<size_t>(order.from)];
    if (source.owner != player) {
        return makeError("NOT_YOUR_TERRITORY", "territory does not belong to the player");
    }
    if (source.army < 1) {
        return makeError("INVALID_ORDER", "territory has no army");
    }

    switch (order.type) {
        case OrderType::Attack:
            if (order.to < 0 || order.to >= kTerritoryCount) {
                return makeError("INVALID_ORDER", "target index out of range");
            }
            if (!areAdjacent(order.from, order.to)) {
                return makeError("NOT_ADJACENT", "target is not adjacent to the source");
            }
            if (order.force < 1 || order.force > source.army) {
                return makeError("INVALID_ORDER", "attack force must be in [1, army]");
            }
            return ValidationResult{};
        case OrderType::Support:
            if (order.to < 0 || order.to >= kTerritoryCount) {
                return makeError("INVALID_ORDER", "target index out of range");
            }
            if (!areAdjacent(order.from, order.to)) {
                return makeError("NOT_ADJACENT", "supported territory is not adjacent to the source");
            }
            return ValidationResult{};
        case OrderType::Hold:
            return ValidationResult{};
    }
    return makeError("INVALID_ORDER", "unknown order type");
}

ValidationResult validateOrders(const GameState& state, int player, const std::vector<Order>& orders) {
    std::array<bool, kTerritoryCount> used{};
    for (size_t i = 0; i < orders.size(); ++i) {
        const Order& order = orders[i];
        ValidationResult result = validateOrder(state, player, order);
        if (!result.ok) {
            result.index = static_cast<int>(i);
            return result;
        }
        if (used[static_cast<size_t>(order.from)]) {
            return makeError("INVALID_ORDER", "duplicate order for the territory", static_cast<int>(i));
        }
        used[static_cast<size_t>(order.from)] = true;
    }
    return ValidationResult{};
}

int territoryCount(const GameState& state, int player) {
    int count = 0;
    for (const Territory& territory : state.territories) {
        if (territory.owner == player) {
            ++count;
        }
    }
    return count;
}

int armyCount(const GameState& state, int player) {
    int count = 0;
    for (const Territory& territory : state.territories) {
        if (territory.owner == player) {
            count += territory.army;
        }
    }
    return count;
}

std::vector<Event> applyIncome(GameState& state) {
    std::vector<Event> events;
    for (int id = 0; id < kTerritoryCount; ++id) {
        Territory& territory = state.territories[static_cast<size_t>(id)];
        if (territory.owner == kNeutralOwner || territory.army >= kArmyLimit) {
            continue;
        }
        ++territory.army;
        Event event;
        event.type = EventType::Income;
        event.owner = territory.owner;
        event.territory = id;
        event.army = territory.army;
        events.push_back(event);
    }
    return events;
}

VictoryResult evaluateVictory(const GameState& state) {
    VictoryResult result;

    std::array<int, kMaxPlayers> counts{};
    int alive = 0;
    int lastAlive = -1;
    for (int player = 0; player < kMaxPlayers; ++player) {
        counts[static_cast<size_t>(player)] = territoryCount(state, player);
        const bool active = !state.eliminated[static_cast<size_t>(player)] &&
                            counts[static_cast<size_t>(player)] > 0;
        if (active) {
            ++alive;
            lastAlive = player;
        }
    }

    for (int player = 0; player < kMaxPlayers; ++player) {
        if (counts[static_cast<size_t>(player)] * 2 > kTerritoryCount) {
            result.over = true;
            result.winner = player;
            result.reason = "territories";
            return result;
        }
    }

    if (alive <= 1) {
        result.over = true;
        result.winner = (alive == 1) ? lastAlive : -1;
        result.reason = "last_player";
        return result;
    }

    if (state.round >= kMaxRounds) {
        int bestPlayer = -1;
        int bestCount = -1;
        int bestTies = 0;
        for (int player = 0; player < kMaxPlayers; ++player) {
            if (state.eliminated[static_cast<size_t>(player)]) {
                continue;
            }
            const int count = counts[static_cast<size_t>(player)];
            if (count > bestCount) {
                bestPlayer = player;
                bestCount = count;
                bestTies = 1;
            } else if (count == bestCount) {
                ++bestTies;
            }
        }
        result.over = true;
        result.reason = "round_limit";
        result.winner = (bestTies == 1) ? bestPlayer : -1;
    }

    return result;
}

}  // namespace risk
