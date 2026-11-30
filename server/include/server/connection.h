#pragma once

#include <asio.hpp>

#include <array>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <string>

#include "server/frame_parser.h"
#include "server/rate_limiter.h"

namespace server {

constexpr std::size_t kMaxWriteQueueBytes = 1024 * 1024;

class Connection : public std::enable_shared_from_this<Connection> {
public:
    using FrameHandler = std::function<void(const std::shared_ptr<Connection>&, std::string)>;
    using ProtocolErrorHandler = std::function<void(const std::shared_ptr<Connection>&, const std::string&)>;
    using CloseHandler = std::function<void(const std::shared_ptr<Connection>&)>;

    Connection(asio::ip::tcp::socket socket, std::uint64_t id, FrameHandler onFrame,
               ProtocolErrorHandler onProtocolError, CloseHandler onClose);

    void start();
    bool send(const std::string& payload);
    void closeAfterFlush();
    void closeNow();

    void armHelloTimer(std::chrono::seconds timeout, std::function<void()> onTimeout);
    void cancelHelloTimer();

    std::uint64_t id() const { return id_; }
    std::string remoteAddress() const;
    bool isClosed() const { return closed_; }
    std::size_t queuedBytes() const { return queuedBytes_; }
    bool allowMessage() { return rateLimiter_.allow(std::chrono::steady_clock::now()); }

private:
    void doRead();
    void handleRead(std::size_t transferred);
    void doWrite();
    void finishClose();

    asio::ip::tcp::socket socket_;
    std::uint64_t id_;
    FrameHandler onFrame_;
    ProtocolErrorHandler onProtocolError_;
    CloseHandler onClose_;

    FrameParser parser_;
    RateLimiter rateLimiter_;
    std::array<char, 8192> readBuffer_{};
    std::deque<std::string> writeQueue_;
    std::size_t queuedBytes_ = 0;

    asio::steady_timer helloTimer_;
    bool closed_ = false;
    bool closing_ = false;
    bool writeInProgress_ = false;
};

}  // namespace server
