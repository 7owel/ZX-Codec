// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <thread>
#include <utility>
#if defined(ZX_TEST_THREAD_FAULT_INJECTION)
#include <atomic>
#include <chrono>
#include <system_error>
#endif

namespace zx_threads {
#if defined(ZX_TEST_THREAD_FAULT_INJECTION)
inline std::atomic<int> g_test_fail_spawn_at{0};
inline std::atomic<int> g_test_spawn_count{0};
inline std::atomic<int> g_test_delay_before_fail_ms{0};

inline void reset_spawn_fault(int fail_at_1based, int delay_ms = 0) noexcept {
    g_test_spawn_count.store(0, std::memory_order_release);
    g_test_delay_before_fail_ms.store(delay_ms, std::memory_order_release);
    g_test_fail_spawn_at.store(fail_at_1based, std::memory_order_release);
}
#endif

// These workers finish their assigned jobs without receiving a stop token.
class JoiningThread {
    std::thread worker_;
public:
    template<class F> explicit JoiningThread(F&& f) {
#if defined(ZX_TEST_THREAD_FAULT_INJECTION)
        const int target = g_test_fail_spawn_at.load(std::memory_order_acquire);
        if (target > 0) {
            const int idx = g_test_spawn_count.fetch_add(1, std::memory_order_acq_rel) + 1;
            if (idx == target) {
                const int d = g_test_delay_before_fail_ms.load(std::memory_order_acquire);
                if (d > 0) std::this_thread::sleep_for(std::chrono::milliseconds(d));
                throw std::system_error(std::make_error_code(std::errc::resource_unavailable_try_again),
                                        "injected thread creation failure");
            }
        }
#endif
        worker_ = std::thread(std::forward<F>(f));
    }
    JoiningThread(JoiningThread&&) noexcept = default;
    JoiningThread& operator=(JoiningThread&&) noexcept = default;
    ~JoiningThread() { if (worker_.joinable()) worker_.join(); }
};
}
