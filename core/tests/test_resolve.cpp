#include <doctest/doctest.h>

#include "risk/resolve.h"
#include "test_helpers.h"

using namespace risk;
using testutil::attack;
using testutil::blankState;
using testutil::findEvent;
using testutil::hasEvent;
using testutil::hold;
using testutil::setTerritory;
using testutil::support;

TEST_CASE("resolve: single attack - capture") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 4));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.territories[1].army == 1);
    CHECK(result.state.territories[0].owner == 0);
    CHECK(result.state.territories[0].army == 1);
    CHECK(hasEvent(result.events, EventType::Attack, 0, 1));
    CHECK(hasEvent(result.events, EventType::Captured));

    const Event* captured = findEvent(result.events, EventType::Captured, 1);
    REQUIRE(captured != nullptr);
    CHECK(captured->owner == 0);
    CHECK(captured->army == 1);
}

TEST_CASE("resolve: single attack - repelled") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 2));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 1);
    CHECK(result.state.territories[1].army == 1);
    CHECK(result.state.territories[0].army == 3);
    CHECK(hasEvent(result.events, EventType::Repelled));
}

TEST_CASE("resolve: single attack - equal strength devastates") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == kNeutralOwner);
    CHECK(result.state.territories[1].army == 0);
    CHECK(hasEvent(result.events, EventType::Devastated));
}

TEST_CASE("resolve: two attacks into one target - strongest wins") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 2, 1, 3);
    setTerritory(state, 1, 2, 1);
    setTerritory(state, 12, 2, 4);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 5));
    orders[1].push_back(attack(2, 1, 3));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.territories[1].army == 3);
    CHECK(result.state.territories[0].army == 0);
    CHECK(result.state.territories[2].army == 0);
}

TEST_CASE("resolve: two equal attacks into one target devastate it") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 2, 1, 4);
    setTerritory(state, 1, 2, 1);
    setTerritory(state, 12, 2, 4);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 4));
    orders[1].push_back(attack(2, 1, 4));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == kNeutralOwner);
    CHECK(result.state.territories[1].army == 0);
    CHECK(hasEvent(result.events, EventType::Devastated));
}

TEST_CASE("resolve: support strengthens an attack") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 5, 0, 3);
    setTerritory(state, 1, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));
    orders[0].push_back(support(5, 1));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.territories[1].army == 1);
    CHECK(hasEvent(result.events, EventType::Support, 5, 1));
    CHECK_FALSE(hasEvent(result.events, EventType::SupportCut, 5, 1));

    // Without the support the same attack is exactly equal to the defence.
    OrdersByPlayer noSupport{};
    noSupport[0].push_back(attack(0, 1, 3));
    const ResolutionResult plain = resolve(state, noSupport);
    CHECK(plain.state.territories[1].owner == kNeutralOwner);
}

TEST_CASE("resolve: support strengthens defence and wins by exactly one") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 4);
    setTerritory(state, 1, 1, 3);
    setTerritory(state, 2, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 4));
    orders[1].push_back(support(2, 1));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 1);
    CHECK(result.state.territories[1].army == 1);
    CHECK(hasEvent(result.events, EventType::Repelled));

    OrdersByPlayer noSupport{};
    noSupport[0].push_back(attack(0, 1, 4));
    const ResolutionResult plain = resolve(state, noSupport);
    CHECK(plain.state.territories[1].owner == kNeutralOwner);
}

TEST_CASE("resolve: support is cut when its territory is attacked harder than its garrison") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 4, 0, 5);
    setTerritory(state, 1, 1, 2);
    setTerritory(state, 5, 1, 1);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));
    orders[0].push_back(attack(4, 5, 2));
    orders[1].push_back(support(5, 1));

    const ResolutionResult result = resolve(state, orders);

    CHECK(hasEvent(result.events, EventType::SupportCut, 5, 1));
    CHECK(result.state.territories[1].owner == kNeutralOwner);
    CHECK(result.state.territories[1].army == 0);
    CHECK(result.state.territories[5].owner == kNeutralOwner);
    CHECK(result.state.territories[5].army == 0);
}

