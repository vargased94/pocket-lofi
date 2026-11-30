#include "core/sequencer.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
using namespace pocket_lofi;

struct Hit {
    std::uint64_t frame;
    std::uint8_t pad;
    std::uint32_t tick;
};

// Advances in fixed blocks and records the absolute frame of every hit.
std::vector<Hit> run(SequencerClock& clock, const Pattern& pattern, std::uint64_t frames, std::uint32_t block) {
    std::vector<Hit> hits;
    while (clock.frame() < frames) {
        const auto start = clock.frame();
        clock.advance(block, pattern, [&](std::uint32_t offset, const SequenceEvent& event) {
            if (offset >= block) {
                hits.push_back({~std::uint64_t{0}, event.pad, event.tick});
            }
            hits.push_back({start + offset, event.pad, event.tick});
        });
    }
    return hits;
}

// Independent reference: floor(time * rate * 60 / (bpm * ppq * 100)) from time zero.
std::uint64_t reference(std::uint64_t time, std::uint64_t rate, std::uint64_t bpm) {
    return time * rate * 60 / (bpm * sequencePpq * timeScale);
}

bool patternEditing() {
    Pattern pattern;
    if (!pattern.setStep(3, 4, true) || !pattern.setStep(0, 4, true) || !pattern.setStep(9, 0, true) ||
        pattern.setStep(0, 4, true) || pattern.setStep(0, 16, true) || pattern.count != 3 ||
        pattern.events[0] != SequenceEvent{0, 9, 100} || pattern.events[1] != SequenceEvent{960, 0, 100} ||
        pattern.events[2] != SequenceEvent{960, 3, 100} || !pattern.hasStep(3, 4) || pattern.hasStep(3, 5)) {
        return false;
    }
    if (pattern.insert({0, 64, 100}) || pattern.insert({barTicks, 0, 100}) || pattern.insert({1, 0, 0}) ||
        pattern.insert({1, 0, 128}) || !pattern.insert({1, 0, 127}) || !pattern.erase(0, 1) || pattern.erase(0, 1) ||
        !pattern.setStep(3, 4, false) || pattern.count != 2) {
        return false;
    }
    Pattern full;
    for (std::size_t pad = 0; pad < performPadCount; ++pad) {
        for (std::uint32_t step = 0; step < patternSteps; ++step) {
            if (!full.setStep(pad, step, true)) {
                return false;
            }
        }
    }
    return full.count == maxPatternEvents && !full.insert({1, 0, 100});
}

bool recordingCompensation() {
    Pattern pattern;
    pattern.bpm = 120;
    SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    const auto advance = [&](std::uint32_t frames) {
        clock.advance(frames, pattern, [](std::uint32_t, const SequenceEvent&) {});
    };
    advance(7500);
    const auto corrected = clock.position(pattern, 500);
    if (clock.frame() != 7500 || clock.position(pattern) != 30000 || corrected != 28000 ||
        clock.position(pattern, 7501) != 0 ||
        quantizeHit(corrected, 0, barTicks, 50).micro != 40 ||
        quantizeHit(corrected, 50, barTicks, 50).micro != 20 ||
        quantizeHit(corrected, 100, barTicks, 50).micro != 0) {
        return false;
    }
    // One 120 BPM bar is 96000 frames; a lookback may cross its regular wrap.
    advance(96250 - 7500);
    if (clock.position(pattern) != 1000 || clock.position(pattern, 500) != 383000) {
        return false;
    }
    // Tempo changes preserve musical time at their anchor without looking
    // into the previous tempo segment.
    pattern.bpm = 60;
    clock.update(pattern);
    advance(750);
    if (clock.position(pattern) != 2500 || clock.position(pattern, 500) != 1500 ||
        clock.position(pattern, 1000) != 1000) {
        return false;
    }
    pattern.bpm = 90;
    clock.switchTo(pattern);
    advance(600);
    if (clock.position(pattern, 500) != 300 || clock.position(pattern, 601) != 0) {
        return false;
    }
    clock.start(pattern);
    return clock.position(pattern, 500) == 0 && clock.frame() == 0;
}

