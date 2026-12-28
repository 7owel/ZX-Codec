// SPDX-License-Identifier: Apache-2.0
#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <numeric>
#include <vector>

// W256's conditional predictor and W257's chroma innovation classifier.
// W271 keeps these causal neighborhoods in both the writer and reader.
namespace MODEL_NAMESPACE {
constexpr int kFeatures = 9, kRegimes = 4;
constexpr int kLocal = 9, kCoarse = 4, kGuide = 3;
constexpr int kContextPlanes = kLocal * kCoarse * kGuide;
#ifdef ZX_CONTEXT_INNOVATION
constexpr int kModels = kContextPlanes * 3;
#else
constexpr int kModels = kContextPlanes;
#endif
constexpr int kSymbols = 108;
constexpr uint32_t kBits = 12, kTotal = 1u << kBits, kLower = 1u << 23;
using Feature = std::array<int, kFeatures>;
using Weights = std::array<int16_t, 16>;
using RegimeWeights = std::array<Weights, kRegimes>;
using Counts = std::array<uint32_t, kSymbols>;

struct Neighborhood {
    const int16_t *detail, *low, *guide, *other, *along, *across;
    int width, low_width, low_height, direction;
    // Replicate two columns once per row. Vertical row selection is shared by
    // all symbols in a row, including the fit pass and the decoder.
    std::vector<int16_t> padded;
    int stride;
    Neighborhood(const int16_t* d,const int16_t* l,const int16_t* g,const int16_t* o,
                 const int16_t* a,const int16_t* ac,int w,int lw,int lh,int dir)
        :detail(d),low(l),guide(g),other(o),along(a),across(ac),width(w),low_width(lw),
         low_height(lh),direction(dir),stride(lw+3) {
        if(lw==1 && lh==1) return;
        padded.resize(size_t(stride)*(lh+3));
        for(int y=-1;y<lh+2;++y) {
            auto* dst=padded.data()+size_t(y+1)*stride;
            auto* src=low+size_t(std::clamp(y,0,lh-1))*lw;
            dst[0]=src[0];
            std::copy_n(src,lw,dst+1);
            dst[lw+1]=dst[lw+2]=src[lw-1];
        }
    }

    Feature at(int y, int x, int& model, int& regime) const {
        const size_t i = size_t(y) * width + x;
        const int west = x ? detail[i - 1] : 0;
        const int north = y ? detail[i - width] : 0;
        const int northwest = x && y ? detail[i - width - 1] : 0;
        const int northeast = y && x + 1 < width ? detail[i - width + 1] : north;
        const int far_west = x > 1 ? detail[i - 2] : west;
        const int far_north = y > 1 ? detail[i - 2 * size_t(width)] : north;
        int anchor=low[0], right=anchor, down=anchor, curvature=0;
        if(!padded.empty()) {
            const auto* center=padded.data()+size_t(y+1)*stride+x+1;
            anchor=center[0]; right=center[1]; down=center[stride];
            if(direction==0) curvature=(anchor+right-center[-1]-center[2])>>2;
            else if(direction==1) curvature=(anchor+down-center[-stride]-center[2*stride])>>2;
            else curvature=(anchor+center[stride+1]-right-down)>>1;
        }
        const int luminance = guide ? guide[i] : 0;
        const int color = other ? other[i] : 0;
        const int along_detail = along ? along[i] : 0;
        const int across_detail = across ? across[i] : 0;
        const unsigned neighborhood = (std::abs(west) + std::abs(north) + std::abs(northwest) +
                                       std::abs(northeast) + std::abs(far_west) + std::abs(far_north) + 3) / 6;
        const unsigned horizontal = std::abs(anchor - right), vertical = std::abs(anchor - down);
        const unsigned slope = horizontal + vertical;
        const unsigned reference = std::abs(luminance) + std::abs(color) +
                                   std::abs(along_detail) + std::abs(across_detail);
        const int n = std::min(kLocal - 1, int(std::bit_width(neighborhood)));
        const int s = std::min(kCoarse - 1, int(std::bit_width(slope)) / 2);
        const int g = std::min(kGuide - 1, int(std::bit_width(reference)) / 2);
        model = (n * kCoarse + s) * kGuide + g;
        regime = (horizontal > vertical) + 2 * (west * north > 0);
        return {west, north, curvature, luminance, color, far_west, far_north,
                along_detail, across_detail};
    }
};

int prediction(const Feature& features, const Weights& weights) {
#if defined(W271_AVX512_DOT)
    const __m512i x=_mm512_maskz_loadu_epi32(0x1ff,features.data());
    const __m512i w=_mm512_cvtepi16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(weights.data())));
    const int value=64+_mm512_reduce_add_epi32(_mm512_mullo_epi32(x,w));
