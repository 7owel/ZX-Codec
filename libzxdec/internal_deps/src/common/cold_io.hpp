// SPDX-License-Identifier: Apache-2.0
#pragma once
// Cross-platform read-only cold-disk I/O detection, sequential prefetching,
// and bounded high-queue-depth cache warming for mapped files.
// Pure read-only header: safe for R_exit read-only targets, zero PE TLS,
// zero extra DLL imports (resolves Win32 helpers from kernel32.dll on demand).

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>
#include <span>

#if !defined(ZX_WASM_SINGLE_THREAD)
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
#endif

namespace zx_cold_io {

struct MemoryRange {
    const void* addr = nullptr;
    size_t bytes = 0;
};

struct ByteSpan {
    uint64_t offset = 0;
    uint32_t length = 0;
};

#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
inline std::atomic<bool> g_test_force_cold{false};
inline std::atomic<bool> g_test_fail_alloc{false};
inline std::atomic<int> g_test_short_read_mode{0};
inline std::atomic<bool> g_test_force_sync_handle{false};
inline std::atomic<uint64_t> g_test_prefetch_calls{0};
inline std::atomic<uint64_t> g_test_prefetch_bytes{0};
inline std::atomic<uint64_t> g_test_warmer_calls{0};
inline std::atomic<uint64_t> g_test_sync_completions{0};
inline std::atomic<uint64_t> g_test_async_completions{0};
inline std::atomic<uint64_t> g_test_sync_short_rejects{0};
inline std::atomic<uint64_t> g_test_async_short_rejects{0};
inline std::atomic<uint64_t> g_test_max_inflight_bytes{0};
inline std::atomic<uint64_t> g_test_max_unread_bytes{0};
inline std::atomic<uint64_t> g_test_max_single_prefetch_bytes{0};
inline std::atomic<uint32_t> g_test_stall_task0_ms{0};
inline std::atomic<uint64_t> g_test_max_uncompleted_override{0};
inline std::atomic<uint64_t> g_test_max_unread_override{0};
inline std::atomic<uint64_t> g_test_window_bytes_override{0};

inline void test_record_max(std::atomic<uint64_t>& dst, uint64_t val) noexcept {
    uint64_t cur = dst.load(std::memory_order_relaxed);
    while (val > cur && !dst.compare_exchange_weak(cur, val, std::memory_order_relaxed)) {}
}

inline void test_reset_counters() noexcept {
    g_test_prefetch_calls.store(0, std::memory_order_relaxed);
    g_test_prefetch_bytes.store(0, std::memory_order_relaxed);
    g_test_warmer_calls.store(0, std::memory_order_relaxed);
    g_test_sync_completions.store(0, std::memory_order_relaxed);
    g_test_async_completions.store(0, std::memory_order_relaxed);
    g_test_sync_short_rejects.store(0, std::memory_order_relaxed);
    g_test_async_short_rejects.store(0, std::memory_order_relaxed);
    g_test_max_inflight_bytes.store(0, std::memory_order_relaxed);
    g_test_max_unread_bytes.store(0, std::memory_order_relaxed);
    g_test_max_single_prefetch_bytes.store(0, std::memory_order_relaxed);
}
#endif

#if defined(ZX_WASM_SINGLE_THREAD)

inline size_t page_size() noexcept { return 4096; }
inline bool is_memory_cold(std::span<const MemoryRange>) noexcept { return false; }
inline bool is_memory_cold(const void*, size_t) noexcept { return false; }
inline void prefetch_memory(std::span<const MemoryRange>) noexcept {}
inline void prefetch_memory(const void*, size_t) noexcept {}
inline void prefetch_window_blocking(const void*, size_t, const void* = nullptr, size_t = 0) noexcept {}
inline void prefetch_range_bounded(const void*, size_t, size_t = (8u << 20), const void* = nullptr, size_t = 0) noexcept {}

class MappedOverlappedWarmer {
public:
    MappedOverlappedWarmer() = default;
    bool warm_spans(const void*, size_t, std::span<const ByteSpan>, uint32_t = 32) const noexcept { return false; }
};

#else

namespace detail {

inline std::atomic<size_t> cached_page_size{0};

#if defined(_WIN32)
using PrefetchVirtualMemoryFn = BOOL(WINAPI*)(HANDLE, ULONG_PTR, PWIN32_MEMORY_RANGE_ENTRY, ULONG);
using GetMappedFileNameWFn = DWORD(WINAPI*)(HANDLE, LPVOID, LPWSTR, DWORD);

// Namespace-scope atomics avoid MSVC dynamic local-static TLS initialization.
inline std::atomic<uintptr_t> pfn_prefetch_vm{0};
inline std::atomic<uintptr_t> pfn_mapped_name{0};
inline std::atomic<int64_t> cached_qpc_freq{0};

inline PrefetchVirtualMemoryFn resolve_prefetch_vm() noexcept {
    uintptr_t raw = pfn_prefetch_vm.load(std::memory_order_acquire);
    if (raw == 0) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        FARPROC proc = k32 ? GetProcAddress(k32, "PrefetchVirtualMemory") : nullptr;
        raw = proc ? reinterpret_cast<uintptr_t>(proc) : uintptr_t(1);
        pfn_prefetch_vm.store(raw, std::memory_order_release);
    }
    return raw == uintptr_t(1) ? nullptr : reinterpret_cast<PrefetchVirtualMemoryFn>(raw);
}

inline GetMappedFileNameWFn resolve_mapped_name() noexcept {
    uintptr_t raw = pfn_mapped_name.load(std::memory_order_acquire);
    if (raw == 0) {
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        FARPROC proc = k32 ? GetProcAddress(k32, "K32GetMappedFileNameW") : nullptr;
        raw = proc ? reinterpret_cast<uintptr_t>(proc) : uintptr_t(1);
        pfn_mapped_name.store(raw, std::memory_order_release);
    }
    return raw == uintptr_t(1) ? nullptr : reinterpret_cast<GetMappedFileNameWFn>(raw);
}

inline int64_t qpc_freq() noexcept {
    int64_t f = cached_qpc_freq.load(std::memory_order_relaxed);
    if (f <= 0) {
        LARGE_INTEGER li{};
        QueryPerformanceFrequency(&li);
        f = li.QuadPart > 0 ? li.QuadPart : 10000000LL;
        cached_qpc_freq.store(f, std::memory_order_relaxed);
    }
    return f;
}

inline int64_t qpc_now() noexcept {
    LARGE_INTEGER li{};
    QueryPerformanceCounter(&li);
    return li.QuadPart;
}
#endif

inline void collect_sample_addrs(std::span<const MemoryRange> ranges,
                                 std::array<const uint8_t*, 4>& out,
                                 size_t& count) noexcept {
    count = 0;
    if (ranges.empty()) return;

    size_t valid_count = 0;
    size_t first_valid = 0;
    size_t last_valid = 0;
    for (size_t i = 0; i < ranges.size(); ++i) {
        if (ranges[i].addr && ranges[i].bytes > 0) {
            if (valid_count == 0) first_valid = i;
            last_valid = i;
            ++valid_count;
        }
    }
    if (valid_count == 0) return;

    auto push_unique = [&](const uint8_t* p) {
        if (count >= out.size()) return;
        for (size_t i = 0; i < count; ++i) {
            const uintptr_t a = reinterpret_cast<uintptr_t>(out[i]);
            const uintptr_t b = reinterpret_cast<uintptr_t>(p);
            const uintptr_t diff = a > b ? a - b : b - a;
            if (diff < 256u * 1024u) return;
        }
        out[count++] = p;
    };

    if (valid_count == 1) {
        const auto* base = static_cast<const uint8_t*>(ranges[first_valid].addr);
        const size_t len = ranges[first_valid].bytes;
        // Sample interior points rather than byte 0, which container open() may
        // have already touched via header/directory verification or 64 KiB readahead.
        if (len >= 512u * 1024u) {
            out[count++] = base + len / 4;
            push_unique(base + len / 2);
            push_unique(base + (len / 4) * 3);
            push_unique(base + len - 1);
        } else {
            out[count++] = base + len / 2;
        }
        return;
    }

    const size_t span_n = last_valid - first_valid + 1;
    const std::array<size_t, 4> picks = {
        first_valid,
        first_valid + span_n / 3,
        first_valid + (span_n * 2) / 3,
        last_valid,
    };
    for (size_t idx : picks) {
        // Walk to nearest valid entry if needed.
        while (idx <= last_valid && (!ranges[idx].addr || ranges[idx].bytes == 0)) ++idx;
        if (idx <= last_valid) {
            const auto* base = static_cast<const uint8_t*>(ranges[idx].addr);
            const size_t len = ranges[idx].bytes;
            // Sample midpoint of multi-page packets/bricks so header validation at
            // packet offset 0 (e.g. MOV frame header checks) never masks cold payloads.
            const auto* p = len >= 16384u ? (base + len / 2) : base;
            if (count == 0) out[count++] = p;
            else push_unique(p);
        }
    }
}

} // namespace detail

