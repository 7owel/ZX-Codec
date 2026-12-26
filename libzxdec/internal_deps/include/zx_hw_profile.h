// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <limits>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <vector>
#elif defined(__linux__) && !defined(ZX_WASM_SINGLE_THREAD)
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sched.h>
#include <set>
#include <string>
#include <unistd.h>
#elif defined(__APPLE__)
#include <sys/sysctl.h>
#include <unistd.h>
#if __has_include(<mach/mach.h>)
#include <mach/mach.h>
#endif
#endif

namespace zx_hw {
inline constexpr uint64_t MiB = uint64_t{1} << 20;

inline uint64_t env_limit(const char* key) {
#if defined(_WIN32)
    char value[32]{};
    DWORD length = GetEnvironmentVariableA(key, value, DWORD(sizeof(value)));
    if (!length || length >= sizeof(value)) return 0;
    const char* p = value;
#else
#if defined(ZX_WASM_SINGLE_THREAD)
    return 0;
#endif
    const char* p = std::getenv(key);
#endif
    uint64_t result = 0;
    if (!p) return 0;
    for (; *p; ++p) {
        if (*p < '0' || *p > '9' || result > (UINT64_MAX - unsigned(*p-'0')) / 10) return 0;
        result = result * 10 + unsigned(*p-'0');
    }
    return result;
}

struct Profile {
    unsigned logical_cpus = 1, physical_cores = 1;
    // Both zero means the OS did not expose multiple core classes.
    unsigned performance_cores = 0, efficiency_cores = 0, workers = 1;
    uint64_t total_bytes = 0, available_bytes = 0, budget_bytes = 0;
    bool available_memory_known = false;

    bool fits(uint64_t bytes) const { return bytes <= budget_bytes; }
    // Always permits the serial path. Call fits() separately for compulsory buffers.
    unsigned worker_limit(uint64_t bytes_per_worker, unsigned jobs) const {
        uint64_t limit = std::min(workers, jobs);
        if (bytes_per_worker) limit = std::min(limit, budget_bytes / bytes_per_worker);
        return unsigned(std::max<uint64_t>(1, limit));
    }
};

#if defined(__linux__) && !defined(ZX_WASM_SINGLE_THREAD)
namespace detail {
inline uint64_t read_number(const std::string& path, uint64_t fallback) {
    uint64_t value = 0;
    std::ifstream file(path);
    return (file >> value) ? value : fallback;
}
inline void cgroup_memory(Profile& p) {
    std::ifstream membership("/proc/self/cgroup");
    std::string line;
    while (std::getline(membership, line)) {
        if (line.rfind("0::/", 0) != 0) continue;
        // A container may mount its own cgroup as the root. In a service on
        // the host, ancestor slices can apply a stricter limit than the leaf.
        std::string sub = line.substr(3);
        if (sub.find("..") != std::string::npos) sub.clear();
        while (true) {
            std::string dir = "/sys/fs/cgroup" + sub;
            uint64_t cap = read_number(dir + "/memory.max", UINT64_MAX);
            if (cap != UINT64_MAX) {
                uint64_t used = read_number(dir + "/memory.current", 0);
                p.total_bytes = std::min(p.total_bytes, cap);
                p.available_bytes = std::min(p.available_bytes, cap - std::min(cap, used));
            }
            if (sub.empty()) break;
            sub.erase(sub.rfind('/'));
        }
        break;
    }
}
}
#endif

// Read memory pressure independently of the more expensive topology query.
inline Profile memory_profile() {
    Profile p;
#if defined(ZX_WASM_SINGLE_THREAD)
    // The web runtime owns its linear-memory limit. Keep its existing allocation policy.
    p.total_bytes = p.available_bytes = p.budget_bytes = SIZE_MAX;
    return p;
#endif
    p.total_bytes = 1024 * MiB;
    p.available_bytes = 512 * MiB;
#if defined(_WIN32)
    MEMORYSTATUSEX memory{};
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        p.available_memory_known = true;
        p.total_bytes = memory.ullTotalPhys;
        p.available_bytes = std::min({memory.ullAvailPhys, memory.ullAvailVirtual, memory.ullAvailPageFile});
    }
#elif defined(__linux__) && !defined(ZX_WASM_SINGLE_THREAD)
    if (auto* f = std::fopen("/proc/meminfo", "r")) {
        char line[256];
        unsigned long long kb = 0;
        while (std::fgets(line, sizeof(line), f)) {
            if (std::sscanf(line, "MemTotal: %llu kB", &kb) == 1) p.total_bytes = kb * 1024;
            if (std::sscanf(line, "MemAvailable: %llu kB", &kb) == 1) {
                p.available_memory_known = true;
                p.available_bytes = kb * 1024; break;
            }
        }
        std::fclose(f);
    }
    detail::cgroup_memory(p);
#elif defined(__APPLE__)
    size_t size = sizeof(p.total_bytes);
    sysctlbyname("hw.memsize", &p.total_bytes, &size, nullptr, 0);
#if __has_include(<mach/mach.h>)
    vm_statistics64_data_t vm{};
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_size_t page = 0;
    auto host = mach_host_self();
    if (host_page_size(host, &page) == KERN_SUCCESS &&
        host_statistics64(host, HOST_VM_INFO64, reinterpret_cast<host_info64_t>(&vm), &count) == KERN_SUCCESS) {
        p.available_memory_known = true;
        p.available_bytes = (uint64_t(vm.free_count) + vm.inactive_count) * page;
    }
    mach_port_deallocate(mach_task_self(), host);
#endif
#endif
    const uint64_t cap = env_limit("ZX_MEMORY_LIMIT_MB");
    if (cap && cap <= UINT64_MAX / MiB) p.total_bytes = std::min(p.total_bytes, cap * MiB);
    p.available_bytes = std::min(p.available_bytes, p.total_bytes);
    // Leave room for host, display and other operations on shared workstations.
    p.budget_bytes = std::min(p.available_bytes/2, p.total_bytes/3);
    return p;
}

