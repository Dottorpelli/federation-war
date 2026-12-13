#pragma once

#include <cstdint>
#include <limits>

namespace fw031::comm_support {

inline constexpr int airstrike_bonus = 2;
inline constexpr int medevac_bonus = 2;

// The caller supplies the currently deployed, living commander eligibility.
// A count of devices is deliberately absent: duplicate equipment cannot stack.
constexpr int bonus_for(int authored_allowance, int comm_level,
                        int bonus) noexcept {
    return authored_allowance>0&&(comm_level==1||comm_level==2)?bonus*comm_level:0;
}

constexpr int nonnegative_count(std::int64_t count) noexcept {
    return count <= 0 ? 0
           : count >= (std::numeric_limits<int>::max)()
               ? (std::numeric_limits<int>::max)()
               : static_cast<int>(count);
}

// Do not write the effective limit into the native mission table. The original
// used-call counter stays monotonic across equipment/selection changes.
constexpr int airstrike_limit(int authored_allowance,
                              int comm_level) noexcept {
    return nonnegative_count(static_cast<std::int64_t>(authored_allowance) +
        bonus_for(authored_allowance, comm_level, airstrike_bonus));
}

constexpr int airstrike_remaining(int authored_allowance, int used,
                                  int comm_level) noexcept {
    if (used < 0) return 0; // A malformed counter must not create free calls.
    return nonnegative_count(static_cast<std::int64_t>(
        airstrike_limit(authored_allowance, comm_level)) - used);
}

// The native Medevac balance already contains authored calls, medal additions,
// later +3 mission events, and every consumed call. Spend bonus calls against
// that SAME signed balance (down to -2 for Mk I, -4 for Mk II), then add the conditional allowance only
// when querying availability. Removing/re-equipping COMM cannot refill it.
// Authored zero prevents a COMM bonus even if a native medal/event added calls.
constexpr int medevac_remaining(int authored_allowance, int native_balance,
                                int comm_level) noexcept {
    return nonnegative_count(static_cast<std::int64_t>(native_balance) +
        bonus_for(authored_allowance, comm_level, medevac_bonus));
}

constexpr bool try_consume_medevac(int authored_allowance, int& native_balance,
                                   int comm_level) noexcept {
    if (medevac_remaining(authored_allowance, native_balance,
                          comm_level) <= 0) return false;
    // The test above proves balance >= -3; this cannot underflow an int.
    --native_balance;
    return true;
}

} // namespace fw031::comm_support
