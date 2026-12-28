// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "clip_decode.hpp"
#include "../../common/bit_ops.hpp"

#include <iomanip>
#include <numeric>
#include <sstream>
#include <utility>

namespace zxv1::clip::master {

constexpr size_t marker_offset = field_offset + fields.size() * field_bytes;
constexpr std::array<uint8_t, 8> marker{'Z', 'X', 'V', '1', 'M', 'X', '1', 0};
constexpr std::array<uint8_t, 8> tail_id{'Z', 'X', 'V', '1', 'M', 'S', 'T', 'R'};
constexpr size_t tail_header_bytes = 64, track_bytes = 64, max_tracks = 32, max_reel_bytes = 255;

struct Timecode {
    uint32_t rate_num{}, rate_den{}, start_frame{};
    bool drop{};
};

inline uint32_t nominal_rate(const Timecode& tc) {
    require(tc.rate_num && tc.rate_den, "missing timecode rate");
    const auto divisor = zx_bits::gcd(tc.rate_num, tc.rate_den);
    const auto num = tc.rate_num / divisor, den = tc.rate_den / divisor;
    require(den == 1 || (den == 1001 && num % 1000 == 0), "unsupported SMPTE timecode rate");
    const auto rate = den == 1 ? num : num / 1000;
    require(rate && rate <= 99 && (!tc.drop || (den == 1001 && (rate == 30 || rate == 60))),
            "invalid nominal rate or drop-frame timecode rate");
    return rate;
}

inline uint32_t frames_per_day(const Timecode& tc) {
    const auto rate = nominal_rate(tc);
    const auto drop = tc.drop ? rate / 15 : 0;
    return rate * 86400 - drop * (1440 - 144);
}

inline Timecode timecode_from_label(std::string_view label, uint32_t num, uint32_t den) {
    require(label.size() == 11 && label[2] == ':' && label[5] == ':' &&
            (label[8] == ':' || label[8] == ';'), "expected HH:MM:SS:FF or HH:MM:SS;FF timecode");
    for (const auto offset : {0u, 3u, 6u, 9u}) {
        require(label[offset] >= '0' && label[offset] <= '9' &&
                label[offset + 1] >= '0' && label[offset + 1] <= '9', "invalid timecode digit");
    }
    Timecode tc{num, den, 0, label[8] == ';'};
    const auto rate = nominal_rate(tc);
    const auto hours = number<uint32_t>(label.substr(0, 2));
    const auto minutes = number<uint32_t>(label.substr(3, 2));
    const auto seconds = number<uint32_t>(label.substr(6, 2));
    const auto frames = number<uint32_t>(label.substr(9, 2));
    const auto drop = tc.drop ? rate / 15 : 0;
    require(hours < 24 && minutes < 60 && seconds < 60 && frames < rate &&
            (!drop || minutes % 10 == 0 || seconds || frames >= drop), "invalid SMPTE frame label");
    const auto total_minutes = hours * 60 + minutes;
    tc.start_frame = (total_minutes * 60 + seconds) * rate + frames -
                     drop * (total_minutes - total_minutes / 10);
    return tc;
}

inline std::string timecode_label(const Timecode& tc) {
    require(tc.start_frame < frames_per_day(tc), "SMPTE start frame exceeds one day");
    const auto rate = nominal_rate(tc);
    auto label_frame = tc.start_frame;
    if (tc.drop) {
        const auto drop = rate / 15;
        const auto per_minute = rate * 60 - drop, per_ten_minutes = rate * 600 - 9 * drop;
        const auto remainder = label_frame % per_ten_minutes;
        label_frame += label_frame / per_ten_minutes * 9 * drop;
        if (remainder >= drop) label_frame += drop * ((remainder - drop) / per_minute);
    }
    std::ostringstream out;
    out << std::setfill('0') << std::setw(2) << label_frame / rate / 3600 << ':'
        << std::setw(2) << label_frame / rate / 60 % 60 << ':'
        << std::setw(2) << label_frame / rate % 60 << (tc.drop ? ';' : ':')
        << std::setw(2) << label_frame % rate;
    return out.str();
}

struct Track {
    uint32_t rate{}, channels{}, bits{};
    int64_t start_sample{};
    uint64_t samples{}, offset{};
    std::string layout;

    uint32_t block_bytes() const {
        require((rate == 48000 || rate == 96000) && channels >= 1 && channels <= 64 &&
                (bits == 16 || bits == 24), "PCM requires 48/96 kHz, 1-64 channels and signed 16/24-bit LE");
        require(!layout.empty() && layout.size() < field_bytes &&
                std::all_of(layout.begin(), layout.end(), [](unsigned char c) {
                    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-' ||
                           c == '+' || c == '(' || c == ')';
                }), "invalid PCM channel layout");
        return channels * (bits / 8);
    }

    uint64_t bytes() const {
        const auto block = block_bytes();
        require(samples && samples <= max_offset / block && start_sample <= INT64_MAX - int64_t(samples),
                "invalid PCM sample count or end time");
        return samples * block;
    }
};

struct Manifest {
    Timecode tc;
    std::string reel;
    std::vector<Track> tracks;

