#pragma once

#include <vector>

#include "risk/types.h"

namespace testutil {

inline risk::GameState blankState() {
    risk::GameState state;
    for (int id = 0; id < risk::kTerritoryCount; ++id) {
        state.territories[static_cast<size_t>(id)] = risk::Territory{id, risk::kNeutralOwner, 0};
    }
    state.round = 1;
    state.eliminated.fill(false);
    return state;
}

inline void setTerritory(risk::GameState& state, int id, int owner, int army) {
    state.territories[static_cast<size_t>(id)] = risk::Territory{id, owner, army};
}

inline risk::Order attack(int from, int to, int force) {
    return risk::Order{from, risk::OrderType::Attack, to, force};
}

inline risk::Order support(int from, int to) {
    return risk::Order{from, risk::OrderType::Support, to, 0};
}

inline risk::Order hold(int from) {
    return risk::Order{from, risk::OrderType::Hold, -1, 0};
}

inline bool hasEvent(const std::vector<risk::Event>& events, risk::EventType type) {
    for (const risk::Event& event : events) {
        if (event.type == type) {
            return true;
        }
    }
    return false;
}

inline bool hasEvent(const std::vector<risk::Event>& events, risk::EventType type, int from, int to) {
    for (const risk::Event& event : events) {
        if (event.type == type && event.from == from && event.to == to) {
            return true;
        }
    }
    return false;
}

inline const risk::Event* findEvent(const std::vector<risk::Event>& events, risk::EventType type, int territory) {
    for (const risk::Event& event : events) {
        if (event.type == type && event.territory == territory) {
            return &event;
        }
    }
    return nullptr;
}

}  // namespace testutil
