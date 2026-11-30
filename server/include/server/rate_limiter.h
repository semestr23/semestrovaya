#pragma once

#include <chrono>

namespace server {

// Token bucket: up to `capacity` messages in a burst, refilled continuously.
class RateLimiter {
public:
    explicit RateLimiter(
        double capacity = 30.0, double refillPerSecond = 20.0,
        std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now());

    bool allow(std::chrono::steady_clock::time_point now);
    void reset(std::chrono::steady_clock::time_point now);

    double tokens() const { return tokens_; }

private:
    double capacity_;
    double refillPerSecond_;
    double tokens_;
    std::chrono::steady_clock::time_point last_;
};

}  // namespace server
