#pragma once

#include <array>
#include <chrono>
#include <string>
#include <unordered_map>
#include <vector>

#include "risk/resolve.h"
#include "risk/rules.h"
#include "risk/types.h"

namespace server {

enum class RoomPhase { Lobby, Orders, Finished };

struct RoomMember {
    int playerId = -1;
    std::string nickname;
    bool ready = false;
    bool connected = true;
};

struct RoomInfo {
    std::string id;
    std::string name;
    int players = 0;
    int maxPlayers = 0;
    std::string phase;
    int hostId = -1;
};

struct ScoreEntry {
    int playerId = -1;
    int territories = 0;
    int armies = 0;
};

struct RoundOutcome {
    bool resolved = false;
    int round = 0;
    std::vector<risk::Event> events;
    bool gameOver = false;
    int winner = -1;
    std::string reason;
    std::vector<ScoreEntry> scores;
};

class Room {
public:
    Room(std::string id, std::string name, int hostId, const std::string& hostNickname,
         int maxPlayers, int orderTimeoutSec);

    const std::string& id() const { return id_; }
    const std::string& name() const { return name_; }
    int hostId() const { return hostId_; }
    int maxPlayers() const { return maxPlayers_; }
    int orderTimeoutSec() const { return orderTimeoutSec_; }
    RoomPhase phase() const { return phase_; }
    const char* phaseName() const;

    const std::vector<RoomMember>& members() const { return members_; }
    bool contains(int playerId) const;
    const RoomMember* findMember(int playerId) const;
    bool isFull() const;
    bool hasStarted() const { return phase_ != RoomPhase::Lobby; }
    bool allDisconnected() const;

    bool hasGame() const { return hasGame_; }
    const risk::GameState& gameState() const { return game_; }
    int round() const { return game_.round; }
    int playerCount() const { return playerCount_; }

    int seatOf(int playerId) const;
    int playerOfSeat(int seat) const;

    bool join(int playerId, const std::string& nickname, std::string& errorCode);
    bool leave(int playerId);
    bool setReady(int playerId, bool ready, std::string& errorCode);
    bool start(int playerId, std::string& errorCode);

    bool submitOrders(int playerId, int round, const std::vector<risk::Order>& orders,
                      std::string& errorCode);
    bool hasSubmitted(int playerId) const;
    bool allOrdersSubmitted() const;
    std::vector<int> readyMask() const;
    const std::vector<risk::Order>& draftOf(int playerId) const;

    RoundOutcome resolveRound();
    const RoundOutcome& finalOutcome() const { return finalOutcome_; }
    long long deadlineEpochMs() const;

    void setConnected(int playerId, bool connected);

    RoomInfo info() const;

private:
    int seatIndexFor(int playerId) const;
    std::vector<ScoreEntry> buildScores() const;

    std::string id_;
    std::string name_;
    int hostId_;
    int maxPlayers_;
    int orderTimeoutSec_;
    RoomPhase phase_ = RoomPhase::Lobby;
    std::vector<RoomMember> members_;

    bool hasGame_ = false;
    int playerCount_ = 0;
    risk::GameState game_;
    std::array<int, risk::kMaxPlayers> seatToPlayer_{{-1, -1, -1, -1}};
    std::unordered_map<int, int> playerToSeat_;
    std::array<std::vector<risk::Order>, risk::kMaxPlayers> drafts_{};
    std::array<bool, risk::kMaxPlayers> submitted_{};
    std::chrono::steady_clock::time_point deadline_{};
    RoundOutcome finalOutcome_{};
};

}  // namespace server
