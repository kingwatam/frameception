#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace frameception {

enum class GateDecision {
    prime,
    skip,
    pair,
};

// Samples compositor updates at a user-selected rate. This does not identify
// decoded video frames, and may miss or repeat them.
class FrameRateGate {
public:
    constexpr explicit FrameRateGate(int fps)
        : period_(fps > 0 ? (10'000'000LL + fps / 2) / fps : 0) {}

    constexpr GateDecision offer(std::int64_t timestamp_100ns) {
        if (period_ <= 0 || timestamp_100ns < 0) return GateDecision::skip;
        if (timestamp_100ns > (std::numeric_limits<std::int64_t>::max)() - period_) {
            reset();
            return GateDecision::skip;
        }
        if (!started_ || timestamp_100ns < last_seen_ ||
            timestamp_100ns - last_seen_ > period_ * 4) {
            started_ = true;
            last_seen_ = timestamp_100ns;
            next_due_ = timestamp_100ns + period_;
            return GateDecision::prime;
        }
        if (timestamp_100ns == last_seen_) return GateDecision::skip;
        last_seen_ = timestamp_100ns;
        if (timestamp_100ns < next_due_) return GateDecision::skip;
        auto remainder = (timestamp_100ns - next_due_) % period_;
        next_due_ = timestamp_100ns + period_ - remainder;
        return GateDecision::pair;
    }

    constexpr void reset() {
        started_ = false;
        last_seen_ = 0;
        next_due_ = 0;
    }

private:
    std::int64_t period_ = 0;
    std::int64_t last_seen_ = 0;
    std::int64_t next_due_ = 0;
    bool started_ = false;
};

namespace detail {
constexpr bool gate_self_test() {
    FrameRateGate fps24(24);
    if (fps24.offer(0) != GateDecision::prime) return false;
    if (fps24.offer(166'667) != GateDecision::skip) return false;
    if (fps24.offer(333'334) != GateDecision::skip) return false;
    if (fps24.offer(500'001) != GateDecision::pair) return false;
    if (fps24.offer(666'668) != GateDecision::skip) return false;
    if (fps24.offer(833'335) != GateDecision::pair) return false;

    FrameRateGate fps30(30);
    if (fps30.offer(0) != GateDecision::prime) return false;
    if (fps30.offer(166'667) != GateDecision::skip) return false;
    if (fps30.offer(333'334) != GateDecision::pair) return false;
    if (fps30.offer(333'334) != GateDecision::skip) return false;
    if (fps30.offer(2'000'000) != GateDecision::prime) return false;
    if (fps30.offer(1) != GateDecision::prime) return false;
    fps30.reset();
    return fps30.offer(2) == GateDecision::prime;
}
static_assert(gate_self_test(), "Frame rate gate regression");
}  // namespace detail

}  // namespace frameception
