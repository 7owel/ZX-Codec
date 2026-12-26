// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <cstddef>
#include <thread>
#include <vector>

namespace w271::detail {

class Workers {
    std::vector<std::thread> threads;

public:
    explicit Workers(std::size_t count) { threads.reserve(count); }
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    template<class Job>
    void start(const Job& job) { threads.emplace_back(job); }

    ~Workers() {
        for (auto& thread : threads) thread.join();
    }
};

}
