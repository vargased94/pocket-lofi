#include "core/audio_command.hpp"

#include <atomic>
#include <cstdio>
#include <thread>

namespace {
using pocket_lofi::AudioCommand;
using pocket_lofi::AudioCommandType;
using pocket_lofi::HoldGesture;
using pocket_lofi::SpscQueue;

bool queueOrderAndReserve() {
    SpscQueue<int, 8> queue;
    int value = 0;
    if (queue.pop(value) || queue.size() != 0) {
        return false;
    }
    // With a reserve of 2, only 6 of 8 slots accept; the reserved slots still take
    // pushes without a reserve, as releases do.
    for (int i = 0; i < 6; ++i) {
        if (!queue.push(i, 2)) {
            return false;
        }
    }
    if (queue.push(6, 2) || !queue.push(6) || !queue.push(7) || queue.push(8) || queue.size() != 8 ||
        queue.push(9, 8) || queue.push(9, 100)) {
        return false;
    }
    // FIFO order survives wrapping around the ring many times.
    for (int expected = 0; expected < 1000; ++expected) {
        if (!queue.pop(value) || value != expected || !queue.push(expected + 8)) {
            return false;
        }
    }
    for (int expected = 1000; expected < 1008; ++expected) {
        if (!queue.pop(value) || value != expected) {
            return false;
        }
    }
    return !queue.pop(value) && queue.size() == 0;
}

// Two real threads: every command arrives once, in order, with nothing invented.
bool queueAcrossThreads() {
    static SpscQueue<AudioCommand, 256> queue;
    constexpr std::uint32_t total = 200'000;
    std::atomic<bool> failed{false};
    std::thread consumer([&] {
        std::uint32_t expected = 1;
        AudioCommand command;
        while (expected <= total) {
            if (queue.pop(command)) {
                if (command.trigger != expected || command.pad != expected % 64 ||
                    command.type != (expected % 2 == 0 ? AudioCommandType::Release : AudioCommandType::Trigger)) {
                    failed = true;
                    return;
                }
                ++expected;
            }
        }
    });
    for (std::uint32_t id = 1; id <= total;) {
        const AudioCommand command{id % 2 == 0 ? AudioCommandType::Release : AudioCommandType::Trigger,
                                   static_cast<std::uint8_t>(id % 64), id};
        if (queue.push(command, id % 2 == 0 ? 0 : 64)) {
            ++id;
        }
    }
    consumer.join();
    return !failed && queue.size() == 0;
}

bool holdFiresOnce() {
    HoldGesture hold;
    if (hold.poll(1000) || hold.down()) {
        return false;
    }
    hold.press(100);
    hold.press(300); // repeats do not restart the hold
    if (!hold.down() || hold.poll(599) || !hold.poll(600) || hold.poll(700)) {
        return false;
    }
    hold.release();
    if (hold.poll(2000)) {
        return false;
    }
    // A short press never fires and reports itself on release; a fired hold does not.
    hold.press(5000);
    if (!hold.release() || hold.release()) {
        return false;
    }
    hold.press(6000);
    if (!hold.poll(6500) || hold.release()) {
        return false;
    }
    hold.press(7000);
    hold.cancel(); // focus loss
    if (hold.down() || hold.release()) {
        return false;
    }
    // Timestamps that wrap still measure the hold.
    hold.press(0xFFFFFF00U);
    return !hold.poll(0xFFFFFF00U + 499U) && hold.poll(0xFFFFFF00U + 500U);
}
}

int main() {
    const bool order = queueOrderAndReserve();
    const bool threads = queueAcrossThreads();
    const bool hold = holdFiresOnce();
    if (!order || !threads || !hold) {
        std::fprintf(stderr, "Audio commands: order=%d threads=%d hold=%d\n", order, threads, hold);
        return 1;
    }
    return 0;
}
