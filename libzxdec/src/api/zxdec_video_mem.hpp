// SPDX-License-Identifier: Apache-2.0
#pragma once

// Pure-decode in-memory & callback container reader for ZXV1 and ZXV1-in-MOV.
// Reuses zxv1::clip::Metadata, master::parse_tail, mov::Index, and zxv1::decode_into.

#include "clip_decode.hpp"
#include "mov_decode.hpp"
#include "decode_scratch.hpp"
#include "frame_decode.hpp"
#include "zxdec_internal.hpp"

#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <span>
#include <vector>

namespace zxdec_video {

class MemoryClipReader {
public:
    using Bytes = std::vector<uint8_t>;
    using View = std::span<const uint8_t>;
    using ReadAt = std::function<void(uint64_t, std::span<uint8_t>)>;

    explicit MemoryClipReader(View borrowed) : view_(borrowed) { parse(); }

    MemoryClipReader(uint64_t total_size, ReadAt read_at) {
        zxv1::clip::require(bool(read_at), "missing ZXV1 callback reader");
        zxv1::clip::require(total_size >= zxv1::clip::header_bytes && total_size <= zxv1::clip::max_offset,
                            "invalid clip length");
        // For callback streams, materialize once into an immutable buffer if <= 2 GiB,
        // so MOV random-access index and multi-core batch frame reads stay zero-lock.
        zxv1::clip::require(total_size <= (2ull << 30), "ZXV1 callback stream exceeds 2 GiB buffer limit");
        owned_.resize(static_cast<size_t>(total_size));
        read_at(0, owned_);
        view_ = owned_;
        parse();
    }

    zxv1::clip::Entry entry(uint64_t index) const {
        zxdec_internal::require(index < count, ZXDEC_ERR_INVALID_ARGUMENT, "frame index out of range");
        if (mov_) {
            const auto& table = *mov_->video;
            const auto chunk = table.chunks[index];
            return {uint64_t(chunk.data() - table.file.data()), chunk.size(), table.times[index]};
        }
        const auto data = range(zxv1::clip::header_bytes + index * zxv1::clip::entry_bytes, zxv1::clip::entry_bytes);
        zxv1::clip::Entry e{
            zxv1::clip::get<uint64_t>(data, 0),
            zxv1::clip::get<uint64_t>(data, 8),
            {std::bit_cast<int64_t>(zxv1::clip::get<uint64_t>(data, 16)),
             std::bit_cast<int64_t>(zxv1::clip::get<uint64_t>(data, 24))}
        };
        zxv1::clip::require(e.offset >= start && e.offset < video_end && e.size &&
                            e.size <= video_end - e.offset &&
                            e.size <= meta.frame_bytes + 65536 && e.time.duration >= 0,
                            "invalid frame index entry");
        return e;
    }

    View packet(const zxv1::clip::Entry& e) const { return range(e.offset, e.size); }

    void read_pcm(size_t i, size_t offset, std::span<uint8_t> dst) const {
        if (!mov_) {
            zxv1::clip::require(i < mastering.tracks.size(), "PCM track index out of range");
            const auto& t = mastering.tracks[i];
            const auto src = range(video_end + t.offset, t.bytes());
            zxv1::clip::require(offset <= src.size() && dst.size() <= src.size() - offset, "short PCM data");
            if (!dst.empty()) std::memcpy(dst.data(), src.data() + offset, dst.size());
            return;
        }
        const auto& audio = mov_->pcm.at(i);
        auto remaining = dst;
        for (auto part : audio.chunks) {
            if (offset >= part.size()) { offset -= part.size(); continue; }
            const auto n = std::min(part.size() - offset, remaining.size());
            std::memcpy(remaining.data(), part.data() + offset, n);
            remaining = remaining.subspan(n);
            if (remaining.empty()) break;
            offset = 0;
        }
        zxv1::clip::require(remaining.empty(), "short PCM data");
        if (!audio.little) {
            zxv1::clip::require(dst.size() % 3 == 0, "partial in24 sample");
            for (size_t j = 0; j < dst.size(); j += 3) std::swap(dst[j], dst[j + 2]);
        }
    }

