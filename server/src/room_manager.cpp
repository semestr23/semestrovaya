#include "server/room_manager.h"

#include <algorithm>
#include <array>

namespace server {
namespace {

constexpr std::array<char, 32> kBase32Alphabet{
    'A', 'B', 'C', 'D', 'E', 'F', 'G', 'H', 'I', 'J', 'K', 'L', 'M', 'N', 'O', 'P',
    'Q', 'R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z', '2', '3', '4', '5', '6', '7',
};

}  // namespace

RoomManager::RoomManager() : rng_(std::random_device{}()) {}

bool RoomManager::isBase32Char(char symbol) {
    return std::find(kBase32Alphabet.begin(), kBase32Alphabet.end(), symbol) !=
           kBase32Alphabet.end();
}

bool RoomManager::isRoomId(const std::string& id) {
    if (id.size() != kRoomIdLength) {
        return false;
    }
    return std::all_of(id.begin(), id.end(), [](char symbol) { return isBase32Char(symbol); });
}

Room* RoomManager::create(const std::string& name, int maxPlayers, int orderTimeoutSec,
                          int hostId, const std::string& hostNickname, std::string& errorCode) {
    if (name.empty() || name.size() > 32) {
        errorCode = "BAD_PROTOCOL";
        return nullptr;
    }
    if (maxPlayers < kMinPlayers || maxPlayers > kMaxPlayers) {
        errorCode = "BAD_PROTOCOL";
        return nullptr;
    }
    if (roomByPlayer_.find(hostId) != roomByPlayer_.end()) {
        errorCode = "BAD_PROTOCOL";
        return nullptr;
    }
    if (rooms_.size() >= kMaxRooms) {
        errorCode = "RATE_LIMITED";
        return nullptr;
    }

    const int timeout = std::clamp(orderTimeoutSec, kMinOrderTimeoutSec, kMaxOrderTimeoutSec);
    const std::string id = generateId();
    if (id.empty()) {
        errorCode = "RATE_LIMITED";
        return nullptr;
    }

    auto inserted = rooms_.emplace(id, Room(id, name, hostId, hostNickname, maxPlayers, timeout));
    roomByPlayer_[hostId] = id;
    return &inserted.first->second;
}

Room* RoomManager::find(const std::string& roomId) {
    auto it = rooms_.find(roomId);
    return it == rooms_.end() ? nullptr : &it->second;
}

Room* RoomManager::findByPlayer(int playerId) {
    auto it = roomByPlayer_.find(playerId);
    if (it == roomByPlayer_.end()) {
        return nullptr;
    }
    return find(it->second);
}

Room* RoomManager::join(const std::string& roomId, int playerId, const std::string& nickname,
                        std::string& errorCode) {
    auto it = rooms_.find(roomId);
    if (it == rooms_.end()) {
        errorCode = "ROOM_NOT_FOUND";
        return nullptr;
    }
    if (roomByPlayer_.find(playerId) != roomByPlayer_.end()) {
        errorCode = "BAD_PROTOCOL";
        return nullptr;
    }
    Room& room = it->second;
    if (!room.join(playerId, nickname, errorCode)) {
        return nullptr;
    }
    roomByPlayer_[playerId] = roomId;
    return &room;
}

bool RoomManager::leave(int playerId, Room** remainingRoom) {
    if (remainingRoom != nullptr) {
        *remainingRoom = nullptr;
    }

    auto playerIt = roomByPlayer_.find(playerId);
    if (playerIt == roomByPlayer_.end()) {
        return false;
    }

    auto roomIt = rooms_.find(playerIt->second);
    if (roomIt == rooms_.end()) {
        roomByPlayer_.erase(playerIt);
        return false;
    }

    Room& room = roomIt->second;
    const bool empty = room.leave(playerId);
    roomByPlayer_.erase(playerIt);

    if (empty) {
        rooms_.erase(roomIt);
        return true;
    }
    if (remainingRoom != nullptr) {
        *remainingRoom = &room;
    }
    return true;
}

bool RoomManager::destroy(const std::string& roomId) {
    auto it = rooms_.find(roomId);
    if (it == rooms_.end()) {
        return false;
    }
    for (const RoomMember& member : it->second.members()) {
        roomByPlayer_.erase(member.playerId);
    }
    rooms_.erase(it);
    return true;
}

std::vector<RoomInfo> RoomManager::list() const {
    std::vector<RoomInfo> result;
    result.reserve(rooms_.size());
    for (const auto& entry : rooms_) {
        result.push_back(entry.second.info());
    }
    std::sort(result.begin(), result.end(), [](const RoomInfo& lhs, const RoomInfo& rhs) {
        return lhs.id < rhs.id;
    });
    return result;
}

std::string RoomManager::generateId() {
    std::uniform_int_distribution<std::size_t> pick(0, kBase32Alphabet.size() - 1);
    for (int attempt = 0; attempt < 100; ++attempt) {
        std::string id;
        id.reserve(kRoomIdLength);
        for (std::size_t i = 0; i < kRoomIdLength; ++i) {
            id.push_back(kBase32Alphabet[pick(rng_)]);
        }
        if (rooms_.find(id) == rooms_.end()) {
            return id;
        }
    }
    return {};
}

}  // namespace server
