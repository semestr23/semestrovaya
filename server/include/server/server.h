#pragma once

#include <asio.hpp>
#include <nlohmann/json.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

#include "server/connection.h"
#include "server/log.h"
#include "server/room_manager.h"
#include "server/session_registry.h"

namespace server {

struct ServerConfig {
    std::uint16_t port = 5555;
    std::string logPath = "server.log";
    std::size_t maxConnections = 200;
    std::chrono::seconds helloTimeout{5};
    std::chrono::seconds sessionGrace{120};
    std::chrono::seconds roomIdleTimeout{300};
};

class Server {
public:
    Server(asio::io_context& io, ServerConfig config);

    bool start(std::string& error);
    void stop();
    std::uint16_t port() const { return config_.port; }

private:
    void doAccept();
    void onFrame(const std::shared_ptr<Connection>& connection, std::string payload);
    void onProtocolError(const std::shared_ptr<Connection>& connection, const std::string& code);
    void onConnectionClosed(const std::shared_ptr<Connection>& connection);

    void handleMessage(const std::shared_ptr<Connection>& connection, const nlohmann::json& message,
                       std::uint32_t requestId, const std::string& type);
    void handleHello(const std::shared_ptr<Connection>& connection, const nlohmann::json& message,
                     std::uint32_t requestId);
    void handlePing(const std::shared_ptr<Connection>& connection, const nlohmann::json& message,
                    std::uint32_t requestId);

    void handleListRooms(const std::shared_ptr<Connection>& connection, std::uint32_t requestId);
    void handleCreateRoom(const std::shared_ptr<Connection>& connection,
                          const nlohmann::json& message, std::uint32_t requestId, Session& session);
    void handleJoinRoom(const std::shared_ptr<Connection>& connection,
                        const nlohmann::json& message, std::uint32_t requestId, Session& session);
    void handleLeaveRoom(const std::shared_ptr<Connection>& connection, std::uint32_t requestId,
                         Session& session);
    void handleSetReady(const std::shared_ptr<Connection>& connection,
                        const nlohmann::json& message, std::uint32_t requestId, Session& session);
    void handleStartGame(const std::shared_ptr<Connection>& connection, std::uint32_t requestId,
                         Session& session);
    void handleSubmitOrders(const std::shared_ptr<Connection>& connection,
                            const nlohmann::json& message, std::uint32_t requestId, Session& session);
    void handleResume(const std::shared_ptr<Connection>& connection,
                      const nlohmann::json& message, std::uint32_t requestId);
    void handleChat(const std::shared_ptr<Connection>& connection,
                    const nlohmann::json& message, std::uint32_t requestId, Session& session);

    void broadcastRoomUpdate(Room& room);
    void broadcastGlobal(const nlohmann::json& payload);
    void broadcastConnection(Room& room, int playerId, bool connected, int exceptPlayerId);
    void armSessionTimer(const std::string& sessionId);
    void cancelSessionTimer(const std::string& sessionId);
    void onSessionExpired(const std::string& sessionId);
    void armRoomIdleTimer(Room& room);
    void cancelRoomIdleTimer(const std::string& roomId);
    void checkRoomIdle(Room& room);
    void broadcastToRoom(Room& room, const nlohmann::json& payload);
    void broadcastReadyState(Room& room);
    void sendGameStarted(Room& room);
    void sendPhaseChange(Room& room);
    void finishRound(Room& room);
    void sendResolution(Room& room, const RoundOutcome& outcome);
    void sendGameOver(Room& room, const RoundOutcome& outcome);
    void startOrdersTimer(Room& room);
    void cancelOrdersTimer(const std::string& roomId);
    nlohmann::json stateJson(const Room& room) const;
    nlohmann::json eventJson(const Room& room, const risk::Event& event) const;
    nlohmann::json orderJson(const risk::Order& order) const;
    nlohmann::json phaseChangeJson(const Room& room) const;
    nlohmann::json readyStateJson(const Room& room) const;
    nlohmann::json gameOverJson(const RoundOutcome& outcome) const;
    void sendSnapshot(const std::shared_ptr<Connection>& connection, Room& room, int playerId);
    void sendPhaseChangeTo(const std::shared_ptr<Connection>& connection, Room& room);
    void sendReadyStateTo(const std::shared_ptr<Connection>& connection, Room& room);
    std::shared_ptr<Connection> connectionOfPlayer(int playerId);

    void sendJson(const std::shared_ptr<Connection>& connection, const nlohmann::json& message);
    void sendError(const std::shared_ptr<Connection>& connection, std::uint32_t requestId,
                   const std::string& code, const std::string& text);
    std::string playerTag(const Connection& connection);

    asio::io_context& io_;
    ServerConfig config_;
    asio::ip::tcp::acceptor acceptor_;
    asio::steady_timer shutdownTimer_;
    Logger logger_;
    SessionRegistry sessions_;
    RoomManager rooms_;
    std::unordered_map<std::string, std::shared_ptr<asio::steady_timer>> orderTimers_;
    std::unordered_map<std::string, std::shared_ptr<asio::steady_timer>> sessionTimers_;
    std::unordered_map<std::string, std::shared_ptr<asio::steady_timer>> roomIdleTimers_;
    std::unordered_map<std::uint64_t, std::shared_ptr<Connection>> connections_;
    std::uint64_t nextConnectionId_ = 1;
    bool shuttingDown_ = false;
};

}  // namespace server
