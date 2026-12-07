// SPDX-FileCopyrightText: 2024 Simon Gene Gottlieb
// SPDX-License-Identifier: BSD-3-Clause
#pragma once

#include <cassert>
#include <concepts>
#include <mutex>
#include <shared_mutex>
#include <type_traits>
#include <utility>

namespace channel {

/** Data Type that is forced to be locked to be accessible
 */
template <typename T, bool Shared=false>
class value_mutex {
    using Mutex = std::conditional_t<Shared, std::shared_mutex, std::mutex>;

    template <typename T2, bool Shared2>
    struct lock {
        using Lock  = std::conditional_t<Shared2, std::shared_lock<Mutex>, std::unique_lock<Mutex>>;
        Lock lock_;
        T2*  value;

        lock(Lock l, T2* v)
            : lock_{std::move(l)}
            , value{v}
        {}
        // a moved-from lock gives no access, like one after unlock()
        lock(lock&& o) noexcept
            : lock_{std::move(o.lock_)}
            , value{std::exchange(o.value, nullptr)}
        {}
        // move-and-swap: `o` takes over the old lock and releases it
        auto operator=(lock _o) noexcept -> lock& {
            auto tmp = lock{_o};
            std::swap(lock_, tmp.lock_);
            std::swap(value, tmp.value);
            return *this;
        }

        auto operator*() -> T2& {
            assert(value && "access after unlock()");
            return *value;
        }
        auto operator*() const -> T2 const& {
            assert(value && "access after unlock()");
            return *value;
        }
        auto operator->() -> T2* {
            assert(value && "access after unlock()");
            return value;
        }
        auto operator->() const -> T2 const* {
            assert(value && "access after unlock()");
            return value;
        }
        void unlock() {
            value = nullptr;
            lock_.unlock();
        }
    };

    mutable Mutex mutex;
    T value;
public:
    template <typename ...Args>
        requires std::constructible_from<T, Args...>
    explicit(sizeof...(Args) > 0) value_mutex(Args&&... args)
        : value(std::forward<Args>(args)...)
    {}

    value_mutex(value_mutex const&) = delete;
    value_mutex(value_mutex&&) = delete;
    auto operator=(value_mutex const&) -> value_mutex& = delete;
    auto operator=(value_mutex&&) -> value_mutex& = delete;

    auto operator*() & {
        return lock<T, false>{std::unique_lock{mutex}, &value};
    }
    auto operator*() const& {
        using L = lock<T const, Shared>;
        return L{typename L::Lock{mutex}, &value};
    }
    auto operator->() & {
        return **this;
    }
    auto operator->() const& {
        return **this;
    }
    // a lock on a temporary would outlive the mutex and the value
    void operator*() const&& = delete;
    void operator->() const&& = delete;
};

}
