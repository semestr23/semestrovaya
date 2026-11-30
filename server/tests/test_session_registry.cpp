#include <doctest/doctest.h>

#include <memory>
#include <string>

#include "server/session_registry.h"

using namespace server;

namespace {

std::shared_ptr<Connection> noConnection() {
    return nullptr;
}

}  // namespace

TEST_CASE("sessions: create assigns a unique id and player id") {
    SessionRegistry registry;
    Session& first = registry.create("анна", 10, noConnection());
    Session& second = registry.create("борис", 11, noConnection());

    CHECK(first.sessionId.size() == 32);
    CHECK(first.sessionId != second.sessionId);
    CHECK(first.playerId != second.playerId);
    CHECK(first.connected);
    CHECK(first.helloed);
    CHECK(registry.size() == 2);

    CHECK(registry.findBySessionId(first.sessionId) == &first);
    CHECK(registry.findByConnection(10) == &first);
    CHECK(registry.findByConnection(11) == &second);
    CHECK(registry.findByPlayerId(first.playerId) == &first);
    CHECK(registry.findByPlayerId(-5) == nullptr);
    CHECK(registry.connectedSessions().size() == 2);
}

TEST_CASE("sessions: detach keeps the session but drops the transport") {
    SessionRegistry registry;
    Session& session = registry.create("анна", 10, noConnection());
    const int playerId = session.playerId;
    const std::string sessionId = session.sessionId;

    Session* detached = registry.detach(10);
    REQUIRE(detached != nullptr);
    CHECK(detached->sessionId == sessionId);
    CHECK(detached->playerId == playerId);
    CHECK_FALSE(detached->connected);
    CHECK(detached->connectionId == 0);

    CHECK(registry.findByConnection(10) == nullptr);
    CHECK(registry.findBySessionId(sessionId) != nullptr);
    CHECK(registry.findByPlayerId(playerId) != nullptr);
    CHECK(registry.connectedSessions().empty());
    CHECK(registry.size() == 1);

    CHECK(registry.detach(10) == nullptr);
}

TEST_CASE("sessions: attach rebinds a known session to a new connection") {
    SessionRegistry registry;
    Session& session = registry.create("анна", 10, noConnection());
    const std::string sessionId = session.sessionId;
    const int playerId = session.playerId;

    REQUIRE(registry.detach(10) != nullptr);
    registry.attach(sessionId, 20, noConnection());

    Session* resumed = registry.findBySessionId(sessionId);
    REQUIRE(resumed != nullptr);
    CHECK(resumed->connected);
    CHECK(resumed->playerId == playerId);
    CHECK(resumed->connectionId == 20);
    CHECK(registry.findByConnection(20) == resumed);
    CHECK(registry.findByConnection(10) == nullptr);
    CHECK(registry.connectedSessions().size() == 1);
}

TEST_CASE("sessions: attach with an unknown id does nothing") {
    SessionRegistry registry;
    registry.attach("ffffffffffffffffffffffffffffffff", 30, noConnection());
    CHECK(registry.size() == 0);
    CHECK(registry.findByConnection(30) == nullptr);
}

TEST_CASE("sessions: removeSession clears the id and connection mapping") {
    SessionRegistry registry;
    Session& session = registry.create("анна", 10, noConnection());
    const std::string sessionId = session.sessionId;

    registry.removeSession(sessionId);
    CHECK(registry.size() == 0);
    CHECK(registry.findBySessionId(sessionId) == nullptr);
    CHECK(registry.findByConnection(10) == nullptr);
}

TEST_CASE("sessions: removeByConnection removes the session") {
    SessionRegistry registry;
    Session& session = registry.create("анна", 10, noConnection());
    const std::string sessionId = session.sessionId;

    registry.removeByConnection(10);
    CHECK(registry.size() == 0);
    CHECK(registry.findBySessionId(sessionId) == nullptr);
    CHECK(registry.findByConnection(10) == nullptr);
}
