#include "server/rate_limiter.h"

#include <algorithm>

namespace server {

RateLimiter::RateLimiter(double capacity, double refillPerSecond,
                         std::chrono::steady_clock::time_point start)
    : capacity_(capacity), refillPerSecond_(refillPerSecond), tokens_(capacity), last_(start) {}

bool RateLimiter::allow(std::chrono::steady_clock::time_point now) {
    const double elapsed = std::chrono::duration<double>(now - last_).count();
    if (elapsed > 0.0) {
        tokens_ = std::min(capacity_, tokens_ + elapsed * refillPerSecond_);
        last_ = now;
    }

    if (tokens_ < 1.0) {
        return false;
    }
    tokens_ -= 1.0;
    return true;
}

void RateLimiter::reset(std::chrono::steady_clock::time_point now) {
    tokens_ = capacity_;
    last_ = now;
}

}  // namespace server
