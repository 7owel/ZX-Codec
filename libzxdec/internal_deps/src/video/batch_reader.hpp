// SPDX-License-Identifier: Apache-2.0
// Private to zxv1_capi.cpp. Source mappings and the output are borrowed only
// while read() is active. Pool threads retain their own scratch across calls.
struct zxv1_batch {
    void start(uint32_t workers) {
        threads.reserve(workers);
        for (uint32_t i = 0; i < workers; ++i)
            threads.emplace_back([this, i] { worker(i); });
    }

    ~zxv1_batch() {
        {
            std::lock_guard lock(queue_mutex);
            stopping = true;
        }
        ready.notify_all();
        for (auto& thread : threads) thread.join();
    }

    void read(const zxv1_batch_item *items, size_t count, void *output,
              size_t capacity, size_t stride) {
        std::lock_guard call_lock(call_mutex);
        if (!count) return;
        arg(items && count <= SIZE_MAX / sizeof(*items), "invalid batch item array");
        const auto item_address = reinterpret_cast<uintptr_t>(items);
        arg(item_address % alignof(zxv1_batch_item) == 0 &&
            count * sizeof(*items) <= UINTPTR_MAX - item_address, "invalid batch item range");
        const auto& first = reader(items[0].reader).meta;
        const auto bytes = static_cast<size_t>(first.frame_bytes);
        check_raw(first, output);
        if (!stride) stride = bytes;
        arg(stride >= bytes, "batch frame stride smaller than frame bytes");
        arg(count == 1 || first.bits <= 8 || stride % 2 == 0,
            "high-depth video requires an even multi-frame stride");
        arg(count - 1 <= (SIZE_MAX - bytes) / stride, "batch output range overflows");
        const size_t extent = (count - 1) * stride + bytes;
        check(capacity >= extent, ZXV1_BUFFER_TOO_SMALL, "insufficient batch pixel capacity");
        const auto address = reinterpret_cast<uintptr_t>(output);
        arg(extent <= UINTPTR_MAX - address, "invalid batch output range");
        const auto disjoint = [&](uintptr_t start, size_t size) {
            return address >= start ? address - start >= size : start - address >= extent;
        };
        arg(disjoint(item_address, count * sizeof(*items)), "output overlaps batch items");

        std::unique_lock lock(queue_mutex);
        struct Reset {
            std::vector<Job>& jobs;
            std::vector<size_t>& order;
            std::vector<size_t>& batch_rem;
            std::vector<size_t>& slot_to_batch;
            ~Reset() { jobs.clear(); order.clear(); batch_rem.clear(); slot_to_batch.clear(); }
        } reset{jobs, order, batch_rem, slot_to_batch};
        const auto profile = zx_hw::memory_profile();
        const size_t allocate_jobs = count > jobs.capacity() ? count : 0;
        check(allocate_jobs <= profile.budget_bytes / sizeof(Job), ZXV1_OUT_OF_MEMORY,
              "Video batch index exceeds available memory budget");
        // Each active worker keeps its own entropy and reconstructed-plane scratch.
        const auto scratch = std::max<uint64_t>(1, uint64_t(bytes) * 2);
        const uint64_t scratch_budget = profile.budget_bytes - allocate_jobs * sizeof(Job);
        check(scratch <= scratch_budget, ZXV1_OUT_OF_MEMORY, "Video batch frame exceeds available memory budget");
        // Repeated short batches warm the same lanes instead of eventually
        // allocating a full frame workspace on every thread in a large pool.
        lane_limit = std::min<uint64_t>(std::min(count, threads.size()), scratch_budget / scratch);
        jobs.reserve(count);
        uint64_t total_packet_bytes = 0;
        for (size_t i = 0; i < count; ++i) {
            const auto& f = reader(items[i].reader);
            arg(f.meta.width == first.width && f.meta.height == first.height &&
                f.meta.tags[0] == first.tags[0], "batch frame layouts differ");
            const auto source = f.video();
            arg(disjoint(reinterpret_cast<uintptr_t>(source.data()), source.size()),
                "output overlaps mapped video");
            const auto entry_i = entry(f, items[i].frame);
            const auto packet = f.packet(entry_i);
            arg(entry_i.offset <= source.size() && packet.size() <= source.size() - entry_i.offset,
                "frame packet outside mapped video");
            total_packet_bytes += packet.size();
            jobs.push_back({&f.meta, &f, source.data(), source.size(), entry_i.offset, packet,
                            {static_cast<uint8_t*>(output) + i * stride, bytes}});
        }
        bool use_cold_pipeline = false;
        if (count >= 2 && total_packet_bytes >= 512u * 1024u) {
            std::array<zx_cold_io::MemoryRange, 4> probes{};
            const std::array<size_t, 4> picks = {0, count / 3, (count * 2) / 3, count - 1};
            size_t probe_n = 0;
            size_t last_pick = SIZE_MAX;
            for (size_t idx : picks) {
                if (idx != last_pick) {
                    probes[probe_n++] = {jobs[idx].packet.data(), jobs[idx].packet.size()};
                    last_pick = idx;
                }
            }
            use_cold_pipeline = zx_cold_io::is_memory_cold({probes.data(), probe_n});
        }
        if (use_cold_pipeline) {
            order.resize(count);
            for (size_t i = 0; i < count; ++i) order[i] = i;
            std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) {
                if (jobs[a].owner != jobs[b].owner)
                    return std::less<const Reader*>{}(jobs[a].owner, jobs[b].owner);
                return jobs[a].file_offset < jobs[b].file_offset;
            });
            struct PfBatch {
                const Reader* owner;
                const uint8_t* map_base;
                uint64_t file_offset;
                size_t bytes;
                bool contiguous;
                size_t start_slot;
                size_t end_slot;
            };
            std::vector<PfBatch> batches;
            size_t kBatchBytes = 8u << 20;
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
            if (const uint64_t ov = zx_cold_io::g_test_window_bytes_override.load(std::memory_order_acquire))
                kBatchBytes = size_t(ov);
#endif
            constexpr uint64_t kMaxGap = 256u * 1024u;
            size_t s = 0;
            while (s < count) {
                const size_t start_s = s;
                const auto& first_job = jobs[order[s]];
                const Reader* const batch_owner = first_job.owner;
                const uint8_t* const map_base = first_job.map_base;
                const size_t map_size = first_job.map_size;
                const uint64_t start_off = first_job.file_offset;
                uint64_t cur_end = start_off + first_job.packet.size();
                size_t exact_bytes = first_job.packet.size();
                bool contig = true;
                ++s;
                while (s < count) {
                    const auto& jb = jobs[order[s]];
                    if (jb.owner != batch_owner) break;
                    const uint64_t p_off = jb.file_offset;
                    const uint64_t p_end = p_off + jb.packet.size();
                    if (p_off > cur_end && p_off - cur_end > kMaxGap) break;
                    const uint64_t next_end = std::max(cur_end, p_end);
                    if (next_end > map_size) break;
                    const bool next_contig = contig && (p_off <= cur_end);
                    const uint64_t next_span = next_contig ? (next_end - start_off)
                                                           : (exact_bytes + jb.packet.size());
                    if (next_span > kBatchBytes) break;
                    contig = next_contig;
                    cur_end = next_end;
                    exact_bytes += jb.packet.size();
                    ++s;
                }
                const size_t batch_bytes = (contig || s - start_s == 1)
                    ? size_t(cur_end - start_off)
                    : exact_bytes;
                batches.push_back({batch_owner, map_base, start_off, batch_bytes,
                                   contig, start_s, s});
            }
            constexpr size_t kMaxUnreadWindows = 4;
            uint64_t kMaxUnreadBytes = 32u << 20;
            uint64_t max_uncompleted_bytes = std::clamp<uint64_t>(
                zx_hw::memory_profile().budget_bytes / 4, 32u << 20, 192u << 20);
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
            if (const uint64_t ov = zx_cold_io::g_test_max_unread_override.load(std::memory_order_acquire))
                kMaxUnreadBytes = ov;
            if (const uint64_t ov = zx_cold_io::g_test_max_uncompleted_override.load(std::memory_order_acquire))
                max_uncompleted_bytes = ov;
#endif
            std::vector<uint64_t> prefix_bytes(batches.size() + 1, 0);
            batch_rem.resize(batches.size());
            slot_to_batch.resize(count);
            for (size_t b = 0; b < batches.size(); ++b) {
                prefix_bytes[b + 1] = prefix_bytes[b] + batches[b].bytes;
                batch_rem[b] = batches[b].end_slot - batches[b].start_slot;
                for (size_t k = batches[b].start_slot; k < batches[b].end_slot; ++k)
                    slot_to_batch[k] = b;
            }
            next = 0;
            pending = count;
            first_error = count;
            prefetched_limit = 0;
            prefetch_waiting = false;
            lock.unlock();
            struct DrainGuard {
                std::mutex& mu;
                std::condition_variable& cv_ready;
                std::condition_variable& cv_done;
                size_t& limit;
                size_t total;
                size_t& rem;
                bool& pf_wait;
                bool active = true;
                ~DrainGuard() {
                    if (!active) return;
                    std::unique_lock g(mu);
                    pf_wait = false;
                    limit = total;
                    cv_ready.notify_all();
                    cv_done.wait(g, [&] { return rem == 0; });
                }
            } drain_guard{queue_mutex, ready, finished, prefetched_limit, count, pending, prefetch_waiting};
            size_t c_claimed = 0;
            size_t c_done = 0;
            for (size_t b = 0; b < batches.size(); ++b) {
                if (b > 0) {
                    std::unique_lock g(queue_mutex);
                    auto within_window = [&]() -> bool {
                        const size_t claimed = next;
                        while (c_claimed < b && claimed >= batches[c_claimed].end_slot) ++c_claimed;
                        while (c_done < b && batch_rem[c_done] == 0) ++c_done;
                        if (c_done == b) return true;
                        const uint64_t uncompleted_after = prefix_bytes[b + 1] - prefix_bytes[c_done];
                        if (uncompleted_after > max_uncompleted_bytes) return false;
                        if (c_claimed == b) return true;
                        const uint64_t unread_after = prefix_bytes[b + 1] - prefix_bytes[c_claimed];
                        return ((b + 1 - c_claimed) <= kMaxUnreadWindows) &&
                               (unread_after <= kMaxUnreadBytes);
                    };
                    if (!within_window()) {
                        prefetch_waiting = true;
                        finished.wait(g, within_window);
                        prefetch_waiting = false;
                    }
                }
                const auto& batch = batches[b];
                uint64_t posix_lookahead = 0;
                const void* next_p = nullptr;
                size_t next_b = 0;
#if !defined(_WIN32)
                if ((batch.contiguous || batch.end_slot - batch.start_slot == 1) &&
                    b + 1 < batches.size() &&
                    batches[b + 1].owner == batch.owner &&
                    (batches[b + 1].contiguous || batches[b + 1].end_slot - batches[b + 1].start_slot == 1)) {
                    const uint64_t next_uncompleted = prefix_bytes[b + 2] - prefix_bytes[c_done];
                    const uint64_t next_unread = prefix_bytes[b + 2] - prefix_bytes[c_claimed];
                    if (next_uncompleted <= max_uncompleted_bytes &&
                        (c_claimed == b || ((b + 2 - c_claimed) <= kMaxUnreadWindows && next_unread <= kMaxUnreadBytes))) {
                        next_p = batches[b + 1].map_base + size_t(batches[b + 1].file_offset);
                        next_b = batches[b + 1].bytes;
                        posix_lookahead = next_b;
                    }
                }
#endif
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                {
                    const uint64_t tracked_uncompleted = (c_done == b)
                        ? std::min<uint64_t>(batch.bytes, kBatchBytes) + posix_lookahead
                        : (prefix_bytes[b + 1] - prefix_bytes[c_done]) + posix_lookahead;
                    const uint64_t tracked_unread = (c_claimed == b)
                        ? std::min<uint64_t>(batch.bytes, kBatchBytes) + posix_lookahead
                        : (prefix_bytes[b + 1] - prefix_bytes[c_claimed]) + posix_lookahead;
                    zx_cold_io::test_record_max(zx_cold_io::g_test_max_inflight_bytes, tracked_uncompleted);
                    zx_cold_io::test_record_max(zx_cold_io::g_test_max_unread_bytes, tracked_unread);
                }
#else
                (void)posix_lookahead;
#endif
                if (batch.contiguous || batch.end_slot - batch.start_slot == 1) {
                    zx_cold_io::prefetch_range_bounded(batch.map_base + size_t(batch.file_offset),
                                                       batch.bytes, kBatchBytes, next_p, next_b);
                } else {
                    std::array<zx_cold_io::MemoryRange, 64> chunk{};
                    size_t n = 0;
                    for (size_t k = batch.start_slot; k < batch.end_slot; ++k) {
                        const auto& jb = jobs[order[k]];
                        if (jb.packet.size() > kBatchBytes) {
                            if (n) { zx_cold_io::prefetch_memory({chunk.data(), n}); n = 0; }
                            zx_cold_io::prefetch_range_bounded(jb.map_base + size_t(jb.file_offset),
                                                               jb.packet.size(), kBatchBytes);
                            continue;
                        }
                        chunk[n++] = {jb.map_base + size_t(jb.file_offset), jb.packet.size()};
                        if (n == chunk.size()) {
                            zx_cold_io::prefetch_memory({chunk.data(), n});
                            n = 0;
                        }
                    }
                    if (n) zx_cold_io::prefetch_memory({chunk.data(), n});
                }
                {
                    std::lock_guard guard(queue_mutex);
                    prefetched_limit = batch.end_slot;
                }
                ready.notify_all();
            }
            lock.lock();
            prefetched_limit = count;
            ready.notify_all();
            finished.wait(lock, [&] { return pending == 0; });
            drain_guard.active = false;
            if (failure) std::rethrow_exception(std::exchange(failure, {}));
            return;
        }
        order.clear();
        next = 0;
        pending = count;
        prefetched_limit = count;
        first_error = count;
        ready.notify_all();
        finished.wait(lock, [&] { return pending == 0; });
        if (failure) std::rethrow_exception(std::exchange(failure, {}));
    }