bool quantizeAndRecordPosition() {
    constexpr auto length = barTicks;
    const auto at = [](std::uint64_t time, int q, std::uint32_t len = barTicks, int swing = 50) {
        const auto hit = quantizeHit(time, q, len, swing);
        return std::pair<std::uint32_t, int>{hit.tick, hit.micro};
    };
    using P = std::pair<std::uint32_t, int>;
    // Base = nearest (swung) step; micro keeps (1 - q) of the distance, rounded to a tick.
    if (at(30000, 0) != P{240, 60} || at(30000, 100) != P{240, 0} || at(30000, 50) != P{240, 30} ||
        at(36000, 100) != P{240, 0} /* a tie goes to the earlier step */ || at(35999, 100) != P{240, 0} ||
        at(36001, 100) != P{480, 0} || at(30049, 0) != P{240, 60} || at(30050, 0) != P{240, 61} ||
        at(23000, 35) != P{240, -7} || at(383900, 100) != P{0, 0} || at(383900, 0) != P{0, -1} ||
        at(30000, 150) != P{240, 0} || at(30000, -5) != P{240, 60} || at(30000, 100, 0) != P{0, 0} ||
        at(5000, 0) != P{0, 50} || at(length * timeScale + 30000, 0) != P{240, 60}) {
        return false;
    }
    // With swing the offset is measured from the swung step, so playback lands on
    // the recorded time and swing is applied once.
    const auto swung = at(30000, 0, length, 60);
    const auto swungLate = at(36000, 0, length, 60);
    const auto total = static_cast<std::uint64_t>(length) * timeScale;
    if (swung != P{240, 12} || swungLate != P{240, 72} ||
        playTime({240, 0, 100, 12}, 60, total) != 30000 || playTime({240, 0, 100, 72}, 60, total) != 36000) {
        return false;
    }
    // Recorded hits off the grid count for their sixteenth and are cleared with it.
    Pattern pattern;
    if (!pattern.insert({250, 3, 100}) || !pattern.insert({479, 3, 100}) || !pattern.insert({240, 4, 100}) ||
        !pattern.hasInStep(3, 1) || pattern.hasStep(3, 1) || pattern.hasInStep(3, 2) || !pattern.hasInStep(4, 1) ||
        pattern.clearStep(3, 1) != 2 || pattern.count != 1 || pattern.clearStep(3, 1) != 0 ||
        pattern.events[0] != SequenceEvent{240, 4, 100}) {
        return false;
    }
    // The clock reports the straight position inside the pattern while playing.
    Pattern bar;
    bar.bpm = 120; // 6000 frames per sixteenth
    SequencerClock clock;
    clock.configure(48000);
    clock.start(bar);
    run(clock, bar, 9000, 1000);
    const bool middle = clock.position(bar) == 36000; // 1.5 sixteenths
    run(clock, bar, 96000 + 3000, 1000);
    return middle && clock.position(bar) == 12000; // wraps into the next bar
}

bool barsAndVelocity() {
    // Two bars at 120 BPM: hits on steps 1 and 17 fall at 0 and 96000, and the
    // pattern loops after 192000 frames.
    Pattern pattern;
    pattern.bpm = 120;
    if (pattern.setStep(0, 16, true) || !pattern.setBars(2) || !pattern.setStep(0, 0, true) ||
        !pattern.setStep(1, 16, true) || !pattern.setStep(2, 31, true) || pattern.lengthTicks() != 2 * barTicks) {
        return false;
    }
    SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    auto hits = run(clock, pattern, 192000 * 2, 512);
    const std::vector<std::uint64_t> expected{0, 96000, 186000, 192000, 288000, 378000};
    if (hits.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].frame != expected[i]) {
            return false;
        }
    }
    // The display step counts across bars; quantizing wraps at the pattern end.
    SequencerClock middle;
    middle.configure(48000);
    middle.start(pattern);
    run(middle, pattern, 96000 + 6000, 1000);
    if (middle.step(pattern) != 17 || quantizeHit(767900, 100, pattern.lengthTicks(), 50).tick != 0 ||
        quantizeHit(383900, 100, pattern.lengthTicks(), 50).tick != 3840) {
        return false;
    }
    // Shrinking is refused while hits remain in the dropped bars; growing is free.
    if (pattern.setBars(1) || pattern.bars != 2 || pattern.setBars(5) || pattern.setBars(0) ||
        !pattern.setBars(4) || !pattern.setStep(3, 63, true) || pattern.setBars(3)) {
        return false;
    }
    // Velocity edits move every hit in the cell and stay within 1..127.
    Pattern velocity;
    if (!velocity.insert({240, 4, 100}) || !velocity.insert({300, 4, 90}) || !velocity.adjustVelocity(4, 1, -95) ||
        velocity.events[0].velocity != 5 || velocity.events[1].velocity != 1 || velocity.velocityInStep(4, 1) != 5 ||
        !velocity.adjustVelocity(4, 1, 200) || velocity.adjustVelocity(4, 1, 1) || velocity.events[1].velocity != 127 ||
        velocity.adjustVelocity(4, 2, 5) || velocity.velocityInStep(4, 2) != 0) {
        return false;
    }
    return true;
}