    bool has_timecode() const { return tc.rate_num != 0; }
    bool empty() const { return !has_timecode() && reel.empty() && tracks.empty(); }
};

inline bool valid_reel(std::string_view id) {
    // Printable ASCII and well-formed UTF-8. The length counts bytes.
    if (id.size() > max_reel_bytes) return false;
    for (size_t i = 0; i < id.size();) {
        const auto first = uint8_t(id[i++]);
        if (first < 0x20 || first == 0x7f) return false;
        if (first < 0x80) continue;
        const size_t more = first < 0xe0 ? 1 : first < 0xf0 ? 2 : 3;
        if (first < 0xc2 || first > 0xf4 || more > id.size() - i) return false;
        auto code = uint32_t(first & (0x7f >> (more + 1)));
        for (size_t j = 0; j < more; ++j) {
            const auto next = uint8_t(id[i++]);
            if ((next & 0xc0) != 0x80) return false;
            code = (code << 6) | (next & 0x3f);
        }
        if ((more == 2 && code < 0x800) || (more == 3 && code < 0x10000) ||
            (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return false;
    }
    return true;
}

inline void validate(const Manifest& manifest) {
    require(!manifest.empty() && manifest.tracks.size() <= max_tracks && valid_reel(manifest.reel),
            "invalid mastering metadata, reel, or track count");
    if (manifest.has_timecode()) require(manifest.tc.start_frame < frames_per_day(manifest.tc), "invalid start frame");
    else require(!manifest.tc.rate_den && !manifest.tc.start_frame && !manifest.tc.drop, "invalid empty timecode");
}

inline uint64_t video_end(std::span<const uint8_t> header, uint64_t file_bytes) {
    const auto extension = header.subspan(marker_offset);
    if (zeros(extension)) return file_bytes;
    require(std::equal(marker.begin(), marker.end(), extension.begin()) &&
            zeros(extension.subspan(24)), "unsupported ZXV1 mastering header");
    const auto offset = get<uint64_t>(extension, 8), length = get<uint64_t>(extension, 16);
    require(offset <= file_bytes && length == file_bytes - offset && length >= tail_header_bytes,
            "invalid mastering extension extent");
    return offset;
}

inline size_t directory_bytes(std::span<const uint8_t> tail) {
    require(tail.size() >= tail_header_bytes && std::equal(tail_id.begin(), tail_id.end(), tail.begin()) &&
            get<uint32_t>(tail, 8) == tail_header_bytes && zeros(tail.subspan(36, 28)),
            "unsupported mastering extension revision");
    const auto flags = get<uint32_t>(tail, 12);
    const auto count = get<uint32_t>(tail, 16), reel_bytes = get<uint32_t>(tail, 20);
    require(flags <= 1 && count <= max_tracks && reel_bytes <= max_reel_bytes, "invalid mastering directory");
    return tail_header_bytes + size_t(count) * track_bytes + reel_bytes;
}

// A callback reader supplies just the directory. Validate track extents against
// the logical tail length, never a synthetic span covering inaccessible PCM.
inline Manifest parse_directory(std::span<const uint8_t> tail, uint64_t tail_size) {
    uint64_t payload = directory_bytes(tail);
    const auto flags = get<uint32_t>(tail, 12);
    const auto count = get<uint32_t>(tail, 16), reel_bytes = get<uint32_t>(tail, 20);
    require(payload <= tail.size() && payload <= tail_size, "truncated mastering directory");
    Manifest manifest;
    manifest.tc = {get<uint32_t>(tail, 24), get<uint32_t>(tail, 28), get<uint32_t>(tail, 32), flags != 0};
    const auto reel = tail.subspan(tail_header_bytes + count * track_bytes, reel_bytes);
    manifest.reel.assign(reel.begin(), reel.end());
    for (size_t i = 0; i < count; ++i) {
        const auto data = tail.subspan(tail_header_bytes + i * track_bytes, track_bytes);
        const auto label = data.subspan(40);
        const auto end = std::find(label.begin(), label.end(), 0);
        require(end != label.end() && zeros({end, label.end()}) && zeros(data.subspan(36, 4)),
                "invalid mastering PCM directory entry");
        Track track{get<uint32_t>(data, 24), get<uint32_t>(data, 28), get<uint32_t>(data, 32),
                    std::bit_cast<int64_t>(get<uint64_t>(data, 16)), get<uint64_t>(data, 8),
                    get<uint64_t>(data, 0), std::string(label.begin(), end)};
        const auto bytes = track.bytes();
        require(track.offset == payload && bytes <= tail_size - payload, "invalid mastering PCM extent");
        payload += bytes;
        manifest.tracks.push_back(std::move(track));
    }
    require(payload == tail_size, "trailing mastering extension data");
    validate(manifest);
    return manifest;
}

inline Manifest parse_tail(std::span<const uint8_t> tail) {
    return parse_directory(tail, tail.size());
}

} // namespace zxv1::clip::master
