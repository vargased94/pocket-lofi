#include "ui/session_report.hpp"

#include <cinttypes>

#if defined(__unix__) || defined(__APPLE__)
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>
#endif

namespace pocket_lofi::ui {

SessionReport::~SessionReport() {
    if (file_ != nullptr) {
        std::fclose(file_);
    }
}

bool SessionReport::open(const char* path) {
    const std::lock_guard lock{mutex_};
    if (file_ != nullptr) {
        std::fclose(file_);
    }
    file_ = path != nullptr ? std::fopen(path, "w") : nullptr;
    start_ = std::chrono::steady_clock::now();
    return file_ != nullptr;
}

void SessionReport::line(std::string_view kind, std::string_view text) {
    const std::lock_guard lock{mutex_};
    if (file_ == nullptr) {
        return;
    }
    const auto elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    std::fprintf(file_, "[%9.3f] %.*s %.*s\n", elapsed, static_cast<int>(kind.size()), kind.data(),
                 static_cast<int>(text.size()), text.data());
    std::fflush(file_);
}

std::string formatLoad(const audio::CallbackLoadSnapshot& load, bool totals) {
    const auto percent = [](int bin) { return bin < 0 ? std::string{"-"} : std::to_string(bin) + "%"; };
    std::string text = "blocks=" + std::to_string(load.blocks) +
                       " p50=" + percent(audio::loadPercentile(load, 0.50)) +
                       " p99=" + percent(audio::loadPercentile(load, 0.99)) +
                       " max=" + percent(audio::loadMaximumBin(load)) +
                       " over=" + std::to_string(load.overruns) +
                       " late=" + std::to_string(load.lateStarts);
    if (totals) {
        char extra[96];
        std::snprintf(extra, sizeof extra, " peak=%.1f%% max_gap=%.2fx",
                      static_cast<double>(load.maxLoadPermille) / 10.0,
                      static_cast<double>(load.maxIntervalPermille) / 1000.0);
        text += extra;
    }
    return text;
}

std::optional<long long> residentKilobytes() noexcept {
#if defined(__linux__)
    if (std::FILE* statm = std::fopen("/proc/self/statm", "r")) {
        long long size = 0;
        long long resident = 0;
        const int read = std::fscanf(statm, "%lld %lld", &size, &resident);
        std::fclose(statm);
        const long page = sysconf(_SC_PAGESIZE);
        if (read == 2 && page > 0) {
            return resident * page / 1024;
        }
    }
#endif
#if defined(__unix__) || defined(__APPLE__)
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
#if defined(__APPLE__)
        return static_cast<long long>(usage.ru_maxrss) / 1024; // bytes on macOS
#else
        return static_cast<long long>(usage.ru_maxrss);        // KiB on Linux
#endif
    }
#endif
    return std::nullopt;
}

std::string hostDescription() {
#if defined(__unix__) || defined(__APPLE__)
    utsname name{};
    if (uname(&name) == 0) {
        return std::string{name.sysname} + ' ' + name.release + ' ' + name.machine + " (" + name.version + ')';
    }
#endif
    return "unknown";
}

void SessionMonitor::writeSecond(const audio::CallbackLoadSnapshot& delta) {
    char video[96];
    std::snprintf(video, sizeof video, " | video frames=%" PRIu64 " draw_avg=%.2fms draw_max=%.2fms", frames_,
                  frames_ != 0 ? frameTotal_ / static_cast<double>(frames_) : 0.0, frameMax_);
    std::string text = "audio " + formatLoad(delta) + video;
    if (const auto resident = residentKilobytes()) {
        peakResident_ = std::max(peakResident_, *resident);
        text += " | rss_kb=" + std::to_string(*resident);
    }
    report_.line("SEC", text);
    allFrames_ += frames_;
    allFrameMax_ = std::max(allFrameMax_, frameMax_);
    frames_ = 0;
    frameTotal_ = 0.0;
    frameMax_ = 0.0;
}

void SessionMonitor::finish(const audio::CallbackLoadSnapshot& total) {
    report_.line("SUMMARY", "audio " + formatLoad(total, true));
    char video[96];
    std::snprintf(video, sizeof video, "video frames=%" PRIu64 " draw_max=%.2fms", allFrames_ + frames_,
                  std::max(allFrameMax_, frameMax_));
    report_.line("SUMMARY", video);
    if (const auto resident = residentKilobytes()) {
        report_.line("SUMMARY", "memory rss_kb=" + std::to_string(*resident) +
                                    " peak_rss_kb=" + std::to_string(std::max(peakResident_, *resident)));
    }
}

} // namespace pocket_lofi::ui
