<!--
    SPDX-FileCopyrightText: 2024 Simon Gene Gottlieb
    SPDX-License-Identifier: CC-BY-4.0
-->

# Channel

Provides utility functions for threaded work loads.
Header-only, requires C++20.

## Usage
With [CPM](https://github.com/cpm-cmake/CPM.cmake):
```cmake
CPMAddPackage("gh:SGSSGene/channel@0.3.0")
target_link_libraries(your_target PRIVATE channel::channel)
```
Then `#include <channel/channel.h>` (which also provides `value_mutex` and `workers`).

## API
- `channel::value_mutex<T>` value with mutex

    Helps locking a mutex before accessing the value.

    Example 1:
    ```
    auto id = channel::value_mutex<int>{0};

    auto [g, v] = *id; // returns a guard and a pointer to the value
    *v = *v + 1; // safe read/write access to *v
    ```
    Example 2:
    ```
    // value_mutex with multiple read access
    auto id = channel::value_mutex<int, /*.shared=*/ true>{0};

    {
        auto [g, v] = *id; // returns a guard and a pointer with write access
        *v = *v + 1;
    }
    {
        auto [g, v] = *std::as_const(id); // guard with only read access
        int x = *v;
    }
    ```
    Note: `v` is a plain pointer. It is only safe while `g` holds the mutex:
    don't use `v` after `g.unlock()` or after `g` was moved from.
    Without structured bindings, `auto l = *id;` gives a lock object that
    loses access to the value after `l.unlock()` or a move.
- `channel::channel`/`channel::sender_receiver` a channel for processing messages

    Example 1
    ```
    // creates a channel LIFO (Last in First out)(stack)
    auto ch = channel::channel<std::string>{};
    ```
    Example 2:
    ```
    // creates a channel FIFO (First in First out)(queue)
    auto ch = channel::channel<std::string, std::deque>{};
    ```
    Example 3:
    ```
    // Every thread needs its own sender_receiver
    auto sender_receiver = ch.make_sender_receiver();
    ```
    Example 4:
    ```
        sender_receiver.send("message"); // sends a message
        // blocks until a message has arrived, or no message is available and all
        // sender/receivers are waiting to receive a message
        auto msg = sender_receiver.recv(); // -> std::optional<std::string>

        // returns a message if one is available, otherwise std::nullopt
        auto msg2 = sender_receiver.try_recv(); // -> std::optional<std::string>
    ```
    Example 5:
    ```
        // processes messages until no work is left; if no message is available,
        // the idle callback is called to produce more work. Once it returns false
        // and all sender_receivers are waiting, loop_or_idle returns.
        sender_receiver.loop_or_idle([&](std::string msg) {
            // work on msg, may call sender_receiver.send(...)
        }, [&]() -> bool {
            // produce new work via sender_receiver.send(...)
            return /*more work left?*/ false;
        });

        // single step of the loop above: -> std::optional<std::string>
        auto msg3 = sender_receiver.recv_or_idle([&]() -> bool { return false; });
    ```
    Example 6:
    ```
        sender_receiver.close(); // unregisters early (the destructor also does this)
        // after close(): recv()/try_recv() return std::nullopt,
        //                send() throws std::logic_error
        ch.join();               // waits until all sender_receivers are closed/destroyed
    ```

    When does `recv()` return `std::nullopt`? Only when no message is queued and
    all *currently existing* sender_receivers are waiting in `recv()`. The last one
    to wait gets `std::nullopt`; once it closes, the next one wakes up and also
    gets `std::nullopt`, until all have finished.
    Notes:
    - a sender_receiver that is created later is not waited for, and `join()`
      returns immediately if none exists (yet);
    - `join()` (also called by the destructor of `channel`) deadlocks if the
      calling thread still owns a sender_receiver of that channel.

- `channel::workers` a group of threads

    ```
    // runs the callback on 8 threads; join() or the destructor waits for them
    auto w = channel::workers{8, [&]() {
        auto sender_receiver = ch.make_sender_receiver();
        sender_receiver.loop_or_idle(/*work*/..., /*idle*/...);
    }};
    w.join();
    ```
    With 0 threads, the callback runs once on the calling thread, inside the
    constructor.
