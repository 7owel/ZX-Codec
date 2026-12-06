// Sixteen independently causal column ranges share the same fit and tables.
// Each range owns one rANS state and the byte range that refills that state.
#include <memory>

namespace MODEL_NAMESPACE {

constexpr int kLanes = 16;
using V = Words;

struct Columns {
    int steps;
    std::array<int, kLanes> starts{}, widths{};

    explicit Columns(int width) : steps((width + kLanes - 1) / kLanes) {
        const int base = width / kLanes, remainder = width % kLanes;
        for (int lane = 0; lane < kLanes; ++lane) {
            starts[lane] = base * lane + std::min(lane, remainder);
            widths[lane] = base + (lane < remainder);
        }
    }
};

#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
void transpose8(const std::array<const int16_t*,8>& input, const std::array<int16_t*,8>& output) {
    __m128i rows[8], pairs[8], quartets[8];
    for (int i = 0; i < 8; ++i) rows[i] = _mm_loadu_si128(reinterpret_cast<const __m128i*>(input[i]));
    for (int i = 0; i < 8; i += 2) {
        pairs[i] = _mm_unpacklo_epi16(rows[i], rows[i+1]);
        pairs[i+1] = _mm_unpackhi_epi16(rows[i], rows[i+1]);
    }
    for (int i = 0; i < 8; i += 4) {
        quartets[i] = _mm_unpacklo_epi32(pairs[i], pairs[i+2]);
        quartets[i+1] = _mm_unpackhi_epi32(pairs[i], pairs[i+2]);
        quartets[i+2] = _mm_unpacklo_epi32(pairs[i+1], pairs[i+3]);
        quartets[i+3] = _mm_unpackhi_epi32(pairs[i+1], pairs[i+3]);
    }
    for (int i = 0; i < 4; ++i) {
        _mm_storeu_si128(reinterpret_cast<__m128i*>(output[2*i]), _mm_unpacklo_epi64(quartets[i], quartets[i+4]));
        _mm_storeu_si128(reinterpret_cast<__m128i*>(output[2*i+1]), _mm_unpackhi_epi64(quartets[i], quartets[i+4]));
    }
}
#endif

void pack_row(const int16_t* source, int16_t* packed, const Columns& shape, int group,
              int source_width, bool padded) {
    int x = 0;
#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
    std::array<const int16_t*,8> input;
    std::array<int16_t*,8> output;
    for (; x + 8 <= shape.widths.back(); x += 8) {
        for (int lane = 0; lane < V::width; lane += 8) {
            for (int i = 0; i < 8; ++i) {
                input[i] = source + shape.starts[group+lane+i] + x;
                output[i] = packed + (x+i) * V::width + lane;
            }
            transpose8(input, output);
        }
    }
#endif
    if (padded) {
        for (int lane = 0; lane < V::width; ++lane) packed[lane-V::width] = source[shape.starts[group+lane]-1];
    }
    const int end = shape.steps + (padded ? 2 : 0);
    for (; x < end; ++x) {
        for (int lane = 0; lane < V::width; ++lane) {
            const int column = group + lane;
            const int i = shape.starts[column] + x;
            packed[x*V::width+lane] = padded ? source[std::min(i,source_width+1)] :
                                                x < shape.widths[column] ? source[i] : 0;
        }
    }
}

void unpack_row(const int16_t* packed, int16_t* output, const Columns& shape, int group) {
    int x = 0;
#if defined(ZXI_STRIP_AVX512_DOT) || defined(ZXI_STRIP_AVX2_DOT)
    std::array<const int16_t*,8> input;
    std::array<int16_t*,8> destination;
    for (; x + 8 <= shape.widths.back(); x += 8) {
        for (int lane = 0; lane < V::width; lane += 8) {
            for (int i = 0; i < 8; ++i) {
                input[i] = packed + (x+i) * V::width + lane;
                destination[i] = output + shape.starts[group+lane+i] + x;
            }
            transpose8(input, destination);
        }
    }
#endif
    for (int lane = 0; lane < V::width; ++lane) {
        const int column = group+lane;
        auto* start = output + shape.starts[column];
        for (int i = x; i < shape.widths[column]; ++i) start[i] = packed[i*V::width+lane];
    }
}

struct CausalRows {
    int stride;
    std::vector<int16_t> detail, innovations;