#elif defined(W271_AVX2_DOT)
    const __m256i x=_mm256_loadu_si256(reinterpret_cast<const __m256i*>(features.data()));
    const __m256i w=_mm256_cvtepi16_epi32(_mm_loadu_si128(reinterpret_cast<const __m128i*>(weights.data())));
    const __m256i products=_mm256_mullo_epi32(x,w);
    __m128i sum=_mm_add_epi32(_mm256_castsi256_si128(products),_mm256_extracti128_si256(products,1));
    sum=_mm_add_epi32(sum,_mm_srli_si128(sum,8));
    sum=_mm_add_epi32(sum,_mm_srli_si128(sum,4));
    const int value=64+features[8]*weights[8]+_mm_cvtsi128_si32(sum);
#else
    int value = 64;
    for (int i = 0; i < kFeatures; ++i)
        value += features[i] * weights[i];
#endif
    return std::clamp(value >> 7, -4095, 4095);
}

int unfold(unsigned value) {
    return value & 1 ? -int(value / 2) - 1 : int(value / 2);
}

unsigned extra_bits(unsigned symbol) {
    return symbol < 64 ? 0 : (symbol - 64) / 4 + 4;
}

struct Symbol {
    uint16_t frequency{}, start{};
};
using Frequencies = std::array<Symbol, kSymbols>;

uint32_t read(const uint8_t*& cursor, const uint8_t* end, unsigned count) {
    if (end - cursor < count)
        throw std::runtime_error("truncated band");
    uint32_t value = 0;
    for (unsigned i = 0; i < count; ++i)
        value |= uint32_t(*cursor++) << (8 * i);
    return value;
}

void refill(uint32_t& state, const uint8_t*& cursor, const uint8_t* end) {
    while (state < kLower)
        state = (state << 8) | read(cursor, end, 1);
}

// The default instance preserves the older static model. The extended instance
// sees only innovations from earlier positions in this band.
class ErrorContext {
#ifdef ZX_CONTEXT_INNOVATION
    int width;
    std::vector<uint16_t> rows;
public:
    explicit ErrorContext(int w) : width(w), rows(2 * size_t(w)) {}

    int select(int model, int x, int y) const {
        const auto* current = rows.data() + size_t(y & 1) * width;
        const auto* above = rows.data() + size_t((y + 1) & 1) * width;
        const unsigned w = x ? current[x - 1] : 0;
        const unsigned n = y ? above[x] : 0;
        const unsigned nw = y && x ? above[x - 1] : n;
        const unsigned ne = y && x + 1 < width ? above[x + 1] : n;
        const unsigned ww = x > 1 ? current[x - 2] : w;
        const unsigned nn = y > 1 ? current[x] : n;
        const unsigned amplitude = (w + ww + n + nw + ne + nn + 3) / 6;
        const int level = model / (kCoarse * kGuide);
        const unsigned reference = (1u << level) / 2 + 1;
        const int class_id = amplitude * 3 < reference * 2 ? 0 :
                             amplitude * 2 < reference * 3 ? 1 : 2;
        return 3 * model + class_id;
    }

    void record(int x, int y, int residual) {
        rows[size_t(y & 1) * width + x] = uint16_t(std::abs(residual));
    }
#else
public:
    explicit ErrorContext(int) {}
    int select(int model, int, int) const { return model; }
    void record(int, int, int) {}
#endif
};