#if defined(_WIN32)
namespace detail {
// POD storage avoids C++ per-thread initialization guards in unloadable DLLs.
inline SRWLOCK cpu_cache_lock = SRWLOCK_INIT;
struct CpuCache {
    DWORD_PTR mask;
    unsigned logical, physical, performance, efficiency;
};
inline CpuCache cpu_cache{};
struct GroupKey {
    DWORD_PTR mask{};
    unsigned count{};
    std::array<USHORT,64> ids{};
    std::array<DWORD,64> active{};
    bool operator==(const GroupKey&) const = default;
};
inline GroupKey cached_groups{};
inline CpuCache multi_group_cache{};
}
#endif

inline void cpu_topology(Profile& p) {
#if defined(_WIN32)
    const auto process = GetCurrentProcess();
    USHORT ngroups = GetActiveProcessorGroupCount();
    const bool single_system_group = ngroups == 1;
    std::vector<USHORT> groups;
    if (!single_system_group) {
        groups.resize(ngroups);
        if (!ngroups || !GetProcessGroupAffinity(process, &ngroups, groups.data())) return;
        groups.resize(ngroups);
    }
    DWORD_PTR mask{}, system_mask{};
    const bool restricted = ngroups == 1 && GetProcessAffinityMask(process, &mask, &system_mask) && mask;
    detail::GroupKey key{};
    const bool cache_groups = !single_system_group && ngroups <= key.ids.size();
    if (cache_groups) {
        key.count = ngroups;
        key.mask = restricted ? mask : 0;
        for (unsigned i=0; i<ngroups; ++i) {
            key.ids[i] = groups[i];
            key.active[i] = GetActiveProcessorCount(groups[i]);
        }
    }
    if ((single_system_group && restricted) || cache_groups) {
        AcquireSRWLockShared(&detail::cpu_cache_lock);
        const bool match = cache_groups ? key == detail::cached_groups : mask == detail::cpu_cache.mask;
        const auto cached = cache_groups ? detail::multi_group_cache : detail::cpu_cache;
        ReleaseSRWLockShared(&detail::cpu_cache_lock);
        if (match) {
            p.logical_cpus = cached.logical; p.physical_cores = cached.physical;
            p.performance_cores = cached.performance; p.efficiency_cores = cached.efficiency;
            return;
        }
    }
    DWORD length = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &length);
    std::vector<unsigned char> buffer(length);
    if (!length || !GetLogicalProcessorInformationEx(RelationProcessorCore,
            reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(buffer.data()), &length)) return;
    unsigned logical = 0, physical = 0, classes[256]{}, peak = 0;
    for (DWORD pos = 0; pos < length;) {
        auto* entry = reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(buffer.data() + pos);
        bool included = false;
        for (WORD i = 0; i < entry->Processor.GroupCount; ++i) {
            const auto& g = entry->Processor.GroupMask[i];
            // A predicate scan avoids the Windows CRT's AVX2 wide-character search in baseline objects.
            if (!single_system_group && std::none_of(groups.begin(), groups.end(),
                    [&](USHORT id) { return id == g.Group; })) continue;
            auto active = g.Mask & (restricted ? mask : ~DWORD_PTR(0));
            if (active) included = true;
            while (active) { ++logical; active &= active - 1; }
        }
        if (included) {
            ++physical;
            unsigned efficiency_class = entry->Processor.EfficiencyClass;
            ++classes[efficiency_class];
            peak = std::max(peak, efficiency_class);
        }
        pos += entry->Size;
    }
    if (physical) {
        p.logical_cpus = logical; p.physical_cores = physical;
        if (classes[peak] < physical) {
            p.performance_cores = classes[peak]; p.efficiency_cores = physical - classes[peak];
        }
        if ((single_system_group && restricted) || cache_groups) {
            const detail::CpuCache counts{mask,logical,physical,p.performance_cores,p.efficiency_cores};
            AcquireSRWLockExclusive(&detail::cpu_cache_lock);
            if (cache_groups) {
                detail::cached_groups = key;
                detail::multi_group_cache = counts;
            } else detail::cpu_cache = counts;
            ReleaseSRWLockExclusive(&detail::cpu_cache_lock);
        }
    }
