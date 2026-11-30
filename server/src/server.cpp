#include "server/server.h"

#include <algorithm>
#include <cctype>
#include <limits>
#include <utility>
#include <vector>

#include "server/protocol.h"

namespace server {
namespace {

std::string trim(const std::string& text) {
    std::size_t begin = 0;
    std::size_t end = text.size();
    while (begin < end && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return text.substr(begin, end - begin);
}

bool readRequestId(const nlohmann::json& message, std::uint32_t& requestId) {
    const auto it = message.find("id");
    if (it == message.end()) {
        return false;
    }
    if (!it->is_number_integer()) {
        return false;
    }
    const long long raw = it->get<long long>();
    if (raw < 0 || raw > 4294967295LL) {
        return false;
    }
    requestId = static_cast<std::uint32_t>(raw);
    return true;
}

bool getStringField(const nlohmann::json& message, const char* name, std::string& out) {
    const auto it = message.find(name);
    if (it == message.end() || !it->is_string()) {
        return false;
    }
    out = it->get<std::string>();
    return true;
}

bool getIntField(const nlohmann::json& message, const char* name, int& out) {
    const auto it = message.find(name);
    if (it == message.end() || !it->is_number_integer()) {
        return false;
    }
    const long long value = it->get<long long>();
    if (value < std::numeric_limits<int>::min() || value > std::numeric_limits<int>::max()) {
        return false;
    }
    out = static_cast<int>(value);
    return true;
}

bool getBoolField(const nlohmann::json& message, const char* name, bool& out) {
    const auto it = message.find(name);
    if (it == message.end() || !it->is_boolean()) {
        return false;
    }
    out = it->get<bool>();
    return true;
}

const char* errorText(const std::string& code) {
    if (code == "BAD_PROTOCOL") return "invalid request";
    if (code == "NOT_IN_ROOM") return "not in a room";
    if (code == "ROOM_NOT_FOUND") return "room not found";
    if (code == "ROOM_FULL") return "room is full";
    if (code == "NOT_HOST") return "only the host can do that";
    if (code == "GAME_ALREADY_STARTED") return "game already started";
    if (code == "WRONG_PHASE") return "action is not allowed in the current phase";
    if (code == "RATE_LIMITED") return "server limit reached";
    if (code == "STALE_ROUND") return "stale round";
    if (code == "INVALID_ORDER") return "invalid order";
    if (code == "NOT_YOUR_TERRITORY") return "not your territory";
    if (code == "NOT_ADJACENT") return "target is not adjacent";
    if (code == "SESSION_EXPIRED") return "session expired";
    return "request failed";
}

}  // namespace

Server::Server(asio::io_context& io, ServerConfig config)
    : io_(io),
      config_(std::move(config)),
      acceptor_(io),
      shutdownTimer_(io),
      logger_(config_.logPath) {}

bool Server::start(std::string& error) {
    asio::error_code ec;
    const asio::ip::tcp::endpoint endpoint(asio::ip::tcp::v4(), config_.port);

    acceptor_.open(endpoint.protocol(), ec);
    if (ec) {
        error = "open: " + ec.message();
        return false;
    }
    acceptor_.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
    if (ec) {
        error = "reuse_address: " + ec.message();
        return false;
    }
    acceptor_.bind(endpoint, ec);
    if (ec) {
        error = "bind: " + ec.message();
        return false;
    }
    acceptor_.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) {
        error = "listen: " + ec.message();
        return false;
    }

