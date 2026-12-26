// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <array>
#include <cstddef>
#ifdef W272_PROFILE
#include <chrono>
#endif

namespace w271::tight::profile {

enum Phase {
    color, spatial,
    decode_tables, samples, count
};

inline constexpr std::array labels = {
    "color", "spatial",
    "decodeTables", "decodeSamples"
};

#ifdef W272_PROFILE
inline thread_local std::array<double, count> totals{};

class Scope {
    using Clock = std::chrono::steady_clock;
    Clock::time_point begin = Clock::now();
    Phase phase;

public:
    explicit Scope(Phase value) : phase(value) {}
    ~Scope() { totals[phase] += std::chrono::duration<double, std::milli>(Clock::now() - begin).count(); }
};
#else
struct Scope { explicit constexpr Scope(Phase) {} };
#endif

}