    explicit CausalRows(int steps) : stride((steps + 1) * V::width), detail(3 * stride),
#ifdef ZX_CONTEXT_INNOVATION
                                    innovations(3 * stride) {}
#else
                                    innovations() {}
#endif

    int offset(int y) const { return (y + 3) % 3 * stride; }
};

class VectorPredictor {
    std::array<std::array<int,kLanes>,5> coefficients{};

    ZXI_STRIP_HOT static int pair_weights(int16_t a, int16_t b) {
        return static_cast<int>((uint32_t(uint16_t(b)) << 16) | uint16_t(a));
    }

    ZXI_STRIP_HOT V coefficient(int feature, V regime) const {
        return V::pick(coefficients[feature].data(),regime);
    }

public:
    explicit VectorPredictor(const RegimeWeights& weights) {
        for (int regime = 0; regime < kRegimes; ++regime) {
            const auto& w = weights[regime];
            coefficients[0][regime] = pair_weights(w[0],w[1]);
            coefficients[1][regime] = pair_weights(w[5],w[6]);
            coefficients[2][regime] = pair_weights(w[7],w[8]);
            coefficients[3][regime] = pair_weights(w[3],w[4]);
            coefficients[4][regime] = w[2];
        }
    }

    ZXI_STRIP_HOT V predict(V west,V north,V far_west,V far_north,V curvature,
                       V along,V across,V guide,V other,V regime) const {
        auto result = V::splat(64) + V::dot_pair(west,north,coefficient(0,regime))
            + V::dot_pair(far_west,far_north,coefficient(1,regime))
            + V::dot_pair(along,across,coefficient(2,regime)) + curvature * coefficient(4,regime);
#ifdef ZX_CONTEXT_INNOVATION
        result = result + V::dot_pair(guide,other,coefficient(3,regime));
#endif
        return (result >> 7).max(V::splat(-4095)).min(V::splat(4095));
    }
};

ZXI_STRIP_HOT V avg6(V sum) {
    // Above 1536 both context classifiers already saturate. On [0,1536]
    // 10923/65536 implements floor(n/6) with a single exact multiply/shift.
    return (sum.min(V::splat(1536)) * V::splat(10923)) >> 16;
}

class KnownRows {
    const Neighborhood& band;
    const Columns& columns;
    const int lane_group;
    const std::array<const int16_t*,5> planes;
    std::array<std::vector<int16_t>,5> signals;
    std::array<std::vector<int16_t>,4> low;
    std::array<int,4> low_tags{-3,-3,-3,-3};
    int row = 0;

    ZXI_STRIP_HOT V coarse(int x, int dx, int dy) const {
        return V::from_i16(low[(row+dy+1)&3].data() + (x+dx+1)*V::width);
    }

public:
    KnownRows(const Neighborhood& source, const Columns& shape, int group, bool encoding)
        : band(source), columns(shape), lane_group(group),
          planes{source.guide, source.other, source.along, source.across, encoding ? source.detail : nullptr} {
        for (size_t i = 0; i < planes.size(); ++i) {
            if (planes[i]) signals[i].resize(columns.steps * V::width);
        }
        if (!band.padded.empty()) {
            for (auto& line : low) line.resize((columns.steps+3)*V::width);
        }
    }

    void prepare(int y) {
        row = y;
        for (size_t i = 0; i < planes.size(); ++i) {
            if (planes[i]) pack_row(planes[i] + size_t(y) * band.width, signals[i].data(),
                                    columns, lane_group, band.width, false);
        }
        if (low[0].empty()) return;
        const int first = y - (band.direction == 1), last = y + 1 + (band.direction == 1);
        for (int from = first; from <= last; ++from) {
            const int slot = (from+1)&3;
            if (low_tags[slot] == from) continue;
            const auto* start = band.padded.data() + size_t(from+1)*band.stride + 1;
            pack_row(start,low[slot].data()+V::width,columns,lane_group,band.low_width,true);
            low_tags[slot] = from;
        }
    }