    logger_.info("", "", "server listening on 0.0.0.0:" + std::to_string(config_.port));
    doAccept();
    return true;
}

void Server::stop() {
    if (shuttingDown_) {
        return;
    }
    shuttingDown_ = true;
    logger_.info("", "", "shutdown requested, flushing connections");

    asio::error_code ec;
    acceptor_.close(ec);

    std::vector<std::shared_ptr<Connection>> snapshot;
    snapshot.reserve(connections_.size());
    for (const auto& entry : connections_) {
        snapshot.push_back(entry.second);
    }
    for (const auto& connection : snapshot) {
        connection->closeAfterFlush();
    }

    if (connections_.empty()) {
        io_.stop();
        return;
    }

    shutdownTimer_.expires_after(std::chrono::seconds(2));
    shutdownTimer_.async_wait([this](const asio::error_code& timerError) {
        if (timerError) {
            return;
        }
        std::vector<std::shared_ptr<Connection>> remaining;
        remaining.reserve(connections_.size());
        for (const auto& entry : connections_) {
            remaining.push_back(entry.second);
        }
        for (const auto& connection : remaining) {
            connection->closeNow();
        }
        io_.stop();
    });
}

void Server::doAccept() {
    acceptor_.async_accept([this](const asio::error_code& ec, asio::ip::tcp::socket socket) {
        if (!ec) {
            if (connections_.size() >= config_.maxConnections) {
                logger_.warn("", "", "connection limit reached, rejecting client");
                asio::error_code ignored;
                socket.close(ignored);
            } else {
                const std::uint64_t connectionId = nextConnectionId_++;
                auto connection = std::make_shared<Connection>(
                    std::move(socket), connectionId,
                    [this](const std::shared_ptr<Connection>& client, std::string payload) {
                        onFrame(client, std::move(payload));
                    },
                    [this](const std::shared_ptr<Connection>& client, const std::string& code) {
                        onProtocolError(client, code);
                    },
                    [this](const std::shared_ptr<Connection>& client) {
                        onConnectionClosed(client);
                    });

                connections_[connectionId] = connection;
                logger_.info("", std::to_string(connectionId),
                             "connected from " + connection->remoteAddress());

                std::weak_ptr<Connection> weak = connection;
                connection->armHelloTimer(config_.helloTimeout, [this, weak]() {
                    if (auto client = weak.lock()) {
                        logger_.warn("", std::to_string(client->id()),
                                     "HELLO timeout, closing connection");
                        client->closeNow();
                    }
                });
                connection->start();
            }
        } else if (ec != asio::error::operation_aborted) {
            logger_.error("", "", "accept failed: " + ec.message());
        }
        if (!shuttingDown_) {
            doAccept();
        }
    });
}

void Server::onFrame(const std::shared_ptr<Connection>& connection, std::string payload) {
    nlohmann::json message;
    try {
        message = nlohmann::json::parse(payload);
    } catch (const std::exception&) {
        sendError(connection, 0, "BAD_JSON", "payload is not valid JSON");
        return;
    }

    if (!message.is_object()) {
        sendError(connection, 0, "BAD_JSON", "payload must be a JSON object");
        return;
    }

    const auto typeIt = message.find("t");
    if (typeIt == message.end() || !typeIt->is_string()) {
        sendError(connection, 0, "BAD_JSON", "missing string field 't'");
        return;
    }

    std::uint32_t requestId = 0;
    if (message.find("id") != message.end() && !readRequestId(message, requestId)) {
        sendError(connection, 0, "BAD_JSON", "field 'id' must be an unsigned 32-bit integer");
        return;
    }

    const std::string type = typeIt->get<std::string>();

    if (!connection->allowMessage()) {
        sendError(connection, requestId, "RATE_LIMITED", "too many messages per second");
        return;
    }

    Session* session = sessions_.findByConnection(connection->id());
    const bool helloed = session != nullptr && session->helloed;
    logger_.info("", helloed ? std::to_string(session->playerId) : std::to_string(connection->id()),
                 "recv " + type + " id=" + std::to_string(requestId));

    if (!helloed && type != "HELLO" && type != "RESUME") {
        sendError(connection, requestId, "BAD_PROTOCOL",
                  "HELLO or RESUME must be the first message");
        return;
    }

    if (type == "HELLO") {
        handleHello(connection, message, requestId);
        return;
    }

    if (type == "RESUME") {
        handleResume(connection, message, requestId);
        return;
    }

    if (session == nullptr) {
        sendError(connection, requestId, "BAD_PROTOCOL", "HELLO must be the first message");
        return;
    }

    if (type == "PING") {
        handlePing(connection, message, requestId);
    } else if (type == "LIST_ROOMS") {
        handleListRooms(connection, requestId);
    } else if (type == "CREATE_ROOM") {
        handleCreateRoom(connection, message, requestId, *session);
    } else if (type == "JOIN_ROOM") {
        handleJoinRoom(connection, message, requestId, *session);
    } else if (type == "LEAVE_ROOM") {
        handleLeaveRoom(connection, requestId, *session);
    } else if (type == "SET_READY") {
        handleSetReady(connection, message, requestId, *session);
    } else if (type == "START_GAME") {
        handleStartGame(connection, requestId, *session);
    } else if (type == "SUBMIT_ORDERS") {
        handleSubmitOrders(connection, message, requestId, *session);
    } else if (type == "CHAT") {
        handleChat(connection, message, requestId, *session);
    } else {
        sendError(connection, requestId, "UNKNOWN_TYPE", "unknown message type: " + type);
    }
}

void Server::handleHello(const std::shared_ptr<Connection>& connection,
                         const nlohmann::json& message, std::uint32_t requestId) {
    Session* existing = sessions_.findByConnection(connection->id());
    if (existing != nullptr && existing->helloed) {
        sendError(connection, requestId, "BAD_PROTOCOL", "session is already established");
        return;
    }

    const auto protocolIt = message.find("protocol");
    const auto nicknameIt = message.find("nickname");
    if (protocolIt == message.end() || !protocolIt->is_number_integer() ||
        nicknameIt == message.end() || !nicknameIt->is_string()) {
        sendError(connection, requestId, "BAD_PROTOCOL",
                  "HELLO requires integer 'protocol' and string 'nickname'");
        return;
    }

    const long long protocol = protocolIt->get<long long>();
    if (protocol != kProtocolVersion) {
        sendError(connection, requestId, "BAD_PROTOCOL",
                  "unsupported protocol version: " + std::to_string(protocol));
        return;
    }

    const std::string nickname = trim(nicknameIt->get<std::string>());
    if (nickname.empty() || nickname.size() > 32) {
        sendError(connection, requestId, "BAD_PROTOCOL", "nickname must be 1..32 bytes");
        return;
    }

    Session& session = sessions_.create(nickname, connection->id(), connection);
    connection->cancelHelloTimer();

    nlohmann::json welcome{
        {"t", "WELCOME"},
        {"id", requestId},
        {"sessionId", session.sessionId},
        {"playerId", session.playerId},
        {"protocol", kProtocolVersion},
    };
    sendJson(connection, welcome);
    logger_.info("", std::to_string(session.playerId),
                 "hello nickname=" + nickname + " session=" + session.sessionId);
}

void Server::handleResume(const std::shared_ptr<Connection>& connection,
                          const nlohmann::json& message, std::uint32_t requestId) {
    Session* current = sessions_.findByConnection(connection->id());
    if (current != nullptr) {
        sendError(connection, requestId, "BAD_PROTOCOL",
                  "session is already established on this connection");
        return;
    }

    std::string sessionId;
    if (!getStringField(message, "sessionId", sessionId)) {
        sendError(connection, requestId, "BAD_JSON", "RESUME requires string 'sessionId'");
        return;
    }

    Session* session = sessions_.findBySessionId(sessionId);
    if (session == nullptr) {
        sendError(connection, requestId, "SESSION_EXPIRED", errorText("SESSION_EXPIRED"));
        return;
    }

    const std::shared_ptr<Connection> previous = session->connection.lock();
    if (previous && previous != connection) {
        const std::uint64_t previousId = session->connectionId;
        sessions_.detach(previousId);
        previous->closeNow();
    }

    sessions_.attach(sessionId, connection->id(), connection);
    connection->cancelHelloTimer();
    cancelSessionTimer(sessionId);

    const int playerId = session->playerId;
    sendJson(connection, {
        {"t", "WELCOME"},
        {"id", requestId},
        {"sessionId", sessionId},
        {"playerId", playerId},
        {"protocol", kProtocolVersion},
    });

    Room* room = rooms_.findByPlayer(playerId);
    if (room == nullptr) {
        logger_.info("", std::to_string(playerId), "session resumed without a room");
        return;
    }

    room->setConnected(playerId, true);
    cancelRoomIdleTimer(room->id());

    if (room->hasGame()) {
        sendSnapshot(connection, *room, playerId);
        if (room->phase() == RoomPhase::Orders) {
            sendPhaseChangeTo(connection, *room);
            sendReadyStateTo(connection, *room);
        } else if (room->phase() == RoomPhase::Finished) {
            sendJson(connection, gameOverJson(room->finalOutcome()));
        }
    } else {
        broadcastRoomUpdate(*room);
    }

    broadcastConnection(*room, playerId, true, playerId);
    logger_.info(room->id(), std::to_string(playerId), "session resumed");
}

void Server::handleChat(const std::shared_ptr<Connection>& connection,
                        const nlohmann::json& message, std::uint32_t requestId,
                        Session& session) {
    std::string scope;
    std::string text;
    if (!getStringField(message, "scope", scope) || !getStringField(message, "text", text)) {
        sendError(connection, requestId, "BAD_JSON", "CHAT requires string 'scope' and 'text'");
        return;
    }
    if (text.empty() || text.size() > 300) {
        sendError(connection, requestId, "BAD_PROTOCOL", "chat text must be 1..300 bytes");
        return;
    }

    if (scope == "global") {
        const nlohmann::json payload{
            {"t", "CHAT"},
            {"id", 0},
            {"from", session.playerId},
            {"scope", "global"},
            {"text", text},
        };
        broadcastGlobal(payload);
        logger_.info("", std::to_string(session.playerId),
                     "chat global len=" + std::to_string(text.size()));
        return;
    }

    if (scope == "player") {
        int to = 0;
        if (!getIntField(message, "to", to)) {
            sendError(connection, requestId, "BAD_JSON", "player chat requires integer 'to'");
            return;
        }

        const std::shared_ptr<Connection> target = connectionOfPlayer(to);
        if (!target) {
            sendError(connection, requestId, "BAD_PROTOCOL", "recipient is not connected");
            return;
        }

        const nlohmann::json payload{
            {"t", "CHAT"},
            {"id", 0},
            {"from", session.playerId},
            {"scope", "player"},
            {"text", text},
        };
        sendJson(target, payload);
        if (to != session.playerId) {
            const std::shared_ptr<Connection> sender = connectionOfPlayer(session.playerId);
            if (sender) {
                sendJson(sender, payload);
            }
        }
        logger_.info("", std::to_string(session.playerId),
                     "chat player to=" + std::to_string(to) +
                         " len=" + std::to_string(text.size()));
        return;
    }

    sendError(connection, requestId, "BAD_PROTOCOL", "chat scope must be 'global' or 'player'");
}

void Server::handlePing(const std::shared_ptr<Connection>& connection,
                        const nlohmann::json& message, std::uint32_t requestId) {
    const auto tsIt = message.find("ts");
    if (tsIt == message.end() || !tsIt->is_number_integer()) {
        sendError(connection, requestId, "BAD_JSON", "PING requires integer field 'ts'");
        return;
    }

    nlohmann::json pong{
        {"t", "PONG"},
        {"id", requestId},
        {"ts", tsIt->get<long long>()},
    };
    sendJson(connection, pong);
}

void Server::handleListRooms(const std::shared_ptr<Connection>& connection,
                             std::uint32_t requestId) {
    nlohmann::json rooms = nlohmann::json::array();
    for (const RoomInfo& info : rooms_.list()) {
        rooms.push_back({
            {"id", info.id},
            {"name", info.name},
            {"players", info.players},
            {"maxPlayers", info.maxPlayers},
            {"phase", info.phase},
            {"hostId", info.hostId},
        });
    }
    sendJson(connection, {
        {"t", "ROOM_LIST"},
        {"id", requestId},
        {"rooms", rooms},
    });
}

void Server::handleCreateRoom(const std::shared_ptr<Connection>& connection,
                              const nlohmann::json& message, std::uint32_t requestId,
                              Session& session) {
    std::string name;
    int maxPlayers = 0;
    int orderTimeoutSec = RoomManager::kDefaultOrderTimeoutSec;

    if (!getStringField(message, "name", name) || !getIntField(message, "maxPlayers", maxPlayers)) {
        sendError(connection, requestId, "BAD_JSON",
                  "CREATE_ROOM requires string 'name' and integer 'maxPlayers'");
        return;
    }
    if (message.find("orderTimeoutSec") != message.end() &&
        !getIntField(message, "orderTimeoutSec", orderTimeoutSec)) {
        sendError(connection, requestId, "BAD_JSON", "'orderTimeoutSec' must be an integer");
        return;
    }

    std::string code;
    Room* room = rooms_.create(trim(name), maxPlayers, orderTimeoutSec, session.playerId,
                               session.nickname, code);
    if (room == nullptr) {
        sendError(connection, requestId, code, errorText(code));
        return;
    }

    logger_.info(room->id(), std::to_string(session.playerId),
                 "room created name=" + room->name() + " maxPlayers=" +
                     std::to_string(room->maxPlayers()) + " timeout=" +
                     std::to_string(room->orderTimeoutSec()));
    broadcastRoomUpdate(*room);
}

void Server::handleJoinRoom(const std::shared_ptr<Connection>& connection,
                            const nlohmann::json& message, std::uint32_t requestId,
                            Session& session) {
    std::string roomId;
    if (!getStringField(message, "roomId", roomId)) {
        sendError(connection, requestId, "BAD_JSON", "JOIN_ROOM requires string 'roomId'");
        return;
    }

    std::string code;
    Room* room = rooms_.join(roomId, session.playerId, session.nickname, code);
    if (room == nullptr) {
        sendError(connection, requestId, code, errorText(code));
        return;
    }

    cancelRoomIdleTimer(room->id());
    logger_.info(room->id(), std::to_string(session.playerId), "joined room");
    broadcastRoomUpdate(*room);
}

void Server::handleLeaveRoom(const std::shared_ptr<Connection>& connection,
                             std::uint32_t requestId, Session& session) {
    Room* current = rooms_.findByPlayer(session.playerId);
    if (current == nullptr) {
        sendError(connection, requestId, "NOT_IN_ROOM", errorText("NOT_IN_ROOM"));
        return;
    }
    if (current->hasGame() && current->phase() != RoomPhase::Finished) {
        sendError(connection, requestId, "WRONG_PHASE", "cannot leave a running game");
        return;
    }

    Room* room = nullptr;
    if (!rooms_.leave(session.playerId, &room)) {
        sendError(connection, requestId, "NOT_IN_ROOM", errorText("NOT_IN_ROOM"));
        return;
    }

    logger_.info(room != nullptr ? room->id() : std::string("-"),
                 std::to_string(session.playerId), "left room");
    if (room != nullptr) {
        broadcastRoomUpdate(*room);
        checkRoomIdle(*room);
    }
}

void Server::handleSetReady(const std::shared_ptr<Connection>& connection,
                            const nlohmann::json& message, std::uint32_t requestId,
                            Session& session) {
    bool ready = false;
    if (!getBoolField(message, "ready", ready)) {
        sendError(connection, requestId, "BAD_JSON", "SET_READY requires boolean 'ready'");
        return;
    }

    Room* room = rooms_.findByPlayer(session.playerId);
    if (room == nullptr) {
        sendError(connection, requestId, "NOT_IN_ROOM", errorText("NOT_IN_ROOM"));
        return;
    }

    std::string code;
    if (!room->setReady(session.playerId, ready, code)) {
        sendError(connection, requestId, code, errorText(code));
        return;
    }

    logger_.info(room->id(), std::to_string(session.playerId), ready ? "ready" : "not ready");
    broadcastRoomUpdate(*room);
}

void Server::handleStartGame(const std::shared_ptr<Connection>& connection,
                             std::uint32_t requestId, Session& session) {
    Room* room = rooms_.findByPlayer(session.playerId);
    if (room == nullptr) {
        sendError(connection, requestId, "NOT_IN_ROOM", errorText("NOT_IN_ROOM"));
        return;
    }

    std::string code;
    if (!room->start(session.playerId, code)) {
        sendError(connection, requestId, code, errorText(code));
        return;
    }

    logger_.info(room->id(), std::to_string(session.playerId),
                 "game start requested, players=" + std::to_string(room->members().size()));

    sendGameStarted(*room);
    sendPhaseChange(*room);
    broadcastReadyState(*room);
    startOrdersTimer(*room);
}

void Server::broadcastRoomUpdate(Room& room) {
    nlohmann::json players = nlohmann::json::array();
    for (const RoomMember& member : room.members()) {
        players.push_back({
            {"id", member.playerId},
            {"nickname", member.nickname},
            {"ready", member.ready},
            {"connected", member.connected},
        });
    }

    const nlohmann::json payload{
        {"t", "ROOM_UPDATE"},
        {"id", 0},
        {"room", {
            {"id", room.id()},
            {"name", room.name()},
            {"hostId", room.hostId()},
            {"phase", room.phaseName()},
            {"players", players},
        }},
    };

    for (const RoomMember& member : room.members()) {
        Session* session = sessions_.findByPlayerId(member.playerId);
        if (session == nullptr) {
            continue;
        }
        const std::shared_ptr<Connection> connection = session->connection.lock();
        if (!connection || connection->isClosed()) {
            continue;
        }
        sendJson(connection, payload);
    }
}

void Server::handleSubmitOrders(const std::shared_ptr<Connection>& connection,
                                const nlohmann::json& message, std::uint32_t requestId,
                                Session& session) {
    int round = 0;
    if (!getIntField(message, "round", round)) {
        sendError(connection, requestId, "BAD_JSON", "SUBMIT_ORDERS requires integer 'round'");
        return;
    }

    const auto ordersIt = message.find("orders");
    if (ordersIt == message.end() || !ordersIt->is_array()) {
        sendError(connection, requestId, "BAD_JSON", "SUBMIT_ORDERS requires array 'orders'");
        return;
    }

    std::vector<risk::Order> orders;
    orders.reserve(ordersIt->size());
    for (const nlohmann::json& item : *ordersIt) {
        if (!item.is_object()) {
            sendError(connection, requestId, "BAD_JSON", "each order must be an object");
            return;
        }

        int from = 0;
        std::string type;
        if (!getIntField(item, "from", from) || !getStringField(item, "type", type)) {
            sendError(connection, requestId, "BAD_JSON",
                      "order requires integer 'from' and string 'type'");
            return;
        }

        risk::Order order;
        order.from = from;
        if (!risk::parseOrderType(type, order.type)) {
            sendError(connection, requestId, "INVALID_ORDER", "unknown order type: " + type);
            return;
        }

        if (order.type == risk::OrderType::Attack) {
            int to = 0;
            int force = 0;
            if (!getIntField(item, "to", to) || !getIntField(item, "force", force)) {
                sendError(connection, requestId, "INVALID_ORDER",
                          "ATTACK requires 'to' and 'force'");
                return;
            }
            order.to = to;
            order.force = force;
        } else if (order.type == risk::OrderType::Support) {
            int to = 0;
            if (!getIntField(item, "to", to)) {
                sendError(connection, requestId, "INVALID_ORDER", "SUPPORT requires 'to'");
                return;
            }
            order.to = to;
        }

        orders.push_back(order);
    }

    Room* room = rooms_.findByPlayer(session.playerId);
    if (room == nullptr) {
        sendError(connection, requestId, "NOT_IN_ROOM", errorText("NOT_IN_ROOM"));
        return;
    }

    std::string code;
    if (!room->submitOrders(session.playerId, round, orders, code)) {
        sendError(connection, requestId, code, errorText(code));
        return;
    }

    logger_.info(room->id(), std::to_string(session.playerId),
                 "orders submitted round=" + std::to_string(round) +
                     " count=" + std::to_string(orders.size()));

    broadcastReadyState(*room);
    if (room->allOrdersSubmitted()) {
        finishRound(*room);
    }
}

void Server::sendGameStarted(Room& room) {
    const nlohmann::json state = stateJson(room);
    for (int seat = 0; seat < room.playerCount(); ++seat) {
        const int playerId = room.playerOfSeat(seat);
        const std::shared_ptr<Connection> client = connectionOfPlayer(playerId);
        if (!client) {
            continue;
        }
        sendJson(client, {
            {"t", "GAME_STARTED"},
            {"id", 0},
            {"playerId", playerId},
            {"state", state},
        });
    }
}

nlohmann::json Server::orderJson(const risk::Order& order) const {
    nlohmann::json result{{"from", order.from}, {"type", risk::orderTypeName(order.type)}};
    if (order.type == risk::OrderType::Attack) {
        result["to"] = order.to;
        result["force"] = order.force;
    } else if (order.type == risk::OrderType::Support) {
        result["to"] = order.to;
    }
    return result;
}

nlohmann::json Server::phaseChangeJson(const Room& room) const {
    return {
        {"t", "PHASE_CHANGE"},
        {"id", 0},
        {"phase", "ORDERS"},
        {"round", room.round()},
        {"deadlineMs", room.deadlineEpochMs()},
    };
}

nlohmann::json Server::readyStateJson(const Room& room) const {
    nlohmann::json mask = nlohmann::json::array();
    for (int playerId : room.readyMask()) {
        mask.push_back(playerId);
    }
    return {
        {"t", "READY_STATE"},
        {"id", 0},
        {"mask", mask},
        {"total", room.playerCount()},
    };
}

nlohmann::json Server::gameOverJson(const RoundOutcome& outcome) const {
    nlohmann::json winner = nullptr;
    if (outcome.winner >= 0) {
        winner = outcome.winner;
    }

    nlohmann::json scores = nlohmann::json::array();
    for (const ScoreEntry& entry : outcome.scores) {
        scores.push_back({
            {"playerId", entry.playerId},
            {"territories", entry.territories},
            {"armies", entry.armies},
        });
    }

    return {
        {"t", "GAME_OVER"},
        {"id", 0},
        {"winner", winner},
        {"reason", outcome.reason},
        {"scores", scores},
    };
}

void Server::sendSnapshot(const std::shared_ptr<Connection>& connection, Room& room,
                          int playerId) {
    nlohmann::json draft = nlohmann::json::array();
    for (const risk::Order& order : room.draftOf(playerId)) {
        draft.push_back(orderJson(order));
    }
    sendJson(connection, {
        {"t", "SNAPSHOT"},
        {"id", 0},
        {"state", stateJson(room)},
        {"yourDraft", draft},
        {"submitted", room.hasSubmitted(playerId)},
    });
}

void Server::sendPhaseChangeTo(const std::shared_ptr<Connection>& connection, Room& room) {
    sendJson(connection, phaseChangeJson(room));
}

void Server::sendReadyStateTo(const std::shared_ptr<Connection>& connection, Room& room) {
    sendJson(connection, readyStateJson(room));
}

void Server::sendPhaseChange(Room& room) {
    broadcastToRoom(room, phaseChangeJson(room));
}

void Server::broadcastReadyState(Room& room) {
    broadcastToRoom(room, readyStateJson(room));
}

void Server::broadcastGlobal(const nlohmann::json& payload) {
    for (Session* session : sessions_.connectedSessions()) {
        const std::shared_ptr<Connection> client = session->connection.lock();
        if (client && !client->isClosed()) {
            sendJson(client, payload);
        }
    }
}

void Server::broadcastToRoom(Room& room, const nlohmann::json& payload) {
    for (int seat = 0; seat < room.playerCount(); ++seat) {
        const std::shared_ptr<Connection> client = connectionOfPlayer(room.playerOfSeat(seat));
        if (client) {
            sendJson(client, payload);
        }
    }
}

std::shared_ptr<Connection> Server::connectionOfPlayer(int playerId) {
    Session* session = sessions_.findByPlayerId(playerId);
    if (session == nullptr) {
        return nullptr;
    }
    std::shared_ptr<Connection> client = session->connection.lock();
    if (!client || client->isClosed()) {
        return nullptr;
    }
    return client;
}

void Server::finishRound(Room& room) {
    cancelOrdersTimer(room.id());
    const RoundOutcome outcome = room.resolveRound();
    if (!outcome.resolved) {
        return;
    }

    logger_.info(room.id(), "",
                 "round " + std::to_string(outcome.round) + " resolved, events=" +
                     std::to_string(outcome.events.size()));

    sendResolution(room, outcome);

    if (outcome.gameOver) {
        logger_.info(room.id(), "",
                     "game over winner=" + std::to_string(outcome.winner) +
                         " reason=" + outcome.reason);
        sendGameOver(room, outcome);
        return;
    }

    sendPhaseChange(room);
    broadcastReadyState(room);
    startOrdersTimer(room);
}

void Server::sendResolution(Room& room, const RoundOutcome& outcome) {
    nlohmann::json events = nlohmann::json::array();
    for (const risk::Event& event : outcome.events) {
        events.push_back(eventJson(room, event));
    }
    const nlohmann::json payload{
        {"t", "RESOLUTION"},
        {"id", 0},
        {"round", outcome.round},
        {"events", events},
    };
    broadcastToRoom(room, payload);
}

void Server::sendGameOver(Room& room, const RoundOutcome& outcome) {
    broadcastToRoom(room, gameOverJson(outcome));
}

void Server::startOrdersTimer(Room& room) {
    cancelOrdersTimer(room.id());

    auto timer = std::make_shared<asio::steady_timer>(io_);
    orderTimers_[room.id()] = timer;

    const std::string roomId = room.id();
    const int round = room.round();

    timer->expires_after(std::chrono::seconds(room.orderTimeoutSec()));
    timer->async_wait([this, roomId, round, timer](const asio::error_code& ec) {
        if (ec) {
            return;
        }
        orderTimers_.erase(roomId);

        Room* current = rooms_.find(roomId);
        if (current == nullptr || current->phase() != RoomPhase::Orders ||
            current->round() != round) {
            return;
        }

        logger_.info(roomId, "",
                     "orders deadline reached, auto-resolving round " + std::to_string(round));
        finishRound(*current);
    });
}

void Server::cancelOrdersTimer(const std::string& roomId) {
    const auto it = orderTimers_.find(roomId);
    if (it == orderTimers_.end()) {
        return;
    }
    asio::error_code ec;
    it->second->cancel(ec);
    orderTimers_.erase(it);
}

void Server::broadcastConnection(Room& room, int playerId, bool connected, int exceptPlayerId) {
    const nlohmann::json payload{
        {"t", "CONNECTION"},
        {"id", 0},
        {"playerId", playerId},
        {"connected", connected},
    };
    for (const RoomMember& member : room.members()) {
        if (member.playerId == exceptPlayerId) {
            continue;
        }
        const std::shared_ptr<Connection> client = connectionOfPlayer(member.playerId);
        if (client) {
            sendJson(client, payload);
        }
    }
}

void Server::armSessionTimer(const std::string& sessionId) {
    cancelSessionTimer(sessionId);

    auto timer = std::make_shared<asio::steady_timer>(io_);
    sessionTimers_[sessionId] = timer;
    timer->expires_after(config_.sessionGrace);
    timer->async_wait([this, sessionId, timer](const asio::error_code& ec) {
        if (ec) {
            return;
        }
        sessionTimers_.erase(sessionId);
        onSessionExpired(sessionId);
    });
}

void Server::cancelSessionTimer(const std::string& sessionId) {
    const auto it = sessionTimers_.find(sessionId);
    if (it == sessionTimers_.end()) {
        return;
    }
    asio::error_code ec;
    it->second->cancel(ec);
    sessionTimers_.erase(it);
}

void Server::onSessionExpired(const std::string& sessionId) {
    Session* session = sessions_.findBySessionId(sessionId);
    if (session == nullptr) {
        return;
    }

    const int playerId = session->playerId;
    Room* room = rooms_.findByPlayer(playerId);
    if (room != nullptr) {
        if (room->hasGame()) {
            logger_.info(room->id(), std::to_string(playerId),
                         "session expired during game, seat kept");
        } else {
            const std::string roomId = room->id();
            Room* remaining = nullptr;
            rooms_.leave(playerId, &remaining);
            logger_.info(roomId, std::to_string(playerId),
                         "session expired, removed from lobby");
            if (remaining != nullptr) {
                broadcastRoomUpdate(*remaining);
            } else {
                cancelRoomIdleTimer(roomId);
                cancelOrdersTimer(roomId);
            }
        }
    }

    sessions_.removeSession(sessionId);
}

void Server::armRoomIdleTimer(Room& room) {
    if (roomIdleTimers_.find(room.id()) != roomIdleTimers_.end()) {
        return;
    }

    auto timer = std::make_shared<asio::steady_timer>(io_);
    roomIdleTimers_[room.id()] = timer;
    const std::string roomId = room.id();
    timer->expires_after(config_.roomIdleTimeout);
    timer->async_wait([this, roomId, timer](const asio::error_code& ec) {
        if (ec) {
            return;
        }
        roomIdleTimers_.erase(roomId);

        Room* current = rooms_.find(roomId);
        if (current == nullptr || !current->allDisconnected()) {
            return;
        }
        logger_.info(roomId, "", "room destroyed after idle timeout");
        cancelOrdersTimer(roomId);
        rooms_.destroy(roomId);
    });
}

void Server::cancelRoomIdleTimer(const std::string& roomId) {
    const auto it = roomIdleTimers_.find(roomId);
    if (it == roomIdleTimers_.end()) {
        return;
    }
    asio::error_code ec;
    it->second->cancel(ec);
    roomIdleTimers_.erase(it);
}

void Server::checkRoomIdle(Room& room) {
    if (room.allDisconnected()) {
        armRoomIdleTimer(room);
    } else {
        cancelRoomIdleTimer(room.id());
    }
}

nlohmann::json Server::stateJson(const Room& room) const {
    const risk::GameState& state = room.gameState();

    nlohmann::json territories = nlohmann::json::array();
    for (const risk::Territory& territory : state.territories) {
        const int owner =
            territory.owner == risk::kNeutralOwner ? -1 : room.playerOfSeat(territory.owner);
        territories.push_back({
            {"id", territory.id},
            {"owner", owner},
            {"army", territory.army},
        });
    }

    nlohmann::json players = nlohmann::json::array();
    for (int seat = 0; seat < room.playerCount(); ++seat) {
        const int playerId = room.playerOfSeat(seat);
        const RoomMember* member = room.findMember(playerId);
        const bool eliminated = state.eliminated[static_cast<std::size_t>(seat)];
        players.push_back({
            {"id", playerId},
            {"nickname", member != nullptr ? member->nickname : std::string()},
            {"connected", member != nullptr && member->connected},
            {"eliminated", eliminated},
            {"alive", !eliminated},
        });
    }

    return {
        {"round", state.round},
        {"phase", room.phaseName()},
        {"territories", territories},
        {"players", players},
    };
}

nlohmann::json Server::eventJson(const Room& room, const risk::Event& event) const {
    nlohmann::json result = {{"type", risk::eventTypeName(event.type)}};
    switch (event.type) {
        case risk::EventType::Attack:
            result["from"] = event.from;
            result["to"] = event.to;
            result["force"] = event.force;
            result["owner"] = room.playerOfSeat(event.owner);
            break;
        case risk::EventType::Support:
            result["from"] = event.from;
            result["to"] = event.to;
            result["owner"] = room.playerOfSeat(event.owner);
            break;
        case risk::EventType::SupportCut:
            result["from"] = event.from;
            result["to"] = event.to;
            break;
        case risk::EventType::Captured:
        case risk::EventType::Repelled:
            result["territory"] = event.territory;
            result["owner"] = room.playerOfSeat(event.owner);
            result["army"] = event.army;
            break;
        case risk::EventType::Devastated:
            result["territory"] = event.territory;
            break;
        case risk::EventType::Income:
            result["owner"] = room.playerOfSeat(event.owner);
            result["territory"] = event.territory;
            result["army"] = event.army;
            break;
        case risk::EventType::Eliminated:
            result["playerId"] = room.playerOfSeat(event.player);
            break;
        case risk::EventType::GameOver:
            break;
    }
    return result;
}

void Server::onProtocolError(const std::shared_ptr<Connection>& connection,
                             const std::string& code) {
    logger_.warn("", playerTag(*connection), "protocol error: " + code);
    if (code == "FRAME_TOO_LARGE") {
        sendError(connection, 0, code, "frame exceeds 64 KiB");
    } else {
        sendError(connection, 0, code, "protocol error");
    }
    connection->closeAfterFlush();
}

void Server::onConnectionClosed(const std::shared_ptr<Connection>& connection) {
    logger_.info("", playerTag(*connection), "disconnected");

    Session* session = sessions_.findByConnection(connection->id());
    if (session != nullptr) {
        const int playerId = session->playerId;
        const std::string sessionId = session->sessionId;

        Room* room = rooms_.findByPlayer(playerId);
        if (room != nullptr) {
            room->setConnected(playerId, false);
            logger_.info(room->id(), std::to_string(playerId),
                         "disconnected, seat kept for resume");
            broadcastConnection(*room, playerId, false, playerId);
            if (!room->hasGame()) {
                broadcastRoomUpdate(*room);
            }
            checkRoomIdle(*room);
        }

        sessions_.detach(connection->id());
        armSessionTimer(sessionId);
    }

    connections_.erase(connection->id());

    if (shuttingDown_ && connections_.empty()) {
        shutdownTimer_.cancel();
        io_.stop();
    }
}

void Server::sendJson(const std::shared_ptr<Connection>& connection,
                      const nlohmann::json& message) {
    if (!connection->send(message.dump())) {
        logger_.warn("", playerTag(*connection), "send dropped: closed or backpressure");
    }
}

void Server::sendError(const std::shared_ptr<Connection>& connection, std::uint32_t requestId,
                       const std::string& code, const std::string& text) {
    nlohmann::json error{
        {"t", "ERROR"},
        {"id", requestId},
        {"code", code},
        {"msg", text},
    };
    logger_.warn("", playerTag(*connection), "ERROR " + code + ": " + text);
    sendJson(connection, error);
}

std::string Server::playerTag(const Connection& connection) {
    const Session* session = sessions_.findByConnection(connection.id());
    return session != nullptr ? std::to_string(session->playerId)
                              : std::to_string(connection.id());
}

}  // namespace server
