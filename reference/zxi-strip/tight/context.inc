#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <cmath>
#include <cstring>
#include <numeric>
#include <vector>

// prior conditional predictor and updated chroma innovation classifier.
// ZXI_STRIP keeps these causal neighborhoods in both the writer and reader.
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

using System = double[kFeatures][kFeatures + 1];

Weights solve(System& system) {
    for (int a = 0; a < kFeatures; ++a)
        system[a][a] += 1;
    for (int a = 0; a < kFeatures; ++a) {
        for (int b = a + 1; b < kFeatures; ++b) {
            const double ratio = system[b][a] / system[a][a];
            for (int c = a + 1; c <= kFeatures; ++c)
                system[b][c] -= ratio * system[a][c];
        }
    }
    Weights weights{};
    double values[kFeatures]{};
    for (int a = kFeatures - 1; a >= 0; --a) {
        double target = system[a][kFeatures];
        for (int b = a + 1; b < kFeatures; ++b)
            target -= values[b] * system[a][b];
        values[a] = std::clamp(target / system[a][a], -2.0, 2.0);
        weights[a] = int16_t(std::lround(values[a] * 128));
    }
    return weights;
}

RegimeWeights estimate(const Neighborhood& positions, int height) {
    System systems[kRegimes]{};
    const size_t count = size_t(height) * positions.width;
    const size_t step = (count + 8191) / 8192;
    for (size_t i = 0; i < count; i += step) {
        int model, regime;
        Feature f = positions.at(int(i / positions.width), int(i % positions.width), model, regime);
        double weight = 1.0 / (1 + (model / (kCoarse * kGuide)));
        auto& system = systems[regime];
        for (int a = 0; a < kFeatures; ++a) {
            for (int b = 0; b < kFeatures; ++b)
                system[a][b] += weight * f[a] * f[b];
            system[a][kFeatures] += weight * f[a] * positions.detail[i];
        }
    }
    RegimeWeights weights{};
    for (int i = 0; i < kRegimes; ++i)
        weights[i] = solve(systems[i]);
    return weights;
}