inline size_t page_size() noexcept {
    size_t sz = detail::cached_page_size.load(std::memory_order_relaxed);
    if (sz == 0) {
#if defined(_WIN32)
        SYSTEM_INFO info{};
        GetSystemInfo(&info);
        sz = info.dwPageSize ? size_t(info.dwPageSize) : 4096u;
#else
        const long p = sysconf(_SC_PAGESIZE);
        sz = p > 0 ? size_t(p) : 4096u;
#endif
        detail::cached_page_size.store(sz, std::memory_order_relaxed);
    }
    return sz;
}

inline bool is_memory_cold(std::span<const MemoryRange> ranges) noexcept {
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
    if (g_test_force_cold.load(std::memory_order_acquire)) return !ranges.empty();
#endif
    std::array<const uint8_t*, 4> samples{};
    size_t count = 0;
    detail::collect_sample_addrs(ranges, samples, count);
    if (count == 0) return false;

#if defined(__linux__)
    const size_t pg = page_size();
    bool mincore_ok = true;
    for (size_t i = 0; i < count; ++i) {
        const uintptr_t aligned = reinterpret_cast<uintptr_t>(samples[i]) & ~(pg - 1);
        unsigned char vec = 0;
        if (::mincore(reinterpret_cast<void*>(aligned), pg, &vec) == 0) {
            if ((vec & 1u) == 0) return true;
        } else {
            mincore_ok = false;
            break;
        }
    }
    if (mincore_ok) return false;
#endif

    // Cross-platform micro-timing probe (primary on Windows, fallback on non-Linux/seccomp).
    // Warm working-set or OS standby pages soft-fault in ~0.2-5 us each.
    // Cold PCIe 5.0 NVMe hard-faults in ~90-140 us; cold HDD hard-faults in 6,000-40,000 us.
    // Early-out after 1 sample if >= 500 us (HDD / slow SSD) or after 2 samples >= 45 us (fast NVMe).
#if defined(_WIN32)
    const int64_t freq = detail::qpc_freq();
    const int64_t thresh_single = (freq * 500LL) / 1000000LL;
    const int64_t thresh_nvme = (freq * 45LL) / 1000000LL;
    int slow_hits = 0;
    volatile uint8_t sink = 0;
    for (size_t i = 0; i < count; ++i) {
        const int64_t t0 = detail::qpc_now();
        sink = *samples[i];
        const int64_t dt = detail::qpc_now() - t0;
        if (dt >= thresh_single) return true;
        if (dt >= thresh_nvme) {
            if (++slow_hits >= 2) return true;
        }
    }
    (void)sink;
    return false;
#else
    using Clock = std::chrono::steady_clock;
    int slow_hits = 0;
    volatile uint8_t sink = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto t0 = Clock::now();
        sink = *samples[i];
        const auto us = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - t0).count();
        if (us >= 500) return true;
        if (us >= 45) {
            if (++slow_hits >= 2) return true;
        }
    }
    (void)sink;
    return false;