    ZXI_STRIP_HOT V signal(size_t plane, int x) const {
        return signals[plane].empty() ? V::splat(0) : V::from_i16(signals[plane].data() + x*V::width);
    }

    ZXI_STRIP_HOT std::pair<V,V> model_and_prediction(int x, V west, V far_west, V north, V northwest,
                                        V northeast, V far_north, const VectorPredictor& predictor
#ifdef ZX_CONTEXT_INNOVATION
                                        , V innovation_sum
#endif
                                        ) const {
        const auto zero = V::splat(0);
        auto curvature = zero, horizontal = zero, vertical = zero;
        if (!low[0].empty()) {
            const auto anchor = coarse(x,0,0), right = coarse(x,1,0), down = coarse(x,0,1);
            horizontal = (anchor - right).abs();
            vertical = (anchor - down).abs();
            switch (band.direction) {
                case 0: curvature = (anchor + right - coarse(x,-1,0) - coarse(x,2,0)) >> 2; break;
                case 1: curvature = (anchor + down - coarse(x,0,-1) - coarse(x,0,2)) >> 2; break;
                default: curvature = (anchor + coarse(x,1,1) - right - down) >> 1; break;
            }
        }
#ifdef ZX_CONTEXT_INNOVATION
        const auto a = signal(0,x), b = signal(1,x);
#else
        // Coarse and luma bands do not receive the fine chroma references.
        const auto a = zero, b = zero;
#endif
        const auto c = signal(2,x), d = signal(3,x);
        const auto n = avg6(west.abs() + far_west.abs() + north.abs() + northwest.abs() + northeast.abs() + far_north.abs()
                            + V::splat(3)).bit_width().min(V::splat(kLocal - 1));
        const auto s = ((horizontal + vertical).bit_width() >> 1).min(V::splat(kCoarse - 1));
        const auto g = ((a.abs() + b.abs() + c.abs() + d.abs()).bit_width() >> 1).min(V::splat(kGuide - 1));
        auto model = (n * V::splat(kCoarse) + s) * V::splat(kGuide) + g;
#ifdef ZX_CONTEXT_INNOVATION
        const auto error = avg6(innovation_sum + V::splat(3));
        const auto reference = (V::splat(1).shl(n) >> 1) + V::splat(1);
        const auto kind = V::choose(error * V::splat(3) < reference * V::splat(2), zero,
                                    V::choose(error * V::splat(2) < reference * V::splat(3), V::splat(1), V::splat(2)));
        model = model * V::splat(3) + kind;
#endif
        const auto regime = V::choose(vertical < horizontal, V::splat(1), zero)
                          + V::choose(zero < west * north, V::splat(2), zero);
        return {model,predictor.predict(west,north,far_west,far_north,curvature,c,d,a,b,regime)};
    }
};

template<bool Encoding, class Process, class EndRow>
void traverse(const Neighborhood& band, int height, const Columns& columns, const RegimeWeights& weights,
              int first_lane, const Process& process, const EndRow& end_row) {
    CausalRows rows(columns.steps);
    const auto lengths = V::load(columns.widths.data() + first_lane);
    const VectorPredictor predictor(weights);
    const auto zero = V::splat(0);
    KnownRows known(band,columns,first_lane,Encoding);
    for (int y = 0; y < height; ++y) {
        known.prepare(y);
        auto* current = rows.detail.data() + rows.offset(y);
        const auto* above = rows.detail.data() + rows.offset(y - 1);
        const auto* far_above = y > 1 ? rows.detail.data() + rows.offset(y - 2) : above;
        auto west = zero, far_west = zero;
#ifdef ZX_CONTEXT_INNOVATION
        auto* error_row = rows.innovations.data() + rows.offset(y);
        const auto* error_above = rows.innovations.data() + rows.offset(y - 1);
        const auto* error_far = y > 1 ? rows.innovations.data() + rows.offset(y - 2) : error_above;
        auto error_west = zero, error_older = zero;
#endif
        for (int x = 0; x < columns.steps; ++x) {
            const auto active = V::splat(x) < lengths;
            if (!V::any(active)) break;
            const auto right_exists = V::splat(x + 1) < lengths;
            const int offset = x * V::width;
            const auto north = V::from_i16(above + offset);
            const auto northwest = x ? V::from_i16(above + offset - V::width) : zero;
            const auto northeast = V::choose(right_exists, V::from_i16(above + offset + V::width), north);
            const auto far_north = V::from_i16(far_above + offset);
#ifdef ZX_CONTEXT_INNOVATION
            const auto error_north = V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset));
            const auto error_nw = x ? V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset - V::width)) : error_north;
            const auto error_ne = V::choose(right_exists,
                V::from_u16(reinterpret_cast<const uint16_t*>(error_above + offset + V::width)), error_north);
            const auto error_nn = V::from_u16(reinterpret_cast<const uint16_t*>(error_far + offset));
            const auto innovation_sum = error_west + error_older + error_north + error_nw + error_ne + error_nn;
