#include <doctest/doctest.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "server/room.h"
#include "server/room_manager.h"

using namespace server;

TEST_CASE("rooms: created room is in lobby with the host as first member") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("Тестовая", 4, 90, 10, "анна", code);
    REQUIRE(room != nullptr);
    CHECK(code.empty());
    CHECK(room->id().size() == 6);
    CHECK(RoomManager::isRoomId(room->id()));
    CHECK(room->name() == "Тестовая");
    CHECK(room->hostId() == 10);
    CHECK(room->maxPlayers() == 4);
    CHECK(room->orderTimeoutSec() == 90);
    CHECK(std::string(room->phaseName()) == "LOBBY");
    CHECK_FALSE(room->hasStarted());

    REQUIRE(room->members().size() == 1);
    CHECK(room->members()[0].playerId == 10);
    CHECK(room->members()[0].nickname == "анна");
    CHECK_FALSE(room->members()[0].ready);

    CHECK(manager.find(room->id()) == room);
    CHECK(manager.findByPlayer(10) == room);
    CHECK(manager.size() == 1);
}

TEST_CASE("rooms: creation validates name, capacity and host state") {
    RoomManager manager;
    std::string code;

    CHECK(manager.create("", 4, 90, 1, "a", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");

    CHECK(manager.create(std::string(33, 'x'), 4, 90, 1, "a", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");

    CHECK(manager.create("ok", 1, 90, 1, "a", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");

    CHECK(manager.create("ok", 5, 90, 1, "a", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");

    Room* room = manager.create("ok", 2, 90, 1, "a", code);
    REQUIRE(room != nullptr);
    CHECK(manager.create("second", 2, 90, 1, "a", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");
}

TEST_CASE("rooms: order timeout is clamped to 30..300 seconds") {
    RoomManager manager;
    std::string code;

    Room* shortRoom = manager.create("short", 2, 5, 1, "a", code);
    REQUIRE(shortRoom != nullptr);
    CHECK(shortRoom->orderTimeoutSec() == 30);

    Room* longRoom = manager.create("long", 2, 9999, 2, "b", code);
    REQUIRE(longRoom != nullptr);
    CHECK(longRoom->orderTimeoutSec() == 300);

    Room* negative = manager.create("negative", 2, -5, 3, "c", code);
    REQUIRE(negative != nullptr);
    CHECK(negative->orderTimeoutSec() == 30);
}

TEST_CASE("rooms: room limit is 50") {
    RoomManager manager;
    std::string code;

    for (int i = 0; i < 50; ++i) {
        Room* room = manager.create("room", 2, 90, 1000 + i, "p" + std::to_string(i), code);
        REQUIRE(room != nullptr);
    }
    CHECK(manager.size() == 50);

    CHECK(manager.create("extra", 2, 90, 99, "extra", code) == nullptr);
    CHECK(code == "RATE_LIMITED");
}

TEST_CASE("rooms: join respects capacity and room existence") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("join", 2, 90, 1, "host", code);
    REQUIRE(room != nullptr);

    Room* joined = manager.join(room->id(), 2, "guest", code);
    REQUIRE(joined != nullptr);
    CHECK(joined == room);
    CHECK(room->members().size() == 2);
    CHECK(manager.findByPlayer(2) == room);

    CHECK(manager.join(room->id(), 3, "third", code) == nullptr);
    CHECK(code == "ROOM_FULL");

    CHECK(manager.join("AAAAAA", 3, "third", code) == nullptr);
    CHECK(code == "ROOM_NOT_FOUND");

    CHECK(manager.join(room->id(), 2, "guest", code) == nullptr);
    CHECK(code == "BAD_PROTOCOL");
}

TEST_CASE("rooms: join validates the room id shape") {
    CHECK(RoomManager::isRoomId("ABCDEF"));
    CHECK(RoomManager::isRoomId("234567"));
    CHECK_FALSE(RoomManager::isRoomId("ABCDE"));
    CHECK_FALSE(RoomManager::isRoomId("abcdef"));
    CHECK_FALSE(RoomManager::isRoomId("ABCDE0"));
}

TEST_CASE("rooms: ready state and start validation") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("start", 3, 90, 1, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 2, "guest", code) != nullptr);

    CHECK_FALSE(room->start(2, code));
    CHECK(code == "NOT_HOST");

    CHECK_FALSE(room->start(1, code));
    CHECK(code == "WRONG_PHASE");

    CHECK(room->setReady(2, true, code));
    CHECK_FALSE(room->start(1, code));
    CHECK(code == "WRONG_PHASE");

    CHECK(room->setReady(1, true, code));
    CHECK(room->setReady(2, true, code));
    CHECK(room->start(1, code));
    CHECK(std::string(room->phaseName()) == "ORDERS");
    CHECK(room->hasStarted());
    CHECK(room->hasGame());

    CHECK_FALSE(room->start(1, code));
    CHECK(code == "GAME_ALREADY_STARTED");

    CHECK_FALSE(room->setReady(1, false, code));
    CHECK(code == "GAME_ALREADY_STARTED");

    CHECK_FALSE(manager.join(room->id(), 3, "late", code));
    CHECK(code == "GAME_ALREADY_STARTED");
}

TEST_CASE("rooms: a single player cannot start") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("solo", 2, 90, 1, "host", code);
    REQUIRE(room != nullptr);
    CHECK(room->setReady(1, true, code));
    CHECK_FALSE(room->start(1, code));
    CHECK(code == "WRONG_PHASE");
}

TEST_CASE("rooms: ready for a non-member is rejected") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("ready", 2, 90, 1, "host", code);
    REQUIRE(room != nullptr);
    CHECK_FALSE(room->setReady(7, true, code));
    CHECK(code == "NOT_IN_ROOM");
}

TEST_CASE("rooms: host moves on leave and empty rooms are destroyed") {
    RoomManager manager;
    std::string code;

    Room* room = manager.create("leave", 4, 90, 1, "one", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 2, "two", code) != nullptr);
    REQUIRE(manager.join(room->id(), 3, "three", code) != nullptr);
    const std::string roomId = room->id();

    Room* remaining = nullptr;
    CHECK(manager.leave(1, &remaining));
    REQUIRE(remaining != nullptr);
    CHECK(remaining->hostId() == 2);
    CHECK(remaining->members().size() == 2);

    remaining = nullptr;
    CHECK(manager.leave(2, &remaining));
    REQUIRE(remaining != nullptr);
    CHECK(remaining->hostId() == 3);

    remaining = nullptr;
    CHECK(manager.leave(3, &remaining));
    CHECK(remaining == nullptr);
    CHECK(manager.find(roomId) == nullptr);
    CHECK(manager.size() == 0);
    CHECK(manager.findByPlayer(3) == nullptr);

    CHECK_FALSE(manager.leave(3, &remaining));
}

TEST_CASE("rooms: list is sorted by id and reports player counts") {
    RoomManager manager;
    std::string code;

    Room* first = manager.create("first", 2, 90, 1, "a", code);
    Room* second = manager.create("second", 3, 90, 2, "b", code);
    Room* third = manager.create("third", 4, 90, 3, "c", code);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    REQUIRE(third != nullptr);
    REQUIRE(manager.join(second->id(), 4, "d", code) != nullptr);

    std::vector<RoomInfo> rooms = manager.list();
    REQUIRE(rooms.size() == 3);

    std::vector<std::string> ids;
    for (const RoomInfo& info : rooms) {
        ids.push_back(info.id);
    }
    std::vector<std::string> sorted = ids;
    std::sort(sorted.begin(), sorted.end());
    CHECK(ids == sorted);

    for (const RoomInfo& info : rooms) {
        if (info.id == second->id()) {
            CHECK(info.players == 2);
            CHECK(info.maxPlayers == 3);
            CHECK(info.hostId == 2);
            CHECK(info.phase == "LOBBY");
        }
    }
}

TEST_CASE("rooms: ids are unique") {
    RoomManager manager;
    std::string code;
    std::set<std::string> ids;

    for (int i = 0; i < 50; ++i) {
        Room* room = manager.create("room", 2, 90, 2000 + i, "p", code);
        REQUIRE(room != nullptr);
        ids.insert(room->id());
    }
    CHECK(ids.size() == 50);
}

TEST_CASE("rooms: start creates the game and assigns seats") {
    RoomManager manager;
    std::string code;
    Room* room = manager.create("game", 2, 90, 100, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 200, "guest", code) != nullptr);
    REQUIRE(room->setReady(100, true, code));
    REQUIRE(room->setReady(200, true, code));
    REQUIRE(room->start(100, code));

    CHECK(room->hasGame());
    CHECK(room->playerCount() == 2);
    CHECK(room->round() == 1);
    CHECK(std::string(room->phaseName()) == "ORDERS");
    CHECK(room->seatOf(100) == 0);
    CHECK(room->seatOf(200) == 1);
    CHECK(room->playerOfSeat(0) == 100);
    CHECK(room->playerOfSeat(1) == 200);
    CHECK(room->playerOfSeat(2) == -1);
    CHECK(room->deadlineEpochMs() > 0);

    const risk::GameState& state = room->gameState();
    CHECK(state.territories[0].owner == 0);
    CHECK(state.territories[0].army == 3);
    CHECK(state.territories[3].owner == 1);
    CHECK(state.territories[3].army == 3);
    CHECK(state.territories[1].owner == risk::kNeutralOwner);
    CHECK(state.territories[1].army == 2);
}

TEST_CASE("rooms: submitOrders validates round, ownership and order fields") {
    RoomManager manager;
    std::string code;
    Room* room = manager.create("orders", 2, 90, 100, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 200, "guest", code) != nullptr);
    REQUIRE(room->setReady(100, true, code));
    REQUIRE(room->setReady(200, true, code));
    REQUIRE(room->start(100, code));

    CHECK(room->submitOrders(100, 1, {}, code));
    CHECK(room->hasSubmitted(100));
    CHECK_FALSE(room->hasSubmitted(200));
    CHECK_FALSE(room->allOrdersSubmitted());
    CHECK((room->readyMask() == std::vector<int>{100}));

    CHECK_FALSE(room->submitOrders(100, 2, {}, code));
    CHECK(code == "STALE_ROUND");

    CHECK_FALSE(room->submitOrders(100, 1, {risk::Order{3, risk::OrderType::Attack, 2, 1}}, code));
    CHECK(code == "NOT_YOUR_TERRITORY");

    CHECK_FALSE(room->submitOrders(100, 1, {risk::Order{0, risk::OrderType::Attack, 15, 1}}, code));
    CHECK(code == "NOT_ADJACENT");

    CHECK_FALSE(room->submitOrders(100, 1, {risk::Order{0, risk::OrderType::Attack, 1, 0}}, code));
    CHECK(code == "INVALID_ORDER");

    CHECK_FALSE(room->submitOrders(100, 1, {risk::Order{0, risk::OrderType::Attack, 1, 4}}, code));
    CHECK(code == "INVALID_ORDER");

    CHECK_FALSE(room->submitOrders(
        100, 1,
        {risk::Order{0, risk::OrderType::Hold, -1, 0}, risk::Order{0, risk::OrderType::Support, 1, 0}},
        code));
    CHECK(code == "INVALID_ORDER");

    CHECK(room->submitOrders(100, 1, {risk::Order{0, risk::OrderType::Attack, 1, 1}}, code));
    CHECK(room->draftOf(100).size() == 1);

    CHECK(room->submitOrders(200, 1, {}, code));
    CHECK(room->allOrdersSubmitted());
    CHECK((room->readyMask() == std::vector<int>{100, 200}));

    CHECK_FALSE(room->submitOrders(999, 1, {}, code));
    CHECK(code == "NOT_IN_ROOM");
}

TEST_CASE("rooms: resolveRound applies income and advances the round") {
    RoomManager manager;
    std::string code;
    Room* room = manager.create("rounds", 2, 90, 100, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 200, "guest", code) != nullptr);
    REQUIRE(room->setReady(100, true, code));
    REQUIRE(room->setReady(200, true, code));
    REQUIRE(room->start(100, code));

    REQUIRE(room->submitOrders(100, 1, {}, code));
    REQUIRE(room->submitOrders(200, 1, {}, code));
    const RoundOutcome first = room->resolveRound();

    CHECK(first.resolved);
    CHECK(first.round == 1);
    CHECK_FALSE(first.gameOver);
    CHECK(room->round() == 2);
    CHECK(room->gameState().territories[0].army == 4);
    CHECK(room->gameState().territories[3].army == 4);
    CHECK(room->gameState().territories[1].army == 2);

    int incomeEvents = 0;
    for (const risk::Event& event : first.events) {
        if (event.type == risk::EventType::Income) {
            ++incomeEvents;
        }
    }
    CHECK(incomeEvents == 6);

    CHECK_FALSE(room->hasSubmitted(100));
    CHECK(room->readyMask().empty());

    REQUIRE(room->submitOrders(100, 2, {risk::Order{5, risk::OrderType::Attack, 1, 4}}, code));
    REQUIRE(room->submitOrders(200, 2, {}, code));
    const RoundOutcome second = room->resolveRound();

    CHECK(second.resolved);
    CHECK(second.round == 2);
    CHECK(room->round() == 3);
    CHECK(room->gameState().territories[1].owner == 0);
    // Captured with 1 army, then income for the next round adds 1.
    CHECK(room->gameState().territories[1].army == 2);
    // All 4 armies left the territory, then income adds 1.
    CHECK(room->gameState().territories[5].army == 1);

    bool captured = false;
    for (const risk::Event& event : second.events) {
        if (event.type == risk::EventType::Captured && event.territory == 1) {
            captured = true;
        }
    }
    CHECK(captured);
}

TEST_CASE("rooms: round limit ends the game") {
    RoomManager manager;
    std::string code;
    Room* room = manager.create("limit", 2, 90, 100, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 200, "guest", code) != nullptr);
    REQUIRE(room->setReady(100, true, code));
    REQUIRE(room->setReady(200, true, code));
    REQUIRE(room->start(100, code));

    RoundOutcome outcome;
    for (int round = 1; round <= 20; ++round) {
        REQUIRE(room->submitOrders(100, room->round(), {}, code));
        REQUIRE(room->submitOrders(200, room->round(), {}, code));
        outcome = room->resolveRound();
        REQUIRE(outcome.resolved);
        if (round < 20) {
            CHECK_FALSE(outcome.gameOver);
        }
    }

    CHECK(outcome.gameOver);
    CHECK(outcome.reason == "round_limit");
    CHECK(outcome.winner == -1);
    REQUIRE(outcome.scores.size() == 2);
    CHECK(outcome.scores[0].territories == 3);
    CHECK(outcome.scores[1].territories == 3);
    CHECK(std::string(room->phaseName()) == "FINISHED");

    CHECK_FALSE(room->submitOrders(100, room->round(), {}, code));
    CHECK(code == "WRONG_PHASE");
}

TEST_CASE("rooms: connection flag is tracked") {
    RoomManager manager;
    std::string code;
    Room* room = manager.create("conn", 2, 90, 100, "host", code);
    REQUIRE(room != nullptr);
    REQUIRE(manager.join(room->id(), 200, "guest", code) != nullptr);

    room->setConnected(200, false);
    REQUIRE(room->findMember(200) != nullptr);
    CHECK_FALSE(room->findMember(200)->connected);
    CHECK_FALSE(room->allDisconnected());

    room->setConnected(200, true);
    CHECK(room->findMember(200)->connected);
    CHECK_FALSE(room->allDisconnected());

    room->setConnected(100, false);
    room->setConnected(200, false);
    CHECK(room->allDisconnected());
}
