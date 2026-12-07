// SPDX-FileCopyrightText: 2024 Simon Gene Gottlieb
// SPDX-License-Identifier: CC0-1.0
#include <catch2/catch_all.hpp>
#include <channel/channel.h>
#include <atomic>
#include <chrono>
#include <deque>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

TEST_CASE("Tests channel with vector", "[channel][vector]") {

    auto results = channel::value_mutex<std::vector<std::string>>{};

    {
        auto queue = channel::channel<std::string>{};

        // secure access to id
        auto sid = channel::value_mutex<size_t>{size_t{0}};

        // function that should be executed by every thread
        auto threadFunc = [&]() {
            // a sender/receiver object, every thread needs to have its own
            auto sender_receiver = queue.make_sender_receiver();
            sender_receiver.loop_or_idle([&](auto value) {
                if (auto iter = value.find('1'); iter != std::string::npos) {
                    results->emplace_back(value);
                }
            }, [&]() {
                // some pseudo work
                auto id = *sid;
                if (*id >= 1000) { // nothing left to do
                    return false;
                }
                *id += 1;
                auto local_id = *id;
                id.unlock();

                auto subjobs = local_id % 7+1;
                for (size_t i{0}; i < subjobs; ++i) {
                    sender_receiver.send(std::to_string(local_id) + "." + std::to_string(i));
                }
                return true;
            });
        };


        // spawn 8 threads
        auto threads = std::vector<std::thread>{};
        for (size_t i{0}; i < 8; ++i) {
            threads.emplace_back(threadFunc);
        }

        // join all threads
        for (auto& t : threads) t.join();
    }

    CHECK(results->size() == 1710);
}

TEST_CASE("Tests channel with deque", "[channel][deque]") {

    auto results = channel::value_mutex<std::vector<std::string>>{};

    {
        auto queue = channel::channel<std::string, std::deque>{};

        // secure access to id
        auto sid = channel::value_mutex<size_t>{size_t{0}};

        // function that should be executed by every thread
        auto threadFunc = [&]() {
            // a sender/receiver object, every thread needs to have its own
            auto sender_receiver = queue.make_sender_receiver();
            sender_receiver.loop_or_idle([&](auto value) {
                if (auto iter = value.find('1'); iter != std::string::npos) {
                    results->emplace_back(value);
                }
            }, [&]() {
                // some pseudo work
                auto id = *sid;
                if (*id >= 1000) { // nothing left to do
                    return false;
                }
                *id += 1;
                auto local_id = *id;
                id.unlock();

                auto subjobs = local_id % 7+1;
                for (size_t i{0}; i < subjobs; ++i) {
                    sender_receiver.send(std::to_string(local_id) + "." + std::to_string(i));
                }
                return true;
            });
        };


        // spawn 8 threads
        auto threads = std::vector<std::thread>{};
        for (size_t i{0}; i < 8; ++i) {
            threads.emplace_back(threadFunc);
        }

        // join all threads
        for (auto& t : threads) t.join();

    }

    CHECK(results->size() == 1710);
}

TEST_CASE("Tests value_mutex", "[value_mutex]") {
    SECTION("simple int") {
        auto myint = channel::value_mutex<int>{};

        SECTION("test lock - 1") {
            auto l = *myint;
            *l = 7;
            l.unlock();
            CHECK(l.value == nullptr); // no access after unlock()
            CHECK(!l.lock_.owns_lock());
            CHECK(**myint == 7);
        }
        SECTION("move lock") {
            auto other = channel::value_mutex<int>{3};
            // always lock `other` before `myint`, to keep a consistent lock order
            auto l3 = *other;
            auto l1 = *myint;
            auto l2 = std::move(l1); // move construction
            CHECK(l1.value == nullptr); // moved-from lock gives no access
            CHECK(!l1.lock_.owns_lock());
            CHECK(l2.lock_.owns_lock());
            *l2 = 4;

            l2 = std::move(l3); // move assignment: releases myint's mutex
            CHECK(l3.value == nullptr);
            CHECK(!l3.lock_.owns_lock());
            CHECK(*l2 == 3);
            CHECK(**myint == 4); // would deadlock if myint were still locked
        }
        SECTION("test lock - 2") {
            auto [g, v] = *myint;
            *v = 5;
            g.unlock();
            CHECK(**myint == 5);
        }
        SECTION("test const lock") {
            auto l = *std::as_const(myint);
            CHECK(*l == 0); // read only

            // check writing doesn't compile
            []<typename T=channel::value_mutex<int>>() {
                static_assert(!requires(T const& l) {
                    { **l = 0 };
                });
            }();
        }
    }

    SECTION("simple std::pair<int, int>") {
        auto mypair = channel::value_mutex<std::pair<int, int>>{};

        SECTION("test lock") {
            mypair->first = 3;
            CHECK(std::as_const(mypair)->first == 3);
        }
        SECTION("test const lock") {
            CHECK(std::as_const(mypair)->first == 0);

            // check writing doesn't compile
            []<typename T=channel::value_mutex<std::pair<int, int>>>() {
                static_assert(!requires(T const& l) {
                    { l->first = 0 };
                });

            }();
        }
    }

    SECTION("test read lock") {
        // check this does not cause a dead lock
        auto myint = channel::value_mutex<int, /*.shared=*/true>{};
        auto l1 = *std::as_const(myint);
        auto l2 = *std::as_const(myint);
        CHECK(*l1 == 0);
        CHECK(*l2 == 0);
    }
}


