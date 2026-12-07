// SPDX-FileCopyrightText: 2024 Simon Gene Gottlieb
// SPDX-License-Identifier: CC0-1.0
#include <channel/channel.h>
#include <cstddef>
#include <iostream>
#include <string>

int main() {
    auto queue = channel::channel<std::string>{};

    // id that can only be accessed while its mutex is locked
    auto id = channel::value_mutex<std::size_t>{std::size_t{0}};

    // function that should be executed by every thread
    auto threadFunc = [&]() {
        // a sender/receiver object, every thread needs to have its own
        auto sender_receiver = queue.make_sender_receiver();
        sender_receiver.loop_or_idle([&](auto value) {
            if (auto iter = value.find('1'); iter != std::string::npos) {
                std::cout << value + "\n";
            }
        }, [&]() {
            // some pseudo work
            auto g = *id; // locks the mutex
            if (*g >= 1000) { // nothing left to do
                return false;
            }
            auto local_id = (*g += 1);
            g.unlock();

            auto subjobs = local_id % 7+1;
            for (std::size_t i{0}; i < subjobs; ++i) {
                sender_receiver.send(std::to_string(local_id) + "." + std::to_string(i));
            }
            return true;
        });
    };


    // run threadFunc on 8 threads, the destructor joins them
    auto workers = channel::workers{8, threadFunc};
}
