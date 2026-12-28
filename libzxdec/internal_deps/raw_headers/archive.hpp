// SPDX-License-Identifier: Apache-2.0
#pragma once
// Pure compile-time whitelist RAW strip dispatcher for libzxdec (Apache-2.0).
// Physically excludes legacy modes 0 (Rice), 9 (Group), and 12 (PatchedGroup).

#include "profile.hpp"
#include "public_profile.hpp"
#include "zxdec_internal.hpp"
#include "lifting.hpp"
#include "predict.hpp"
#include "metadata.hpp"
#include "direct.hpp"
#include "lanes.hpp"
#include <optional>

namespace rw {
constexpr unsigned STRIPE = 32, HEADER = 80;
enum Method : Byte {
    Rice = 0,
    Independent = 1,
    Guided = 2,
    IndependentContext = 3,
    GuidedContext = 4,
    SplitZstd = 5,
    Absolute = 6,
    LocalFit = 7,
    TwoGreen = 8,
    Group = 9,
    NoiseFit = 10,
    Lifted = 11,
    PatchedGroup = 12,
    TileLanes = 13
};

struct Header {
    uint16_t version = 3;
    Shape shape{};
    Byte bits = 0, preset = 0;
    uint16_t strip = 0;
    uint32_t count = 0, mapSize = 0, white = 0, black = 0, flags = 0;
    uint64_t metaSize = 0, metaRaw = 0, payload = 0, original = 0;

    static Header parse(View b) {
        Cursor c{b};
        auto magic = c.take(4);
        auto version = c.h();
        need(std::memcmp(magic.data(), "ZXRW", 4) == 0 && version >= 1 && version <= 3 && c.h() == HEADER,
             "unsupported ZXRW version");
        Header h;
        h.version = version;
        h.shape.w = c.i();
        h.shape.h = c.i();
        h.shape.ch = c.b();
        h.bits = c.b();
        const auto bayer = c.b();
        need(h.bits >= 1 && h.bits <= 16 && bayer <= 1, "invalid sensor sample layout");
        h.shape.bayer = bayer != 0;
        h.preset = c.b();
        for (auto& v : h.shape.cfa) v = c.b();
        h.strip = c.h();
        h.shape.black = c.h();
        h.count = c.i();
        h.mapSize = c.i();
        h.metaSize = c.q();
        h.metaRaw = c.q();
        h.payload = c.q();
        h.original = c.q();
        h.black = c.i();
        h.white = c.i();
        h.flags = c.i();
        c.end();
        sample_count(h.shape.w, h.shape.h, h.shape.ch);
        need((h.strip == STRIPE || h.strip == 64) && h.count == ceildiv(h.shape.h, h.strip) &&
             h.mapSize <= 80 + 4 * (7 + 131072) && h.original <= UINT32_MAX &&
             h.metaRaw <= h.original + 8 + 8ull * (h.original / 9 + 1) && h.flags <= 2 && h.preset <= 1,
             "inconsistent ZXRW header");
        need(!h.shape.bayer || h.shape.ch == 1, "invalid CFA plane count");
        if (version == 3) need(!h.original && !h.metaRaw && !h.metaSize && !h.flags, "invalid v3 reserved fields");
        if (h.shape.bayer) {
            auto cfa = h.shape.cfa;
            std::sort(cfa.begin(), cfa.end());
            need(cfa == std::array<Byte, 4>{0, 1, 1, 2} && ((h.shape.cfa[0] == 1) == (h.shape.cfa[3] == 1)),
                 "invalid Bayer pattern");
        }
        return h;
    }
};

inline Maps readmaps(View bytes) {
    Cursor c{bytes};
    Maps m;
    for (auto& a : m) {
        a.base = c.h();
        a.shift = c.b();
        auto n = c.i();
        need(n <= 65536 && a.shift <= 15, "invalid ADC table");
        a.values.resize(n);
        int last = -1;
        for (auto& v : a.values) {
            v = c.h();
            need(v > last, "unordered ADC table");
            last = v;
        }
    }
    c.end();
    return m;
}

inline Shape band(const Header& h, size_t i) {
    auto s = h.shape;
    s.h = std::min<uint32_t>(h.strip, h.shape.h - uint32_t(i) * h.strip);
    return s;
}

inline void check_strip_mode(const Header& h, unsigned mode) {
    if (zxdec_profile::raw_mode_excluded(mode))
        throw zxdec_internal::StatusError(ZXDEC_ERR_UNSUPPORTED, zxdec_profile::raw_mode_error);
    need(zxdec_profile::raw_mode_read_allowed(h.version, mode), "unknown strip codec for version");
    need(mode < Absolute || h.shape.bayer, "strip codec requires Bayer");
    need(mode != TileLanes || lane_shape(h.shape), "unsupported eight-tile layout");
}

inline Words unpacket(const Header& h, size_t index, View b) {
    need(!b.empty(), "empty strip");
    const unsigned mode = b[0];
    check_strip_mode(h, mode);
    const auto s = band(h, index);
    b = b.subspan(1);
    if (mode == TileLanes) return lane_read(s, b);
    if (mode == Lifted) return lift_read(s, b);
    if (mode == NoiseFit) return local_read(s, b, false, true);
    if (mode == SplitZstd) return z_read(s, b);
    if (mode == Absolute) return direct_read(s, b);
    if (mode == LocalFit || mode == TwoGreen) return local_read(s, b, mode == TwoGreen);
    need(mode >= Independent && mode <= GuidedContext, "unknown strip codec");
    return compact_read(s, b, mode == Guided || mode == GuidedContext, mode >= IndependentContext);
}

} // namespace rw
