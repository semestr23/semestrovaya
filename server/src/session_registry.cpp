#include "server/session_registry.h"

#include <random>

namespace server {
namespace {

std::string generateSessionId() {
    static const char* kHex = "0123456789abcdef";
    std::random_device device;
    std::uniform_int_distribution<int> digit(0, 15);

    std::string id;
    id.reserve(32);
    for (int i = 0; i < 32; ++i) {
        id.push_back(kHex[digit(device)]);
    }
    return id;
}

}  // namespace

Session& SessionRegistry::create(const std::string& nickname, std::uint64_t connectionId,
                                 const std::shared_ptr<Connection>& connection) {
    Session session;
    session.sessionId = generateSessionId();
    session.playerId = nextPlayerId_++;
    session.nickname = nickname;
    session.helloed = true;
    session.connected = true;
    session.connectionId = connectionId;
    session.connection = connection;

    const std::string sessionId = session.sessionId;
    auto inserted = bySession_.emplace(sessionId, std::move(session));
    sessionIdByConnection_[connectionId] = sessionId;
    return inserted.first->second;
}

Session* SessionRegistry::findBySessionId(const std::string& sessionId) {
    auto it = bySession_.find(sessionId);
    return it == bySession_.end() ? nullptr : &it->second;
}

Session* SessionRegistry::findByConnection(std::uint64_t connectionId) {
    auto it = sessionIdByConnection_.find(connectionId);
    if (it == sessionIdByConnection_.end()) {
        return nullptr;
    }
    return findBySessionId(it->second);
}

Session* SessionRegistry::findByPlayerId(int playerId) {
    for (auto& entry : bySession_) {
        if (entry.second.playerId == playerId) {
            return &entry.second;
        }
    }
    return nullptr;
}

Session* SessionRegistry::detach(std::uint64_t connectionId) {
    auto it = sessionIdByConnection_.find(connectionId);
    if (it == sessionIdByConnection_.end()) {
        return nullptr;
    }

    Session* session = findBySessionId(it->second);
    sessionIdByConnection_.erase(it);
    if (session == nullptr) {
        return nullptr;
    }

    session->connected = false;
    session->connectionId = 0;
    session->connection.reset();
    return session;
}

void SessionRegistry::attach(const std::string& sessionId, std::uint64_t connectionId,
                             const std::shared_ptr<Connection>& connection) {
    Session* session = findBySessionId(sessionId);
    if (session == nullptr) {
        return;
    }
    session->connected = true;
    session->helloed = true;
    session->connectionId = connectionId;
    session->connection = connection;
    sessionIdByConnection_[connectionId] = sessionId;
}

void SessionRegistry::removeSession(const std::string& sessionId) {
    bySession_.erase(sessionId);
    for (auto it = sessionIdByConnection_.begin(); it != sessionIdByConnection_.end();) {
        if (it->second == sessionId) {
            it = sessionIdByConnection_.erase(it);
        } else {
            ++it;
        }
    }
}

void SessionRegistry::removeByConnection(std::uint64_t connectionId) {
    auto it = sessionIdByConnection_.find(connectionId);
    if (it == sessionIdByConnection_.end()) {
        return;
    }
    const std::string sessionId = it->second;
    removeSession(sessionId);
}

std::vector<Session*> SessionRegistry::connectedSessions() {
    std::vector<Session*> result;
    result.reserve(bySession_.size());
    for (auto& entry : bySession_) {
        Session& session = entry.second;
        if (session.connected) {
            result.push_back(&session);
        }
    }
    return result;
}

}  // namespace server
