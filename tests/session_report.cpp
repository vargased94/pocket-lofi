// Session report and audio callback load (CON-06).
#include "audio/callback_load.hpp"
#include "ui/session_report.hpp"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace {
using namespace pocket_lofi;
namespace fs = std::filesystem;

#define CHECK(condition)                                                                 \
    do {                                                                                 \
        if (!(condition)) {                                                              \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                \
        }                                                                                \
    } while (false)

std::vector<std::string> readLines(const fs::path& path) {
    std::ifstream input{path};
    std::vector<std::string> lines;
    for (std::string line; std::getline(input, line);) {
        lines.push_back(line);
    }
    return lines;
}

fs::path temporaryFile(const char* name) {
    return fs::temp_directory_path() / (std::string{"pocket-lofi-"} + name + "-" +
                                        std::to_string(static_cast<long long>(std::hash<std::thread::id>{}(
                                            std::this_thread::get_id()) % 100000)) + ".txt");
}

bool recordBins() {
    audio::CallbackLoad load;
    load.record(50, 1000, 0);    // 5 %
    load.record(999, 1000, 0);   // 99.9 %: still on time
    load.record(1000, 1000, 0);  // exactly the deadline: on time
    load.record(1001, 1000, 0);  // past the deadline
    load.record(5000, 1000, 0);  // 500 %: last bin
    load.record(10, 0, 0);       // no deadline: ignored
    const auto snapshot = load.snapshot();
    CHECK(snapshot.blocks == 5);
    CHECK(snapshot.histogram[5] == 1);
    CHECK(snapshot.histogram[99] == 1);
    CHECK(snapshot.histogram[100] == 2);
    CHECK(snapshot.histogram[audio::CallbackLoadSnapshot::bins - 1] == 1);
    CHECK(snapshot.overruns == 2);
    CHECK(snapshot.maxLoadPermille == 5000);
    load.reset();
    const auto cleared = load.snapshot();
    CHECK(cleared.blocks == 0 && cleared.overruns == 0 && cleared.maxLoadPermille == 0);
    CHECK(audio::loadMaximumBin(cleared) == -1);
    return true;
}

bool recordIntervals() {
    audio::CallbackLoad load;
    load.record(10, 1000, 0);     // first block: no gap
    load.record(10, 1000, 1000);  // on period
    load.record(10, 1000, 1500);  // 1.5 periods: not late
    load.record(10, 1000, 1501);  // late
    load.record(10, 1000, 3000);  // late
    const auto snapshot = load.snapshot();
    CHECK(snapshot.lateStarts == 2);
    CHECK(snapshot.maxIntervalPermille == 3000);
    return true;
}

bool percentiles() {
    audio::CallbackLoadSnapshot load;
    CHECK(audio::loadPercentile(load, 0.5) == -1);
    load.histogram[3] = 98;
    load.histogram[7] = 1;
    load.histogram[50] = 1;
    load.blocks = 100;
    CHECK(audio::loadPercentile(load, 0.50) == 3);
    CHECK(audio::loadPercentile(load, 0.98) == 3);
    CHECK(audio::loadPercentile(load, 0.99) == 7);
    CHECK(audio::loadPercentile(load, 1.0) == 50);
    CHECK(audio::loadMaximumBin(load) == 50);
    CHECK(audio::loadPercentile(load, 0.0) == -1);
    CHECK(audio::loadPercentile(load, 1.5) == -1);
    CHECK(ui::formatLoad(load) == "blocks=100 p50=3% p99=7% max=50% over=0 late=0");
    load.maxLoadPermille = 505;
    load.maxIntervalPermille = 1250;
    CHECK(ui::formatLoad(load, true) == "blocks=100 p50=3% p99=7% max=50% over=0 late=0 peak=50.5% max_gap=1.25x");
    CHECK(ui::formatLoad(audio::CallbackLoadSnapshot{}) == "blocks=0 p50=- p99=- max=- over=0 late=0");
    return true;
}