#endif
}

inline bool is_memory_cold(const void* ptr, size_t bytes) noexcept {
    if (!ptr || !bytes) return false;
    const MemoryRange r{ptr, bytes};
    return is_memory_cold({&r, 1});
}

inline void prefetch_memory(std::span<const MemoryRange> ranges) noexcept {
    if (ranges.empty()) return;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
    g_test_prefetch_calls.fetch_add(1, std::memory_order_relaxed);
    uint64_t tracked = 0;
    for (const auto& r : ranges) {
        if (r.addr && r.bytes) tracked += r.bytes;
    }
    g_test_prefetch_bytes.fetch_add(tracked, std::memory_order_relaxed);
    test_record_max(g_test_max_single_prefetch_bytes, tracked);
#endif
#if defined(_WIN32)
    auto fn = detail::resolve_prefetch_vm();
    if (!fn) return;
    const HANDLE proc = GetCurrentProcess();
    std::array<WIN32_MEMORY_RANGE_ENTRY, 64> stack_entries{};
    size_t n = 0;
    for (const auto& r : ranges) {
        if (r.addr && r.bytes) {
            stack_entries[n].VirtualAddress = const_cast<void*>(r.addr);
            stack_entries[n].NumberOfBytes = r.bytes;
            if (++n == stack_entries.size()) {
                fn(proc, n, stack_entries.data(), 0);
                n = 0;
            }
        }
    }
    if (n) fn(proc, n, stack_entries.data(), 0);
#elif defined(MADV_WILLNEED)
    const size_t pg = page_size();
    for (const auto& r : ranges) {
        if (!r.addr || !r.bytes) continue;
        const uintptr_t start = reinterpret_cast<uintptr_t>(r.addr);
        const uintptr_t aligned = start & ~(pg - 1);
        const size_t delta = size_t(start - aligned);
        const size_t len = (r.bytes + delta + pg - 1) & ~(pg - 1);
        (void)::madvise(reinterpret_cast<void*>(aligned), len, MADV_WILLNEED);
    }
#else
    (void)ranges;
#endif
}

