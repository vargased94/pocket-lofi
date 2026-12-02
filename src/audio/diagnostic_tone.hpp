#pragma once

#include <SDL.h>

#include "callback_load.hpp"
#include "core/audio_command.hpp"
#include "core/hit_history.hpp"
#include "core/note_repeat.hpp"
#include "core/loudness.hpp"
#include "core/master_fx.hpp"
#include "core/mixer.hpp"
#include "core/seqlock.hpp"
#include "wav_clip.hpp"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace pocket_lofi::audio {

class AudioOutput;

class DiagnosticTone final {
public:
    static constexpr float peakAmplitude = 0.0630957344F; // -24 dBFS
    static constexpr double frequencyHz = 440.0;

    [[nodiscard]] bool prepare(int sampleRate, double frequency,
                               std::uint64_t durationFrames,
                               std::uint64_t fadeFrames) noexcept;
    void requestStart() noexcept;

    static void callback(void* userdata, Uint8* stream, int length) noexcept;

private:
    friend class AudioOutput;

    void render(float* interleaved, std::size_t frames) noexcept;
    void start() noexcept;

    std::atomic<bool> pendingStart_{false};
    double phase_ = 0.0;
    double phaseStep_ = 0.0;
    std::uint64_t cursor_ = 0;
    std::uint64_t durationFrames_ = 0;
    std::uint64_t fadeFrames_ = 0;
    bool prepared_ = false;
    bool active_ = false;
};

class AudioOutput final {
public:
    AudioOutput() = default;
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;
    ~AudioOutput();

    enum class Mode { Diagnostic, Perform };
    // Perform asks for 128 frames, then 256 and 512. preferredFrames (one of
    // validBlockFrames) is tried first; the others remain fallbacks.
    static constexpr std::array<Uint16, 4> validBlockFrames{128, 256, 512, 1024};
    [[nodiscard]] static constexpr bool validBlock(int frames) noexcept {
        for (const auto valid : validBlockFrames) {
            if (frames == valid) return true;
        }
        return false;
    }
    [[nodiscard]] bool open(const PerformWavPaths& padWavPaths = {},
                            Mode mode = Mode::Diagnostic, const PerformWavPaths& labels = {},
                            int preferredFrames = 0) noexcept;
    void close() noexcept;
    [[nodiscard]] bool handle(const SDL_Event& event) noexcept;
    [[nodiscard]] bool playTestClip() noexcept;
    // Main thread only (single producer). Returns false if the queue refused it.
    [[nodiscard]] bool playPad(std::size_t pad) noexcept { return triggerPad(pad) != 0; }
    // Queues a trigger and returns its identifier, or 0 when it is rejected because
    // only the capacity reserved for releases is left.
    [[nodiscard]] std::uint32_t triggerPad(std::size_t pad, std::uint64_t inputCounter = 0) noexcept;
    struct TriggerReceipt {
        std::uint64_t inputCounter;
        std::uint64_t frame;
        std::uint32_t trigger;
        std::uint8_t pad;
    };
    [[nodiscard]] bool popTriggerReceipt(TriggerReceipt& receipt) noexcept {
        return triggerReceipts_.pop(receipt);
    }
    [[nodiscard]] std::uint32_t droppedTriggerReceipts() const noexcept {
        return droppedTriggerReceipts_.load(std::memory_order_relaxed);
    }
    // Queues the release of one trigger. If the queue is full the release goes to
    // a per-pad atomic fallback, so it is never lost (ADR-022).
    void releasePad(std::size_t pad, std::uint32_t trigger) noexcept;
    // Fades out every voice and the preview at the next block.
    void panic() noexcept;