TEST_CASE("Tests workers", "[workers]") {
    SECTION("0 workers") {
        std::atomic_int x{};
        auto workers = channel::workers{0, [&](){
            ++x;
        }};
        workers.join();
        CHECK(x.load() == 1);
    }

    SECTION("1 workers") {
        std::atomic_int x{};
        auto workers = channel::workers{1, [&](){
            ++x;
        }};
        workers.join();
        CHECK(x.load() == 1);
    }

    SECTION("5 workers") {
        std::atomic_int x{};
        auto workers = channel::workers{5, [&](){
            ++x;
        }};
        workers.join();
        CHECK(x.load() == 5);
    }

    SECTION("move and return") {
        static_assert(!std::is_copy_constructible_v<channel::workers>);
        static_assert(std::is_move_constructible_v<channel::workers>);
        std::atomic_int x{};
        auto make = [&]() {
            auto w = channel::workers{2, [&](){ ++x; }};
            return w;
        };
        auto w1 = make();
        auto w2 = std::move(w1);
        w2 = channel::workers{3, [&](){ ++x; }}; // joins the previous two
        w2.join();
        CHECK(x.load() == 5);
    }
}

TEST_CASE("Tests channel ordering", "[channel]") {
    SECTION("std::vector is LIFO") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        sr.send(1); sr.send(2); sr.send(3);
        CHECK(sr.try_recv() == 3);
        CHECK(sr.try_recv() == 2);
        CHECK(sr.try_recv() == 1);
    }
    SECTION("std::deque is FIFO") {
        auto ch = channel::channel<int, std::deque>{};
        auto sr = ch.make_sender_receiver();
        sr.send(1); sr.send(2); sr.send(3);
        CHECK(sr.try_recv() == 1);
        CHECK(sr.try_recv() == 2);
        CHECK(sr.try_recv() == 3);
    }
}

TEST_CASE("Tests channel single thread", "[channel]") {
    SECTION("try_recv on empty channel") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        CHECK(sr.try_recv() == std::nullopt);
    }
    SECTION("recv returns value, then nullopt when sole receiver") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        sr.send(42);
        CHECK(sr.recv() == 42);
        CHECK(sr.recv() == std::nullopt);
    }
    SECTION("default-initialized channel") {
        channel::channel<int> ch;
        auto sr = ch.make_sender_receiver();
        CHECK(sr.recv() == std::nullopt);
    }
    SECTION("move-only type") {
        auto ch = channel::channel<std::unique_ptr<int>>{};
        auto sr = ch.make_sender_receiver();
        sr.send(std::make_unique<int>(7));
        auto v = sr.recv();
        REQUIRE(v.has_value());
        REQUIRE(*v != nullptr);
        CHECK(**v == 7);
    }
}

TEST_CASE("Tests channel close and join", "[channel]") {
    SECTION("join without sender_receiver returns") {
        auto ch = channel::channel<int>{};
        ch.join();
    }
    SECTION("close wakes up a blocked recv") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        auto result = std::optional<int>{-1};
        auto started = std::atomic_bool{false};
        auto returned = std::atomic_bool{false};
        auto t = std::thread{[&]() {
            auto sr2 = ch.make_sender_receiver();
            started = true;
            result = sr2.recv(); // blocks while `sr` is open
            returned = true;
        }};
        // let the thread register and block in recv() before closing `sr`
        while (!started) std::this_thread::yield();
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        CHECK(!returned); // recv() must not return while `sr` is open
        sr.close();
        t.join();
        CHECK(result == std::nullopt);
    }
    SECTION("join waits for all sender_receivers") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        auto done = std::atomic_bool{false};
        auto t = std::thread{[&]() {
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
            done = true;
            sr.close();
        }};
        ch.join();
        CHECK(done.load());
        t.join();
    }
    SECTION("calls after close()") {
        auto ch = channel::channel<int>{};
        auto sr = ch.make_sender_receiver();
        sr.close();
        CHECK(sr.recv() == std::nullopt);
        CHECK(sr.try_recv() == std::nullopt);
        CHECK_THROWS_AS(sr.send(1), std::logic_error);
        sr.close(); // closing twice is a no-op
    }
}

TEST_CASE("Tests workers with channel", "[workers][channel]") {
    auto ch = channel::channel<int>{};
    auto sum = std::atomic_int{0};
    auto next = channel::value_mutex<int>{0};
    {
        auto w = channel::workers{4, [&]() {
            auto sr = ch.make_sender_receiver();
            sr.loop_or_idle([&](int v) {
                sum += v;
            }, [&]() {
                auto n = *next;
                if (*n >= 100) return false;
                auto v = ++*n;
                n.unlock();
                sr.send(v);
                return true;
            });
        }};
    }
    CHECK(sum == 5050);
}
