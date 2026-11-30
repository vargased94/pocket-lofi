#pragma once

#include "audio/diagnostic_tone.hpp"

#include <array>
#include <cstdio>

namespace pocket_lofi::ui {

// Main thread only. Hold results in memory until the window closes so writing
// the report does not add latency to later events in the same session.
class LatencyProbe final {
public:
    explicit LatencyProbe(audio::AudioOutput& audio) noexcept
        : audio_(audio), frequency_(SDL_GetPerformanceFrequency()) {}

    ~LatencyProbe() {
        collect();
        const auto* backend = SDL_GetCurrentAudioDriver();
        const auto dropped = audio_.droppedTriggerReceipts();
        const auto unobserved = pending_ > dropped ? pending_ - dropped : 0;
        std::fprintf(stderr,
                     "latency-probe backend=%s rate=%d block=%u counter_hz=%llu received=%zu "
                     "rejected=%zu dropped_audio=%u dropped_report=%zu unobserved=%zu\n",
                     backend ? backend : "none",
                     audio_.sampleRate(), static_cast<unsigned>(audio_.blockFrames()),
                     static_cast<unsigned long long>(frequency_), count_, rejected_,
                     static_cast<unsigned>(dropped), overflow_, unobserved);
        for (std::size_t i = 0; i < count_; ++i) {
            const auto& sample = samples_[i];
            const auto elapsed = sample.observed - sample.receipt.inputCounter;
            const auto milliseconds = 1000.0 * static_cast<double>(elapsed) / static_cast<double>(frequency_);
            std::fprintf(stderr, "trigger=%u pad=%u frame=%llu observed_upper_ms=%.3f source=%s\n",
                         static_cast<unsigned>(sample.receipt.trigger), static_cast<unsigned>(sample.receipt.pad),
                         static_cast<unsigned long long>(sample.receipt.frame), milliseconds,
                         sample.source);
        }
    }

    void trigger(std::uint32_t id, bool controller) noexcept {
        if (id == 0) {
            ++rejected_;
        } else {
            sources_[id % sources_.size()] = {id, controller};
            ++pending_;
        }
    }

    [[nodiscard]] bool waiting() const noexcept {
        return pending_ > audio_.droppedTriggerReceipts();
    }

    void collect() noexcept {
        audio::AudioOutput::TriggerReceipt receipt{};
        while (audio_.popTriggerReceipt(receipt)) {
            --pending_;
            if (count_ == samples_.size()) {
                ++overflow_;
                continue;
            }
            const auto& source = sources_[receipt.trigger % sources_.size()];
            samples_[count_++] = {receipt, SDL_GetPerformanceCounter(),
                                  source.id != receipt.trigger ? "unknown" : source.controller ? "controller" : "keyboard"};
        }
    }

private:
    struct Sample {
        audio::AudioOutput::TriggerReceipt receipt;
        std::uint64_t observed;
        const char* source;
    };
    struct Source {
        std::uint32_t id = 0;
        bool controller = false;
    };

    audio::AudioOutput& audio_;
    std::uint64_t frequency_;
    std::array<Sample, 1024> samples_{};
    std::array<Source, 512> sources_{};
    std::size_t count_ = 0;
    std::size_t pending_ = 0;
    std::size_t rejected_ = 0;
    std::size_t overflow_ = 0;
};

} // namespace pocket_lofi::ui
