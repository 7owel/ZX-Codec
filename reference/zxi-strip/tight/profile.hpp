#pragma once

#include <array>
#include <cstddef>
#ifdef ZXI_STRIP_PROFILE
#include <chrono>
#endif

namespace zxi_strip::tight::profile {

enum Phase { color, spatial, storage, fit, events, encode_tables, entropy,
             decode_tables, samples, count };

inline constexpr std::array labels = {"color", "spatial", "bandAssembly", "fit", "events",
                                      "encodeTables", "encodeEntropy", "decodeTables", "decodeSamples"};

#ifdef ZXI_STRIP_PROFILE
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
