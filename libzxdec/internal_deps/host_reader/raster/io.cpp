// SPDX-License-Identifier: Apache-2.0
#include "internal.hpp"
#include "hardware/desktop_budget.hpp"

#include <cstdlib>

namespace zxi {
Settings settings(const zxi_options* supplied) {
    const zxi_options options = supplied ? *supplied : zxi_options{};
    require(options.effort <= ZXI_COMPACT && options.threads <= 64, ZXI_INVALID_ARGUMENT,
            "Use Fast or Compact and a thread count of 0 to 64");
    const auto workers=zx_graphics::startup_profile().worker_limit(0,options.threads ? options.threads : 16u);
    return {options.effort, workers, options.stripe_rows};
}

bool valid_utf8(std::string_view text) {
    for (size_t i = 0; i < text.size();) {
        const auto head = Byte(text[i++]);
        if (head < 128) {
            if (head == 0) return false;
            continue;
        }
        const unsigned tail = head >= 0xf0 ? 3 : head >= 0xe0 ? 2 : 1;
        if (head < 0xc2 || head > 0xf4 || tail > text.size() - i) return false;
        unsigned value = head & (0x7fu >> (tail + 1));
        for (unsigned n = 0; n < tail; ++n) {
            const auto next = Byte(text[i++]);
            if ((next & 0xc0) != 0x80) return false;
            value = (value << 6) | (next & 0x3f);
        }
        constexpr unsigned minima[]{0, 0x80, 0x800, 0x10000};
        if (value < minima[tail] || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff))
            return false;
    }
    return true;
}

Path path_from_utf8(const char* utf8_path) {
    require(utf8_path && *utf8_path && valid_utf8(utf8_path), ZXI_INVALID_ARGUMENT, "Expected a UTF-8 path");
    const auto characters = std::strlen(utf8_path);
    return Path(std::u8string(reinterpret_cast<const char8_t*>(utf8_path), characters));
}

View byte_view(const void* data, size_t size) {
    require(data || !size, ZXI_INVALID_ARGUMENT, "Null pointer for a nonempty byte range");
    return {static_cast<const Byte*>(data), size};
}

zxi_buffer allocate(size_t size) {
    if (!size) return {};
    if (!zx_hw::memory_profile().fits(size)) throw std::bad_alloc();
    void* data = std::malloc(size);
    if (!data) throw std::bad_alloc();
    return {data, size};
}

zxi_buffer copy_out(View bytes) {
    auto out = allocate(bytes.size());
    if (out.size) std::memcpy(out.data, bytes.data(), out.size);
    return out;
}

void Release::operator()(void* data) const noexcept { std::free(data); }

Source::Source(const void* data, size_t length) : size(length), memory(byte_view(data, length)) {}

Source::Source(const Path& path) : file(path, std::ios::binary | std::ios::ate) {
    require(bool(file), ZXI_IO_ERROR, "Could not open the input file");
    const auto end = file.tellg();
    require(end >= std::streamoff{0}, ZXI_IO_ERROR, "Could not determine input length");
    size = static_cast<uint64_t>(static_cast<std::streamoff>(end));
}

Source::Source(uint64_t length, std::function<void(uint64_t, Mutable)> read)
    : size(length), callback(std::move(read)) {}

void Source::read(uint64_t at, Mutable destination) const {
    if (destination.empty()) return;
    if (callback) { callback(at, destination); return; }
    if (!memory.empty()) {
        std::memcpy(destination.data(), memory.data() + host_size(at), destination.size());
        return;
    }
    std::lock_guard lock(file_lock);
    file.clear();
    file.seekg(static_cast<std::streamoff>(at));
    const auto count = static_cast<std::streamsize>(destination.size());
    require(bool(file.read(reinterpret_cast<char*>(destination.data()), count)), ZXI_IO_ERROR,
            "Could not read the requested input bytes");
}

View Slice::get(uint64_t at, size_t bytes, Bytes& scratch) const {
    require(at <= size && bytes <= size - at, ZXI_CORRUPT, "Byte range exceeds the stream");
    if (!bytes) return {};
    if (!source->memory.empty()) return source->memory.subspan(host_size(offset + at), bytes);
    require(bytes <= static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()),
            ZXI_UNSUPPORTED, "Read exceeds the platform stream limit");
    scratch.resize(bytes);
    source->read(offset + at, scratch);
    return scratch;
}

Slice Slice::sub(uint64_t at, uint64_t bytes) const {
    require(at <= size && bytes <= size - at, ZXI_CORRUPT, "Substream exceeds the file");
    return {source, offset + at, bytes};
}

Slice memory_source(const void* data, size_t size) {
    return {std::make_shared<Source>(data, size), 0, size};
}

Slice file_source(const char* path) {
    auto source = std::make_shared<Source>(path_from_utf8(path));
    const auto size = source->size;
    return {std::move(source), 0, size};
}
}

