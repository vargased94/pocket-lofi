// Sampler features from docs/research/SAMPLERS_REFERENCIA.md (ADR-036..039), core only:
// grid lookup, note repeat, hit history, transient detection, Chop modes, keys
// and colour, mixer ducking words and the new DJFX modes. Deterministic; no SDL.
#include "core/chop_editor.hpp"
#include "core/dj_fx.hpp"
#include "core/hit_history.hpp"
#include "core/master_fx.hpp"
#include "core/mixer.hpp"
#include "core/note_repeat.hpp"
#include "core/onset_detect.hpp"
#include "core/sequencer.hpp"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <numbers>
#include <vector>

namespace {
std::atomic<bool> watchHeap{false};
std::atomic<unsigned> heapOperations{0};
void noteHeap() noexcept {
    if (watchHeap.load(std::memory_order_relaxed)) {
        heapOperations.fetch_add(1, std::memory_order_relaxed);
    }
}
} // namespace

void* operator new(std::size_t size) {
    noteHeap();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void* operator new[](std::size_t size) {
    noteHeap();
    if (void* memory = std::malloc(size == 0 ? 1 : size)) {
        return memory;
    }
    throw std::bad_alloc{};
}
void operator delete(void* memory) noexcept {
    noteHeap();
    std::free(memory);
}
void operator delete[](void* memory) noexcept {
    noteHeap();
    std::free(memory);
}
void operator delete(void* memory, std::size_t) noexcept { ::operator delete(memory); }
void operator delete[](void* memory, std::size_t) noexcept { ::operator delete[](memory); }

namespace {
using namespace pocket_lofi;

#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            return false;                                                                      \
        }                                                                                      \
    } while (false)

Pattern pattern120(int swing = minSwing, std::uint32_t bars = 1) {
    Pattern pattern;
    pattern.bpm = 120;
    pattern.swing = swing;
    pattern.bars = bars;
    return pattern;
}