void decode(const Neighborhood& positions, int height, int16_t* output,
            const uint8_t* cursor, const uint8_t* end) {
    RegimeWeights weights{};
    for (auto& regime : weights)
        for(int k=0;k<kFeatures;++k) {
            regime[k]=int16_t(read(cursor,end,2));
            if(std::abs(int(regime[k]))>256) throw 4;
        }
    std::array<Frequencies, kModels> models{};
#ifdef ZX_PACKED_DECODE_INDEX
    static_assert(kBits == 12 && kSymbols <= 128);
    constexpr uint32_t valid = 1u << 31;
    constexpr unsigned tokenShift = 2 * kBits;
    std::vector<std::array<uint32_t, kTotal>> index(kModels);
#else
    std::vector<std::array<uint8_t, kTotal>> index(kModels);
#endif
    {
    [[maybe_unused]] w271::tight::profile::Scope timer(w271::tight::profile::decode_tables);
    for (int i = 0; i < kModels; ++i) {
        const unsigned used = read(cursor, end, 1);
        unsigned start = 0;
        unsigned prev=0;
        for (unsigned j = 0; j < used; ++j) {
            unsigned key=read(cursor,end,1);
            unsigned gap=key==255 ? read(cursor,end,1) : key>>3;
            unsigned small=key==255 ? read(cursor,end,1) : key&7;
            if(small>7) throw 4;
            const unsigned token=prev+gap;
            unsigned freq=1+small;
            if(small==7) {
                unsigned a=read(cursor,end,1);
                freq+=(a&127)+((a&128) ? read(cursor,end,1)<<7 : 0);
            }
            prev=token+1;
            if (token >= kSymbols || !freq || start + freq > kTotal || models[i][token].frequency)
                throw 4;
            models[i][token] = {uint16_t(freq), uint16_t(start)};
            auto first = index[i].begin() + start;
#ifdef ZX_PACKED_DECODE_INDEX
            const uint32_t packed = valid | (token << tokenShift) | ((freq - 1) << kBits);
            for (unsigned offset = 0; offset < freq; ++offset)
                first[offset] = packed | offset;
#else
            std::fill_n(first, freq, uint8_t(token));
#endif
            start += freq;
        }
        if (used && start != kTotal)
            throw 5;
    }
    }

    uint32_t state = read(cursor, end, 4);
    if (state < kLower)
        throw 6;
    ErrorContext errors(positions.width);
    [[maybe_unused]] w271::tight::profile::Scope timer(w271::tight::profile::samples);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < positions.width; ++x) {
            int model, regime;
            const auto f = positions.at(y, x, model, regime);
            model = errors.select(model, x, y);
            const unsigned slot = state & (kTotal - 1);
#ifdef ZX_PACKED_DECODE_INDEX
            const uint32_t packed = index[model][slot];
            if (!(packed & valid))
                throw 7;
            const unsigned token = ((packed & ~valid) >> tokenShift);
            const unsigned frequency = ((packed >> kBits) & (kTotal - 1)) + 1;
            state = (state >> kBits) * frequency + (packed & (kTotal - 1));
#else
            const unsigned token = index[model][slot];
            const auto p = models[model][token];
            if (!p.frequency)
                throw 7;
            state = (state >> kBits) * p.frequency + slot - p.start;
#endif
            refill(state, cursor, end);
            const unsigned extra = extra_bits(token);
            unsigned value = token;
            if (extra) {
                value = ((4 + ((token - 64) & 3)) << extra) | (state & ((1u << extra) - 1));
                state >>= extra;
                refill(state, cursor, end);
            }
            const int residual = unfold(value);
            errors.record(x, y, residual);
            const int decoded = prediction(f, weights[regime]) + residual;
            if (decoded < -32768 || decoded > 32767)
                throw 8;
            output[size_t(y) * positions.width + x] = int16_t(decoded);
        }
    }
    if (cursor != end || state != kLower)
        throw 9;
}
}

#include "context_lanes.inc"


