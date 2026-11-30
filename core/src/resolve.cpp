#include "risk/resolve.h"

#include <algorithm>

#include "risk/map.h"
#include "risk/rules.h"

namespace risk {
namespace {

struct SupportLink {
    int from;
    int to;
    int owner;
};

struct PendingOrder {
    int player;
    Order order;
};

bool ownsTerritory(const GameState& state, int territory, int player) {
    return state.territories[static_cast<size_t>(territory)].owner == player;
}

}  // namespace

ResolutionResult resolve(const GameState& state, const OrdersByPlayer& orders) {
    ResolutionResult result;
    result.state = state;

    std::array<std::array<int, kMaxPlayers>, kTerritoryCount> attack{};
    std::array<std::array<int, kMaxPlayers>, kTerritoryCount> support{};
    std::array<int, kTerritoryCount> incomingAttack{};
    std::array<int, kTerritoryCount> garrison{};

    for (int id = 0; id < kTerritoryCount; ++id) {
        garrison[static_cast<size_t>(id)] = state.territories[static_cast<size_t>(id)].army;
        result.state.territories[static_cast<size_t>(id)].army = garrison[static_cast<size_t>(id)];
    }

    std::vector<PendingOrder> pending;
    for (int player = 0; player < kMaxPlayers; ++player) {
        if (state.eliminated[static_cast<size_t>(player)]) {
            continue;
        }
        for (const Order& order : orders[static_cast<size_t>(player)]) {
            if (order.from < 0 || order.from >= kTerritoryCount) {
                continue;
            }
            if (!ownsTerritory(state, order.from, player)) {
                continue;
            }
            pending.push_back(PendingOrder{player, order});
        }
    }
    std::sort(pending.begin(), pending.end(), [](const PendingOrder& lhs, const PendingOrder& rhs) {
        return lhs.order.from < rhs.order.from;
    });

    std::vector<SupportLink> supportLinks;
    for (const PendingOrder& item : pending) {
        const Order& order = item.order;
        if (order.type == OrderType::Attack) {
            if (order.to < 0 || order.to >= kTerritoryCount) {
                continue;
            }
            const int available = garrison[static_cast<size_t>(order.from)];
            const int force = std::min(std::max(order.force, 0), available);
            if (force <= 0) {
                continue;
            }
            garrison[static_cast<size_t>(order.from)] -= force;
            attack[static_cast<size_t>(order.to)][static_cast<size_t>(item.player)] += force;
            incomingAttack[static_cast<size_t>(order.to)] += force;

            Event event;
            event.type = EventType::Attack;
            event.from = order.from;
            event.to = order.to;
            event.force = force;
            event.owner = item.player;
            result.events.push_back(event);
        } else if (order.type == OrderType::Support) {
            if (order.to < 0 || order.to >= kTerritoryCount) {
                continue;
            }
            supportLinks.push_back(SupportLink{order.from, order.to, item.player});

            Event event;
            event.type = EventType::Support;
            event.from = order.from;
            event.to = order.to;
            event.owner = item.player;
            result.events.push_back(event);
        }
    }

    // Support is cut when the supporting territory is attacked with more force
    // than its full pre-resolution garrison.
    for (const SupportLink& link : supportLinks) {
        if (incomingAttack[static_cast<size_t>(link.from)] >
            state.territories[static_cast<size_t>(link.from)].army) {
            Event event;
            event.type = EventType::SupportCut;
            event.from = link.from;
            event.to = link.to;
            result.events.push_back(event);
        } else {
            support[static_cast<size_t>(link.to)][static_cast<size_t>(link.owner)] += 1;
        }
    }

    // Outgoing forces have left their home territories before the battles.
    for (int id = 0; id < kTerritoryCount; ++id) {
        result.state.territories[static_cast<size_t>(id)].army = garrison[static_cast<size_t>(id)];
    }

    for (int target = 0; target < kTerritoryCount; ++target) {
        int totalAttack = 0;
        for (int player = 0; player < kMaxPlayers; ++player) {
            totalAttack += attack[static_cast<size_t>(target)][static_cast<size_t>(player)];
        }
        if (totalAttack == 0) {
            continue;
        }

        const int defender = state.territories[static_cast<size_t>(target)].owner;
        const int defenseSupport =
            (defender >= 0) ? support[static_cast<size_t>(target)][static_cast<size_t>(defender)] : 0;
        const int defense = garrison[static_cast<size_t>(target)] + defenseSupport + 1;

        int best = 0;
        int bestOwner = -1;
        int bestTies = 0;
        for (int player = 0; player < kMaxPlayers; ++player) {
            const int strength = attack[static_cast<size_t>(target)][static_cast<size_t>(player)] +
                                 support[static_cast<size_t>(target)][static_cast<size_t>(player)];
            if (strength <= 0) {
                continue;
            }
            if (strength > best) {
                best = strength;
                bestOwner = player;
                bestTies = 1;
            } else if (strength == best) {
                ++bestTies;
            }
        }

        Event event;
        event.territory = target;
        if (best > defense && bestTies == 1) {
            event.type = EventType::Captured;
            event.owner = bestOwner;
            event.army = best - defense;
            result.state.territories[static_cast<size_t>(target)].owner = bestOwner;
            result.state.territories[static_cast<size_t>(target)].army = best - defense;
        } else if (best > defense || best == defense) {
            event.type = EventType::Devastated;
            result.state.territories[static_cast<size_t>(target)].owner = kNeutralOwner;
            result.state.territories[static_cast<size_t>(target)].army = 0;
        } else {
            const int remaining = std::max(1, defense - best);
            event.type = EventType::Repelled;
            event.owner = defender;
            event.army = remaining;
            result.state.territories[static_cast<size_t>(target)].owner = defender;
            result.state.territories[static_cast<size_t>(target)].army = remaining;
        }
        result.events.push_back(event);
    }

    for (int player = 0; player < kMaxPlayers; ++player) {
        if (state.eliminated[static_cast<size_t>(player)]) {
            continue;
        }
        // Only a player who actually held territory can lose the last one.
        if (territoryCount(state, player) > 0 && territoryCount(result.state, player) == 0) {
            result.state.eliminated[static_cast<size_t>(player)] = true;
            Event event;
            event.type = EventType::Eliminated;
            event.player = player;
            result.events.push_back(event);
        }
    }

    return result;
}

}  // namespace risk