bool differences() {
    audio::CallbackLoadSnapshot earlier;
    earlier.histogram[4] = 10;
    earlier.blocks = 10;
    earlier.overruns = 1;
    earlier.maxLoadPermille = 300;
    auto later = earlier;
    later.histogram[4] = 15;
    later.histogram[9] = 2;
    later.blocks = 17;
    later.overruns = 1;
    later.lateStarts = 3;
    later.maxLoadPermille = 400;
    const auto delta = audio::difference(later, earlier);
    CHECK(delta.blocks == 7 && delta.histogram[4] == 5 && delta.histogram[9] == 2);
    CHECK(delta.overruns == 0 && delta.lateStarts == 3);
    CHECK(delta.maxLoadPermille == 400);
    // A reopened device restarts its counters: never wrap around.
    const auto reopened = audio::difference(earlier, later);
    CHECK(reopened.blocks == 0 && reopened.histogram[9] == 0 && reopened.lateStarts == 0);
    return true;
}

bool reportLines() {
    const auto path = temporaryFile("report");
    {
        ui::SessionReport report;
        report.line("IGNORED", "not open yet"); // no file: nothing happens
        CHECK(report.open(path.string().c_str()));
        CHECK(report.isOpen());
        report.line("NOTE", "hello world");
        std::vector<std::thread> writers;
        for (int writer = 0; writer < 4; ++writer) {
            writers.emplace_back([&report, writer] {
                for (int i = 0; i < 250; ++i) {
                    report.line("STEP", "writer " + std::to_string(writer) + " line " + std::to_string(i));
                }
            });
        }
        for (auto& writer : writers) {
            writer.join();
        }
    }
    const auto lines = readLines(path);
    CHECK(lines.size() == 1001);
    const std::regex format{R"(\[ *[0-9]+\.[0-9]{3}\] (NOTE hello world|STEP writer [0-3] line [0-9]+))"};
    for (const auto& line : lines) {
        CHECK(std::regex_match(line, format));
    }
    fs::remove(path);
    ui::SessionReport missing;
    CHECK(!missing.open((fs::temp_directory_path() / "pocket-lofi-no-such-dir" / "x" / "r.txt").string().c_str()));
    CHECK(!missing.isOpen());
    missing.line("NOTE", "dropped");
    return true;
}

bool monitorLines() {
    const auto path = temporaryFile("monitor");
    {
        ui::SessionReport report;
        CHECK(report.open(path.string().c_str()));
        ui::SessionMonitor monitor{report};
        monitor.page("PERFORM");
        monitor.page("PERFORM");     // unchanged: no line
        monitor.status("");          // empty: no line
        monitor.status("LOADED A01");
        monitor.status("LOADED A01");
        audio::CallbackLoadSnapshot load;
        int reads = 0;
        CHECK(!monitor.tick(1000, [&] { ++reads; return load; })); // primes
        monitor.frame(2.0);
        monitor.frame(4.0);
        load.histogram[6] = 375;
        load.blocks = 375;
        CHECK(!monitor.tick(1999, [&] { ++reads; return load; }));
        CHECK(reads == 1);
        CHECK(monitor.tick(2000, [&] { ++reads; return load; }));
        CHECK(reads == 2);
        monitor.page("SEQ");
        monitor.finish(load);
    }
    const auto lines = readLines(path);
    std::ostringstream all;
    for (const auto& line : lines) {
        all << line << '\n';
    }
    const auto text = all.str();
    CHECK(text.find("] PAGE PERFORM\n") != std::string::npos);
    CHECK(text.find("PAGE PERFORM", text.find("PAGE PERFORM") + 1) == std::string::npos);
    CHECK(text.find("] STATUS LOADED A01\n") != std::string::npos);
    CHECK(text.find("STATUS LOADED A01", text.find("STATUS LOADED A01") + 1) == std::string::npos);
    CHECK(text.find("] SEC audio blocks=375 p50=6% p99=6% max=6% over=0 late=0 | video frames=2 "
                    "draw_avg=3.00ms draw_max=4.00ms") != std::string::npos);
    CHECK(text.find("] PAGE SEQ\n") != std::string::npos);
    CHECK(text.find("] SUMMARY audio blocks=375") != std::string::npos);
    CHECK(text.find("] SUMMARY video frames=2 draw_max=4.00ms") != std::string::npos);
    fs::remove(path);
    return true;
}
}

int main() {
    const bool ok = recordBins() && recordIntervals() && percentiles() && differences() && reportLines() &&
                    monitorLines();
    std::puts(ok ? "session report: ok" : "session report: FAILED");
    return ok ? 0 : 1;
}