#elif defined(__linux__) && !defined(ZX_WASM_SINGLE_THREAD)
    long online = sysconf(_SC_NPROCESSORS_ONLN);
    p.logical_cpus = p.physical_cores = online > 0 ? unsigned(online) : 1;
    // Cache sysfs hardware attributes. The calling thread's allowed mask is live.
    struct Core { int first; uint64_t type; };
    static std::map<int, Core> table;
    static std::mutex lock;
    for (int entries = CPU_SETSIZE; entries <= 8192; entries *= 2) {
        const auto release = [](cpu_set_t* mask) { CPU_FREE(mask); };
        std::unique_ptr<cpu_set_t, decltype(release)> mask(CPU_ALLOC(entries), release);
        if (!mask) return;
        const size_t size = CPU_ALLOC_SIZE(entries);
        CPU_ZERO_S(size, mask.get());
        if (sched_getaffinity(0, size, mask.get()) != 0) {
            if (errno == EINVAL) continue;
            return;
        }
        std::lock_guard guard(lock);
        std::set<int> cores;
        std::map<uint64_t,unsigned> classes;
        unsigned logical = 0;
        for (int cpu = 0; cpu < entries; ++cpu) {
            if (!CPU_ISSET_S(cpu, size, mask.get())) continue;
            ++logical;
            auto it = table.find(cpu);
            if (it == table.end()) {
                std::string base = "/sys/devices/system/cpu/cpu" + std::to_string(cpu);
                int sibling = cpu;
                std::ifstream siblings(base + "/topology/thread_siblings_list");
                int parsed = -1;
                if (siblings >> parsed && parsed >= 0) sibling = parsed;
                auto type = detail::read_number(base + "/topology/core_type", 0);
                if (!type) type = detail::read_number(base + "/cpu_capacity", 0);
                it = table.emplace(cpu, Core{sibling, type}).first;
            }
            if (cores.insert(it->second.first).second) ++classes[it->second.type];
        }
        if (logical) {
            p.logical_cpus = logical; p.physical_cores = unsigned(cores.size());
            if (classes.size() > 1 && classes.begin()->first) {
                p.performance_cores = classes.rbegin()->second;
                p.efficiency_cores = p.physical_cores - p.performance_cores;
            }
        }
        return;
    }
#elif defined(__APPLE__)
    auto get = [](const char* key) {
        unsigned n = 0;
        size_t size = sizeof(n);
        return sysctlbyname(key, &n, &size, nullptr, 0) == 0 ? n : 0u;
    };
    p.logical_cpus = std::max(1u, get("hw.logicalcpu"));
    p.physical_cores = std::max(1u, get("hw.physicalcpu"));
    if (get("hw.nperflevels") > 1) {
        auto fast = get("hw.perflevel0.physicalcpu");
        if (fast && fast < p.physical_cores) {
            p.performance_cores = fast; p.efficiency_cores = p.physical_cores - fast;
        }
    }
#endif
}

enum class Workload { interactive, full_speed_save };

inline Profile detect(Workload workload = Workload::interactive) {
    auto p = memory_profile();
    cpu_topology(p);
    const unsigned cpu = p.performance_cores
        ? p.performance_cores + (p.efficiency_cores + 1)/2 : p.physical_cores;
    p.workers = unsigned(std::max<uint64_t>(1, std::min<uint64_t>({cpu, 64, p.budget_bytes / (64 * MiB)})));
    if (workload == Workload::interactive && p.logical_cpus <= 4)
        p.workers = std::min(p.workers, std::max(1u, p.logical_cpus-1));
    const auto limit = env_limit("ZX_WORKERS");
    if (limit) p.workers = unsigned(std::min<uint64_t>(limit, p.workers));
    return p;
}
} // namespace zx_hw