int prediction(const Feature& features, const Weights& weights) {
#if defined(ZXI_STRIP_AVX512_DOT)
    const __m512i x=_mm512_maskz_loadu_epi32(0x1ff,features.data());
    const __m512i w=_mm512_cvtepi16_epi32(_mm256_loadu_si256(reinterpret_cast<const __m256i*>(weights.data())));
    const int value=64+_mm512_reduce_add_epi32(_mm512_mullo_epi32(x,w));
#elif defined(ZXI_STRIP_AVX2_DOT)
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

unsigned fold(int value) {
    return value >= 0 ? 2 * value : -2 * value - 1;
}

int unfold(unsigned value) {
    return value & 1 ? -int(value / 2) - 1 : int(value / 2);
}

unsigned head(unsigned value) {
    if (value < 64)
        return value;
    const unsigned width = std::bit_width(value);
    return 64 + 4 * (width - 7) + ((value >> (width - 3)) & 3);
}

unsigned extra_bits(unsigned symbol) {
    return symbol < 64 ? 0 : (symbol - 64) / 4 + 4;
}

struct Symbol {
    uint16_t frequency{}, start{};
};
using Frequencies = std::array<Symbol, kSymbols>;

Frequencies normalize(const Counts& counts) {
    Frequencies symbols{};
    const uint64_t count = std::accumulate(counts.begin(), counts.end(), uint64_t(0));
    if (!count)
        return symbols;
    std::vector<int> live;
    for (int i = 0; i < kSymbols; ++i)
        if (counts[i])
            live.push_back(i);
    const uint32_t share = kTotal - uint32_t(live.size());
    std::array<uint64_t, kSymbols> fraction{};
    uint32_t sum = 0;
    for (int i : live) {
        const uint64_t scaled = uint64_t(counts[i]) * share;
        const auto frequency = uint16_t(1 + scaled / count);
        fraction[i] = scaled % count;
        symbols[i].frequency = frequency;
        sum += frequency;
    }
    std::stable_sort(live.begin(), live.end(), [&](int a, int b) {return fraction[a] > fraction[b];});
    for (uint32_t i = 0; i < kTotal - sum; ++i)
        ++symbols[live[i]].frequency;
    unsigned start = 0;
    for (auto& entry : symbols) {
        entry.start = uint16_t(start);
        start += entry.frequency;
    }
    return symbols;
}

void append(std::vector<uint8_t>& bytes, uint32_t value, unsigned count) {
    for (unsigned i = 0; i < count; ++i)
        bytes.push_back(uint8_t(value >> (8 * i)));
}

uint32_t read(const uint8_t*& cursor, const uint8_t* end, unsigned count) {
    if (end - cursor < count)
        throw std::runtime_error("truncated band");
    uint32_t value = 0;
    for (unsigned i = 0; i < count; ++i)
        value |= uint32_t(*cursor++) << (8 * i);
    return value;
}

void put(uint32_t& state, std::vector<uint8_t>& bytes, unsigned shift, unsigned start, unsigned freq) {
    const uint32_t limit = ((kLower >> shift) << 8) * freq;
    while (state >= limit) {
        bytes.push_back(uint8_t(state));
        state >>= 8;
    }
    state = ((state / freq) << shift) + state % freq + start;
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

std::vector<uint8_t> encode(const Neighborhood& positions, int height) {
    const size_t size = size_t(height) * positions.width;
    const auto weights = [&] {
        zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::fit);
        return estimate(positions, height);
    }();
    std::array<Counts, kModels> counts{};
    struct Event {uint16_t value, model;};
    std::vector<Event> events(size);
    ErrorContext errors(positions.width);
    {
    zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::events);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < positions.width; ++x) {
            const size_t i = size_t(y) * positions.width + x;
            int model, regime;
            const auto f = positions.at(y, x, model, regime);
            const int residual = positions.detail[i] - prediction(f, weights[regime]);
            model = errors.select(model, x, y);
            errors.record(x, y, residual);
            const unsigned value = fold(residual);
            const unsigned symbol = head(value);
            if (symbol >= kSymbols || value > 65535)
                throw 2;
            ++counts[model][symbol];
            events[i] = {uint16_t(value), uint16_t(model)};
        }
    }
    }

    std::vector<uint8_t> header;
    for (const auto& regime : weights)
        for(int k=0;k<kFeatures;++k)
            append(header, uint16_t(regime[k]), 2);
    std::array<Frequencies, kModels> models{};
    std::vector<std::array<uint32_t,kSymbols>> reciprocals(kModels);
    {
    zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::encode_tables);
    for (int i = 0; i < kModels; ++i) {
        models[i] = normalize(counts[i]);
        const auto& symbols = models[i];
        append(header, uint32_t(std::count_if(symbols.begin(), symbols.end(),
                        [](Symbol s) {return s.frequency != 0;})), 1);
        unsigned prev=0;
        for (unsigned t = 0; t < kSymbols; ++t) {
            if (!symbols[t].frequency)
                continue;
            unsigned freq=symbols[t].frequency;
            if(freq>1) reciprocals[i][t]=uint32_t(((uint64_t(1)<<32)+freq-1)/freq);
            // Frequent short gaps and unit frequencies share one byte.
            unsigned key=((t-prev)<<3) | std::min(freq-1,7u);
            if(key<255) append(header,key,1);
            else { append(header,255,1); append(header,t-prev,1); append(header,std::min(freq-1,7u),1); }
            if(freq>=8) {
                unsigned rest=freq-8;
                if(rest>=128) { append(header,(rest&127)|128,1); append(header,rest>>7,1); }
                else append(header,rest,1);
            }
            prev=t+1;
        }
    }
    }

    uint32_t state = kLower;
    std::vector<uint8_t> bytes;
    bytes.reserve(size);
    zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::entropy);
    for (size_t i = size; i;) {
        const Event e = events[--i];
        const unsigned symbol = head(e.value), extra = extra_bits(symbol);
        if (extra)
            put(state, bytes, extra, e.value & ((1u << extra) - 1), 1);
        const auto p = models[e.model][symbol];
        const uint32_t freq=p.frequency;
        const uint32_t limit=((kLower>>kBits)<<8)*freq;
        while(state>=limit) { bytes.push_back(uint8_t(state)); state>>=8; }
        uint32_t quotient=state;
        if(freq>1) {
            quotient=uint32_t((uint64_t(state)*reciprocals[e.model][symbol])>>32);
            quotient-=uint32_t(quotient*freq>state);
        }
        state=(quotient<<kBits)+(state-quotient*freq)+p.start;
    }
    append(header, state, 4);
    header.reserve(header.size()+bytes.size());
    header.insert(header.end(),bytes.rbegin(),bytes.rend());
    return header;
}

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
    zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::decode_tables);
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
    zxi_strip::tight::profile::Scope timer(zxi_strip::tight::profile::samples);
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