private:
    struct Job {
        const Metadata* meta;
        const Reader* owner;
        const uint8_t* map_base;
        size_t map_size;
        uint64_t file_offset;
        std::span<const uint8_t> packet;
        std::span<uint8_t> output;
    };
    std::mutex call_mutex, queue_mutex;
    std::condition_variable ready, finished;
    std::vector<std::thread> threads;
    std::vector<Job> jobs;
    std::vector<size_t> order;
    std::vector<size_t> batch_rem;
    std::vector<size_t> slot_to_batch;
    size_t next{}, pending{}, prefetched_limit{}, first_error{}, lane_limit{1};
    bool stopping{}, prefetch_waiting{};
    std::exception_ptr failure;

    void worker(unsigned lane) {
        zxv1::FrameDecodeScratch scratch;
        std::unique_lock lock(queue_mutex);
        for (;;) {
            ready.wait(lock, [&] { return stopping || (lane < lane_limit && pending && next < prefetched_limit); });
            if (stopping) return;
            const size_t slot = next++;
            const size_t index = order.empty() ? slot : order[slot];
            if (prefetch_waiting) finished.notify_one();
            {
                const auto& job = jobs[index];
                lock.unlock();
#if defined(ZX_TEST_COLD_IO_FAULT_INJECTION)
                if (slot == 0) {
                    const uint32_t stall = zx_cold_io::g_test_stall_task0_ms.load(std::memory_order_acquire);
                    if (stall) std::this_thread::sleep_for(std::chrono::milliseconds(stall));
                }
#endif
                std::exception_ptr problem;
                try {
                    zxv1::decode_into_worker(job.packet, job.meta->planes, job.meta->bits, job.output, scratch);
                } catch (...) { problem = std::current_exception(); }
                lock.lock();
                if (problem && index < first_error) {
                    first_error = index;
                    failure = std::move(problem);
                }
            }
            if (!slot_to_batch.empty()) --batch_rem[slot_to_batch[slot]];
            if (--pending == 0 || prefetch_waiting) finished.notify_one();
        }
    }
};
