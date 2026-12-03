# Quality strategy
*English · [Español](TESTING.es.md)*

Catch2/CTest candidates; headless unit tests, WAV/JSON integration, golden audio with numeric tolerance, synthetic signals, fixed seed. ASan/UBSan and TSan sanitizers in separate runs; do not use their timings as a benchmark. Test the callback with an allocation counter and queue stress. CI Windows/macOS/Linux; ARM once the sysroot is pinned. Do not publish a release from CI alone.

Hardware log: date, firmware, ABI, build commit, backend, negotiated format, buffer, voices, FX, duration, p50/p99/max, misses, RSS, temperature if available, measured latency and method. Target p99 <50% of the block, zero misses in a 30-min scenario; if it fails, investigate and revise the budget. Recovery tests with disposable copies, never unique real data.

Definition of done in AGENTS.md. Final acceptance: import, chop, play, record, groove, FX, mix, resample, save, restart, recover and export a beat on the console.
