// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "../host_thread_slot.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
namespace zxperf {
enum Stage { Directory, Payload, Frequency, Entropy, Predict, Output, Task, Longest, Scratch, Stages };
struct Profile {
    uint64_t n[Stages]{};
    void merge(const Profile& p) {
        for (int i=0;i<Longest;++i) n[i]+=p.n[i];
        n[Longest]=std::max(n[Longest],p.n[Longest]);
        n[Scratch]=std::max(n[Scratch],p.n[Scratch]);
    }
};
struct ThreadProfile {
    Profile* current{};
    Profile local{}, workers[4]{};
    size_t kernel_bytes{};
};
inline zx_host::ThreadSlot<ThreadProfile> profiles;
inline ThreadProfile& state() noexcept { return profiles.get(); }
inline uint64_t now() { return std::chrono::duration_cast<std::chrono::nanoseconds>(
    std::chrono::steady_clock::now().time_since_epoch()).count(); }
struct Timer {
    uint64_t t=state().current ? now() : 0;
    void next(Stage stage){
        if(t){auto end=now();state().current->n[stage]+=end-t;t=end;}
    }
};
}
