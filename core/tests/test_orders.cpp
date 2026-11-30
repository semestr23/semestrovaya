#include <doctest/doctest.h>

#include "risk/rules.h"
#include "test_helpers.h"

using namespace risk;
using testutil::attack;
using testutil::blankState;
using testutil::hold;
using testutil::setTerritory;
using testutil::support;

TEST_CASE("validate: legal orders pass") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    CHECK(validateOrder(state, 0, attack(0, 1, 1)).ok);
    CHECK(validateOrder(state, 0, attack(0, 1, 5)).ok);
    CHECK(validateOrder(state, 0, support(0, 1)).ok);
    CHECK(validateOrder(state, 0, hold(0)).ok);
}

TEST_CASE("validate: rejects force 0 and force above army") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    const ValidationResult zero = validateOrder(state, 0, attack(0, 1, 0));
    CHECK_FALSE(zero.ok);
    CHECK(zero.code == "INVALID_ORDER");

    const ValidationResult tooMuch = validateOrder(state, 0, attack(0, 1, 6));
    CHECK_FALSE(tooMuch.ok);
    CHECK(tooMuch.code == "INVALID_ORDER");
}

TEST_CASE("validate: ownership, adjacency, index range, empty garrison") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);
    setTerritory(state, 2, 0, 0);

    CHECK(validateOrder(state, 0, attack(1, 0, 1)).code == "NOT_YOUR_TERRITORY");
    CHECK(validateOrder(state, 0, attack(0, 15, 1)).code == "NOT_ADJACENT");
    CHECK(validateOrder(state, 0, support(0, 15)).code == "NOT_ADJACENT");
    CHECK(validateOrder(state, 0, attack(0, 0, 1)).code == "NOT_ADJACENT");
    CHECK(validateOrder(state, 0, hold(16)).code == "INVALID_ORDER");
    CHECK(validateOrder(state, 0, attack(0, 99, 1)).code == "INVALID_ORDER");
    CHECK(validateOrder(state, 0, hold(2)).code == "INVALID_ORDER");
    CHECK(validateOrder(state, 9, hold(0)).code == "INVALID_ORDER");
}

TEST_CASE("validate: duplicate orders for one territory are rejected") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);

    std::vector<Order> orders{attack(0, 1, 2), hold(0)};
    const ValidationResult duplicate = validateOrders(state, 0, orders);
    CHECK_FALSE(duplicate.ok);
    CHECK(duplicate.code == "INVALID_ORDER");
    CHECK(duplicate.index == 1);

    std::vector<Order> single{attack(0, 1, 2)};
    CHECK(validateOrders(state, 0, single).ok);
}

TEST_CASE("validate: bad order index is reported") {
    GameState state = blankState();
    setTerritory(state, 0, 0, 5);
    setTerritory(state, 1, 1, 2);
    setTerritory(state, 2, 0, 4);

    std::vector<Order> orders{attack(0, 1, 2), attack(2, 1, 9)};
    const ValidationResult result = validateOrders(state, 0, orders);
    CHECK_FALSE(result.ok);
    CHECK(result.index == 1);
}
