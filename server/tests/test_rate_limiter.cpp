#include <doctest/doctest.h>

#include <chrono>

#include "server/rate_limiter.h"

using namespace server;
using Clock = std::chrono::steady_clock;

TEST_CASE("rate limiter: burst capacity is enforced") {
    const auto start = Clock::now();
    RateLimiter limiter(3.0, 1.0, start);

    CHECK(limiter.allow(start));
    CHECK(limiter.allow(start));
    CHECK(limiter.allow(start));
    CHECK_FALSE(limiter.allow(start));
}

TEST_CASE("rate limiter: tokens refill over time") {
    const auto start = Clock::now();
    RateLimiter limiter(2.0, 1.0, start);

    CHECK(limiter.allow(start));
    CHECK(limiter.allow(start));
    CHECK_FALSE(limiter.allow(start));
    CHECK_FALSE(limiter.allow(start + std::chrono::milliseconds(500)));
    CHECK(limiter.allow(start + std::chrono::seconds(1)));
    CHECK_FALSE(limiter.allow(start + std::chrono::seconds(1)));
}

TEST_CASE("rate limiter: refill is capped at capacity") {
    const auto start = Clock::now();
    RateLimiter limiter(2.0, 10.0, start);

    CHECK(limiter.allow(start + std::chrono::seconds(10)));
    CHECK(limiter.allow(start + std::chrono::seconds(10)));
    CHECK_FALSE(limiter.allow(start + std::chrono::seconds(10)));
    CHECK(limiter.tokens() == doctest::Approx(0.0));
}

TEST_CASE("rate limiter: reset restores the burst") {
    const auto start = Clock::now();
    RateLimiter limiter(1.0, 0.1, start);

    CHECK(limiter.allow(start));
    CHECK_FALSE(limiter.allow(start));

    limiter.reset(start);
    CHECK(limiter.allow(start));
}