    void decode_frame(uint64_t index, void* raw, size_t capacity, uint32_t workers) const {
        zxdec_internal::require(workers >= 1u && workers <= 32u, ZXDEC_ERR_INVALID_ARGUMENT,
                                "plane_workers must be 1 through 32");
        zxdec_internal::require(raw != nullptr, ZXDEC_ERR_INVALID_ARGUMENT, "missing pixel buffer");
        zxdec_internal::require(capacity >= meta.frame_bytes, ZXDEC_ERR_BUFFER_TOO_SMALL,
                                "insufficient pixel capacity");
        zxdec_internal::require(meta.bits <= 8 || (reinterpret_cast<uintptr_t>(raw) % 2u) == 0u,
                                ZXDEC_ERR_INVALID_ARGUMENT,
                                "high-depth video output requires 2-byte alignment");
        const auto pkt = packet(entry(index));
        std::span<uint8_t> output(static_cast<uint8_t*>(raw), static_cast<size_t>(meta.frame_bytes));
        if (meta.bits <= 8 || meta.planes.size() != 3 || !meta.planes[1].green_difference ||
            pkt.size() < 4 || (std::memcmp(pkt.data(), "ZIF1", 4) && std::memcmp(pkt.data(), "ZIF2", 4))) {
            zxv1::decode_into(pkt, meta.planes, meta.bits, output, workers);
            return;
        }
        std::unique_ptr<zxv1::ReaderDecodeScratch> scratch;
        {
            std::lock_guard lock(scratch_mutex_);
            scratch = std::move(idle_scratch_);
        }
        if (!scratch) scratch = std::make_unique<zxv1::ReaderDecodeScratch>();
        zxv1::decode_into(pkt, meta.planes, meta.bits, output, workers, nullptr, true, scratch.get());
        std::lock_guard lock(scratch_mutex_);
        if (!idle_scratch_) idle_scratch_ = std::move(scratch);
    }

    zxv1::clip::Metadata meta;
    uint64_t count{}, start{}, video_end{};
    zxv1::clip::master::Manifest mastering;

private:
    View range(uint64_t offset, uint64_t length) const {
        zxv1::clip::require(offset <= view_.size() && length <= view_.size() - offset,
                            "ZXV1 byte range exceeds input");
        return view_.subspan(static_cast<size_t>(offset), static_cast<size_t>(length));
    }

    void parse() {
        using namespace zxv1::clip;
        const uint64_t size = view_.size();
        require(size >= header_bytes && size <= max_offset, "invalid clip length");
        const auto data = range(0, header_bytes);
        if (!std::equal(signature.begin(), signature.end(), data.begin())) {
            mov_ = std::make_unique<zxv1::mov::Index>();
            mov_->parse(view_);
            meta = std::move(mov_->meta);
            mastering = std::move(mov_->mastering);
            count = mov_->video->count;
            video_end = size;
            return;
        }
        require(get<uint32_t>(data, 8) == header_bytes && get<uint32_t>(data, 12) == entry_bytes,
                "unsupported ZXV1 intermediate header");
        video_end = master::video_end(data, size);
        meta.width = get<uint32_t>(data, 16);
        meta.height = get<uint32_t>(data, 20);
        meta.time_num = get<uint32_t>(data, 24);
        meta.time_den = get<uint32_t>(data, 28);
        count = get<uint64_t>(data, 32);
        start = payload_offset(count);
        require(get<uint64_t>(data, 48) == start && start < video_end, "invalid clip directory");
        for (size_t i = 0; i < fields.size(); ++i) {
            const auto token = std::span(data).subspan(field_offset + i * field_bytes, field_bytes);
            const auto end = std::find(token.begin(), token.end(), 0);
            require(end != token.end() && zeros(std::span(end, token.end())), "invalid clip metadata");
            meta.tags[i].assign(token.begin(), end);
        }
        meta.describe_layout();
        require(get<uint64_t>(data, 40) == meta.frame_bytes, "incorrect frame byte count");
        if (video_end < size) mastering = master::parse_tail(range(video_end, size - video_end));
    }

    Bytes owned_;
    View view_;
    std::unique_ptr<zxv1::mov::Index> mov_;
    mutable std::mutex scratch_mutex_;
    mutable std::unique_ptr<zxv1::ReaderDecodeScratch> idle_scratch_;
};

} // namespace zxdec_video
