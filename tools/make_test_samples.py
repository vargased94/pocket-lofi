"""Writes four short original PCM16 mono 48 kHz test samples (kick, snare, hat, keys).

They are synthesized here, so they carry no third-party rights. Deterministic seed.
Usage: python3 -I tools/make_test_samples.py OUTPUT_DIR
"""
import math
import random
import struct
import sys
import wave
from pathlib import Path

RATE = 48000


def save(folder: Path, name: str, samples) -> None:
    with wave.open(str(folder / name), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", max(-32767, min(32767, int(s * 32767)))) for s in samples))


def main() -> int:
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[-1], file=sys.stderr)
        return 2
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    noise = random.Random(7)
    n = int(0.35 * RATE)
    save(folder, "kick.wav", [0.9 * math.sin(2 * math.pi * (50 + 90 * math.exp(-i / 1500)) * i / RATE) * math.exp(-i / 6000) for i in range(n)])
    n = int(0.25 * RATE)
    save(folder, "snare.wav", [(0.5 * noise.uniform(-1, 1) + 0.3 * math.sin(2 * math.pi * 190 * i / RATE)) * math.exp(-i / 3000) for i in range(n)])
    n = int(0.08 * RATE)
    save(folder, "hat.wav", [0.35 * noise.uniform(-1, 1) * math.exp(-i / 700) for i in range(n)])
    n = int(0.8 * RATE)
    chord = (261.63, 329.63, 392.0)
    save(folder, "keys.wav", [0.3 * (math.sin(2 * math.pi * chord[0] * i / RATE) + 0.5 * math.sin(2 * math.pi * chord[1] * i / RATE)
                                     + 0.4 * math.sin(2 * math.pi * chord[2] * i / RATE)) * math.exp(-i / 16000) for i in range(n)])
    return 0


if __name__ == "__main__":
    sys.exit(main())
