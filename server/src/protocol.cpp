#include "server/protocol.h"

namespace server {

std::string encodeFrame(const std::string& payload) {
    std::string frame;
    frame.resize(4 + payload.size());

    const std::uint32_t length = static_cast<std::uint32_t>(payload.size());
    frame[0] = static_cast<char>((length >> 24) & 0xFF);
    frame[1] = static_cast<char>((length >> 16) & 0xFF);
    frame[2] = static_cast<char>((length >> 8) & 0xFF);
    frame[3] = static_cast<char>(length & 0xFF);

    for (std::size_t i = 0; i < payload.size(); ++i) {
        frame[4 + i] = payload[i];
    }
    return frame;
}

}  // namespace server