#endif
            const auto [model, predicted] = known.model_and_prediction(x, west, far_west, north, northwest,
                                                                       northeast, far_north, predictor
#ifdef ZX_CONTEXT_INNOVATION
                                                                       , innovation_sum
#endif
                                                                       );
            const auto residual = process(known, y, x, active, model, predicted);
            const auto value = predicted + residual;
            if (V::any(V::both(active, V::either(value < V::splat(-32768), V::splat(32767) < value)))) {
                throw 8;
            }
            value.to_i16(current + offset);
            far_west = x ? west : value;
            west = value;
#ifdef ZX_CONTEXT_INNOVATION
            const auto error = residual.abs();
            error.to_i16(error_row + offset);
            error_older = x ? error_west : error;
            error_west = error;
#endif
        }
        end_row(y, current);
    }
}

RegimeWeights read_weights(const uint8_t*& cursor, const uint8_t* end) {
    RegimeWeights weights{};
    for (auto& row : weights) {
        for (int k = 0; k < kFeatures; ++k) {
            row[k] = static_cast<int16_t>(read(cursor, end, 2));
            if (std::abs(int(row[k])) > 256) throw 4;
        }
    }
    return weights;
}

void emit_models(const std::array<Frequencies, kModels>& models, std::vector<uint8_t>& header) {
    for (const auto& table : models) {
        append(header, static_cast<unsigned>(std::count_if(table.begin(), table.end(),
               [](Symbol symbol) { return symbol.frequency != 0; })), 1);
        unsigned previous = 0;
        for (unsigned token = 0; token < kSymbols; ++token) {
            const unsigned freq = table[token].frequency;
            if (!freq) continue;
            const unsigned small = std::min(freq - 1, 7u), gap = token - previous;
            const unsigned key = (gap << 3) | small;
            if (key < 255) append(header, key, 1);
            else {
                append(header, 255, 1);
                append(header, gap, 1);
                append(header, small, 1);
            }
            if (freq >= 8) {
                unsigned rest = freq - 8;
                if (rest >= 128) {
                    append(header, (rest & 127) | 128, 1);
                    append(header, rest >> 7, 1);
                } else append(header, rest, 1);
            }
            previous = token + 1;
        }
    }
}