inline void prefetch_memory(const void* ptr, size_t bytes) noexcept {
    if (!ptr || !bytes) return;
    const MemoryRange r{ptr, bytes};
    prefetch_memory({&r, 1});
}

// Prefetch a sequential window so its pages are resident before parallel workers
// touch them. On Windows, PrefetchVirtualMemory completes synchronously at high
// sequential throughput (~5.8 GB/s PCIe 5.0, ~114 MiB/s HDD). On POSIX/Linux,
// madvise(MADV_WILLNEED) is async, so we advise lookahead on the next window
// and sequentially touch one byte per page of the current window.
inline void prefetch_window_blocking(const void* ptr, size_t bytes,
                                     const void* next_ptr = nullptr,
                                     size_t next_bytes = 0) noexcept {
    if (!ptr || !bytes) return;
#if defined(_WIN32)
    (void)next_ptr;
    (void)next_bytes;
    prefetch_memory(ptr, bytes);
#else
    prefetch_memory(ptr, bytes);
    if (next_ptr && next_bytes) prefetch_memory(next_ptr, next_bytes);
    const size_t pg = page_size();
    const auto* p = static_cast<const uint8_t*>(ptr);
    volatile uint8_t sink = 0;
    for (size_t off = 0; off < bytes; off += pg) sink = p[off];
    sink = p[bytes - 1];
    (void)sink;
#endif
}

