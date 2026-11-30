#include "server/connection.h"

#include <utility>

#include "server/protocol.h"

namespace server {

Connection::Connection(asio::ip::tcp::socket socket, std::uint64_t id, FrameHandler onFrame,
                       ProtocolErrorHandler onProtocolError, CloseHandler onClose)
    : socket_(std::move(socket)),
      id_(id),
      onFrame_(std::move(onFrame)),
      onProtocolError_(std::move(onProtocolError)),
      onClose_(std::move(onClose)),
      helloTimer_(socket_.get_executor()) {}

void Connection::start() {
    if (closed_) {
        return;
    }
    asio::error_code ec;
    socket_.set_option(asio::ip::tcp::no_delay(true), ec);
    doRead();
}

bool Connection::send(const std::string& payload) {
    if (closed_ || closing_) {
        return false;
    }
    const std::size_t frameSize = payload.size() + 4;
    if (queuedBytes_ + frameSize > kMaxWriteQueueBytes) {
        return false;
    }

    std::string frame = encodeFrame(payload);
    const bool idle = writeQueue_.empty();
    queuedBytes_ += frame.size();
    writeQueue_.push_back(std::move(frame));
    if (idle) {
        doWrite();
    }
    return true;
}

void Connection::closeAfterFlush() {
    if (closed_) {
        return;
    }
    closing_ = true;
    if (writeQueue_.empty()) {
        finishClose();
    }
}

void Connection::closeNow() {
    finishClose();
}

void Connection::armHelloTimer(std::chrono::seconds timeout, std::function<void()> onTimeout) {
    helloTimer_.expires_after(timeout);
    helloTimer_.async_wait([this, handler = std::move(onTimeout)](const asio::error_code& ec) {
        if (!ec && !closed_) {
            handler();
        }
    });
}

void Connection::cancelHelloTimer() {
    asio::error_code ec;
    helloTimer_.cancel(ec);
}

std::string Connection::remoteAddress() const {
    asio::error_code ec;
    const asio::ip::tcp::endpoint endpoint = socket_.remote_endpoint(ec);
    if (ec) {
        return "unknown";
    }
    return endpoint.address().to_string() + ":" + std::to_string(endpoint.port());
}

void Connection::doRead() {
    if (closed_ || closing_) {
        return;
    }
    auto self = shared_from_this();
    socket_.async_read_some(asio::buffer(readBuffer_), [self](const asio::error_code& ec,
                                                              std::size_t transferred) {
        if (ec) {
            self->finishClose();
            return;
        }
        self->handleRead(transferred);
    });
}

void Connection::handleRead(std::size_t transferred) {
    parser_.feed(readBuffer_.data(), transferred);

    std::string payload;
    for (;;) {
        const FrameParser::Status status = parser_.next(payload);
        if (status == FrameParser::Status::NeedMore) {
            break;
        }
        if (status == FrameParser::Status::TooLarge) {
            if (onProtocolError_) {
                onProtocolError_(shared_from_this(), "FRAME_TOO_LARGE");
            }
            return;
        }
        if (onFrame_) {
            onFrame_(shared_from_this(), std::move(payload));
        }
        if (closed_ || closing_) {
            return;
        }
    }

    doRead();
}

void Connection::doWrite() {
    if (closed_ || writeInProgress_ || writeQueue_.empty()) {
        return;
    }
    writeInProgress_ = true;
    const std::size_t frameSize = writeQueue_.front().size();
    auto self = shared_from_this();
    asio::async_write(socket_, asio::buffer(writeQueue_.front()),
                      [self, frameSize](const asio::error_code& ec, std::size_t) {
        self->writeInProgress_ = false;
        if (ec) {
            self->finishClose();
            return;
        }

        // finishClose() may have cleared the queue while this write was in flight.
        self->queuedBytes_ =
            self->queuedBytes_ >= frameSize ? self->queuedBytes_ - frameSize : 0;
        if (!self->writeQueue_.empty()) {
            self->writeQueue_.pop_front();
        }
        if (self->closed_) {
            return;
        }
        if (!self->writeQueue_.empty()) {
            self->doWrite();
        } else if (self->closing_) {
            self->finishClose();
        }
    });
}

void Connection::finishClose() {
    if (closed_) {
        return;
    }
    closed_ = true;
    closing_ = true;
    cancelHelloTimer();

    asio::error_code ec;
    socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
    socket_.close(ec);

    writeQueue_.clear();
    queuedBytes_ = 0;

    if (onClose_) {
        onClose_(shared_from_this());
    }
}

}  // namespace server
