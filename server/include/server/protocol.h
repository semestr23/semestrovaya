#pragma once

#include <cstdint>
#include <string>

namespace server {

constexpr std::uint32_t kMaxFrameSize = 64 * 1024;
constexpr int kProtocolVersion = 1;

std::string encodeFrame(const std::string& payload);

}  // namespace server
