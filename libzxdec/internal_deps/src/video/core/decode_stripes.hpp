// SPDX-License-Identifier: Apache-2.0
// Included in the frame codec's private namespace.
inline unsigned plane_budget(unsigned requested, size_t plane, size_t planes) {
    if (planes == 1) return requested;
    if (requested <= 4 || requested <= planes) return 1;
    return unsigned(requested / planes + (plane < requested % planes));
}

// Each job owns a contiguous range. The caller runs job zero and joins all
// children before returning, including on failure to start a worker.
template<class Task> void decode_ranges(size_t count, unsigned budget, const Task& task, zx_tile::WorkPool* pool=nullptr) {
    const size_t lanes = std::min<size_t>(count, budget);
    if (lanes <= 1) { task(0, count); return; }
    auto range = [&](size_t lane) {
        const size_t base = count / lanes, extra = count % lanes;
        const size_t first = base * lane + std::min(lane, extra);
        task(first, first + base + (lane < extra));
    };
    if (pool) {
        // WorkPool already owns exception slots and joins all workers.
        pool->run(unsigned(lanes),lanes,[&](unsigned,size_t lane){range(lane);});
        return;
    }
    std::vector<std::exception_ptr> errors(lanes);
    auto run = [&](size_t lane) {
        try { range(lane); }
        catch (...) { errors[lane] = std::current_exception(); }
    };
    {
        std::vector<zxv1::JoiningThread> threads;
        threads.reserve(lanes - 1);
        for (size_t i = 1; i < lanes; ++i) threads.emplace_back([&, i] { run(i); });
        run(0);
    }
    for (const auto& e : errors) if (e) std::rethrow_exception(e);
}