const int32_t* read_lookup(const uint8_t*& cursor, const uint8_t* end) {
    // Only one band runs at a time on this worker. Reuse its decode table
    // and clear a row only when an active model becomes unused.
    static thread_local std::vector<int32_t> lookup(size_t(kModels) * kTotal);
    static thread_local std::array<bool,kModels> live{};
    for (int model = 0; model < kModels; ++model) {
        const unsigned used = read(cursor, end, 1);
        auto* values = lookup.data() + size_t(model)*kTotal;
        if (!used) {
            if (live[model]) std::fill_n(values,kTotal,0);
            live[model] = false;
            continue;
        }
        live[model] = true;
        unsigned start = 0, previous = 0;
        for (unsigned j = 0; j < used; ++j) {
            const unsigned key = read(cursor, end, 1);
            const unsigned gap = key == 255 ? read(cursor, end, 1) : key >> 3;
            const unsigned small = key == 255 ? read(cursor, end, 1) : key & 7;
            if (small > 7) throw 4;
            const unsigned token = previous + gap;
            unsigned freq = 1 + small;
            if (small == 7) {
                const auto a = read(cursor, end, 1);
                freq += (a & 127) + ((a & 128) ? read(cursor, end, 1) << 7 : 0);
            }
            if (token >= kSymbols || start + freq > kTotal) throw 4;
            const auto entry = int32_t(((token + 1) << 24) | ((freq - 1) << 12) | start);
            std::fill_n(values + start, freq, entry);
            start += freq;
            previous = token + 1;
        }
        if (start != kTotal) throw 5;
    }
    return lookup.data();
}

struct LaneEvent { uint16_t frequency_index, bypass; };

struct EncodeSymbol {
    uint32_t reciprocal, renorm_limit;
    uint16_t multiplier, bias;
    uint8_t shift;
};

EncodeSymbol encode_symbol(Symbol p) {
    const unsigned frequency = p.frequency;
    // The rANS encoder keeps state below 2^31. The rounded-up reciprocal
    // gives the exact quotient there when scaled by 2^(31 + ceil(log2(f))).
    const unsigned shift = std::bit_width(frequency - 1);
    const auto reciprocal = frequency == 1 ? UINT32_MAX : uint32_t(((uint64_t(1) << (31 + shift)) + frequency - 1) / frequency);
    return {reciprocal, ((kLower >> kBits) << 8) * frequency, static_cast<uint16_t>(kTotal - frequency),
            static_cast<uint16_t>(p.start + (frequency == 1 ? kTotal - 1 : 0)),
            static_cast<uint8_t>(frequency == 1 ? 0 : shift - 1)};
}

ZXI_STRIP_HOT uint32_t emit_renorm(uint32_t state, uint32_t limit, uint8_t*& front) {
    const uint32_t shifted = state >> 8;
    const unsigned count = unsigned(state >= limit) + unsigned(shifted >= limit);
    // Both stores are before the live stream. A two-byte guard permits them
    // even when the scratch buffer is filled by the end of a band.
    front[-1] = static_cast<uint8_t>(state);
    front[-2] = static_cast<uint8_t>(shifted);
    front -= count;
    return state >> (count * 8);
}

struct WriteHead { uint32_t state; uint8_t* front; };

ZXI_STRIP_HOT void encode_event(LaneEvent event, const EncodeSymbol* distributions, WriteHead& head) {
    auto state = head.state;
    const unsigned extra = extra_bits(event.frequency_index & 127);
    if (extra) {
        state = emit_renorm(state, (kLower >> extra) << 8, head.front);
        state = (state << extra) | (event.bypass & ((1u << extra) - 1));
    }
    const auto p = distributions[event.frequency_index];
    state = emit_renorm(state, p.renorm_limit, head.front);
    const auto quotient = uint32_t((uint64_t(state) * p.reciprocal) >> 32) >> p.shift;
    head.state = state + quotient * p.multiplier + p.bias;
}

