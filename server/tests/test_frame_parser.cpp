#include <doctest/doctest.h>

#include <string>

#include "server/frame_parser.h"
#include "server/protocol.h"

using server::FrameParser;

namespace {

std::string header(std::uint32_t length) {
    std::string raw(4, '\0');
    raw[0] = static_cast<char>((length >> 24) & 0xFF);
    raw[1] = static_cast<char>((length >> 16) & 0xFF);
    raw[2] = static_cast<char>((length >> 8) & 0xFF);
    raw[3] = static_cast<char>(length & 0xFF);
    return raw;
}

}  // namespace

TEST_CASE("frame parser: complete frame") {
    FrameParser parser;
    const std::string frame = server::encodeFrame("hello");
    parser.feed(frame.data(), frame.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "hello");
    CHECK(parser.next(payload) == FrameParser::Status::NeedMore);
}

TEST_CASE("frame parser: partial header arrives in pieces") {
    FrameParser parser;
    const std::string frame = server::encodeFrame("abcd");

    parser.feed(frame.data(), 2);
    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::NeedMore);

    parser.feed(frame.data() + 2, 2);
    CHECK(parser.next(payload) == FrameParser::Status::NeedMore);
    CHECK(parser.buffered() == 4);

    parser.feed(frame.data() + 4, frame.size() - 4);
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "abcd");
}

TEST_CASE("frame parser: partial payload") {
    FrameParser parser;
    const std::string frame = server::encodeFrame("0123456789");

    parser.feed(frame.data(), 8);
    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::NeedMore);

    parser.feed(frame.data() + 8, frame.size() - 8);
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "0123456789");
}

TEST_CASE("frame parser: two frames in one chunk") {
    FrameParser parser;
    const std::string both = server::encodeFrame("one") + server::encodeFrame("two");
    parser.feed(both.data(), both.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "one");
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "two");
    CHECK(parser.next(payload) == FrameParser::Status::NeedMore);
}

TEST_CASE("frame parser: byte-by-byte input") {
    FrameParser parser;
    const std::string frame = server::encodeFrame("{\"t\":\"PING\"}");

    int frames = 0;
    std::string payload;
    for (char byte : frame) {
        parser.feed(&byte, 1);
        if (parser.next(payload) == FrameParser::Status::Frame) {
            ++frames;
        }
    }
    CHECK(frames == 1);
    CHECK(payload == "{\"t\":\"PING\"}");
}

TEST_CASE("frame parser: empty payload is a valid frame") {
    FrameParser parser;
    const std::string frame = header(0);
    parser.feed(frame.data(), frame.size());

    std::string payload = "dirty";
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload.empty());
}

TEST_CASE("frame parser: maximum frame size is accepted") {
    FrameParser parser;
    std::string body(server::kMaxFrameSize, 'a');
    const std::string frame = header(server::kMaxFrameSize) + body;
    parser.feed(frame.data(), frame.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload.size() == server::kMaxFrameSize);
}

TEST_CASE("frame parser: oversized length fails immediately") {
    FrameParser parser;
    const std::string over = header(server::kMaxFrameSize + 1);
    parser.feed(over.data(), over.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::TooLarge);
    CHECK(parser.next(payload) == FrameParser::Status::TooLarge);

    parser.feed("more", 4);
    CHECK(parser.next(payload) == FrameParser::Status::TooLarge);
}

TEST_CASE("frame parser: frame before the oversized one is still delivered") {
    FrameParser parser;
    const std::string data = server::encodeFrame("ok") + header(server::kMaxFrameSize + 10);
    parser.feed(data.data(), data.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "ok");
    CHECK(parser.next(payload) == FrameParser::Status::TooLarge);
}

TEST_CASE("frame parser: reset recovers after failure") {
    FrameParser parser;
    const std::string over = header(server::kMaxFrameSize + 1);
    parser.feed(over.data(), over.size());

    std::string payload;
    CHECK(parser.next(payload) == FrameParser::Status::TooLarge);

    parser.reset();
    const std::string frame = server::encodeFrame("again");
    parser.feed(frame.data(), frame.size());
    CHECK(parser.next(payload) == FrameParser::Status::Frame);
    CHECK(payload == "again");
}