// Segment oversized sequential ranges so no single OS prefetch call exceeds max_chunk.
inline void prefetch_range_bounded(const void* ptr, size_t bytes,
                                   size_t max_chunk = (8u << 20),
                                   const void* next_ptr = nullptr,
                                   size_t next_bytes = 0) noexcept {
    if (!ptr || !bytes) return;
    if (!max_chunk) max_chunk = (8u << 20);
    if (bytes <= max_chunk) {
        prefetch_window_blocking(ptr, bytes, next_ptr, next_bytes);
        return;
    }
    const auto* base = static_cast<const uint8_t*>(ptr);
    size_t off = 0;
    while (off < bytes) {
        const size_t chunk = std::min(max_chunk, bytes - off);
        const bool is_last = (off + chunk >= bytes);
        prefetch_window_blocking(base + off, chunk,
                                 is_last ? next_ptr : nullptr,
                                 is_last ? next_bytes : 0);
        off += chunk;
    }
}

// High-queue-depth async cache warmer for sparse cold mapped-file reads.
// On Windows, re-opens the backing file of a mapped view via K32GetMappedFileNameW
// + \\?\GLOBALROOT\... with FILE_FLAG_OVERLAPPED and dispatches up to QD=32
// concurrent ReadFile IRPs into a bounded <= 8 MiB scratch buffer, populating
// the OS page cache shared with MapViewOfFile at full NVMe / SATA NCQ depth.
// Falls back cleanly to PrefetchVirtualMemory / madvise if unavailable.
class MappedOverlappedWarmer {
public:
    MappedOverlappedWarmer() = default;
    MappedOverlappedWarmer(const MappedOverlappedWarmer&) = delete;
    MappedOverlappedWarmer& operator=(const MappedOverlappedWarmer&) = delete;

#if defined(_WIN32)
    ~MappedOverlappedWarmer() { close(); }

    void close() noexcept {
        for (uint32_t i = 0; i < event_count_; ++i) {
            if (events_[i]) {
                CloseHandle(events_[i]);
                events_[i] = nullptr;
            }
        }
        event_count_ = 0;
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
        attempted_ = false;
        base_ = nullptr;
        size_ = 0;
    }

    bool prepare(const void* mapped_base, size_t mapped_bytes) const noexcept {
        if (handle_ != INVALID_HANDLE_VALUE && base_ == mapped_base && size_ == mapped_bytes) return true;
        if (attempted_ && base_ == mapped_base && size_ == mapped_bytes) return false;
        if (handle_ != INVALID_HANDLE_VALUE) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
        attempted_ = true;
        base_ = mapped_base;
        size_ = mapped_bytes;
        if (!mapped_base || !mapped_bytes) return false;
        auto fn = detail::resolve_mapped_name();
        if (!fn) return false;
        constexpr wchar_t kPrefix[] = L"\\\\?\\GLOBALROOT";
        constexpr size_t kPrefixLen = (sizeof(kPrefix) / sizeof(wchar_t)) - 1;
        std::array<wchar_t, kPrefixLen + 1024> global_path{};
        std::memcpy(global_path.data(), kPrefix, kPrefixLen * sizeof(wchar_t));
        const DWORD len = fn(GetCurrentProcess(), const_cast<void*>(mapped_base),
                             global_path.data() + kPrefixLen,
                             DWORD(global_path.size() - kPrefixLen - 1));
        if (len == 0 || len >= global_path.size() - kPrefixLen - 1) return false;
        global_path[kPrefixLen + len] = L'\0';
        DWORD flags = FILE_FLAG_OVERLAPPED;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
        if (g_test_force_sync_handle.load(std::memory_order_acquire)) flags = FILE_ATTRIBUTE_NORMAL;
#endif
        HANDLE h = CreateFileW(global_path.data(), GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                               nullptr, OPEN_EXISTING, flags, nullptr);
        if (h == INVALID_HANDLE_VALUE) return false;
        LARGE_INTEGER fsz{};
        if (!GetFileSizeEx(h, &fsz) || fsz.QuadPart < 0 || uint64_t(fsz.QuadPart) < mapped_bytes) {
            CloseHandle(h);
            return false;
        }
        handle_ = h;
        return true;
    }

