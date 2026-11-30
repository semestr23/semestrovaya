#pragma once

#include <array>
#include <string>
#include <vector>

namespace risk {

constexpr int kTerritoryCount = 16;
constexpr int kMinPlayers = 2;
constexpr int kMaxPlayers = 4;
constexpr int kArmyLimit = 20;
constexpr int kMaxRounds = 20;
constexpr int kNeutralOwner = -1;
constexpr int kNeutralGarrison = 2;
constexpr int kStartArmy = 3;

enum class OrderType { Attack, Support, Hold };

enum class EventType {
    Attack,
    Support,
    SupportCut,
    Captured,
    Repelled,
    Devastated,
    Income,
    Eliminated,
    GameOver
};

struct Territory {
    int id = 0;
    int owner = kNeutralOwner;
    int army = 0;
};

struct Order {
    int from = -1;
    OrderType type = OrderType::Hold;
    int to = -1;
    int force = 0;
};

struct GameState {
    int round = 1;
    std::array<Territory, kTerritoryCount> territories{};
    std::array<bool, kMaxPlayers> eliminated{};
};

struct Event {
    EventType type = EventType::Attack;
    int from = -1;
    int to = -1;
    int force = 0;
    int owner = -1;
    int territory = -1;
    int player = -1;
    int army = 0;
    int winner = -2;
    std::string reason;
};

inline const char* orderTypeName(OrderType type) {
    switch (type) {
        case OrderType::Attack: return "ATTACK";
        case OrderType::Support: return "SUPPORT";
        case OrderType::Hold: return "HOLD";
    }
    return "HOLD";
}

inline bool parseOrderType(const std::string& text, OrderType& out) {
    if (text == "ATTACK") {
        out = OrderType::Attack;
        return true;
    }
    if (text == "SUPPORT") {
        out = OrderType::Support;
        return true;
    }
    if (text == "HOLD") {
        out = OrderType::Hold;
        return true;
    }
    return false;
}

inline const char* eventTypeName(EventType type) {
    switch (type) {
        case EventType::Attack: return "ATTACK";
        case EventType::Support: return "SUPPORT";
        case EventType::SupportCut: return "SUPPORT_CUT";
        case EventType::Captured: return "CAPTURED";
        case EventType::Repelled: return "REPELLED";
        case EventType::Devastated: return "DEVASTATED";
        case EventType::Income: return "INCOME";
        case EventType::Eliminated: return "ELIMINATED";
        case EventType::GameOver: return "GAME_OVER";
    }
    return "UNKNOWN";
}

}  // namespace risk
