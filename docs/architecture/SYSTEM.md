# Hybrid Modular Architecture
*English · [Español](SYSTEM.es.md)*

Modular monolith. apps/pocket-lofi composes src/{core,application,audio,sampler,sequencer,profiles,dsp,mixer,resampling,storage,library,input,platform,ui}. tests, benchmarks, assets, config, cmake/toolchains, packaging/portmaster. Create files when they have a real responsibility.

```mermaid
graph TD
App --> UI
App --> Input
App --> Audio
App --> Storage
App --> Library
App --> Platform
Audio --> Sequencer
Audio --> Sampler
Audio --> Mixer
Audio --> Resampling
Sampler --> Profiles
Mixer --> DSP
Sequencer --> Core
Sampler --> Core
DSP --> Core
Storage --> Core
Platform --> SDL2
```

Editable persistent state (main), runtime state (audio), visual state (main). The worker decodes, saves, indexes and analyzes; it never modifies runtime directly. Main is the single producer of SPSC commands to audio; return through a separate queue. Prepare immutable snapshots and publish handles with a generation; audio confirms retirement, the worker frees. Do not destroy buffers in the callback. Full queues: coalesce continuous parameters outside audio, explicitly reject non-critical operations, reserve capacity for releases/stop and a bounded panic mechanism. Never silently lose a note-off. Disposable telemetry with a counter. Define capacity through stress tests.

AudioCommand: type, target, parameter, value, targetFrame, trigger/generation identifier when applicable. Late events are applied at the first available frame and counted. Stable order per frame and documented priority; release/choke before a new trigger when they coincide. Transport separate from the monotonic audio clock. Project changes prepared outside the callback, safe swap with fade and confirmation.

Target 48 kHz float32 stereo, 512 frames (10.667 ms), test 256. Negotiate the actual format; adapt the backend outside the core. 32 voices, 64 pads, 3 buses ×2 slots and 2 master slots as a proposal. Callback p99 <50% of the block; zero missed deadlines in a representative 30-min test. Measure physical latency, do not confuse it with block size. UI 320×240 logical, 640×480 physical target, nearest neighbor, 60 FPS. Eco 16 voices/1024/30 FPS; Balanced 32/512/60; Studio 64/256/60 desktop. Do not change quality during capture without authorization.

Memory: stereo float32 48k audio = 384000 bytes/s; 320s =117.19 MiB; skipback 30s=10.99 MiB. Preliminary budgets DSP24, UI12, state8, cache16, reserve24 MiB; measure RSS and load peaks, limit the pool according to actual free RAM. No hardware guarantee.

Candidate stack: C++20, SDL2, ALSA as alternative, CMake, Catch2/CTest, dr_wav, nlohmann/json, SQLite, miniz, xxHash/SHA256, Signalsmith Stretch. Versions/licenses pending. Desktop CI Windows/macOS/Linux, sanitizers, ARM with a verified sysroot. PortMaster as target, not certified compatibility.
