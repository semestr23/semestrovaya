#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "server/connection.h"

namespace server {

struct Session {
    std::string sessionId;
    int playerId = -1;
    std::string nickname;
    bool helloed = false;
    bool connected = false;
    std::uint64_t connectionId = 0;
    std::weak_ptr<Connection> connection;
};

class SessionRegistry {
public:
    Session& create(const std::string& nickname, std::uint64_t connectionId,
                    const std::shared_ptr<Connection>& connection);

    Session* findBySessionId(const std::string& sessionId);
    Session* findByConnection(std::uint64_t connectionId);
    Session* findByPlayerId(int playerId);

    // Keeps the session alive after the transport is gone (grace period).
    Session* detach(std::uint64_t connectionId);
    void attach(const std::string& sessionId, std::uint64_t connectionId,
                const std::shared_ptr<Connection>& connection);
    void removeSession(const std::string& sessionId);
    void removeByConnection(std::uint64_t connectionId);

    std::vector<Session*> connectedSessions();
    std::size_t size() const { return bySession_.size(); }

private:
    std::unordered_map<std::string, Session> bySession_;
    std::unordered_map<std::uint64_t, std::string> sessionIdByConnection_;
    int nextPlayerId_ = 0;
};

}  // namespace server
