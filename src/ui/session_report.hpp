#pragma once

// Session report (CON-06): one timestamped text file per test run with what was
// done, what the app answered and how audio, video and memory behaved. Written by
// the main thread and the e2e driver thread, never by the audio callback, which
// only updates the counters in audio/callback_load.hpp.

#include "audio/callback_load.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>

namespace pocket_lofi::ui {

class SessionReport final {
public:
    SessionReport() = default;
    SessionReport(const SessionReport&) = delete;
    SessionReport& operator=(const SessionReport&) = delete;
    ~SessionReport();

    // Creates or truncates the file. False if it cannot be opened.
    [[nodiscard]] bool open(const char* path);
    [[nodiscard]] bool isOpen() const noexcept { return file_ != nullptr; }
    // Thread safe (not for the audio callback). Each line is "[seconds] KIND text",
    // flushed at once so a crash keeps everything written before it.
    void line(std::string_view kind, std::string_view text);

private:
    std::mutex mutex_;
    std::FILE* file_ = nullptr;
    std::chrono::steady_clock::time_point start_{};
};

// "blocks=375 p50=4% p99=6% max=8% over=0 late=0": percentiles and maximum are the
// lower edge of 1 % bins of the block deadline (p50=4% means 4 to 5 %). With
// totals, adds the exact peak and longest gap since the device opened.
[[nodiscard]] std::string formatLoad(const audio::CallbackLoadSnapshot& load, bool totals = false);
// Resident memory of this process in KiB (Linux /proc), or the peak (getrusage)
// elsewhere; nothing if neither is available.
[[nodiscard]] std::optional<long long> residentKilobytes() noexcept;
[[nodiscard]] std::string hostDescription();

// Main thread: turns per-second observations into report lines.
class SessionMonitor final {
public:
    explicit SessionMonitor(SessionReport& report) : report_(report) {}

    void page(std::string_view name) {
        if (name != page_) {
            page_ = std::string{name};
            report_.line("PAGE", page_);
        }
    }
    void status(std::string_view text) {
        if (text != status_) {
            status_ = std::string{text};
            if (!status_.empty()) {
                report_.line("STATUS", status_);
            }
        }
    }
    void frame(double milliseconds) noexcept {
        ++frames_;
        frameTotal_ += milliseconds;
        frameMax_ = std::max(frameMax_, milliseconds);
    }
    // Writes one SEC line when a second has passed since the previous one.
    // readLoad is called only then, to keep the snapshot copy off idle loops.
    template <typename ReadLoad>
    bool tick(std::uint32_t nowMs, ReadLoad&& readLoad) {
        if (!started_) {
            started_ = true;
            lastMs_ = nowMs;
            previous_ = readLoad();
            return false;
        }
        if (nowMs - lastMs_ < 1000) {
            return false;
        }
        const auto load = readLoad();
        writeSecond(audio::difference(load, previous_));
        previous_ = load;
        lastMs_ = nowMs;
        return true;
    }
    void finish(const audio::CallbackLoadSnapshot& total);

private:
    void writeSecond(const audio::CallbackLoadSnapshot& delta);

    SessionReport& report_;
    std::string page_;
    std::string status_;
    bool started_ = false;
    std::uint32_t lastMs_ = 0;
    audio::CallbackLoadSnapshot previous_{};
    std::uint64_t frames_ = 0;
    double frameTotal_ = 0.0;
    double frameMax_ = 0.0;
    std::uint64_t allFrames_ = 0;
    double allFrameMax_ = 0.0;
    long long peakResident_ = 0;
};

} // namespace pocket_lofi::ui
