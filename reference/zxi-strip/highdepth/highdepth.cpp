#include "highdepth.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <stdexcept>

namespace zxi_strip::highdepth {
namespace {

constexpr uint8_t literal_stripe = 0;
constexpr uint8_t predicted_stripe = 1;
constexpr uint32_t scale_bits = 12;
constexpr uint32_t scale = 1u << scale_bits;
constexpr uint32_t state_floor = 1u << 23;
constexpr size_t state_count = 4;
constexpr size_t state_bytes = state_count * sizeof(uint32_t);
constexpr size_t alphabet = 256;

struct Geometry {
    size_t pixels;
    size_t samples;
    size_t bytes;
    bool wide;
    uint32_t mask;
    uint32_t center;
};

Geometry geometry(uint32_t width, uint32_t rows, uint8_t channels, uint8_t depth) {
    constexpr uint32_t max_dimension = 300000;
    constexpr uint64_t max_stripe_bytes = uint64_t{1} << 30;
    if (!width || !rows || width > max_dimension || rows > max_dimension ||
        (channels != 3 && channels != 4) ||
        (depth != 8 && depth != 10 && depth != 16)) {
        throw std::invalid_argument("Invalid high-depth stripe geometry or precision");
    }
    const uint64_t pixels = uint64_t(width) * rows;
    const bool wide = depth > 8;
    const uint64_t bytes = pixels * channels * (wide ? 2u : 1u);
    if (pixels > std::numeric_limits<uint32_t>::max() ||
        bytes > max_stripe_bytes ||
        pixels > (std::numeric_limits<size_t>::max() - 1) / sizeof(uint16_t) / channels) {
        throw std::invalid_argument("High-depth stripe is too large");
    }
    const size_t samples = static_cast<size_t>(pixels) * channels;
    return {static_cast<size_t>(pixels), samples, static_cast<size_t>(bytes),
            wide, (1u << depth) - 1u, 1u << (depth - 1)};
}

void append32(std::vector<uint8_t>& bytes, uint32_t value) {
    for (unsigned shift = 0; shift < 32; shift += 8) {
        bytes.push_back(static_cast<uint8_t>(value >> shift));
    }
}

std::span<const uint8_t> take(std::span<const uint8_t>& bytes, size_t count) {
    if (count > bytes.size()) {
        throw std::runtime_error("Truncated high-depth stripe payload");
    }
    const auto result = bytes.first(count);
    bytes = bytes.subspan(count);
    return result;
}

uint32_t read32(std::span<const uint8_t>& bytes) {
    const auto field = take(bytes, 4);
    return uint32_t(field[0]) | (uint32_t(field[1]) << 8) |
           (uint32_t(field[2]) << 16) | (uint32_t(field[3]) << 24);
}

struct Model {
    std::array<uint16_t, alphabet> frequency{};
    std::array<uint16_t, alphabet> start{};
    uint32_t symbols = 0;
};

Model make_model(std::span<const uint8_t> input) {
    std::array<uint32_t, alphabet> counts{};
    for (uint8_t byte : input) {
        ++counts[byte];
    }
    Model model;
    for (auto count : counts) {
        model.symbols += (count != 0);
    }

    // Give each observed symbol one slot. Divide the remaining slots by cumulative
    // occurrence count so the normalized frequencies sum exactly to the scale.
    const uint32_t remainder = scale - model.symbols;
    uint32_t count_sum = 0;
    uint32_t allotment = 0;
    uint32_t start = 0;
    for (size_t symbol = 0; symbol < alphabet; ++symbol) {
        if (counts[symbol]) {
            count_sum += counts[symbol];
            const auto next = static_cast<uint32_t>(uint64_t(count_sum) * remainder / input.size());
            const uint32_t frequency = 1 + next - allotment;
            model.frequency[symbol] = static_cast<uint16_t>(frequency);
            model.start[symbol] = static_cast<uint16_t>(start);
            start += frequency;
            allotment = next;
        }
    }
    return model;
}

// Per byte plane: a little-endian uint32 body length. Zero selects literal
// bytes (one per pixel); one selects a constant body byte. Longer bodies hold
// an rANS model, four little-endian states, and the renormalization bytes.
void encode_lane(std::span<const uint8_t> input, std::vector<uint8_t>& output,
                 std::vector<uint8_t>& scratch) {
    const Model model = make_model(input);
    if (model.symbols == 1 && input.size() > 1) {
        append32(output, 1);
        output.push_back(input.front());
        return;
    }
    const size_t header = 1 + 3 * model.symbols + state_bytes;
    if (header < input.size()) {
        scratch.resize(input.size() - header - 1);
        size_t cursor = scratch.size();
        std::array<uint32_t, state_count> states;
        states.fill(state_floor);
        bool fits = true;

        // State arithmetic and lane order follow 残差上下文ANS/rans.cpp,
        // with a single transmitted probability table for each byte plane.
        for (size_t index = input.size(); index-- > 0 && fits;) {
            const uint8_t symbol = input[index];
            const uint32_t frequency = model.frequency[symbol];
            auto& state = states[index % state_count];
            const uint32_t flush_at = ((state_floor >> scale_bits) << 8) * frequency;
            while (state >= flush_at) {
                if (!cursor) {
                    fits = false;
                    break;
                }
                scratch[--cursor] = static_cast<uint8_t>(state);
                state >>= 8;
            }
            if (fits) {
                state = ((state / frequency) << scale_bits) + (state % frequency) + model.start[symbol];
            }
        }

        if (fits) {
            append32(output, static_cast<uint32_t>(header + scratch.size() - cursor));
            output.push_back(static_cast<uint8_t>(model.symbols - 1));
            for (size_t symbol = 0; symbol < alphabet; ++symbol) {
                const uint16_t frequency = model.frequency[symbol];
                if (frequency) {
                    output.push_back(static_cast<uint8_t>(symbol));
                    output.push_back(static_cast<uint8_t>(frequency));
                    output.push_back(static_cast<uint8_t>(frequency >> 8));
                }
            }
            for (uint32_t state : states) {
                append32(output, state);
            }
            const auto tail = std::span(scratch).subspan(cursor);
            output.insert(output.end(), tail.begin(), tail.end());
            return;
        }
    }

    append32(output, 0);
    output.insert(output.end(), input.begin(), input.end());
}

void decode_lane(std::span<const uint8_t>& bytes, std::span<uint8_t> output) {
    const uint32_t length = read32(bytes);
    if (!length) {
        const auto literal = take(bytes, output.size());
        std::copy(literal.begin(), literal.end(), output.begin());
        return;
    }
    if (length >= output.size()) {
        throw std::runtime_error("Invalid high-depth stripe byte-plane length");
    }
    auto body = take(bytes, length);
    const uint8_t first = take(body, 1)[0];
    if (length == 1) {
        std::fill(output.begin(), output.end(), first);
        return;
    }

    const unsigned symbols = unsigned(first) + 1;
    if (symbols < 2) {
        throw std::runtime_error("Invalid high-depth stripe probability table");
    }
    const auto model = take(body, 3 * symbols);
    std::array<uint32_t, scale> cells;
    uint32_t start = 0;
    int previous = -1;
    for (unsigned index = 0; index < symbols; ++index) {
        const uint32_t symbol = model[3 * index];
        const uint32_t frequency = uint32_t(model[3 * index + 1]) | (uint32_t(model[3 * index + 2]) << 8);
        if (static_cast<int>(symbol) <= previous || !frequency || frequency > scale - start) {
            throw std::runtime_error("Invalid high-depth stripe probability table");
        }
        for (uint32_t slot = 0; slot < frequency; ++slot) {
            cells[start + slot] = (symbol << 24) | (slot << scale_bits) | (frequency - 1);
        }
        previous = static_cast<int>(symbol);
        start += frequency;
    }
    if (start != scale) {
        throw std::runtime_error("Incomplete high-depth stripe probability table");
    }

    std::array<uint32_t, state_count> states;
    for (auto& state : states) {
        state = read32(body);
        if (state < state_floor || state >= (state_floor << 8)) {
            throw std::runtime_error("Invalid high-depth stripe rANS state");
        }
    }
    size_t cursor = 0;
    for (size_t index = 0; index < output.size(); ++index) {
        auto& state = states[index % state_count];
        const uint32_t cell = cells[state & (scale - 1)];
        const uint32_t frequency = (cell & (scale - 1)) + 1;
        const uint32_t slot = (cell >> scale_bits) & (scale - 1);
        state = frequency * (state >> scale_bits) + slot;
        while (state < state_floor) {
            if (cursor == body.size()) {
                throw std::runtime_error("Truncated high-depth stripe rANS body");
            }
            state = (state << 8) | body[cursor++];
        }
        output[index] = static_cast<uint8_t>(cell >> 24);
    }
    if (cursor != body.size() ||
        !std::all_of(states.begin(), states.end(), [](uint32_t state) { return state == state_floor; })) {
        throw std::runtime_error("Invalid high-depth stripe rANS termination");
    }
}

// MED uses the transformed values in the previous row and the current row's
// west neighbor. With zero above the first row, it reduces to a west predictor.
int med(int west, int north, int corner) {
    return std::clamp(west + north - corner, std::min(west, north), std::max(west, north));
}

constexpr std::array<size_t, 4> channel_order{1, 0, 2, 3};

void predict(std::span<const uint16_t> input, size_t width, size_t rows, size_t channels,
             size_t channel, const Geometry& g, std::span<uint16_t> previous,
             std::span<uint8_t> low, std::span<uint8_t> high) {
    std::fill(previous.begin(), previous.end(), uint16_t{0});
    const bool difference = channel == 0 || channel == 2;
    size_t index = 0;
    for (size_t y = 0; y < rows; ++y) {
        int west = 0;
        int corner = 0;
        for (size_t x = 0; x < width; ++x, ++index) {
            const auto* pixel = input.data() + index * channels;
            uint32_t value = pixel[channel];
            if (difference) {
                value = (value + g.center - pixel[1]) & g.mask;
            }
            const int north = previous[x];
            const int predicted = x ? med(west, north, corner) : north;
            const uint32_t error = (value - uint32_t(predicted)) & g.mask;
            const uint32_t code = ((error << 1) ^ ((error & g.center) ? g.mask : 0u)) & g.mask;
            low[index] = static_cast<uint8_t>(code);
            if (g.wide) {
                high[index] = static_cast<uint8_t>(code >> 8);
            }
            previous[x] = static_cast<uint16_t>(value);
            west = static_cast<int>(value);
            corner = north;
        }
    }
}

void reconstruct(std::span<uint16_t> output, size_t width, size_t rows, size_t channels,
                 size_t channel, const Geometry& g, std::span<uint16_t> previous,
                 std::span<const uint8_t> low, std::span<const uint8_t> high) {
    std::fill(previous.begin(), previous.end(), uint16_t{0});
    const bool difference = channel == 0 || channel == 2;
    size_t index = 0;
    for (size_t y = 0; y < rows; ++y) {
        int west = 0;
        int corner = 0;
        for (size_t x = 0; x < width; ++x, ++index) {
            uint32_t code = low[index];
            if (g.wide) {
                code |= uint32_t(high[index]) << 8;
            }
            if (code > g.mask) {
                throw std::runtime_error("High-depth stripe residual exceeds its declared precision");
            }
            const int north = previous[x];
            const int predicted = x ? med(west, north, corner) : north;
            const uint32_t error = (code >> 1) ^ (0u - (code & 1u));
            const uint32_t value = (uint32_t(predicted) + error) & g.mask;
            previous[x] = static_cast<uint16_t>(value);
            west = static_cast<int>(value);
            corner = north;

            auto* pixel = output.data() + index * channels;
            pixel[channel] = static_cast<uint16_t>(difference ? (value + pixel[1] - g.center) & g.mask : value);
        }
    }
}

std::vector<uint8_t> encode_literal(std::span<const uint16_t> input, const Geometry& g) {
    std::vector<uint8_t> output;
    output.reserve(1 + g.bytes);
    output.push_back(literal_stripe);
    for (uint16_t value : input) {
        output.push_back(static_cast<uint8_t>(value));
        if (g.wide) {
            output.push_back(static_cast<uint8_t>(value >> 8));
        }
    }
    return output;
}

}  // namespace

std::vector<uint8_t> encode(std::span<const uint16_t> pixels, uint32_t width, uint32_t rows,
                            uint8_t channels, uint8_t depth) {
    const auto g = geometry(width, rows, channels, depth);
    if (pixels.size() != g.samples ||
        (depth < 16 && std::any_of(pixels.begin(), pixels.end(), [g](uint16_t value) { return value > g.mask; }))) {
        throw std::invalid_argument("High-depth stripe samples do not match the geometry or declared precision");
    }

    std::vector<uint8_t> output{predicted_stripe};
    std::vector<uint16_t> previous(width);
    std::vector<uint8_t> low(g.pixels);
    std::vector<uint8_t> high(g.wide ? g.pixels : 0);
    std::vector<uint8_t> scratch;
    for (size_t plane = 0; plane < channels; ++plane) {
        predict(pixels, width, rows, channels, channel_order[plane], g, previous, low, high);
        encode_lane(low, output, scratch);
        if (g.wide) {
            encode_lane(high, output, scratch);
        }
        if (output.size() >= 1 + g.bytes) {
            return encode_literal(pixels, g);
        }
    }
    return output;
}

std::vector<uint16_t> decode(std::span<const uint8_t> bytes, uint32_t width, uint32_t rows,
                             uint8_t channels, uint8_t depth) {
    const auto g = geometry(width, rows, channels, depth);
    const uint8_t mode = take(bytes, 1)[0];
    if (mode == literal_stripe) {
        if (bytes.size() != g.bytes) {
            throw std::runtime_error("Invalid literal high-depth stripe length");
        }
        std::vector<uint16_t> pixels(g.samples);
        size_t cursor = 0;
        for (auto& value : pixels) {
            value = bytes[cursor++];
            if (g.wide) {
                value |= static_cast<uint16_t>(uint32_t(bytes[cursor++]) << 8);
            }
            if (value > g.mask) {
                throw std::runtime_error("Literal high-depth sample exceeds its declared precision");
            }
        }
        return pixels;
    }
    const size_t lanes = size_t(channels) * (g.wide ? 2u : 1u);
    if (mode != predicted_stripe || bytes.size() < lanes * 5 || bytes.size() >= g.bytes) {
        throw std::runtime_error("Invalid predicted high-depth stripe payload");
    }

    std::vector<uint16_t> pixels(g.samples);
    std::vector<uint16_t> previous(width);
    std::vector<uint8_t> low(g.pixels);
    std::vector<uint8_t> high(g.wide ? g.pixels : 0);
    for (size_t plane = 0; plane < channels; ++plane) {
        decode_lane(bytes, low);
        if (g.wide) {
            decode_lane(bytes, high);
        }
        reconstruct(pixels, width, rows, channels, channel_order[plane], g, previous, low, high);
    }
    if (!bytes.empty()) {
        throw std::runtime_error("Trailing bytes in high-depth stripe payload");
    }
    return pixels;
}

}  // namespace zxi_strip::highdepth
