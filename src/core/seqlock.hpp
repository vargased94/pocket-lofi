#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace pocket_lofi {

// Single-writer seqlock over N 64-bit words. The writer (main) never waits; the
// reader (audio) copies the words and reports a torn read, which it simply drops
// and retries on its next block. Every access is atomic, so there is no data race.
// Lock-free, no allocation; read is bounded (N loads plus two counter loads).
template <std::size_t N>
class SeqlockWords final {
public:
    using Words = std::array<std::uint64_t, N>;
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free,
                  "The seqlock must not use a lock.");

    explicit SeqlockWords(const Words& initial = {}) noexcept {
        for (std::size_t i = 0; i < N; ++i) {
            words_[i].store(initial[i], std::memory_order_relaxed);
        }
    }

    // Writer only. An odd sequence marks a write in progress.
    void publish(const Words& words) noexcept {
        const auto sequence = sequence_.load(std::memory_order_relaxed);
        sequence_.store(sequence + 1, std::memory_order_relaxed);
        std::atomic_thread_fence(std::memory_order_release);
        for (std::size_t i = 0; i < N; ++i) {
            words_[i].store(words[i], std::memory_order_relaxed);
        }
        sequence_.store(sequence + 2, std::memory_order_release);
    }

    // Reader. False when a write was in progress or happened during the copy;
    // out is then unspecified and must be ignored.
    [[nodiscard]] bool read(Words& out) const noexcept {
        const auto before = sequence_.load(std::memory_order_acquire);
        if ((before & 1U) != 0) {
            return false;
        }
        for (std::size_t i = 0; i < N; ++i) {
            out[i] = words_[i].load(std::memory_order_relaxed);
        }
        std::atomic_thread_fence(std::memory_order_acquire);
        return sequence_.load(std::memory_order_relaxed) == before;
    }

private:
    std::atomic<std::uint32_t> sequence_{0};
    std::array<std::atomic<std::uint64_t>, N> words_{};
};

} // namespace pocket_lofi