    bool warm_spans(const void* mapped_base, size_t mapped_bytes,
                    std::span<const ByteSpan> spans, uint32_t max_qd = 32) const noexcept {
        if (spans.empty()) return true;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
        g_test_warmer_calls.fetch_add(1, std::memory_order_relaxed);
#endif
        if (!prepare(mapped_base, mapped_bytes)) return false;

        constexpr uint32_t kMaxChunk = 256u * 1024u;
        // Split oversized spans on the fly into <= 256 KiB pieces (zero vector heap allocs)
        // and cap scratch RAM <= 8 MiB with strict nothrow allocation.
        try {
            uint32_t slot_bytes = 0;
            uint64_t total_ops = 0;
            uint64_t total_span_bytes = 0;
            for (const auto& sp : spans) {
                if (!sp.length || sp.offset >= mapped_bytes || sp.length > mapped_bytes - sp.offset) continue;
                const uint64_t chunks = (uint64_t(sp.length) + kMaxChunk - 1u) / kMaxChunk;
                total_ops += chunks;
                total_span_bytes += sp.length;
                const uint32_t first_chunk = std::min(sp.length, kMaxChunk);
                if (first_chunk > slot_bytes) slot_bytes = first_chunk;
            }
            if (total_ops == 0) return true;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
            test_record_max(g_test_max_single_prefetch_bytes, total_span_bytes);
#else
            (void)total_span_bytes;
#endif
            const uint32_t qd = std::min<uint32_t>(std::max<uint32_t>(1u, max_qd),
                                                   uint32_t(std::min<uint64_t>(32u, total_ops)));
            while (event_count_ < qd) {
                HANDLE ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
                if (!ev) return false;
                events_[event_count_++] = ev;
            }
            const size_t total_scratch = size_t(qd) * slot_bytes;
            if (scratch_cap_ < total_scratch) {
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                if (g_test_fail_alloc.load(std::memory_order_acquire)) return false;
#endif
                // Release old scratch before allocating a larger buffer so instantaneous peak stays <= 8 MiB.
                scratch_.reset();
                scratch_cap_ = 0;
                uint8_t* raw = new (std::nothrow) uint8_t[total_scratch];
                if (!raw) return false;
                scratch_.reset(raw);
                scratch_cap_ = total_scratch;
            }

            size_t cur_span = 0;
            uint64_t cur_off = 0;
            uint32_t cur_rem = 0;
            auto next_op = [&](ByteSpan& out) noexcept -> bool {
                while (cur_rem == 0) {
                    if (cur_span >= spans.size()) return false;
                    const auto& sp = spans[cur_span++];
                    if (!sp.length || sp.offset >= mapped_bytes || sp.length > mapped_bytes - sp.offset) continue;
                    cur_off = sp.offset;
                    cur_rem = sp.length;
                }
                const uint32_t n = std::min(cur_rem, kMaxChunk);
                out = {cur_off, n};
                cur_off += n;
                cur_rem -= n;
                return true;
            };

            struct Slot {
                OVERLAPPED ov{};
                uint32_t expected = 0;
                bool active = false;
                bool pending = false;
            };
            std::array<Slot, 32> slots{};

            struct Guard {
                HANDLE h;
                std::array<Slot, 32>& slots;
                uint32_t qd;
                ~Guard() {
                    for (uint32_t i = 0; i < qd; ++i) {
                        if (slots[i].active && slots[i].pending) {
                            CancelIoEx(h, &slots[i].ov);
                            DWORD dummy = 0;
                            GetOverlappedResult(h, &slots[i].ov, &dummy, TRUE);
                            slots[i].pending = false;
                            slots[i].active = false;
                        }
                    }
                }
            } guard{handle_, slots, qd};

            auto submit = [&](uint32_t s, const ByteSpan& op) noexcept -> bool {
                Slot& slot = slots[s];
                slot.ov = {};
                slot.ov.hEvent = events_[s];
                slot.ov.Offset = DWORD(op.offset);
                slot.ov.OffsetHigh = DWORD(op.offset >> 32);
                slot.expected = op.length;
                slot.active = true;
                slot.pending = false;
                DWORD got = 0;
                uint8_t* dst = scratch_.get() + size_t(s) * slot_bytes;
                if (!::ReadFile(handle_, dst, op.length, &got, &slot.ov)) {
                    if (GetLastError() == ERROR_IO_PENDING) {
                        slot.pending = true;
                    } else {
                        slot.active = false;
                        return false;
                    }
                } else {
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                    g_test_sync_completions.fetch_add(1, std::memory_order_relaxed);
                    const int sr = g_test_short_read_mode.load(std::memory_order_acquire);
                    if ((sr == 1 || sr == 3) && got > 0) --got;
#endif
                    if (got != slot.expected) {
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                        g_test_sync_short_rejects.fetch_add(1, std::memory_order_relaxed);
#endif
                        slot.active = false;
                        return false;
                    }
                }
                return true;
            };

            uint32_t inflight = 0;
            ByteSpan op{};
            for (uint32_t s = 0; s < qd && next_op(op); ++s) {
                if (!submit(s, op)) return false;
                ++inflight;
            }
            uint32_t cur = 0;
            while (inflight > 0) {
                Slot& slot = slots[cur];
                if (slot.active) {
                    if (slot.pending) {
                        DWORD got = 0;
                        const BOOL ok = GetOverlappedResult(handle_, &slot.ov, &got, TRUE);
                        slot.pending = false;
                        slot.active = false;
                        --inflight;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                        g_test_async_completions.fetch_add(1, std::memory_order_relaxed);
                        const int sr = g_test_short_read_mode.load(std::memory_order_acquire);
                        if (ok && (sr == 2 || sr == 3) && got > 0) --got;
#endif
                        if (!ok || got != slot.expected) {
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                            g_test_async_short_rejects.fetch_add(1, std::memory_order_relaxed);
#endif
                            return false;
                        }
                    } else {
                        slot.active = false;
                        --inflight;
                    }
                    if (next_op(op)) {
                        if (!submit(cur, op)) return false;
                        ++inflight;
                    }
                }
                cur = (cur + 1) % qd;
            }
            return true;
        } catch (...) {
            return false;
        }
    }

private:
    mutable HANDLE handle_ = INVALID_HANDLE_VALUE;
    mutable bool attempted_ = false;
    mutable const void* base_ = nullptr;
    mutable size_t size_ = 0;
    mutable std::array<HANDLE, 32> events_{};
    mutable uint32_t event_count_ = 0;
    mutable std::unique_ptr<uint8_t[]> scratch_;
    mutable size_t scratch_cap_ = 0;
#else
    ~MappedOverlappedWarmer() = default;

    bool warm_spans(const void* mapped_base, size_t mapped_bytes,
                    std::span<const ByteSpan> spans, uint32_t = 32) const noexcept {
        if (!mapped_base || !mapped_bytes || spans.empty()) return true;
        const auto* base = static_cast<const uint8_t*>(mapped_base);
        const size_t pg = page_size();
#if defined(MADV_WILLNEED)
        for (const auto& sp : spans) {
            if (!sp.length || sp.offset >= mapped_bytes || sp.length > mapped_bytes - sp.offset) continue;
            const uintptr_t start = reinterpret_cast<uintptr_t>(base + sp.offset);
            const uintptr_t aligned = start & ~(pg - 1);
            const size_t delta = size_t(start - aligned);
            const size_t len = (size_t(sp.length) + delta + pg - 1) & ~(pg - 1);
            (void)::madvise(reinterpret_cast<void*>(aligned), len, MADV_WILLNEED);
        }
        return true;
#else
        (void)base;
        (void)pg;
        return false;
#endif
    }
#endif
};

#endif

} // namespace zx_cold_io
