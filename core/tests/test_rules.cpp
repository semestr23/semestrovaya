#include <doctest/doctest.h>

#include "risk/map.h"
#include "risk/rules.h"
#include "test_helpers.h"

using namespace risk;
using testutil::blankState;
using testutil::setTerritory;

TEST_CASE("income: every owned territory gains one army, cap is 20") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 20);
    setTerritory(state, 1, 0, 19);
    setTerritory(state, 2, 0, 1);
    setTerritory(state, 3, kNeutralOwner, 2);

    const std::vector<Event> events = applyIncome(state);

    CHECK(state.territories[0].army == 20);
    CHECK(state.territories[1].army == 20);
    CHECK(state.territories[2].army == 2);
    CHECK(state.territories[3].army == 2);

    REQUIRE(events.size() == 2);
    CHECK(events[0].type == EventType::Income);
    CHECK(events[0].territory == 1);
    CHECK(events[0].army == 20);
    CHECK(events[1].territory == 2);
    CHECK(events[1].army == 2);
}

TEST_CASE("counts: territories and armies per player") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 0, 2);
    setTerritory(state, 2, 1, 7);
    setTerritory(state, 3, kNeutralOwner, 2);

    CHECK(territoryCount(state, 0) == 2);
    CHECK(territoryCount(state, 1) == 1);
    CHECK(territoryCount(state, 2) == 0);
    CHECK(armyCount(state, 0) == 7);
    CHECK(armyCount(state, 1) == 7);
    CHECK(armyCount(state, 2) == 0);
}

TEST_CASE("victory: more than half of the map wins") {
    GameState state = blankState();
    for (int id = 0; id < 9; ++id) {
        setTerritory(state, id, 0, 3);
    }
    for (int id = 9; id < 16; ++id) {
        setTerritory(state, id, 1, 3);
    }

    const VictoryResult result = evaluateVictory(state);

    CHECK(result.over);
    CHECK(result.winner == 0);
    CHECK(result.reason == "territories");
}

TEST_CASE("victory: exactly half is not enough") {
    GameState state = blankState();
    for (int id = 0; id < 8; ++id) {
        setTerritory(state, id, 0, 3);
    }
    for (int id = 8; id < 16; ++id) {
        setTerritory(state, id, 1, 3);
    }

    CHECK_FALSE(evaluateVictory(state).over);
}

TEST_CASE("victory: last surviving player wins") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 3);
    setTerritory(state, 1, 1, 3);
    state.eliminated[2] = true;
    state.eliminated[3] = true;

    CHECK_FALSE(evaluateVictory(state).over);

    state.eliminated[1] = true;
    const VictoryResult result = evaluateVictory(state);

    CHECK(result.over);
    CHECK(result.winner == 0);
    CHECK(result.reason == "last_player");
}

TEST_CASE("victory: no players left is a draw") {
    GameState state = blankState();
    for (int player = 0; player < kMaxPlayers; ++player) {
        state.eliminated[static_cast<size_t>(player)] = true;
    }

    const VictoryResult result = evaluateVictory(state);

    CHECK(result.over);
    CHECK(result.winner == -1);
    CHECK(result.reason == "last_player");
}

TEST_CASE("victory: round limit decides by territory count") {
    GameState state = blankState();
    state.round = kMaxRounds;
    for (int id = 0; id < 5; ++id) {
        setTerritory(state, id, 0, 3);
    }
    for (int id = 5; id < 8; ++id) {
        setTerritory(state, id, 1, 3);
    }

    const VictoryResult result = evaluateVictory(state);

    CHECK(result.over);
    CHECK(result.winner == 0);
    CHECK(result.reason == "round_limit");
}

TEST_CASE("victory: round limit with equal counts is a draw") {
    GameState state = blankState();
    state.round = kMaxRounds;
    for (int id = 0; id < 4; ++id) {
        setTerritory(state, id, 0, 3);
    }
    for (int id = 4; id < 8; ++id) {
        setTerritory(state, id, 1, 3);
    }

    const VictoryResult result = evaluateVictory(state);

    CHECK(result.over);
    CHECK(result.winner == -1);
    CHECK(result.reason == "round_limit");
}

TEST_CASE("victory: game is not over during the first rounds") {
    const GameState state = makeInitialState(2);
    CHECK_FALSE(evaluateVictory(state).over);
}