std::vector<uint8_t> encode_lanes(const Neighborhood& band, int height) {
    using namespace zxi_strip::tight::profile;
    const Columns columns(band.width);
    const size_t lane_size = size_t(height) * columns.steps;
    const auto weights = [&] {
        Scope timer(fit);
        return estimate(band, height);
    }();
    std::array<Counts, kModels> counts{};
    const auto sequence = std::make_unique_for_overwrite<LaneEvent[]>(kLanes * lane_size);
    {
        Scope timer(events);
        for (int group = 0; group < kLanes; group += V::width) {
            traverse<true>(band, height, columns, weights, group,
                [&](const KnownRows& row, int y, int x, V::Mask mask, V model, V predicted) {
                    const auto residual = row.signal(4,x) - predicted;
                    const auto folded = (residual << 1) ^ (residual >> 31);
                    if (V::any(V::both(mask,V::splat(65535) < folded))) throw 2;
                    const auto bit_count = folded.bit_width();
                    const auto extended = V::splat(64) + ((bit_count - V::splat(7)) << 2)
                        + (folded.shr((bit_count - V::splat(3)).max(V::splat(0))) & V::splat(3));
                    const auto token = V::choose(folded < V::splat(64), folded, extended);
                    std::array<int, V::width> models, values, tokens;
                    model.store(models.data());
                    folded.store(values.data());
                    token.store(tokens.data());
                    const int active = x < columns.widths.back() ? V::width : std::min(V::width, band.width % kLanes - group);
                    auto* event = sequence.get() + group * lane_size + size_t(y) * columns.steps + x;
                    for (int lane = 0; lane < active; ++lane) {
                        ++counts[models[lane]][tokens[lane]];
                        event[lane * lane_size] =
                            {static_cast<uint16_t>(models[lane] * 128 + tokens[lane]), static_cast<uint16_t>(values[lane])};
                    }
                    return residual;
                }, [](int, const int16_t*) {});
        }
    }

    std::vector<uint8_t> header;
    std::array<Frequencies, kModels> models{};
    std::vector<EncodeSymbol> distributions(kModels * 128);
    {
        Scope timer(encode_tables);
        for (const auto& row : weights) {
            for (int k = 0; k < kFeatures; ++k) append(header, uint16_t(row[k]), 2);
        }
        for (int i = 0; i < kModels; ++i) {
            models[i] = normalize(counts[i]);
            for (int token = 0; token < kSymbols; ++token) {
                const auto p = models[i][token];
                if (p.frequency) distributions[i * 128 + token] = encode_symbol(p);
            }
        }
        emit_models(models, header);
    }

    Scope timer(entropy);
    std::array<std::vector<uint8_t>, kLanes> payload;
    std::array<uint32_t, kLanes> states{};
    // Run four independent state updates together to hide multiply latency.
    // Two refills of up to two bytes give the worst-case space for one sample.
    constexpr int writers = 4;
    const auto scratch_size = 4 * lane_size + 2;
    const auto scratch = std::make_unique_for_overwrite<uint8_t[]>(writers * scratch_size);
    for (int lane = 0; lane < kLanes; lane += writers) {
        std::array<WriteHead,writers> heads;
        for (int i = 0; i < writers; ++i) heads[i] = {kLower, scratch.get() + (i+1)*scratch_size};
        for (int y = height; y-- > 0;) {
            const auto* row = sequence.get() + lane * lane_size + size_t(y) * columns.steps;
            const int common = columns.widths.back();
            for (int i = 0; i < writers; ++i) {
                if (columns.widths[lane+i] != common) encode_event(row[i*lane_size+common], distributions.data(), heads[i]);
            }
            for (int x = common; x-- > 0;) {
                encode_event(row[x], distributions.data(), heads[0]);
                encode_event(row[lane_size+x], distributions.data(), heads[1]);
                encode_event(row[2*lane_size+x], distributions.data(), heads[2]);
                encode_event(row[3*lane_size+x], distributions.data(), heads[3]);
            }
        }
        for (int i = 0; i < writers; ++i) {
            states[lane+i] = heads[i].state;
            payload[lane+i].assign(heads[i].front, scratch.get() + (i+1)*scratch_size);
        }
    }

    size_t total = header.size() + kLanes * 8;
    for (const auto& lane : payload) total += lane.size();
    header.reserve(total);
    for (int lane = 0; lane < kLanes; ++lane) {
        append(header, static_cast<uint32_t>(payload[lane].size()), 4);
        append(header, states[lane], 4);
    }
    for (const auto& lane : payload) header.insert(header.end(), lane.begin(), lane.end());
    return header;
}

