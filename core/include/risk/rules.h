#pragma once

#include <string>
#include <vector>

#include "risk/types.h"

namespace risk {

struct ValidationResult {
    bool ok = true;
    std::string code;
    std::string message;
    int index = -1;
};

ValidationResult validateOrder(const GameState& state, int player, const Order& order);
ValidationResult validateOrders(const GameState& state, int player, const std::vector<Order>& orders);

struct VictoryResult {
    bool over = false;
    int winner = -1;
    std::string reason;
};

std::vector<Event> applyIncome(GameState& state);

int territoryCount(const GameState& state, int player);
int armyCount(const GameState& state, int player);

VictoryResult evaluateVictory(const GameState& state);

}  // namespace risk