// 120 BPM at 48 kHz: a beat is 24000 frames, a sixteenth 6000.
bool gridLookup() {
    SequencerClock clock;
    clock.configure(48'000);
    auto straight = pattern120();
    clock.start(straight);
    CHECK(clock.frameOfTicks(stepTicks) == 6'000);
    CHECK(clock.gridFrameFrom(0, stepTicks, minSwing) == 0);
    CHECK(clock.gridFrameFrom(1, stepTicks, minSwing) == 6'000);
    CHECK(clock.gridFrameFrom(6'000, stepTicks, minSwing) == 6'000);
    CHECK(clock.gridFrameFrom(6'001, sequencePpq / 2, minSwing) == 12'000);
    // Swing 75 delays odd sixteenths by half a sixteenth, like the sequencer.
    CHECK(clock.gridFrameFrom(1, stepTicks, maxSwing) == 9'000);
    CHECK(clock.gridFrameFrom(9'001, stepTicks, maxSwing) == 12'000);
    CHECK(clock.gridFrameFrom(1, sequencePpq / 2, maxSwing) == 12'000); // eighths are not swung
    // The sequencer plays a swung hit on that same frame.
    auto swung = pattern120(maxSwing);
    CHECK(swung.insert({stepTicks, 0, defaultVelocity, 0}));
    SequencerClock played;
    played.configure(48'000);
    played.start(swung);
    std::uint64_t hitFrame = 0;
    played.advance(12'000, swung, [&](std::uint32_t offset, const SequenceEvent&) { hitFrame = offset; });
    CHECK(hitFrame == played.gridFrameFrom(1, stepTicks, maxSwing));
    // No rate or no division: the request comes back unchanged.
    SequencerClock idle;
    CHECK(idle.gridFrameFrom(77, stepTicks, minSwing) == 77);
    CHECK(clock.gridFrameFrom(77, 0, minSwing) == 77);
    // Frames since the latest beat line; zero while stopped.
    clock.advance(10'000, straight, [](std::uint32_t, const SequenceEvent&) {});
    CHECK(clock.framesSinceGrid(sequencePpq) == 10'000);
    clock.advance(20'000, straight, [](std::uint32_t, const SequenceEvent&) {});
    CHECK(clock.framesSinceGrid(sequencePpq) == 6'000);
    CHECK(clock.framesSinceGrid(stepTicks) == 0);
    CHECK(clock.framesSinceGrid(0) == 0);
    clock.stop();
    CHECK(clock.framesSinceGrid(sequencePpq) == 0);
    return true;
}

bool noteRepeat() {
    CHECK(rollTicks(RollDivision::Off) == 0 && rollTicks(RollDivision::Eighth) == 480 &&
          rollTicks(RollDivision::Sixteenth) == 240 && rollTicks(RollDivision::ThirtySecond) == 120);
    CHECK(nextRoll(RollDivision::Off) == RollDivision::Eighth && nextRoll(RollDivision::ThirtySecond) == RollDivision::Off);
    CHECK(rollNames[static_cast<std::size_t>(RollDivision::Sixteenth)] == "1/16");

    SequencerClock clock;
    clock.configure(48'000);
    const auto pattern = pattern120();
    clock.start(pattern);
    NoteRepeat roll;
    CHECK(!roll.any() && roll.nextOnClock(3, clock, RollDivision::Sixteenth, minSwing) == NoteRepeat::none);
    roll.press(3, 7, 100);
    CHECK(roll.held(3) && roll.id(3) == 7 && roll.mask() == (std::uint64_t{1} << 3));
    // Pressed 100 frames after a line: the next line is far enough away.
    CHECK(roll.nextOnClock(3, clock, RollDivision::Sixteenth, minSwing) == 6'000);
    roll.played(3, 6'000);
    CHECK(roll.nextOnClock(3, clock, RollDivision::Sixteenth, minSwing) == 12'000);
    CHECK(roll.nextOnClock(3, clock, RollDivision::Off, minSwing) == NoteRepeat::none);
    // Pressed 1000 frames before a line (less than half a division): no flam, skip it.
    roll.press(4, 9, 5'000);
    CHECK(roll.nextOnClock(4, clock, RollDivision::Sixteenth, minSwing) == 12'000);
    // Swing moves the odd sixteenth.
    roll.press(5, 11, 100);
    CHECK(roll.nextOnClock(5, clock, RollDivision::Sixteenth, maxSwing) == 9'000);
    // Only the release of the press that started the roll stops it.
    roll.release(4, 8);
    CHECK(roll.held(4));
    roll.release(4, 9);
    CHECK(!roll.held(4) && roll.nextOnClock(4, clock, RollDivision::Sixteenth, minSwing) == NoteRepeat::none);
    // Out of range pads are ignored.
    roll.press(performPadCount, 1, 0);
    roll.release(performPadCount, 1);
    CHECK(!roll.held(performPadCount) && roll.id(performPadCount) == 0);
    roll.played(performPadCount, 1);
    roll.clear();
    CHECK(!roll.any() && roll.mask() == 0);

    // Free grid (transport stopped): 1/8 at 120 BPM is 12000 frames from the press.
    NoteRepeat free;
    free.press(0, 1, 1'000);
    CHECK(free.nextFree(0, RollDivision::Eighth, 120, 48'000) == 13'000);
    free.played(0, 13'000);
    CHECK(free.nextFree(0, RollDivision::Eighth, 120, 48'000) == 25'000);
    CHECK(free.nextFree(0, RollDivision::Eighth, 0, 48'000) == NoteRepeat::none);
    CHECK(free.nextFree(0, RollDivision::Eighth, 120, 0) == NoteRepeat::none);
    CHECK(free.nextFree(1, RollDivision::Eighth, 120, 48'000) == NoteRepeat::none);
    // A fractional period (97 BPM at 44.1 kHz) never drifts: repeat k is anchor + floor(k * n / d).
    NoteRepeat exact;
    exact.press(2, 1, 1'000);
    const std::uint64_t numerator = std::uint64_t{240} * 44'100 * 60;
    const std::uint64_t denominator = std::uint64_t{97} * sequencePpq;
    for (std::uint64_t k = 1; k <= 1'000; ++k) {
        const auto frame = exact.nextFree(2, RollDivision::Sixteenth, 97, 44'100);
        CHECK(frame == 1'000 + k * numerator / denominator);
        exact.played(2, frame);
    }
    // A new domain restarts the grid from the given frame, without an extra hit.
    exact.rebase(500'000);
    CHECK(exact.nextFree(2, RollDivision::Sixteenth, 97, 44'100) == 500'000 + numerator / denominator);
    return true;
}

bool hitHistory() {
    auto pattern = pattern120();
    CHECK(patternPassFrames(pattern, 48'000) == 96'000);
    Pattern noTempo;
    noTempo.bpm = 0;
    CHECK(patternPassFrames(noTempo, 48'000) == 0);
    HitHistory history;
    const auto time = [](std::uint32_t step, std::uint32_t extraTicks) {
        return static_cast<std::uint64_t>(step * stepTicks + extraTicks) * timeScale;
    };
    history.add({1, 100, time(0, 0), 1, 1'000});      // an older pass
    history.add({2, 90, time(2, 30), 1, 100'000});     // last pass, off-grid
    history.add({3, 100, time(5, 0), 1, 150'000});     // newest of identity 1
    history.add({4, 100, time(7, 0), 2, 160'000});     // another pattern
    history.add({70, 100, time(9, 0), 1, 120'000});    // invalid pad
    CHECK(history.size() == 5);
    bool full = true;
    CHECK(history.recall(1, 96'000, pattern, maxQuantize, &full) == 2 && !full);
    CHECK(pattern.count == 2 && pattern.hasStep(2, 2) && pattern.hasStep(3, 5) && !pattern.hasInStep(1, 0) &&
          pattern.velocityInStep(2, 2) == 90);
    // Recalling again adds nothing: the hits are already there.
    CHECK(history.recall(1, 96'000, pattern, maxQuantize) == 0 && pattern.count == 2);
    CHECK(history.recall(3, 96'000, pattern, maxQuantize) == 0);
    CHECK(history.recall(1, 0, pattern, maxQuantize) == 0);
    // A full pattern reports it.
    Pattern packed = pattern120();
    for (std::size_t pad = 0; pad < performPadCount; ++pad) {
        for (std::uint32_t step = 0; step < patternSteps; ++step) {
            CHECK(packed.insert({step * stepTicks, static_cast<std::uint8_t>(pad), defaultVelocity, 0}));
        }
    }
    Pattern unchanged = packed;
    history.clear();
    history.add({2, 100, time(2, 30), 1, 10});
    CHECK(history.recall(1, 96'000, packed, 0, &full) == 0 && full);
    CHECK(packed.count == unchanged.count);
    // The ring keeps the newest capacity hits.
    history.clear();
    for (std::size_t i = 0; i < HitHistory::capacity + 88; ++i) {
        history.add({static_cast<std::uint8_t>(i % performPadCount), 100, 0, 9, i});
    }
    CHECK(history.size() == HitHistory::capacity);
    history.clear();
    CHECK(history.size() == 0);
    return true;
}

// A burst: a 220 Hz sine with a 40 ms decay, from frame at, at amplitude.
void addBurst(std::vector<float>& stereo, std::uint32_t rate, std::uint32_t at, float amplitude) {
    const auto frames = static_cast<std::uint32_t>(stereo.size() / 2);
    for (std::uint32_t i = 0; at + i < frames && i < rate / 4; ++i) {
        const double t = static_cast<double>(i) / rate;
        const auto value = static_cast<float>(amplitude * std::sin(2.0 * std::numbers::pi * 220.0 * t) * std::exp(-t / 0.04));
        stereo[(at + i) * 2] += value;
        stereo[(at + i) * 2 + 1] += value;
    }
}

bool onsets() {
    constexpr std::uint32_t rate = 48'000;
    constexpr std::uint32_t frames = rate * 2;
    std::vector<float> audio(frames * 2, 0.0F);
    // A low deterministic noise floor (about -80 dBFS).
    std::uint32_t seed = 12345;
    for (auto& sample : audio) {
        seed = seed * 1664525U + 1013904223U;
        sample = (static_cast<float>(seed >> 8) / 16777216.0F - 0.5F) * 2e-4F;
    }
    auto three = audio;
    addBurst(three, rate, 12'000, 0.3F);
    addBurst(three, rate, 48'000, 0.9F); // each burst ends before the next one
    addBurst(three, rate, 84'000, 0.6F);
    const auto near = [](std::uint32_t found, std::uint32_t expected) {
        return found + 96 >= expected && found <= expected + 96; // 2 ms
    };
    const auto all = detectOnsets(three, 0, frames, rate);
    CHECK(all.count == 3 && near(all.frames[0], 12'000) && near(all.frames[1], 48'000) && near(all.frames[2], 84'000));
    // The limit keeps the strongest, in time order.
    const auto two = detectOnsets(three, 0, frames, rate, 2);
    CHECK(two.count == 2 && near(two.frames[0], 48'000) && near(two.frames[1], 84'000));
    // Only inside the range, and not within 60 ms of its start.
    const auto inside = detectOnsets(three, 40'000, 60'000, rate);
    CHECK(inside.count == 1 && near(inside.frames[0], 48'000));
    CHECK(detectOnsets(three, 47'000, 60'000, rate).count == 0);
    // Silence, a quiet burst below the floor, an empty range and no rate give nothing.
    CHECK(detectOnsets(audio, 0, frames, rate).count == 0);
    auto quiet = audio;
    addBurst(quiet, rate, 24'000, 0.003F);
    CHECK(detectOnsets(quiet, 0, frames, rate).count == 0);
    CHECK(detectOnsets(three, 30'000, 30'000, rate).count == 0 && detectOnsets(three, 0, frames, 0).count == 0 &&
          detectOnsets(three, 0, frames, rate, 0).count == 0 && detectOnsets({}, 0, frames, rate).count == 0);
    // Two attacks 30 ms apart count once.
    auto flam = audio;
    addBurst(flam, rate, 24'000, 0.5F);
    addBurst(flam, rate, 25'440, 0.9F);
    CHECK(detectOnsets(flam, 0, frames, rate).count == 1);
    // At most maxOnsets; the end is clamped to the clip.
    std::vector<float> busy(rate * 4 * 2, 0.0F);
    for (std::uint32_t i = 0; i < 20; ++i) {
        addBurst(busy, rate, 6'000 + i * 9'000, 0.2F + 0.03F * static_cast<float>(i));
    }
    const auto many = detectOnsets(busy, 0, rate * 10, rate);
    CHECK(many.count == maxOnsets);
    for (std::size_t i = 1; i < many.count; ++i) {
        CHECK(many.frames[i - 1] < many.frames[i]);
    }
    for (std::size_t i = 0; i < audio.size(); ++i) {
        CHECK(std::isfinite(audio[i]));
    }
    return true;
}

bool chopModes() {
    ChopEditor editor;
    CHECK(editor.begin(0, 192'000, 48'000, {0, 192'000}));
    editor.setTempo(120);
    CHECK(editor.mode() == ChopSliceMode::Equal && editor.gridFrames() == 0 && editor.sliceCount() == 1);
    CHECK(editor.selectParameter(8) && editor.parameter() == ChopParam::Mode);
    // 1/4 at 120 BPM: eight 24000-frame slices.
    CHECK(editor.adjust(1) && editor.mode() == ChopSliceMode::Quarter && editor.gridFrames() == 24'000 &&
          editor.sliceCount() == 8 && editor.slice(1) == (SampleRegion{24'000, 48'000}) &&
          editor.slice(7) == (SampleRegion{168'000, 192'000}) && editor.slice(8) == SampleRegion{});
    CHECK(editor.adjust(1) && editor.mode() == ChopSliceMode::Eighth && editor.sliceCount() == 16);
    // 1/16 would give 32 slices: 16 at most, from the region start.
    CHECK(editor.adjust(1) && editor.mode() == ChopSliceMode::Sixteenth && editor.sliceCount() == maxChopSlices &&
          editor.slice(15) == (SampleRegion{90'000, 96'000}));
    // HITS: the region start plus the attacks inside it, once main has detected them.
    CHECK(editor.adjust(1) && editor.mode() == ChopSliceMode::Hits && editor.needsOnsets() && editor.sliceCount() == 1);
    const std::array<std::uint32_t, 3> hits{50'000, 10'000, 300'000};
    editor.setOnsets(editor.region(), hits);
    CHECK(!editor.needsOnsets() && editor.sliceCount() == 3 && editor.slice(0) == (SampleRegion{0, 10'000}) &&
          editor.slice(1) == (SampleRegion{10'000, 50'000}) && editor.slice(2) == (SampleRegion{50'000, 192'000}));
    CHECK(editor.sliceAt(20'000) == 1 && editor.assignCount() == 3 && editor.assignRegion(2) == editor.slice(2));
    // The mode wraps both ways and is undoable.
    CHECK(editor.adjust(1) && editor.mode() == ChopSliceMode::Equal && editor.adjust(-1) &&
          editor.mode() == ChopSliceMode::Hits && editor.undo() && editor.mode() == ChopSliceMode::Equal &&
          editor.undo() && editor.mode() == ChopSliceMode::Hits && editor.undo() &&
          editor.mode() == ChopSliceMode::Sixteenth);
    CHECK(editor.redo() && editor.mode() == ChopSliceMode::Hits && !editor.needsOnsets() && editor.sliceCount() == 3);
    // A new region needs new attacks.
    editor.setCursor(96'000);
    static_cast<void>(editor.markEnd());
    CHECK(editor.region() == (SampleRegion{0, 96'000}) && editor.needsOnsets());
    // Tempo is clamped to the sequencer range; a region shorter than a note is one slice.
    editor.setTempo(10);
    CHECK(editor.tempo() == 30);
    editor.setTempo(1'000);
    CHECK(editor.tempo() == 300);
    ChopEditor shortRegion;
    CHECK(shortRegion.begin(0, 48'000, 48'000, {0, 1'000}));
    shortRegion.setTempo(120);
    CHECK(shortRegion.selectParameter(8) && shortRegion.adjust(1) && shortRegion.sliceCount() == 1 &&
          shortRegion.slice(0) == (SampleRegion{0, 1'000}));
    return true;
}

bool chopKeysAndColour() {
    CHECK(keyOffset(ChopKeys::Chromatic, 15) == 15 && keyOffset(ChopKeys::Major, 7) == 12 &&
          keyOffset(ChopKeys::Minor, 2) == 3 && keyOffset(ChopKeys::Dorian, 5) == 9 &&
          keyOffset(ChopKeys::Pentatonic, 5) == 12 && keyOffset(ChopKeys::Pentatonic, 15) == 36);
    ChopEditor editor;
    CHECK(editor.begin(2, 48'000, 48'000, {1'000, 9'000}));
    CHECK(editor.assignCount() == 1 && editor.assignPitch(0) == 0 && editor.keyShift() == 0 && editor.keysFit());
    CHECK(editor.selectParameter(9) && editor.parameter() == ChopParam::Keys);
    // Chromatic: the whole region on 16 pads, a semitone apart.
    CHECK(editor.adjust(1) && editor.keys() == ChopKeys::Chromatic && editor.assignCount() == chopKeyPads &&
          editor.assignRegion(9) == editor.region() && editor.assignPitch(0) == 0 && editor.assignPitch(15) == 15);
    // Major reaches +26: the set moves down an octave.
    CHECK(editor.adjust(1) && editor.keys() == ChopKeys::Major && editor.keyShift() == -12 &&
          editor.assignPitch(0) == -12 && editor.assignPitch(15) == 14 && editor.keysFit());
    // Sixteen pads must fit from the target.
    CHECK(editor.beginAssign());
    editor.moveTarget(45); // the target starts after the source pad (3)
    CHECK(editor.target() == 48 && editor.targetsFit());
    editor.moveTarget(1);
    CHECK(!editor.targetsFit());
    editor.cancelAssign();
    // From +24 every scale fits by moving down octaves.
    ChopEditor high;
    CHECK(high.begin(2, 48'000, 48'000, {0, 48'000}, maxPadPitch));
    CHECK(high.selectParameter(9));
    for (int keys = 1; keys < static_cast<int>(ChopKeys::Count); ++keys) {
        CHECK(high.adjust(1) && high.keysFit() && validPadPitch(high.assignPitch(0)) &&
              validPadPitch(high.assignPitch(15)));
    }
    CHECK(high.adjust(1) && high.keys() == ChopKeys::Off && high.assignPitch(5) == maxPadPitch);
    // Colour tags 0..6: clamped, undoable, validated by begin.
    CHECK(editor.selectParameter(1) && editor.parameter() == ChopParam::Color && editor.color() == 0 &&
          !editor.adjust(-1));
    for (int i = 0; i < 6; ++i) {
        CHECK(editor.adjust(1));
    }
    CHECK(editor.color() == maxPadColor && !editor.adjust(1) && editor.undo() && editor.color() == maxPadColor - 1);
    ChopEditor coloured;
    CHECK(coloured.begin(0, 10, 10, {0, 10}, 0, false, false, false, 0, SoundProfile::Clean, 3) &&
          coloured.color() == 3);
    CHECK(!ChopEditor{}.begin(0, 10, 10, {0, 10}, 0, false, false, false, 0, SoundProfile::Clean, maxPadColor + 1));
    CHECK(!ChopEditor{}.begin(0, 10, 10, {0, 10}, 0, false, false, false, 0, SoundProfile::Clean, -1));
    return true;
}

bool mixerDucking() {
    MixerSettings settings;
    CHECK(!settings.ducking() && settings.valid() && settings.duckKey == noDuckKey &&
          settings.duckRelease == defaultDuckRelease);
    MixerSettings out;
    CHECK(MixerSettings::unpack(settings.pack(), out) && out == settings);
    settings.buses[0].duck = 70;
    settings.buses[2].duck = maxBusDuck;
    settings.duckKey = static_cast<int>(performPadCount) - 1;
    settings.duckRelease = 500;
    CHECK(settings.valid() && settings.ducking());
    CHECK(MixerSettings::unpack(settings.pack(), out) && out == settings);
    for (const auto release : duckReleases) {
        auto changed = settings;
        changed.duckRelease = release;
        CHECK(changed.valid() && MixerSettings::unpack(changed.pack(), out) && out.duckRelease == release);
    }
    // Out-of-range values are invalid.
    auto bad = settings;
    bad.buses[1].duck = maxBusDuck + 1;
    CHECK(!bad.valid());
    bad = settings;
    bad.buses[1].duck = -1;
    CHECK(!bad.valid());
    bad = settings;
    bad.duckKey = static_cast<int>(performPadCount);
    CHECK(!bad.valid());
    bad = settings;
    bad.duckKey = -2;
    CHECK(!bad.valid());
    bad = settings;
    bad.duckRelease = 120;
    CHECK(!bad.valid() && duckReleaseIndex(120) < 0 && duckReleaseIndex(200) == 3);
    // Corrupt words are refused and leave the target untouched.
    const MixerSettings untouched;
    auto target = untouched;
    auto words = settings.pack();
    words[MixerSettings::duckWord] |= std::uint64_t{1} << 31;
    CHECK(!MixerSettings::unpack(words, target) && target == untouched);
    words = settings.pack();
    words[MixerSettings::duckWord] |= std::uint64_t{1} << 63;
    CHECK(!MixerSettings::unpack(words, target) && target == untouched);
    words = settings.pack();
    words[MixerSettings::duckWord] = (words[MixerSettings::duckWord] & ~(std::uint64_t{0x7f} << 21)) |
                                     std::uint64_t{performPadCount + 1} << 21; // key 64
    CHECK(!MixerSettings::unpack(words, target) && target == untouched);
    words = settings.pack();
    words[MixerSettings::duckWord] = (words[MixerSettings::duckWord] & ~std::uint64_t{0x7f}) | 101; // depth 101
    CHECK(!MixerSettings::unpack(words, target) && target == untouched);
    return true;
}

bool djfxSettings() {
    CHECK(maxFxDjfx == 10 && djfxNames.size() == 11 && djfxNames[6] == "TAPE STOP" && djfxNames[7] == "HALF TIME" &&
          djfxNames[8] == "RPT 1/4" && djfxNames[10] == "RPT 1/16");
    MasterFxSettings settings;
    MasterFxSettings out;
    for (int mode = 0; mode <= maxFxDjfx; ++mode) {
        settings.djfx = mode;
        CHECK(settings.valid() && MasterFxSettings::unpack(settings.pack(), out) && out.djfx == mode);
    }
    settings.djfx = maxFxDjfx + 1;
    CHECK(!settings.valid());
    return true;
}

// Feeds a ramp x(n) = n * 1e-6 and returns the processed output.
struct DjfxRun {
    DjfxStage stage;
    std::uint64_t frame = 0;
    float process() {
        const float x = static_cast<float>(frame) * 1e-6F;
        ++frame;
        return stage.process({x, x})[0];
    }
};

bool djfxModes() {
    constexpr int rate = 48'000;
    constexpr int bpm = 120; // a beat is 24000 frames
    const auto close = [](float a, double b) { return std::fabs(static_cast<double>(a) - b) < 2e-6; };

    // TAPE STOP: the output slows down over one beat, then stays silent.
    {
        DjfxRun run;
        run.stage.prepare(rate);
        for (int i = 0; i < 30'000; ++i) {
            static_cast<void>(run.process());
        }
        heapOperations.store(0);
        watchHeap.store(true);
        run.stage.engage(true, DjfxStage::tapeStopMode, bpm);
        float previous = run.process();
        bool slowing = true;
        bool finite = true;
        for (int i = 1; i < 23'000; ++i) {
            const float y = run.process();
            finite = finite && std::isfinite(y);
            // The read position never moves backwards and never passes the input.
            slowing = slowing && (i < 300 || y + 1e-7F >= previous) &&
                      y <= static_cast<float>(run.frame) * 1e-6F + 1e-6F;
            previous = y;
        }
        for (int i = 0; i < 2'000; ++i) {
            static_cast<void>(run.process());
        }
        const float silent = run.process();
        watchHeap.store(false);
        CHECK(finite && slowing && silent == 0.0F && heapOperations.load() == 0);
        // Near the end the read speed is almost zero: two late outputs barely differ.
        run.stage.engage(false, DjfxStage::tapeStopMode, bpm);
    }
    // HALF TIME: from the newest frame at half speed, restarting on every beat line.
    {
        DjfxRun run;
        run.stage.prepare(rate);
        for (int i = 0; i < 30'000; ++i) {
            static_cast<void>(run.process());
        }
        const auto engagedAt = run.frame; // 30000: anchor is frame 29999
        run.stage.engage(true, DjfxStage::halfTimeMode, bpm, 0);
        float y = 0.0F;
        for (int p = 0; p <= 1'000; ++p) {
            y = run.process();
        }
        CHECK(close(y, (static_cast<double>(engagedAt) - 1.0 + 500.0) * 1e-6));
        for (int p = 1'001; p <= 24'000 + 1'000; ++p) {
            y = run.process();
        }
        // The next beat restarts from the newest frame then (the one just recorded).
        CHECK(close(y, (static_cast<double>(engagedAt) + 24'000.0 + 500.0) * 1e-6));
        run.stage.engage(false, DjfxStage::halfTimeMode, bpm);
        // Engaged 10000 frames after a beat line, the first cycle ends on the next one.
        DjfxRun phased;
        phased.stage.prepare(rate);
        for (int i = 0; i < 30'000; ++i) {
            static_cast<void>(phased.process());
        }
        phased.stage.engage(true, DjfxStage::halfTimeMode, bpm, 10'000);
        for (int p = 0; p <= 14'000 + 1'000; ++p) {
            y = phased.process();
        }
        CHECK(close(y, (30'000.0 + 14'000.0 + 500.0) * 1e-6));
    }
    // RPT 1/8: the loop starts on the latest eighth line (5000 frames ago), the rest
    // of the eighth plays live, then the 12000-frame loop repeats.
    {
        DjfxRun run;
        run.stage.prepare(rate);
        for (int i = 0; i < 30'000; ++i) {
            static_cast<void>(run.process());
        }
        const auto engagedAt = run.frame;
        run.stage.engage(true, DjfxStage::firstRepeatMode + 1, bpm, 5'000);
        float y = 0.0F;
        // Live: position 5000 .. 11999 (frames engagedAt .. engagedAt + 6999).
        for (int p = 5'000; p < 6'000; ++p) {
            y = run.process();
        }
        CHECK(close(y, static_cast<double>(run.frame - 1) * 1e-6));
        for (int p = 6'000; p <= 18'000; ++p) {
            y = run.process();
        }
        // Position 18000 repeats offset 6000 of the loop: input frame engagedAt - 5000 + 6000.
        CHECK(close(y, (static_cast<double>(engagedAt) + 1'000.0) * 1e-6));
        // Every repeat is the same: one loop later, the same value.
        for (int p = 18'001; p <= 30'000; ++p) {
            y = run.process();
        }
        CHECK(close(y, (static_cast<double>(engagedAt) + 1'000.0) * 1e-6));
    }
    // RPT with nothing recorded and the other repeat divisions: bounded, finite.
    for (int mode = DjfxStage::firstRepeatMode; mode <= DjfxStage::lastRepeatMode; ++mode) {
        DjfxRun run;
        run.stage.prepare(rate);
        run.stage.engage(true, mode, 300, 999'999);
        float peak = 0.0F;
        for (int i = 0; i < 48'000; ++i) {
            const float y = run.process();
            CHECK(std::isfinite(y));
            peak = std::max(peak, std::fabs(y));
        }
        CHECK(peak <= 0.05F);
        run.stage.engage(false, mode, 300);
        for (int i = 0; i < 1'000; ++i) {
            static_cast<void>(run.process());
        }
        CHECK(run.stage.idle());
    }
    return true;
}

} // namespace

int main() {
    const bool grid = gridLookup();
    const bool repeat = noteRepeat();
    const bool history = hitHistory();
    const bool attacks = onsets();
    const bool chop = chopModes() && chopKeysAndColour();
    const bool mixer = mixerDucking();
    const bool djfx = djfxSettings() && djfxModes();
    if (!grid || !repeat || !history || !attacks || !chop || !mixer || !djfx) {
        std::fprintf(stderr, "Sampler core: grid=%d repeat=%d history=%d onsets=%d chop=%d mixer=%d djfx=%d\n", grid,
                     repeat, history, attacks, chop, mixer, djfx);
        return 1;
    }
    return 0;
}
