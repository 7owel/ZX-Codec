// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "zxi_capi.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace zxi {
using Byte = uint8_t;
using Bytes = std::vector<Byte>;
using View = std::span<const Byte>;
using Mutable = std::span<Byte>;
using Path = std::filesystem::path;

struct Error : std::runtime_error {
    zxi_status status;
    Error(zxi_status code, const char* message) : std::runtime_error(message), status(code) {}
};

inline void require(bool valid, zxi_status status, const char* message) {
    if (!valid) throw Error(status, message);
}

inline uint64_t le(View data, size_t offset, size_t width) {
    uint64_t result = 0;
    for (size_t n = 0; n < width; ++n) result |= uint64_t(data[offset+n]) << (8*n);
    return result;
}

template<class Integer>
Integer add(Integer a, Integer b) {
    require(b <= std::numeric_limits<Integer>::max() - a, ZXI_UNSUPPORTED, "Byte range is too large");
    return a + b;
}

inline size_t product(size_t a, size_t b) {
    require(!a || b <= SIZE_MAX / a, ZXI_UNSUPPORTED, "Pixel buffer is too large");
    return a * b;
}

inline size_t host_size(uint64_t n) {
    require(n <= SIZE_MAX, ZXI_UNSUPPORTED, "Stream is too large for this address space");
    return static_cast<size_t>(n);
}

constexpr uint32_t max_dimension = 300000;
constexpr size_t mib = size_t{1} << 20;

struct Settings {
    uint32_t effort, threads, stripe_rows;
};

Settings settings(const zxi_options* options);

template<class Job>
void parallel(uint32_t count, uint32_t threads, const Job& job, bool share_threads = false) {
    if (!count) return;
    const auto workers = std::min(count, threads);
    const auto inner = share_threads ? threads / workers : 1u;
    if (workers == 1) {
        for (uint32_t i = 0; i < count; ++i) job(i, inner);
        return;
    }
    std::atomic<uint64_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex failure_lock;
    std::exception_ptr failure;
    auto work = [&] {
        try {
            while (!failed.load(std::memory_order_relaxed)) {
                const auto i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= count) break;
                job(static_cast<uint32_t>(i), inner);
            }
        } catch (...) {
            std::lock_guard lock(failure_lock);
            if (!failure) failure = std::current_exception();
            failed.store(true, std::memory_order_relaxed);
        }
    };
    {
        struct JoinGuard {
            std::vector<std::thread> threads;
            ~JoinGuard() noexcept {
                for (auto& t : threads) {
                    if (t.joinable()) t.join();
                }
            }
        } pool;
        pool.threads.reserve(workers - 1);
        try {
            for (uint32_t i = 1; i < workers; ++i) pool.threads.emplace_back(work);
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
        work();
    }
    if (failure) std::rethrow_exception(failure);
}

template<class StateFactory, class Job>
void parallel_with_state(uint32_t count, uint32_t threads, StateFactory&& make_state, const Job& job) {
    if (!count) return;
    const auto workers = std::min(count, threads);
    if (workers == 1) {
        auto state = make_state();
        for (uint32_t i = 0; i < count; ++i) job(i, state);
        return;
    }
    std::atomic<uint64_t> next{0};
    std::atomic<bool> failed{false};
    std::mutex failure_lock;
    std::exception_ptr failure;
    auto work = [&] {
        try {
            auto state = make_state();
            while (!failed.load(std::memory_order_relaxed)) {
                const auto i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= count) break;
                job(static_cast<uint32_t>(i), state);
            }
        } catch (...) {
            std::lock_guard lock(failure_lock);
            if (!failure) failure = std::current_exception();
            failed.store(true, std::memory_order_relaxed);
        }
    };
    {
        struct JoinGuard {
            std::vector<std::thread> threads;
            ~JoinGuard() noexcept {
                for (auto& t : threads) {
                    if (t.joinable()) t.join();
                }
            }
        } pool;
        pool.threads.reserve(workers - 1);
        try {
            for (uint32_t i = 1; i < workers; ++i) pool.threads.emplace_back(work);
        } catch (...) {
            failed.store(true, std::memory_order_relaxed);
            throw;
        }
        work();
    }
    if (failure) std::rethrow_exception(failure);
}

bool valid_utf8(std::string_view text);
Path path_from_utf8(const char* utf8_path);
View byte_view(const void* data, size_t size);
zxi_buffer allocate(size_t size);
zxi_buffer copy_out(View bytes);
struct Release { void operator()(void* data) const noexcept; };
using Allocation = std::unique_ptr<void, Release>;

struct Source {
    Source(const void* data, size_t size);
    explicit Source(const Path& path);
    Source(uint64_t length, std::function<void(uint64_t, Mutable)> read);
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;
#if !defined(_WIN32)
    ~Source();
#endif
    void read(uint64_t at, Mutable destination) const;
    uint64_t size = 0;
    View memory;
    std::function<void(uint64_t, Mutable)> callback;
    std::shared_ptr<Bytes> backing;
#if defined(_WIN32)
    struct CloseFile { void operator()(void*) const noexcept; };
    std::unique_ptr<void, CloseFile> file;
#else
    int fd = -1;
#endif
};

struct Slice {
    std::shared_ptr<Source> source;
    uint64_t offset, size;
    View get(uint64_t at, size_t bytes, Bytes& scratch) const;
    View get_into(uint64_t at, size_t bytes, std::unique_ptr<Byte[]>& scratch, size_t& capacity) const;
    Slice sub(uint64_t at, uint64_t bytes) const;
};

Slice memory_source(const void* data, size_t size);
Slice file_source(const char* path);
void clear_last_error() noexcept;
void set_last_error(const char* message) noexcept;

struct Destination { Mutable bytes; size_t stride; };

void validate_layout(uint32_t w, uint32_t h, uint32_t channels, uint32_t depth,
                     uint32_t alpha, zxi_status invalid);
size_t pixel_bytes(uint32_t channels, uint32_t depth);
size_t row_bytes(uint32_t width, uint32_t channels, uint32_t depth);
size_t span_length(size_t stride, size_t row, uint32_t height);
Destination destination_for(void* data, size_t length, size_t stride,
                            uint32_t width, uint32_t height, size_t pixel_size);
zxi_rect region_for(uint32_t width, uint32_t height, const zxi_rect* region);

class Raster {
public:
    explicit Raster(Slice data);
    void read(const zxi_rect& region, const Settings& options, const Destination& destination,
              zxi_read_stats* stats) const;

    zxi_image_info info{};
    Bytes icc;
    zx_image_metadata display_metadata{};
    uint64_t metadata_bytes = 0;
private:
    struct Part { uint64_t offset; size_t bytes; };
    struct Job { uint32_t index; zxi_rect bounds; };
    struct WorkerScratch;
    void decode(const Job&, const zxi_rect&, const Destination&, WorkerScratch&) const;

    Slice data_;
    bool tiled_ = false;
    uint32_t tile_columns_ = 0, tile_width_ = 0;
    Byte mode_ = 0;
    std::vector<Part> parts_;
};

template<class Read>
zxi_image allocate_image(zxi_image_info info, View icc, const Read& read) {
    const auto stride = row_bytes(info.width, info.channels, info.depth);
    const auto length = product(stride, info.height);
    auto pixels = allocate(length);
    Allocation keep_pixels(pixels.data);
    auto profile = copy_out(icc);
    Allocation keep_profile(profile.data);
    read(Destination{Mutable(static_cast<Byte*>(pixels.data), length), stride});
    keep_pixels.release();
    keep_profile.release();
    return {info, pixels, profile};
}
}

