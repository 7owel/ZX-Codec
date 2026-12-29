// SPDX-License-Identifier: Apache-2.0
#pragma once
// Pure compile-time whitelist RAW entropy decoder helpers for libzxdec (Apache-2.0).
// Excludes encoder histogram normalization, symbolizers, and legacy Rice mode 0 helpers.

#include "base.hpp"
#include <cmath>
#include <memory>

namespace rw {

struct BitReader {
    View source;
    size_t pos = 0;
    unsigned bit = 0;

    uint32_t get(unsigned n) {
        // Token::length is at most 12, hence at most three source bytes
        // including the partial first byte. Keep all tail loads bounded.
        const size_t left = source.size() - pos;
        uint32_t word = 0;
        if (left >= 4) {
            std::memcpy(&word, source.data() + pos, sizeof(word));
        } else {
            need(bit + n <= left * 8, "truncated residual bits");
            for (size_t j = 0; j < left; ++j)
                word |= uint32_t(source[pos + j]) << (8 * j);
        }
        const unsigned next = bit + n;
        const unsigned v = (word >> bit) & ((1u << n) - 1);
        pos += next >> 3;
        bit = next & 7;
        return v;
    }

    void end() {
        need(bit ? source.size() - pos == 1 && (source[pos] >> bit) == 0
                 : pos == source.size(), "trailing residual bits");
    }
};

inline int unfold(unsigned u) { return int(u >> 1) ^ -int(u & 1); }

constexpr int ALPHABET = 112, CONTEXTS = 108, SCALE = 12, TOTAL = 1 << SCALE;
constexpr uint32_t RANS_L = 1u << 23;

struct Token {
    static unsigned length(unsigned s) { return s < 16 ? 0 : 1 + (s - 16) / 8; }
    static unsigned base(unsigned s) { return s < 16 ? s : (8 + (s - 16) % 8) << length(s); }
};

struct Distribution {
    std::array<uint16_t, ALPHABET> freq{}, start{};

    int index() {
        int acc = 0;
        for (int s = 0; s < ALPHABET; s++) {
            start[s] = uint16_t(acc);
            acc += freq[s];
        }
        return acc;
    }
};

struct RansReader {
    std::array<Distribution, CONTEXTS> d;
    using Lookup = std::array<Byte, TOTAL>;
    std::unique_ptr<Lookup[]> lookup;
    std::array<int16_t, CONTEXTS> slot{};
    BitReader extra;
    Cursor stream;
    uint32_t states[4];
    size_t event = 0;

    explicit RansReader(View input) : extra{{}}, stream{input} {
        uint32_t bytes = stream.i(), packed = stream.i();
        need(bytes <= CONTEXTS * (1 + 3 * ALPHABET), "invalid rANS table size");
        auto tables = expand(stream.take(packed), bytes);
        Cursor m{tables};
        slot.fill(-1);
        lookup = std::make_unique_for_overwrite<Lookup[]>(CONTEXTS);
        unsigned available = 0;
        for (int c = 0; c < CONTEXTS; c++) {
            unsigned count = m.b();
            if (!count) continue;
            for (unsigned j = 0; j < count; j++) {
                unsigned sym = m.b(), freq = m.h();
                need(sym < ALPHABET && freq && d[c].freq[sym] == 0, "invalid rANS frequency");
                d[c].freq[sym] = uint16_t(freq);
            }
            need(d[c].index() == TOTAL, "rANS total mismatch");
            // Pooled contexts are carried as repeated tables in the old grammar.
            if (c && slot[c - 1] >= 0 && d[c - 1].freq == d[c].freq) {
                slot[c] = slot[c - 1];
                continue;
            }
            slot[c] = int16_t(available++);
            auto& lut = lookup[slot[c]];
            for (int s = 0; s < ALPHABET; s++) {
                if (d[c].freq[s]) std::fill_n(lut.begin() + d[c].start[s], d[c].freq[s], Byte(s));
            }
        }
        m.end();
        auto n = stream.i();
        extra.source = stream.take(n);
        for (auto& x : states) {
            x = stream.i();
            need(x >= RANS_L, "invalid initial rANS state");
        }
    }

    unsigned value(unsigned c) {
        need(slot[c] >= 0, "missing rANS context");
        auto& x = states[(event++) & 3];
        unsigned at = x & (TOTAL - 1);
        unsigned s = lookup[slot[c]][at];
        x = d[c].freq[s] * (x >> SCALE) + at - d[c].start[s];
        // x >= RANS_L >> SCALE before refill. A second byte is
        // needed exactly when x < RANS_L / 256.
        if (stream.v.size() - stream.pos >= 2) {
            const auto* p = stream.v.data() + stream.pos;
            const unsigned one = x < RANS_L;
            const unsigned two = x < (RANS_L >> 8);
            stream.pos += one + two;
            const unsigned next = (x << 8) | p[0];
            x = two ? (next << 8) | p[1] : one ? next : x;
        } else {
            while (x < RANS_L) x = (x << 8) | stream.b();
        }
        if (s < 16) return s;
        return Token::base(s) + extra.get(Token::length(s));
    }

    void end() {
        extra.end();
        stream.end();
        for (auto x : states) need(x == RANS_L, "invalid final rANS state");
    }
};

} // namespace rw
