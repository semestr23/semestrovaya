#include "server/room.h"

#include <algorithm>

#include "risk/map.h"

namespace server {
namespace {

const std::vector<risk::Order> kNoOrders;

}  // namespace

Room::Room(std::string id, std::string name, int hostId, const std::string& hostNickname,
           int maxPlayers, int orderTimeoutSec)
    : id_(std::move(id)),
      name_(std::move(name)),
      hostId_(hostId),
      maxPlayers_(maxPlayers),
      orderTimeoutSec_(orderTimeoutSec) {
    members_.push_back(RoomMember{hostId, hostNickname, false, true});
}

const char* Room::phaseName() const {
    switch (phase_) {
        case RoomPhase::Lobby: return "LOBBY";
        case RoomPhase::Orders: return "ORDERS";
        case RoomPhase::Finished: return "FINISHED";
    }
    return "LOBBY";
}

bool Room::contains(int playerId) const {
    return findMember(playerId) != nullptr;
}

const RoomMember* Room::findMember(int playerId) const {
    for (const RoomMember& member : members_) {
        if (member.playerId == playerId) {
            return &member;
        }
    }
    return nullptr;
}

bool Room::isFull() const {
    return static_cast<int>(members_.size()) >= maxPlayers_;
}

bool Room::allDisconnected() const {
    return std::all_of(members_.begin(), members_.end(),
                       [](const RoomMember& member) { return !member.connected; });
}

bool Room::join(int playerId, const std::string& nickname, std::string& errorCode) {
    if (hasStarted()) {
        errorCode = "GAME_ALREADY_STARTED";
        return false;
    }
    if (contains(playerId)) {
        errorCode = "BAD_PROTOCOL";
        return false;
    }
    if (isFull()) {
        errorCode = "ROOM_FULL";
        return false;
    }
    members_.push_back(RoomMember{playerId, nickname, false, true});
    return true;
}

bool Room::leave(int playerId) {
    const auto it = std::find_if(members_.begin(), members_.end(),
                                 [playerId](const RoomMember& member) {
                                     return member.playerId == playerId;
                                 });
    if (it == members_.end()) {
        return members_.empty();
    }
    members_.erase(it);

    if (members_.empty()) {
        return true;
    }
    if (hostId_ == playerId) {
        hostId_ = members_.front().playerId;
    }
    return false;
}

bool Room::setReady(int playerId, bool ready, std::string& errorCode) {
    if (hasStarted()) {
        errorCode = "GAME_ALREADY_STARTED";
        return false;
    }
    for (RoomMember& member : members_) {
        if (member.playerId == playerId) {
            member.ready = ready;
            return true;
        }
    }
    errorCode = "NOT_IN_ROOM";
    return false;
}

bool Room::start(int playerId, std::string& errorCode) {
    if (!contains(playerId)) {
        errorCode = "NOT_IN_ROOM";
        return false;
    }
    if (playerId != hostId_) {
        errorCode = "NOT_HOST";
        return false;
    }
    if (hasStarted()) {
        errorCode = "GAME_ALREADY_STARTED";
        return false;
    }
    if (members_.size() < 2) {
        errorCode = "WRONG_PHASE";
        return false;
    }
    const bool everyoneReady = std::all_of(members_.begin(), members_.end(),
                                           [](const RoomMember& member) { return member.ready; });
    if (!everyoneReady) {
        errorCode = "WRONG_PHASE";
        return false;
    }

    playerCount_ = static_cast<int>(members_.size());
    game_ = risk::makeInitialState(playerCount_);

    seatToPlayer_.fill(-1);
    playerToSeat_.clear();
    for (int seat = 0; seat < playerCount_; ++seat) {
        seatToPlayer_[static_cast<std::size_t>(seat)] = members_[static_cast<std::size_t>(seat)].playerId;
        playerToSeat_[members_[static_cast<std::size_t>(seat)].playerId] = seat;
    }

    drafts_.fill(std::vector<risk::Order>{});
    submitted_.fill(false);
    hasGame_ = true;
    phase_ = RoomPhase::Orders;
    deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(orderTimeoutSec_);
    return true;
}

int Room::seatIndexFor(int playerId) const {
    const auto it = playerToSeat_.find(playerId);
    if (it == playerToSeat_.end()) {
        return -1;
    }
    return it->second;
}

int Room::seatOf(int playerId) const {
    return seatIndexFor(playerId);
}

int Room::playerOfSeat(int seat) const {
    if (seat < 0 || seat >= playerCount_) {
        return -1;
    }
    return seatToPlayer_[static_cast<std::size_t>(seat)];
}

bool Room::submitOrders(int playerId, int round, const std::vector<risk::Order>& orders,
                        std::string& errorCode) {
    if (!hasGame_ || phase_ != RoomPhase::Orders) {
        errorCode = "WRONG_PHASE";
        return false;
    }
    if (round != game_.round) {
        errorCode = "STALE_ROUND";
        return false;
    }

    const int seat = seatIndexFor(playerId);
    if (seat < 0) {
        errorCode = "NOT_IN_ROOM";
        return false;
    }
    if (game_.eliminated[static_cast<std::size_t>(seat)]) {
        errorCode = "INVALID_ORDER";
        return false;
    }

    const risk::ValidationResult validation = risk::validateOrders(game_, seat, orders);
    if (!validation.ok) {
        errorCode = validation.code;
        return false;
    }

    drafts_[static_cast<std::size_t>(seat)] = orders;
    submitted_[static_cast<std::size_t>(seat)] = true;
    return true;
}

bool Room::hasSubmitted(int playerId) const {
    const int seat = seatIndexFor(playerId);
    if (seat < 0) {
        return false;
    }
    return submitted_[static_cast<std::size_t>(seat)];
}

bool Room::allOrdersSubmitted() const {
    if (!hasGame_) {
        return false;
    }
    bool hasActivePlayer = false;
    for (int seat = 0; seat < playerCount_; ++seat) {
        if (game_.eliminated[static_cast<std::size_t>(seat)]) {
            continue;
        }
        hasActivePlayer = true;
        if (!submitted_[static_cast<std::size_t>(seat)]) {
            return false;
        }
    }
    return hasActivePlayer;
}

std::vector<int> Room::readyMask() const {
    std::vector<int> mask;
    if (!hasGame_) {
        return mask;
    }
    for (int seat = 0; seat < playerCount_; ++seat) {
        if (submitted_[static_cast<std::size_t>(seat)]) {
            mask.push_back(playerOfSeat(seat));
        }
    }
    return mask;
}

const std::vector<risk::Order>& Room::draftOf(int playerId) const {
    const int seat = seatIndexFor(playerId);
    if (seat < 0) {
        return kNoOrders;
    }
    return drafts_[static_cast<std::size_t>(seat)];
}

RoundOutcome Room::resolveRound() {
    RoundOutcome outcome;
    if (!hasGame_ || phase_ != RoomPhase::Orders) {
        return outcome;
    }

    const int resolvedRound = game_.round;
    risk::OrdersByPlayer ordersBySeat{};
    for (int seat = 0; seat < playerCount_; ++seat) {
        ordersBySeat[static_cast<std::size_t>(seat)] = drafts_[static_cast<std::size_t>(seat)];
    }

    const risk::ResolutionResult resolution = risk::resolve(game_, ordersBySeat);
    game_ = resolution.state;

    outcome.resolved = true;
    outcome.round = resolvedRound;
    outcome.events = resolution.events;

    const risk::VictoryResult victory = risk::evaluateVictory(game_);
    if (victory.over) {
        phase_ = RoomPhase::Finished;
        outcome.gameOver = true;
        outcome.winner = victory.winner >= 0 ? playerOfSeat(victory.winner) : -1;
        outcome.reason = victory.reason;
        outcome.scores = buildScores();
        finalOutcome_ = outcome;
        return outcome;
    }

    game_.round = resolvedRound + 1;
    const std::vector<risk::Event> income = risk::applyIncome(game_);
    outcome.events.insert(outcome.events.end(), income.begin(), income.end());

    drafts_.fill(std::vector<risk::Order>{});
    submitted_.fill(false);
    deadline_ = std::chrono::steady_clock::now() + std::chrono::seconds(orderTimeoutSec_);
    return outcome;
}

long long Room::deadlineEpochMs() const {
    const auto now = std::chrono::steady_clock::now();
    const auto remaining =
        std::chrono::duration_cast<std::chrono::milliseconds>(deadline_ - now);
    const auto systemNow = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(systemNow + remaining).count();
}

void Room::setConnected(int playerId, bool connected) {
    for (RoomMember& member : members_) {
        if (member.playerId == playerId) {
            member.connected = connected;
            return;
        }
    }
}

std::vector<ScoreEntry> Room::buildScores() const {
    std::vector<ScoreEntry> scores;
    scores.reserve(static_cast<std::size_t>(playerCount_));
    for (int seat = 0; seat < playerCount_; ++seat) {
        ScoreEntry entry;
        entry.playerId = playerOfSeat(seat);
        entry.territories = risk::territoryCount(game_, seat);
        entry.armies = risk::armyCount(game_, seat);
        scores.push_back(entry);
    }
    return scores;
}

RoomInfo Room::info() const {
    RoomInfo result;
    result.id = id_;
    result.name = name_;
    result.players = static_cast<int>(members_.size());
    result.maxPlayers = maxPlayers_;
    result.phase = phaseName();
    result.hostId = hostId_;
    return result;
}

}  // namespace server