TEST_CASE("resolve: support survives an attack that is not stronger than the garrison") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 4, 0, 5);
    setTerritory(state, 1, 1, 2);
    setTerritory(state, 5, 1, 3);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));
    orders[0].push_back(attack(4, 5, 2));
    orders[1].push_back(support(5, 1));

    const ResolutionResult result = resolve(state, orders);

    CHECK_FALSE(hasEvent(result.events, EventType::SupportCut, 5, 1));
    CHECK(result.state.territories[1].owner == 1);
    CHECK(result.state.territories[1].army == 1);
}

TEST_CASE("resolve: mutual attack swaps territories") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 3);
    setTerritory(state, 1, 1, 3);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));
    orders[1].push_back(attack(1, 0, 3));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.territories[1].army == 2);
    CHECK(result.state.territories[0].owner == 1);
    CHECK(result.state.territories[0].army == 2);
}

TEST_CASE("resolve: attack from a territory captured in the same round still lands") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 3);
    setTerritory(state, 1, 1, 3);
    setTerritory(state, 2, 1, 6);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 3));
    orders[1].push_back(attack(1, 0, 2));
    orders[1].push_back(attack(2, 0, 6));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[0].owner == 1);
    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.territories[1].army == 1);
}

TEST_CASE("resolve: holds and unattacked territories keep their armies") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 3);
    setTerritory(state, 1, 1, 2);

    OrdersByPlayer orders{};
    orders[0].push_back(Order{0, OrderType::Hold, -1, 0});

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[0].army == 3);
    CHECK(result.state.territories[1].army == 2);
    CHECK(result.events.empty());
}

TEST_CASE("resolve: orders from a non-owner or an eliminated player are ignored") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);
    setTerritory(state, 12, 2, 4);
    state.eliminated[3] = true;

    OrdersByPlayer orders{};
    orders[1].push_back(attack(0, 1, 5));
    orders[3].push_back(hold(12));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[0].owner == 0);
    CHECK(result.state.territories[0].army == 5);
    CHECK(result.state.territories[1].owner == 1);
    CHECK(result.state.territories[1].army == 2);
    CHECK(result.events.empty());
}

TEST_CASE("resolve: elimination is reported") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 1);
    setTerritory(state, 12, 2, 4);
    state.eliminated[3] = true;

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 5));

    const ResolutionResult result = resolve(state, orders);

    CHECK(result.state.territories[1].owner == 0);
    CHECK(result.state.eliminated[1]);
    CHECK(hasEvent(result.events, EventType::Eliminated));
}

TEST_CASE("resolve: two runs of the same input are identical") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 6);
    setTerritory(state, 5, 0, 4);
    setTerritory(state, 1, 1, 3);
    setTerritory(state, 2, 1, 5);
    setTerritory(state, 4, 2, 2);
    setTerritory(state, 6, 2, 4);

    OrdersByPlayer orders{};
    orders[0].push_back(attack(0, 1, 4));
    orders[0].push_back(support(5, 1));
    orders[1].push_back(attack(2, 1, 3));
    orders[1].push_back(support(1, 2));
    orders[2].push_back(attack(4, 0, 2));

    const ResolutionResult first = resolve(state, orders);
    const ResolutionResult second = resolve(state, orders);

    REQUIRE(first.events.size() == second.events.size());
    for (size_t i = 0; i < first.events.size(); ++i) {
        CHECK(first.events[i].type == second.events[i].type);
        CHECK(first.events[i].from == second.events[i].from);
        CHECK(first.events[i].to == second.events[i].to);
        CHECK(first.events[i].territory == second.events[i].territory);
        CHECK(first.events[i].owner == second.events[i].owner);
        CHECK(first.events[i].army == second.events[i].army);
    }

    for (int id = 0; id < kTerritoryCount; ++id) {
        CHECK(first.state.territories[static_cast<size_t>(id)].owner ==
              second.state.territories[static_cast<size_t>(id)].owner);
        CHECK(first.state.territories[static_cast<size_t>(id)].army ==
              second.state.territories[static_cast<size_t>(id)].army);
    }
}
