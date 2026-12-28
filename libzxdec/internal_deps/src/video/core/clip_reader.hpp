// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "clip_decode.hpp"
#include "mov_decode.hpp"
#include "file_window.hpp"

namespace zxv1::clip {
class RawInput : public FileMapping {
    Read view_;
public:
    RawInput(const fs::path& path, uint64_t bytes, [[maybe_unused]] bool stream = false)
        : FileMapping(path, bytes), view_(*this, 0, bytes) {
#ifndef _WIN32
        if (!stream) release_descriptor();
#endif
    }

    std::span<const uint8_t> range(uint64_t offset, uint64_t length) const {
        const auto data = view_.bytes();
        require(offset <= data.size() && length <= data.size() - offset, "mapped range exceeds file length");
        return data.subspan(size_t(offset), size_t(length));
    }

    std::span<const uint8_t> frame(uint64_t index, uint64_t frame_bytes) const {
        return range(index * frame_bytes, frame_bytes);
    }
};

class Reader {
public:
    explicit Reader(const fs::path& path, [[maybe_unused]] bool stream = false) : size_(fs::file_size(path)), input_(path, size_, stream) {
        require(size_ >= header_bytes && size_ <= max_offset, "invalid clip file length");
        const auto data = input_.range(0, header_bytes);
        if (!std::equal(signature.begin(), signature.end(), data.begin())) {
            mov_ = std::make_unique<mov::Index>();
            mov_->parse(input_.range(0, size_));
            meta = std::move(mov_->meta);
            mastering = std::move(mov_->mastering);
            count = mov_->video->count;
            video_end = size_; // Batch overlap checks must cover the complete mapping.
            return;
        }
        require(get<uint32_t>(data, 8) == header_bytes && get<uint32_t>(data, 12) == entry_bytes,
                "unsupported ZXV1 intermediate header");
        video_end = master::video_end(data, size_);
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
        if (video_end < size_) mastering = master::parse_tail(input_.range(video_end, size_ - video_end));
    }

    Entry entry(uint64_t index) const {
        require(index < count, "frame index out of range");
        if (mov_) {
            const auto& table = *mov_->video;
            const auto chunk = table.chunks[index];
            return {uint64_t(chunk.data() - table.file.data()), chunk.size(), table.times[index]};
        }
        const auto data = input_.range(header_bytes + index * entry_bytes, entry_bytes);
        Entry e{get<uint64_t>(data, 0), get<uint64_t>(data, 8),
                {std::bit_cast<int64_t>(get<uint64_t>(data, 16)), std::bit_cast<int64_t>(get<uint64_t>(data, 24))}};
        require(e.offset >= start && e.offset < video_end && e.size && e.size <= video_end - e.offset &&
                e.size <= meta.frame_bytes + 65536 && e.time.duration >= 0, "invalid frame index entry");
        return e;
    }

    std::span<const uint8_t> packet(const Entry& entry) const {
        return input_.range(entry.offset, entry.size);
    }

    std::vector<Entry> index() const {
        std::vector<Entry> entries;
        walk_index([&](const Entry& item) { entries.push_back(item); });
        return entries;
    }

    void validate_index() const { walk_index([](const Entry&) {}); }

private:
    template<class Visitor> void walk_index(Visitor visit) const {
        if (mov_) {
            for (uint64_t i = 0; i < count; ++i) visit(entry(i));
            return; // MOV extents were validated at open, including interleaved PCM.
        }
        auto end = start;
        for (uint64_t i = 0; i < count; ++i) {
            const auto e = entry(i);
            require(e.offset == end, "frame payloads are out of order");
            end += e.size;
            visit(e);
        }
        require_end(end);
    }

public:
    void require_end(uint64_t end) const { require(end == video_end, "trailing video data"); }

    std::span<const uint8_t> video() const { return input_.range(0, video_end); }

    std::span<const uint8_t> pcm(size_t i) const {
        require(!mov_, "use read_pcm for chunked MOV audio");
        require(i < mastering.tracks.size(), "PCM track index out of range");
        const auto& track = mastering.tracks[i];
        return input_.range(video_end + track.offset, track.bytes());
    }

    const RawInput& mapping() const { return input_; }
    bool is_mov() const { return bool(mov_); }

    void read_pcm(size_t i, size_t offset, std::span<uint8_t> dst) const {
        if (!mov_) {
            const auto src=pcm(i);
            require(offset<=src.size() && dst.size()<=src.size()-offset, "short PCM data");
            if(!dst.empty())std::memcpy(dst.data(), src.data()+offset, dst.size());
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
        require(remaining.empty(), "short PCM data");
        if (!audio.little) {
            require(dst.size()%3 == 0, "partial in24 sample");
            for (size_t j=0; j<dst.size(); j+=3) std::swap(dst[j], dst[j+2]);
        }
    }

    Metadata meta;
    uint64_t count{}, start{}, video_end{};
    master::Manifest mastering;

private:
    uint64_t size_;
    RawInput input_;
    std::unique_ptr<mov::Index> mov_;
};

} // namespace zxv1::clip