bool microtiming() {
    const auto length = static_cast<std::uint64_t>(barTicks) * timeScale;
    // Offsets add after swing; a negative offset on step 1 wraps to the bar end.
    if (playTime({0, 0, 100, -50}, 50, length) != length - 5000 || playTime({240, 0, 100, 0}, 60, length) != 28800 ||
        playTime({240, 0, 100, -119}, 75, length) != 24000 + 12000 - 11900 || playTime({0, 0, 100, 0}, 50, 0) != 0) {
        return false;
    }
    Pattern limits;
    if (limits.insert({0, 0, 100, 120}) || limits.insert({0, 0, 100, -120}) || !limits.insert({0, 0, 100, -119}) ||
        !limits.nudge(0, 0, 500) || limits.events[0].micro != maxMicro || limits.nudge(0, 0, 1) ||
        !limits.nudge(0, 0, -1000) || limits.microInStep(0, 0) != -maxMicro || limits.nudge(0, 1, 5) ||
        limits.microInStep(0, 1) != 0) {
        return false;
    }
    // Playback follows real time, not the stored order: within a step, between a
    // swung odd step and the next even one, and across the bar end.
    Pattern pattern;
    pattern.bpm = 120;   // 0.25 frames per hundredth of a tick
    pattern.swing = 75;
    if (!pattern.insert({0, 0, 100, 50}) || !pattern.insert({0, 1, 100, -50}) ||
        !pattern.insert({960, 2, 100, 30}) || !pattern.insert({960, 3, 100, -30}) ||
        !pattern.insert({240, 4, 100, 119}) || !pattern.insert({480, 5, 100, -119})) {
        return false;
    }
    SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    const auto hits = run(clock, pattern, 192000, 128);
    const std::vector<std::pair<std::uint64_t, std::uint8_t>> expected{
        {1250, 0},                  // step 1 +50
        {9025, 5},                  // step 3 -119: 48000 - 11900 = 36100
        {11975, 4},                 // step 2 swung +120, +119: 24000 + 12000 + 11900 = 47900
        {23250, 3}, {24750, 2},     // step 5, -30 before +30
        {94750, 1},                 // step 1 -50 wraps to just before bar 2
        {97250, 0}, {105025, 5}, {107975, 4}, {119250, 3}, {120750, 2}, {190750, 1}};
    if (hits.size() != expected.size()) {
        std::fprintf(stderr, "micro hits %zu\n", hits.size());
        return false;
    }
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].frame != expected[i].first || hits[i].pad != expected[i].second) {
            std::fprintf(stderr, "micro hit %zu: %llu pad %u\n", i, static_cast<unsigned long long>(hits[i].frame),
                         hits[i].pad);
            return false;
        }
    }
    return true;
}

bool patternSwitchAtBar() {
    // PTN A at 120 BPM (bar = 96000 frames) switches on its next bar line to PTN B
    // at 90 BPM (bar = 128000 frames); B starts from its own beginning there.
    Pattern a;
    a.bpm = 120;
    Pattern b;
    b.bpm = 90;
    if (!a.setStep(0, 0, true) || !a.setStep(0, 8, true) || !b.setStep(1, 0, true) || !b.setStep(1, 4, true)) {
        return false;
    }
    SequencerClock clock;
    clock.configure(48000);
    clock.start(a);
    auto hits = run(clock, a, 30000, 1000);                 // A01 at 0
    if (clock.nextBarFrame() != 96000) {
        return false;
    }
    auto more = run(clock, a, 96000, 1000);                 // A01 at 48000
    hits.insert(hits.end(), more.begin(), more.end());
    clock.switchTo(b);
    more = run(clock, b, 96000 + 128000 + 1000, 1000);      // A02 at 96000, 128000, 224000
    hits.insert(hits.end(), more.begin(), more.end());
    const std::vector<std::pair<std::uint64_t, std::uint8_t>> expected{
        {0, 0}, {48000, 0}, {96000, 1}, {128000, 1}, {224000, 1}};
    if (hits.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].frame != expected[i].first || hits[i].pad != expected[i].second) {
            return false;
        }
    }
    // The next bar line follows the new tempo: 96000 + 128000.
    return clock.nextBarFrame() == 352000 && clock.step(b) == 0;
}

