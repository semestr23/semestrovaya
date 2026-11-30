#include <doctest/doctest.h>

#include <string>

#include "server/protocol.h"

TEST_CASE("protocol: frame header is big-endian") {
    const std::string frame = server::encodeFrame("abc");
    REQUIRE(frame.size() == 7);
    CHECK(static_cast<unsigned char>(frame[0]) == 0);
    CHECK(static_cast<unsigned char>(frame[1]) == 0);
    CHECK(static_cast<unsigned char>(frame[2]) == 0);
    CHECK(static_cast<unsigned char>(frame[3]) == 3);
    CHECK(frame.substr(4) == "abc");
}

TEST_CASE("protocol: empty payload frame") {
    const std::string frame = server::encodeFrame("");
    REQUIRE(frame.size() == 4);
    CHECK(frame == std::string(4, '\0'));
}

TEST_CASE("protocol: length covers multi-byte UTF-8 payload") {
    const std::string payload = "привет";
    const std::string frame = server::encodeFrame(payload);
    REQUIRE(frame.size() == 4 + payload.size());
    const auto length = (static_cast<unsigned char>(frame[0]) << 24) |
                        (static_cast<unsigned char>(frame[1]) << 16) |
                        (static_cast<unsigned char>(frame[2]) << 8) |
                        static_cast<unsigned char>(frame[3]);
    CHECK(length == payload.size());
    CHECK(frame.substr(4) == payload);
}
