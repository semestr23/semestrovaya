#include "server/frame_parser.h"

#include <cstdint>

#include "server/protocol.h"

namespace server {
namespace {

constexpr std::size_t kHeaderSize = 4;

std::uint32_t readLength(const char* data) {
    const auto* bytes = reinterpret_cast<const unsigned char*>(data);
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) |
           static_cast<std::uint32_t>(bytes[3]);
}

}  // namespace

void FrameParser::feed(const char* data, std::size_t length) {
    if (failed_ || data == nullptr || length == 0) {
        return;
    }
    if (offset_ > 0 && offset_ == buffer_.size()) {
        buffer_.clear();
        offset_ = 0;
    }
    buffer_.append(data, length);
}

FrameParser::Status FrameParser::next(std::string& payload) {
    if (failed_) {
        return Status::TooLarge;
    }
    const std::size_t available = buffer_.size() - offset_;
    if (available < kHeaderSize) {
        compact();
        return Status::NeedMore;
    }

    const std::uint32_t length = readLength(buffer_.data() + offset_);
    if (length > kMaxFrameSize) {
        failed_ = true;
        buffer_.clear();
        offset_ = 0;
        return Status::TooLarge;
    }
    if (available < kHeaderSize + length) {
        compact();
        return Status::NeedMore;
    }

    payload.assign(buffer_, offset_ + kHeaderSize, length);
    offset_ += kHeaderSize + length;
    compact();
    return Status::Frame;
}

std::size_t FrameParser::buffered() const {
    return buffer_.size() - offset_;
}

void FrameParser::reset() {
    buffer_.clear();
    offset_ = 0;
    failed_ = false;
}

void FrameParser::compact() {
    if (offset_ == 0) {
        return;
    }
    if (offset_ >= buffer_.size()) {
        buffer_.clear();
        offset_ = 0;
        return;
    }
    if (offset_ >= 4096 || offset_ * 2 >= buffer_.size()) {
        buffer_.erase(0, offset_);
        offset_ = 0;
    }
}

}  // namespace server