bool patternSwitchOnBlockStart() {
    // Regression: at 300 BPM a bar is 38400 frames, exactly 300 blocks of 128, so
    // bar lines land on block starts. Rendering the block before one, the next bar
    // line is exactly that block's end; on the line itself it is the following bar,
    // so a caller that only accepts lines inside the block never switches. Same
    // after a tempo re-anchor (120 BPM until frame 1920, then 300 BPM).
    Pattern a;
    a.bpm = 300;
    if (!a.setStep(0, 0, true)) {
        return false;
    }
    SequencerClock clock;
    clock.configure(48000);
    clock.start(a);
    run(clock, a, 38400 - 128, 128);
    if (clock.nextBarFrame() != 38400) {
        return false;
    }
    run(clock, a, 38400, 128);
    if (clock.nextBarFrame() != 76800) {
        return false;
    }
    Pattern slow = a;
    slow.bpm = 120;
    SequencerClock tempo;
    tempo.configure(48000);
    tempo.start(slow);
    run(tempo, slow, 1920, 128);
    tempo.update(a);                                           // time 7680 at frame 1920
    run(tempo, a, 39552 - 128, 128);
    return tempo.frame() == 39424 && tempo.nextBarFrame() == 39552;
}

bool swingTiming() {
    // Straight at 50%; odd sixteenths move by (2s - 1) x step; off-grid ticks do not move.
    if (swungTime(240, 50) != 24000 || swungTime(480, 57) != 48000 || swungTime(240, 57) != 24000 + 3360 ||
        swungTime(250, 75) != 25000) {
        return false;
    }
    // SEQUENCER: at 85 BPM, 57% delays the odd sixteenth by 24.706 ms; 60% by 35.294 ms.
    const auto delayMs = [](int swing) {
        const auto frames = static_cast<double>(reference(swungTime(240, swing), 48000, 85)) -
                            static_cast<double>(reference(swungTime(240, 50), 48000, 85));
        return frames * 1000.0 / 48000.0;
    };
    return std::abs(delayMs(57) - 24.706) < 0.021 && std::abs(delayMs(60) - 35.294) < 0.021 && delayMs(50) == 0.0;
}

bool eventsOnBlockBoundaries() {
    // 120 BPM at 48 kHz: one sixteenth is exactly 6000 frames; 120-frame blocks put
    // every hit on a block start, and 128-frame blocks inside blocks.
    Pattern pattern;
    pattern.bpm = 120;
    for (std::uint32_t step = 0; step < patternSteps; ++step) {
        pattern.setStep(0, step, true);
    }
    for (const std::uint32_t block : {120U, 128U, 1U, 6000U, 7000U}) {
        SequencerClock clock;
        clock.configure(48000);
        clock.start(pattern);
        auto hits = run(clock, pattern, 6000 * 40, block);
        // The last block may reach past the limit; only hits before it count.
        std::erase_if(hits, [](const Hit& hit) { return hit.frame >= 6000 * 40; });
        if (hits.size() != 40) {
            return false;
        }
        for (std::size_t i = 0; i < hits.size(); ++i) {
            if (hits[i].frame != i * 6000 || hits[i].tick != (i % 16) * stepTicks) {
                std::fprintf(stderr, "block %u hit %zu at %llu\n", block, i, static_cast<unsigned long long>(hits[i].frame));
                return false;
            }
        }
    }
    return true;
}

bool oneHourWithoutDrift() {
    // Every hit for one hour at 85 BPM with 57% swing must land exactly on the
    // independently computed frame: no accumulated error at all.
    Pattern pattern;
    pattern.swing = 57;
    for (std::uint32_t step = 0; step < patternSteps; ++step) {
        pattern.setStep(0, step, true);
        if (step % 2 == 1) {
            pattern.setStep(5, step, true);
        }
    }
    constexpr std::uint64_t hour = 48000ULL * 3600;
    SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    const auto hits = run(clock, pattern, hour, 512);
    const auto length = static_cast<std::uint64_t>(barTicks) * timeScale;
    std::size_t index = 0;
    std::uint64_t expected = 0;
    for (std::uint64_t loop = 0;; ++loop) {
        bool past = false;
        for (std::size_t e = 0; e < pattern.count; ++e) {
            const auto frame = reference(loop * length + swungTime(pattern.events[e].tick, 57), 48000, 85);
            if (frame >= hour) {
                past = true;
                break;
            }
            if (index >= hits.size() || hits[index].frame != frame || hits[index].pad != pattern.events[e].pad) {
                std::fprintf(stderr, "drift at hit %zu\n", index);
                return false;
            }
            ++index;
            ++expected;
        }
        if (past) {
            break;
        }
    }
    // 85 BPM for an hour is 1275 bars of 24 hits.
    return index == hits.size() && expected == 1275 * 24;
}

