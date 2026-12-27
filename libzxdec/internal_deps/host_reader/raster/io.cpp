// SPDX-License-Identifier: Apache-2.0
#include "internal.hpp"
#include "hardware/desktop_budget.hpp"

#include <cstdlib>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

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

#if defined(_WIN32)
void Source::CloseFile::operator()(void* handle) const noexcept { CloseHandle(handle); }

Source::Source(const Path& path) {
    const auto handle = CreateFileW(path.c_str(), GENERIC_READ,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                    nullptr, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    require(handle != INVALID_HANDLE_VALUE, ZXI_IO_ERROR, "Could not open the input file");
    file.reset(handle);
    require(GetFileType(handle) == FILE_TYPE_DISK, ZXI_IO_ERROR, "Input path is not a regular file");
    LARGE_INTEGER length{};
    require(GetFileSizeEx(handle, &length) && length.QuadPart >= 0, ZXI_IO_ERROR,
            "Could not determine input length");
    size = static_cast<uint64_t>(length.QuadPart);
}
#else
Source::Source(const Path& path) {
    fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    require(fd >= 0, ZXI_IO_ERROR, "Could not open the input file");
    struct stat st{};
    if (fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 0) {
        ::close(fd);
        fd = -1;
        require(false, ZXI_IO_ERROR, "Could not determine input length");
    }
    size = static_cast<uint64_t>(st.st_size);
#ifdef POSIX_FADV_SEQUENTIAL
    if (size >= 256u * 1024u) (void)::posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#endif
}

Source::~Source() {
    if (fd >= 0) ::close(fd);
}
#endif

Source::Source(uint64_t length, std::function<void(uint64_t, Mutable)> read)
    : size(length), callback(std::move(read)) {}

void Source::read(uint64_t at, Mutable destination) const {
    if (destination.empty()) return;
    require(at <= size && destination.size() <= size - at, ZXI_CORRUPT, "Read exceeds source size");
    if (callback) { callback(at, destination); return; }
    if (!memory.empty()) {
        std::memcpy(destination.data(), memory.data() + host_size(at), destination.size());
        return;
    }
#if defined(_WIN32)
    while (!destination.empty()) {
        OVERLAPPED position{};
        position.Offset = static_cast<DWORD>(at);
        position.OffsetHigh = static_cast<DWORD>(at >> 32);
        const auto count = static_cast<DWORD>(std::min<size_t>(destination.size(), 1u << 30));
        DWORD received = 0;
        require(ReadFile(file.get(), destination.data(), count, &received, &position) && received > 0,
                ZXI_IO_ERROR, "Could not read the requested input bytes");
        destination = destination.subspan(received);
        at += received;
    }
#else
    constexpr auto limit = static_cast<uint64_t>(std::numeric_limits<off_t>::max());
    require(at <= limit && destination.size() <= limit - at, ZXI_IO_ERROR,
            "Read exceeds the platform offset limit");
    auto* dest = destination.data();
    size_t remaining = destination.size();
    while (remaining > 0) {
        const auto chunk = std::min(remaining, static_cast<size_t>(std::numeric_limits<ssize_t>::max()));
        const ssize_t got = ::pread(fd, dest, chunk, static_cast<off_t>(at));
        if (got < 0 && errno == EINTR) continue;
        require(got > 0, ZXI_IO_ERROR, "Could not read the requested input bytes");
        const auto n = static_cast<size_t>(got);
        dest += n;
        at += n;
        remaining -= n;
    }
#endif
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

View Slice::get_into(uint64_t at, size_t bytes, std::unique_ptr<Byte[]>& scratch, size_t& capacity) const {
    require(at <= size && bytes <= size - at, ZXI_CORRUPT, "Byte range exceeds the stream");
    if (!bytes) return {};
    if (!source->memory.empty()) return source->memory.subspan(host_size(offset + at), bytes);
    require(bytes <= static_cast<uint64_t>(std::numeric_limits<std::streamsize>::max()),
            ZXI_UNSUPPORTED, "Read exceeds the platform stream limit");
    if (capacity < bytes) {
        scratch.reset();
        capacity = 0;
        require(zx_hw::memory_profile().fits(bytes), ZXI_OUT_OF_MEMORY, "Raster read exceeds available memory budget");
        scratch = std::make_unique_for_overwrite<Byte[]>(bytes);
        capacity = bytes;
    }
    source->read(offset + at, {scratch.get(), bytes});
    return {scratch.get(), bytes};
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

