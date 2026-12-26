// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../../tile/read_pool.hpp"

namespace zxv1::clip {

// On an I/O or decode error, let active windows unwind and skip all later
// ranges. WorkPool joins every participant before rethrowing to the stager.
template<class F>
void run_mapped_jobs(unsigned workers, size_t count, F job) {
    zx_tile::WorkPool pool;
    std::atomic<bool> cancelled{false};
    pool.run(workers, count, [&](unsigned w, size_t index) {
        if (cancelled.load(std::memory_order_relaxed)) return;
        try { job(w, index); }
        catch (...) {
            cancelled.store(true, std::memory_order_relaxed);
            throw;
        }
    });
}

} // namespace zxv1::clip
