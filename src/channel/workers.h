// SPDX-FileCopyrightText: 2025 Simon Gene Gottlieb
// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <cstddef>
#include <thread>
#include <vector>

namespace channel {
struct workers {
private:
    std::vector<std::jthread> workers_;

public:
    // starts `threadCt` threads, each running `cb()`.
    // If `threadCt == 0`, `cb()` runs once synchronously on the calling
    // thread, inside this constructor (useful to run single-threaded).
    template <typename CB>
    workers(std::size_t threadCt, CB&& cb) {
        if (threadCt == 0) {
            cb();
        } else for (std::size_t i{0}; i < threadCt; ++i) {
            workers_.emplace_back(cb);
        }
    }
    workers(workers const&) = delete;
    workers(workers&&) = default;
    auto operator=(workers const&) -> workers& = delete;
    auto operator=(workers&&) -> workers& = default;

    ~workers() {
        join();
    }
    void join() {
        workers_.clear();
    }
};
}