ZXI_STRIP_HOT void refill_lanes(V& state, V& offset, V limit, const uint8_t* bytes, V::Mask active) {
    const auto needed = V::both(active, state < V::splat(kLower));
    if (!V::any(needed)) return;
    const auto twice = V::both(needed, state < V::splat(kLower >> 8));
    const auto count = V::choose(twice, V::splat(2), V::choose(needed, V::splat(1), V::splat(0)));
    const auto end = offset + count;
    if (V::any(V::both(needed, limit < end))) throw 6;
    const auto raw = V::gather_bytes(bytes,offset,needed);
    const auto one = (state << 8) | (raw & V::splat(255));
    const auto two = (one << 8) | ((raw >> 8) & V::splat(255));
    state = V::choose(needed, V::choose(twice, two, one), state);
    offset = end;
}

void decode_lanes(const Neighborhood& band, int height, int16_t* output,
                  const uint8_t* cursor, const uint8_t* end, bool has_lookahead) {
    using namespace zxi_strip::tight::profile;
    const Columns columns(band.width);
    const auto weights = read_weights(cursor, end);
    const auto lookup = [&] {
        Scope timer(decode_tables);
        return read_lookup(cursor, end);
    }();
    std::array<int, kLanes> sizes{}, starts{}, limits{}, states{};
    for (int lane = 0; lane < kLanes; ++lane) {
        const unsigned size = read(cursor, end, 4), state = read(cursor, end, 4);
        if (size >= INT32_MAX || state < kLower || state >= (kLower << 8)) throw 6;
        sizes[lane] = static_cast<int>(size);
        states[lane] = static_cast<int>(state);
    }
    if (end - cursor >= INT32_MAX - 4) throw 6;
    const int length = static_cast<int>(end - cursor);
    int position = 0;
    for (int lane = 0; lane < kLanes; ++lane) {
        if (sizes[lane] > length - position) throw 6;
        starts[lane] = position;
        position += sizes[lane];
        limits[lane] = position;
    }
    if (position != length) throw 9;
    // The gather reads four bytes while the lane consumes at most two. Read
    // the band directly when the enclosing stripe provides three guard bytes.
    auto* stream = cursor;
    std::unique_ptr<uint8_t[]> guard;
    if (!has_lookahead) {
        guard = std::make_unique_for_overwrite<uint8_t[]>(size_t(length) + 3);
        std::copy(cursor,end,guard.get());
        std::fill_n(guard.get()+length,3,0);
        stream = guard.get();
    }
    Scope timer(samples);
    for (int group = 0; group < kLanes; group += V::width) {
        auto state = V::load(states.data() + group), offset = V::load(starts.data() + group);
        const auto limit = V::load(limits.data() + group);
        traverse<false>(band, height, columns, weights, group,
            [&](const KnownRows&, int, int, V::Mask active, V model, V) {
                const auto slot = state & V::splat(kTotal - 1);
                const auto entry = V::gather(lookup, (model << kBits) + slot);
                if (V::any(V::both(active, entry == V::splat(0)))) throw 7;
                const auto token = (entry >> 24) - V::splat(1);
                const auto freq = ((entry >> 12) & V::splat(kTotal - 1)) + V::splat(1);
                const auto update = (state >> kBits) * freq + slot - (entry & V::splat(kTotal - 1));
                state = V::choose(active, update, state);
                refill_lanes(state,offset,limit,stream,active);
                const auto extra = V::both(active, V::splat(63) < token);
                auto value = token;
                if (V::any(extra)) {
                    const auto width = V::choose(extra, ((token - V::splat(64)) >> 2) + V::splat(4), V::splat(0));
                    const auto low = state & (V::splat(1).shl(width) - V::splat(1));
                    value = V::choose(extra, (V::splat(4) + (token & V::splat(3))).shl(width) | low, token);
                    state = state.shr(width);
                    refill_lanes(state,offset,limit,stream,extra);
                }
                return (value >> 1) ^ (V::splat(0) - (value & V::splat(1)));
            }, [&](int y, const int16_t* row) { unpack_row(row,output+size_t(y)*band.width,columns,group); });
        if (V::any(V::either(offset < limit, limit < offset)) ||
            V::any(V::either(state < V::splat(kLower), V::splat(kLower) < state))) throw 9;
    }
}

}