    // Sequencer (ADR-023). Main publishes pattern snapshots through three slots;
    // it fails while the previous snapshot has not been claimed by audio.
    // atNextBar queues a different pattern: while playing it starts on the next
    // bar line of the current one (ADR-024); stopped, it applies at once. Audio
    // claims a queued pattern at the next block start, so a later submission
    // replaces it before the bar line and only the latest choice plays.
    [[nodiscard]] bool submitPattern(const Pattern& pattern, bool atNextBar = false,
                                     std::uint64_t identity = 0) noexcept;
    // Drops a queued switch that has not reached its bar line. Main only.
    void cancelQueuedPattern() noexcept;
    // True until every submission and cancellation has been applied by audio.
    [[nodiscard]] bool patternPending() const noexcept {
        return cancelQueued_.load(std::memory_order_acquire) || pendingPattern_.load(std::memory_order_acquire) >= 0 ||
               queuedPattern_.load(std::memory_order_acquire) >= 0;
    }
    // Identity of the pattern audio plays. Main only, once patternPending() is false.
    [[nodiscard]] std::uint64_t activePatternIdentity() const noexcept {
        return patternIdentities_[static_cast<std::size_t>(activePattern_.load(std::memory_order_acquire))];
    }
    void play() noexcept;
    void stopTransport() noexcept;
    // Main prepares the full snapshot. Audio owns read access from publication
    // to the release of the idle marker after its last render.
    [[nodiscard]] bool playChain(const PatternChain& chain, std::span<const Pattern> patterns) noexcept;
    [[nodiscard]] bool chainBusy() const noexcept { return chainPosition_.load(std::memory_order_acquire) != chainIdle; }
    struct ChainPlayback {
        std::size_t entry;
        std::size_t slot;
        int bpm;
    };
    [[nodiscard]] std::optional<ChainPlayback> chainPlayback() const noexcept; // main only
    // Overdub (DESK-28): while armed and playing, each pad trigger the callback
    // applies returns its pad and straight musical position through a second SPSC
    // queue (audio produces, main consumes). A full queue drops and counts the hit.
    struct RecordedHit {
        std::uint8_t pad = 0;
        std::uint64_t time = 0; // hundredths of a tick inside the pattern
        std::uint64_t patternIdentity = 0; // main's project generation + pattern slot
    };
    // Main only. Zero keeps the existing recording position. The caller will
    // supply the calibrated range before exposing this setting to the session.
    [[nodiscard]] bool setRecordingCompensation(std::uint32_t milliseconds) noexcept;
    void setRecording(bool armed) noexcept;
    [[nodiscard]] bool recording() const noexcept { return recordArmed_.load(std::memory_order_relaxed); }
    [[nodiscard]] bool popRecorded(RecordedHit& hit) noexcept;
    [[nodiscard]] std::uint32_t droppedRecords() const noexcept { return droppedRecords_.load(std::memory_order_relaxed); }
    // Retroactive recording (ADR-036): while the transport runs (not a SONG), every
    // pad hit audio applies, live or repeated, armed or not, also goes to this queue
    // with its device frame; main keeps them in a HitHistory for RECALL. A full
    // queue drops the hit and counts it.
    [[nodiscard]] bool popHistory(HistoryHit& hit) noexcept { return history_.pop(hit); }
    [[nodiscard]] std::uint32_t droppedHistory() const noexcept { return droppedHistory_.load(std::memory_order_relaxed); }
    // Note repeat (ADR-037). Main only; audio applies it to the next presses.
    // Off stops every roll at the next block.
    void setRoll(RollDivision division) noexcept {
        rollDivision_.store(static_cast<std::uint8_t>(division), std::memory_order_relaxed);
    }
    [[nodiscard]] RollDivision roll() const noexcept {
        return static_cast<RollDivision>(rollDivision_.load(std::memory_order_relaxed));
    }
    // Skip-back (ADR-036): audio keeps the last skipBackSeconds of the master output
    // in a ring allocated by open. requestSkipBack asks audio to pause writing it;
    // takeSkipBack, called on later main iterations, copies the newest audio once
    // audio has paused (leading silence removed; empty if all silent), resumes the
    // ring and returns true. While it waits it returns false. Main only.
    static constexpr std::uint32_t skipBackSeconds = 30;
    [[nodiscard]] bool requestSkipBack() noexcept;
    [[nodiscard]] bool skipBackPending() const noexcept { return skipToken_ != 0; }
    [[nodiscard]] bool takeSkipBack(std::vector<float>& out);
    [[nodiscard]] std::size_t skipBackBytes() const noexcept { return skipRing_.capacity() * sizeof(float); }
    // Published by the callback after each block.
    [[nodiscard]] bool playing() const noexcept { return playing_.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint32_t playStep() const noexcept { return playStep_.load(std::memory_order_relaxed); }
    [[nodiscard]] std::uint32_t rejectedTriggers() const noexcept { return rejectedTriggers_; }
    [[nodiscard]] std::uint32_t fallbackReleases() const noexcept { return fallbackReleases_; }
    // Previews a source-frame region of an assigned pad at a pitch, reversed and/or
    // looped, without changing the kit. A looped preview runs until stopPreview.
    [[nodiscard]] bool previewRegion(std::size_t pad, SampleRegion region, int pitch = 0,
                                     bool reverse = false, bool loop = false,
                                     SoundProfile profile = SoundProfile::Clean) noexcept;
    void stopPreview() noexcept;
    [[nodiscard]] bool submitKit(KitAssets kit) noexcept;
    void retireKit() noexcept;
    [[nodiscard]] bool kitPending() const noexcept { return pendingKit_.load(std::memory_order_acquire) >= 0; }
    [[nodiscard]] const KitAssets& kit() const noexcept {
        return kits_[activeKit_.load(std::memory_order_acquire)];
    }
    void summarizeFallback(std::span<WaveformColumn> columns) const noexcept { clip_.summarize(columns); }
    [[nodiscard]] const char* status() const noexcept { return status_.data(); }
    [[nodiscard]] bool available() const noexcept { return device_ != 0; }
    // For tests that pause the device to observe queue limits.
    [[nodiscard]] SDL_AudioDeviceID device() const noexcept { return device_; }
    [[nodiscard]] int sampleRate() const noexcept { return obtained_.freq; }
    [[nodiscard]] Uint16 blockFrames() const noexcept { return obtained_.samples; }
    // Main only (FX-01). Publishes the master FX settings as two words under a
    // sequence counter (seqlock): audio reads them at the next block start and,
    // if it caught a write in progress, simply tries again on the next block.
    // Newer calls replace older ones. Kept across close/open. Fails on invalid settings.
    [[nodiscard]] bool setMasterFx(const MasterFxSettings& settings) noexcept;
    // Main only (MX-01). Publishes the 64 pad channels the same way; gains glide
    // over 10 ms on sounding pads. Kept across close/open. Fails on invalid settings.
    [[nodiscard]] bool setMixer(const MixerSettings& settings) noexcept;
    // Resample (RS-01): audio copies the finished master output into a preallocated
    // SPSC ring while capturing; main drains it. If main falls behind the capture
    // stops and captureOverflowed() is set: audio never waits.
    static constexpr std::size_t captureCapacity = std::size_t{1} << 18; // floats (~1.4 s stereo at 48 kHz)
    [[nodiscard]] bool startCapture() noexcept;
    void stopCapture() noexcept { capturing_.store(false, std::memory_order_release); }
    [[nodiscard]] bool capturing() const noexcept { return capturing_.load(std::memory_order_acquire); }
    [[nodiscard]] bool captureOverflowed() const noexcept { return captureOverflow_.load(std::memory_order_acquire); }
    // Main only: moves up to out.size() floats (whole frames) and returns how many.
    [[nodiscard]] std::size_t popCapture(std::span<float> out) noexcept;
    // Main only (FX-05): the DJFX momentary button; audio applies it at the next block.
    void setDjfxHeld(bool held) noexcept { djfxHeld_.store(held, std::memory_order_relaxed); }
    // Level meter (ME-01): one block per callback, measured after the master chain.
    // Audio produces, main consumes; a full queue drops the block and counts it.
    [[nodiscard]] bool popMeterBlock(MeterBlock& block) noexcept { return meterBlocks_.pop(block); }
    [[nodiscard]] std::uint32_t droppedMeterBlocks() const noexcept {
        return droppedMeterBlocks_.load(std::memory_order_relaxed);
    }
    // Callback load (CON-06): render time per block against its deadline and the
    // gap between block starts, counted since open. Main only.
    [[nodiscard]] CallbackLoadSnapshot callbackLoad() const noexcept { return callbackLoad_.snapshot(); }

private:
    enum class Request : std::uint8_t { None, Tone, Wav };
    static_assert(std::atomic<Request>::is_always_lock_free && std::atomic<std::uint64_t>::is_always_lock_free &&
                  std::atomic<int>::is_always_lock_free && std::atomic<std::uint32_t>::is_always_lock_free,
                  "Audio playback requests must not use a lock in the callback.");

    static void callback(void* userdata, Uint8* stream, int length) noexcept;

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec obtained_{};
    DiagnosticTone tone_{};
    // Master chain: prepared by open before the callback runs, then audio-owned.
    MasterFx masterFx_{};
    // Seqlocks: main publishes, audio reads at the block start and retries a torn read.
    static std::array<std::uint64_t, 2> fxWords(const MasterFxSettings& settings) noexcept {
        const auto words = settings.pack();
        return {words.first, words.second};
    }
    SeqlockWords<2> masterFxWords_{fxWords({})};
    std::array<std::uint64_t, 2> appliedMasterFx_ = fxWords({}); // audio only
    SeqlockWords<MixerSettings::wordCount> mixerWords_{MixerSettings{}.pack()};
    MixerSettings::Words appliedMixer_ = MixerSettings{}.pack(); // audio only
    MixerSettings mixer_{};                                       // audio only: last applied
    KWeighting meterWeighting_{};                                 // audio only after open
    std::atomic<bool> djfxHeld_{false};
    std::vector<float> captureRing_;                 // allocated by open, never resized while open
    std::atomic<std::size_t> captureWrite_{0};       // audio
    std::atomic<std::size_t> captureRead_{0};        // main
    std::atomic<bool> capturing_{false};
    std::atomic<bool> captureOverflow_{false};
    SpscQueue<MeterBlock, 256> meterBlocks_{};
    std::atomic<std::uint32_t> droppedMeterBlocks_{0};
    [[nodiscard]] bool prepareMasterFx() noexcept; // main, before the device starts
    WavClip clip_{};
    // Owners are written and retired by main only. Audio reads raw pointers from
    // the active slot and acknowledges the switch before main may reuse the old slot.
    std::array<KitAssets, 2> kits_{};
    std::array<PadVoices::Views, 2> kitViews_{};
    std::atomic<int> activeKit_{0};
    std::atomic<int> pendingKit_{-1};
    PadVoices padVoices_{};
    // Single producer; pending requests coalesce to the latest command per audio block.
    std::atomic<Request> pending_{Request::None};
    static constexpr std::size_t commandCapacity = 256;
    static constexpr std::size_t releaseReserve = 64;
    // Single producer (main), single consumer (callback), drained at each block start.
    SpscQueue<AudioCommand, commandCapacity> commands_{};
    // Opt-in trace, audio produces and main consumes. Overflow drops only the
    // receipt. The device owns the frame counter until close joins the callback.
    SpscQueue<TriggerReceipt, 256> triggerReceipts_{};
    std::atomic<std::uint32_t> droppedTriggerReceipts_{0};
    std::uint64_t callbackFrame_ = 0;
    // CON-06: audio writes the counters; counterHz_ is set by open before the device
    // starts, and lastCallbackStart_ belongs to audio while the device is open.
    CallbackLoad callbackLoad_{};
    std::uint64_t counterHz_ = 0;
    std::uint64_t lastCallbackStart_ = 0;
    // Releases that did not fit: trigger identifier per pad plus a mask of pending pads.
    std::array<std::atomic<std::uint32_t>, performPadCount> fallbackRelease_{};
    std::atomic<std::uint64_t> fallbackMask_{0};
    std::atomic<bool> panic_{false};
    // Pattern slots. Audio reads the active slot and the queued one it claimed;
    // main writes only a slot that is neither (queued is read before active, and
    // audio stores active before clearing queued). Identities are main-written.
    static constexpr int patternSlots = 3;
    std::array<Pattern, patternSlots> patterns_{};
    std::array<std::uint64_t, patternSlots> patternIdentities_{};
    std::atomic<int> activePattern_{0};
    std::atomic<int> pendingPattern_{-1};   // published by main, claimed by audio
    std::atomic<int> queuedPattern_{-1};    // audio-owned: claimed, waits for the bar line
    std::atomic<bool> cancelQueued_{false}; // main sets, audio clears after dropping the queue
    std::atomic<bool> pendingAtBar_{false}; // written before pendingPattern_
    enum class Transport : int { None, Play, Stop };
    std::atomic<Transport> transport_{Transport::None};
    static constexpr int chainIdle = -1;
    static constexpr int chainStarting = -2;
    std::atomic<int> chainPosition_{chainIdle};
    PatternChain chain_{};
    std::array<Pattern, maxPatterns> chainPatterns_{};
    SequencerClock clock_{};
    std::atomic<bool> playing_{false};
    SpscQueue<RecordedHit, 256> recorded_{};
    std::atomic<bool> recordArmed_{false};
    std::atomic<std::uint32_t> recordingLookback_{0};
    std::atomic<std::uint32_t> droppedRecords_{0};
    // Audio only: frame until which sequencer hits of a pad just recorded live are skipped.
    std::array<std::uint64_t, performPadCount> liveUntil_{};
    SpscQueue<HistoryHit, 256> history_{};
    std::atomic<std::uint32_t> droppedHistory_{0};
    // Note repeat: main sets the division; the state is audio-owned. rollOnClock_
    // is the frame domain of the held pads (transport or device frames).
    std::atomic<std::uint8_t> rollDivision_{0};
    NoteRepeat roll_{};
    bool rollOnClock_ = false;
    // Skip-back ring (frames of float stereo). Audio writes it after the master
    // chain unless skipFreeze_ holds a token; it then stores that token in
    // skipFrozen_ and writes nothing until the freeze is lifted. Main reads the
    // ring only while skipFrozen_ equals its own token.
    std::vector<float> skipRing_;
    std::size_t skipFrames_ = 0;
    std::size_t skipWrite_ = 0;  // audio (main reads it while frozen)
    std::size_t skipFilled_ = 0; // audio (main reads it while frozen)
    std::atomic<std::uint32_t> skipFreeze_{0};
    std::atomic<std::uint32_t> skipFrozen_{0};
    std::uint32_t skipToken_ = 0;     // main: outstanding request, 0 = none
    std::uint32_t skipCounter_ = 0;   // main: last token issued
    std::atomic<std::uint32_t> playStep_{0};
    // Main-thread bookkeeping and telemetry.
    std::uint32_t nextTrigger_ = 0;
    std::uint32_t rejectedTriggers_ = 0;
    std::uint32_t fallbackReleases_ = 0;
    // Latest preview request packed in one word: present, stop, loop, reverse,
    // pitch, pad, start and length of the output frames. Newer requests replace older ones before the next block.
    std::atomic<std::uint64_t> pendingPreview_{0};
    // Profile of the latest preview request, stored before pendingPreview_ (release).
    std::atomic<std::uint8_t> pendingPreviewProfile_{0};
    Request playback_ = Request::None;
    std::size_t clipCursor_ = 0;
    std::array<char, 64> status_{'A', 'U', 'D', 'I', 'O', ' ', 'O', 'F', 'F', '\0'};
};

} // namespace pocket_lofi::audio
