#pragma once

#include <cstddef>
#include <string>

namespace server {

// Incremental parser for the length-prefixed framing:
// 4 bytes big-endian payload length followed by the payload itself.
class FrameParser {
public:
    enum class Status { NeedMore, Frame, TooLarge };

    void feed(const char* data, std::size_t length);
    Status next(std::string& payload);
    std::size_t buffered() const;
    void reset();

private:
    void compact();

    std::string buffer_;
    std::size_t offset_ = 0;
    bool failed_ = false;
};

}  // namespace server