bool tempoAndPatternChanges() {
    Pattern pattern;
    pattern.bpm = 120;
    for (std::uint32_t step = 0; step < patternSteps; ++step) {
        pattern.setStep(0, step, true);
    }
    SequencerClock clock;
    clock.configure(48000);
    clock.start(pattern);
    auto hits = run(clock, pattern, 15000, 1000); // hits at 0, 6000, 12000
    // Double the tempo at frame 15000: the next sixteenth (musically at 18000) now
    // comes 1500 frames later, and every hit stays consecutive.
    pattern.bpm = 240;
    clock.update(pattern);
    const auto after = run(clock, pattern, 30000, 1000);
    hits.insert(hits.end(), after.begin(), after.end());
    if (hits.size() < 8 || hits[2].frame != 12000 || hits[3].frame != 16500 || hits[4].frame != 19500) {
        std::fprintf(stderr, "tempo change: %llu %llu\n", static_cast<unsigned long long>(hits[3].frame),
                     static_cast<unsigned long long>(hits[4].frame));
        return false;
    }
    for (std::size_t i = 0; i < hits.size(); ++i) {
        if (hits[i].tick != (i % 16) * stepTicks) {
            return false; // nothing lost or repeated
        }
    }
    // Editing while playing: a step ahead plays in this bar, a removed step does not,
    // a step already passed waits for the next loop.
    Pattern sparse;
    sparse.bpm = 120;
    sparse.setStep(1, 0, true);
    sparse.setStep(1, 8, true);
    SequencerClock edit;
    edit.configure(48000);
    edit.start(sparse);
    auto edits = run(edit, sparse, 10000, 500); // A02 at 0
    sparse.setStep(2, 4, true);                  // 24000: ahead
    sparse.setStep(2, 1, true);                  // 6000: passed
    sparse.setStep(1, 8, false);                 // 48000: removed
    edit.update(sparse);
    const auto later = run(edit, sparse, 96000 + 7000, 500);
    edits.insert(edits.end(), later.begin(), later.end());
    const std::vector<std::pair<std::uint64_t, std::uint8_t>> expected{
        {0, 1}, {24000, 2}, {96000, 1}, {102000, 2}};
    if (edits.size() != expected.size()) {
        return false;
    }
    for (std::size_t i = 0; i < expected.size(); ++i) {
        if (edits[i].frame != expected[i].first || edits[i].pad != expected[i].second) {
            return false;
        }
    }
    return true;
}

bool transportAndOrder() {
    Pattern pattern;
    pattern.setStep(7, 0, true);
    pattern.setStep(2, 0, true);
    SequencerClock clock;
    clock.configure(48000);
    std::vector<Hit> none = run(clock, pattern, 50000, 256);
    if (!none.empty() || clock.playing() || clock.step(pattern) != patternSteps) {
        return false;
    }
    SequencerClock unconfigured;
    unconfigured.start(pattern);
    if (unconfigured.playing()) {
        return false;
    }
    clock.start(pattern);
    const auto hits = run(clock, pattern, 10, 10);
    // Simultaneous hits keep pad order and both land on frame 0 of the bar.
    if (hits.size() != 2 || hits[0].pad != 2 || hits[1].pad != 7 || hits[0].frame != 0 || hits[1].frame != 0) {
        return false;
    }
    // 85 BPM: a sixteenth is 8470.6 frames, so frame 9000 shows step 1.
    run(clock, pattern, 9000, 10);
    if (clock.step(pattern) != 1) {
        return false;
    }
    clock.stop();
    if (!run(clock, pattern, 9000 + 400000, 512).empty()) {
        return false;
    }
    clock.start(pattern); // restarts from the bar start
    const auto restart = run(clock, pattern, 1, 1);
    Pattern empty;
    SequencerClock silent;
    silent.configure(48000);
    silent.start(empty);
    return restart.size() == 2 && run(silent, empty, 100000, 512).empty() && silent.playing();
}
}

int main() {
    const bool editing = patternEditing();
    const bool swing = swingTiming() && quantizeAndRecordPosition() && barsAndVelocity() && microtiming() &&
                       patternSwitchAtBar() && patternSwitchOnBlockStart();
    const bool boundaries = eventsOnBlockBoundaries();
    const bool drift = oneHourWithoutDrift();
    const bool changes = tempoAndPatternChanges() && recordingCompensation();
    const bool transport = transportAndOrder();
    if (!editing || !swing || !boundaries || !drift || !changes || !transport) {
        std::fprintf(stderr, "Sequencer: editing=%d swing=%d boundaries=%d drift=%d changes=%d transport=%d\n",
                     editing, swing, boundaries, drift, changes, transport);
        return 1;
    }
    return 0;
}
