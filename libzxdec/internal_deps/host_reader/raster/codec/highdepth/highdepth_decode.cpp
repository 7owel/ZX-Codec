// SPDX-License-Identifier: Apache-2.0
#include "highdepth.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <stdexcept>

namespace w271::highdepth {
namespace {

constexpr uint8_t literal_stripe = 0;
constexpr uint8_t predicted_stripe = 1;
constexpr uint32_t scale_bits = 12;
constexpr uint32_t scale = 1u << scale_bits;
constexpr uint32_t state_floor = 1u << 23;
constexpr size_t state_count = 4;
[[maybe_unused]] constexpr size_t state_bytes = state_count * sizeof(uint32_t);
[[maybe_unused]] constexpr size_t alphabet = 256;

struct Geometry {
    size_t pixels;
    size_t samples;
    size_t bytes;
    bool wide;
    uint32_t mask;
    uint32_t center;
};

Geometry geometry(uint32_t width, uint32_t rows, uint8_t channels, uint8_t depth) {
    if (!width || !rows || (channels != 3 && channels != 4) ||
        (depth != 8 && depth != 10 && depth != 16)) {
        throw std::invalid_argument("Invalid high-depth stripe geometry or precision");
    }
    const uint64_t pixels = uint64_t(width) * rows;
    if (pixels > std::numeric_limits<uint32_t>::max() ||
        pixels > (std::numeric_limits<size_t>::max() - 1) / sizeof(uint16_t) / channels) {
        throw std::invalid_argument("High-depth stripe is too large");
    }
    const size_t samples = static_cast<size_t>(pixels) * channels;
    const bool wide = depth > 8;
    return {static_cast<size_t>(pixels), samples, samples * (wide ? 2u : 1u),
            wide, (1u << depth) - 1u, 1u << (depth - 1)};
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

}  // namespace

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

}  // namespace w271::highdepth
