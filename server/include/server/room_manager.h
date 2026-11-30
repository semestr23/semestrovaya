#pragma once

#include <cstddef>
#include <random>
#include <string>
#include <unordered_map>
#include <vector>

#include "server/room.h"

namespace server {

class RoomManager {
public:
    static constexpr std::size_t kMaxRooms = 50;
    static constexpr std::size_t kRoomIdLength = 6;
    static constexpr int kMinPlayers = 2;
    static constexpr int kMaxPlayers = 4;
    static constexpr int kMinOrderTimeoutSec = 30;
    static constexpr int kMaxOrderTimeoutSec = 300;
    static constexpr int kDefaultOrderTimeoutSec = 90;

    RoomManager();

    static bool isRoomId(const std::string& id);
    static bool isBase32Char(char symbol);

    Room* create(const std::string& name, int maxPlayers, int orderTimeoutSec, int hostId,
                 const std::string& hostNickname, std::string& errorCode);
    Room* join(const std::string& roomId, int playerId, const std::string& nickname,
               std::string& errorCode);
    Room* find(const std::string& roomId);
    Room* findByPlayer(int playerId);

    // Removes the player from their room. Sets *remainingRoom when the room
    // still exists, or nullptr when the room was destroyed.
    bool leave(int playerId, Room** remainingRoom);
    bool destroy(const std::string& roomId);

    std::vector<RoomInfo> list() const;
    std::size_t size() const { return rooms_.size(); }

private:
    std::string generateId();

    std::unordered_map<std::string, Room> rooms_;
    std::unordered_map<int, std::string> roomByPlayer_;
    std::mt19937 rng_;
};

}  // namespace server
