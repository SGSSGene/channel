// SPDX-FileCopyrightText: 2024 Simon Gene Gottlieb
// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include "value_mutex.h"
#include "workers.h"

#include <cassert>
#include <concepts>
#include <cstddef>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>
#include <deque>
#include <vector>

namespace channel {
template <typename channel_t>
class sender_receiver {
    using value_t = typename channel_t::value_t;
    channel_t* channel{};

    // only created via channel_t::make_sender_receiver()
    friend channel_t;
    explicit sender_receiver(channel_t* c)
        : channel{c}
    {
        assert(channel);
        auto _ = std::lock_guard{channel->mutex};
        channel->number_of_sender_receiver += 1;
    }

public:
    sender_receiver(sender_receiver const&) = delete;
    sender_receiver(sender_receiver&&) = delete;
    ~sender_receiver() {
        close();
    }

    auto operator=(sender_receiver const&) = delete;
    auto operator=(sender_receiver&&) = delete;

    void close() {
        if (channel) {
            auto _ = std::lock_guard{channel->mutex};
            channel->number_of_sender_receiver -= 1;
            if (channel->number_of_sender_receiver > 0) {
                channel->cv_on_msg.notify_one();
            } else {
                channel->cv_on_close.notify_all();
            }
            channel = nullptr;
        }
    }

    // send value to channel
    void send(value_t value) {
        if (!channel) throw std::logic_error{"channel::sender_receiver::send() after close()"};
        {
            auto _ = std::lock_guard{channel->mutex};
            channel->insert(std::move(value));
        }
        // Notify after unlocking, so the woken thread does not block on the
        // mutex at once. Safe: this sender_receiver keeps the channel alive.
        channel->cv_on_msg.notify_one();
    }

    // waits blocking for new message
    // if all sender_receivers are blocking, then one sender_receiver returns from `recv()`
    // returns a value if available, otherwise blocks, returns immediately if all
    //   sender_receivers are in a blocking call.
    [[nodiscard]]
    auto recv() -> std::optional<value_t> {
        if (!channel) return std::nullopt;
        auto g = std::unique_lock{channel->mutex};
        while (channel->empty()) {
            if (channel->number_of_blocking_recv+1
                == channel->number_of_sender_receiver) {
                return std::nullopt;
            }
            channel->number_of_blocking_recv += 1;

            channel->cv_on_msg.wait(g);
            channel->number_of_blocking_recv -= 1;
        }
        return channel->pop();
    }

    // peeks for new message
    // returns a value if available, otherwise std::nullopt
    [[nodiscard]]
    auto try_recv() -> std::optional<value_t> {
        if (!channel) return std::nullopt;
        auto g = std::unique_lock{channel->mutex};
        if (channel->empty()) return std::nullopt;
        return channel->pop();
    }

    // returns a message if one is available; while none is, calls `idle()`
    // (e.g. to produce new messages), regardless of what other
    // sender_receivers are doing. Once `idle()` returns false, behaves like
    // `recv()`: blocks until a message arrives, or returns std::nullopt when
    // all sender_receivers are waiting.
    template <typename CB>
    [[nodiscard]]
    auto recv_or_idle(CB&& idle) {
        do {
            if (auto value = try_recv()) {
                return value;
            }
        } while(idle());
        return recv();
    }

    // loops over the work,
    // if no work is available it will loop over idle_cb.
    // if idle_cb returns false, the loop will abort if also no work is available
    template <typename WorkCB, typename IdleCB>
    void loop_or_idle(WorkCB&& work_cb, IdleCB&& idle_cb) {
        while (true) {
            // function that receives data, and executes the idle callback
            // if nothing is available.
            auto value = recv_or_idle(idle_cb);
            // no value available: stop
            if (!value) break;
            work_cb(std::move(*value));
        }
    }


};

template <typename _value_t, template <class, class...> typename type = std::vector>
class channel {
    static_assert(std::same_as<type<_value_t>, std::vector<_value_t>>
        || std::same_as<type<_value_t>, std::deque<_value_t>>);

    friend class sender_receiver<channel>;

    using value_t = _value_t;
    type<value_t> stack;

    std::size_t number_of_sender_receiver{};
    std::size_t number_of_blocking_recv{};

    std::mutex mutex;
    std::condition_variable cv_on_msg;
    std::condition_variable cv_on_close;

    [[nodiscard]]
    auto empty() const {
        return stack.empty();
    }
    template <typename T>
    void insert(T&& t) {
        stack.emplace_back(std::forward<T>(t));
    }

    [[nodiscard]]
    auto pop() {
        assert(stack.size());
        if constexpr (std::same_as<type<_value_t>, std::vector<_value_t>>) {
            auto top = std::move(stack.back());
            stack.pop_back();
            return top;
        } else {
            auto top = std::move(stack.front());
            stack.pop_front();
            return top;
        }
    }
public:
    channel() = default;
    ~channel() {
        join();
    }

    // creates a new sender_receiver
    [[nodiscard]]
    auto make_sender_receiver() {
        return sender_receiver{this};
    }

    // waits until all sender_receivers are destroyed
    // must not be called (also implicitly via ~channel()) while the calling
    // thread still owns a sender_receiver of this channel: that deadlocks.
    void join() {
        // Waiting under `mutex` guarantees that the last `close()` has
        // released the mutex and no longer touches this channel.
        auto g = std::unique_lock{mutex};
        cv_on_close.wait(g, [this] { return number_of_sender_receiver == 0; });
    }
};

}
