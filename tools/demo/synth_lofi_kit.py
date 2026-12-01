"""Original lo-fi jazz kit, synthesized from scratch (no third-party audio).

Writes 15 PCM16 mono 48 kHz WAVs named NN-name.wav so the sampler lists them in
pad order. Levels are prepared here because the app has no mixer yet: each voice
is mixed at -6 dB by the engine, so peaks stay low enough for the full beat.
Used by the JAZZ demo (session_jazz.py).
Usage: python3 -I tools/demo/synth_lofi_kit.py OUTPUT_DIR
"""
import math
import random
import struct
import sys
import wave
from pathlib import Path

RATE = 48000
BAR = 4 * 60 / 78  # 3.077 s at 78 BPM
rng = random.Random(1978)


def write(folder, name, data, peak):
    top = max(1e-9, max(abs(x) for x in data))
    data = [x * peak / top for x in data]
    with wave.open(str(folder / name), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, x)) * 32767)) for x in data))


def lowpass(data, cutoff):
    a = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    y, out = 0.0, []
    for x in data:
        y += a * (x - y)
        out.append(y)
    return out


def highpass(data, cutoff):
    low = lowpass(data, cutoff)
    return [x - l for x, l in zip(data, low)]


def fade(data, attack=0.002, release=0.08):
    n, a, r = len(data), int(attack * RATE), int(release * RATE)
    return [x * min(1.0, i / max(1, a)) * min(1.0, (n - 1 - i) / max(1, r)) for i, x in enumerate(data)]


def saturate(data, drive):
    norm = math.tanh(drive)
    return [math.tanh(drive * x) / norm for x in data]


def noise(n):
    return [rng.uniform(-1, 1) for _ in range(n)]


def midi(note):
    return 440.0 * 2 ** ((note - 69) / 12)


def rhodes(notes, length=BAR + 0.12):
    n = int(length * RATE)
    out = [0.0] * n
    for k, note in enumerate(notes):
        f = midi(note) * 2 ** (rng.uniform(-3, 3) / 1200)
        phase = 0.0
        for i in range(n):
            t = i / RATE
            # Slow tape wow and a little flutter on the pitch.
            wow = 1 + 0.0025 * math.sin(2 * math.pi * 0.55 * t) + 0.0008 * math.sin(2 * math.pi * 7.1 * t)
            phase += 2 * math.pi * f * wow / RATE
            index = 1.6 * math.exp(-t / 0.18) + 0.25
            tone = math.sin(phase + index * math.sin(phase))  # FM tine
            env = (1 - math.exp(-t / 0.004)) * math.exp(-t / 2.1)
            out[i] += tone * env / len(notes) * (1.0 - 0.06 * k)
    tremolo = [x * (1 + 0.09 * math.sin(2 * math.pi * 4.3 * i / RATE)) for i, x in enumerate(out)]
    return fade(lowpass(saturate(tremolo, 1.6), 2600), 0.003, 0.18)


def bass(note, length=1.5):
    n, f = int(length * RATE), midi(note)
    out = []
    for i in range(n):
        t = i / RATE
        p = 2 * math.pi * f * t
        tone = math.sin(p) + 0.35 * math.sin(2 * p) + 0.12 * math.sin(3 * p)
        out.append(tone * (1 - math.exp(-t / 0.006)) * math.exp(-t / 0.75))
    return fade(lowpass(saturate(out, 1.4), 900), 0.004, 0.12)


def kick():
    n, phase, out = int(0.5 * RATE), 0.0, []
    click = lowpass(noise(int(0.004 * RATE)), 3000)
    for i in range(n):
        t = i / RATE
        phase += 2 * math.pi * (47 + 75 * math.exp(-t / 0.035)) / RATE
        body = math.sin(phase) * math.exp(-t / 0.28)
        out.append(body + (0.35 * click[i] if i < len(click) else 0.0))
    return fade(lowpass(saturate(out, 2.2), 3500), 0.0005, 0.06)


def snare():
    n = int(0.42 * RATE)
    hiss = lowpass(highpass(noise(n), 900), 6500)
    out = [0.55 * math.sin(2 * math.pi * 188 * i / RATE) * math.exp(-i / RATE / 0.05) +
           0.8 * hiss[i] * math.exp(-i / RATE / 0.11) for i in range(n)]
    # Small room: two quiet early reflections.
    for delay, gain in ((0.019, 0.22), (0.031, 0.15)):
        d = int(delay * RATE)
        for i in range(n - 1, d - 1, -1):
            out[i] += gain * out[i - d]
    return fade(lowpass(saturate(out, 1.8), 7000), 0.0005, 0.08)


def hat(length, decay):
    n = int(length * RATE)
    tone = lowpass(highpass(noise(n), 6000), 10000)
    return fade([x * math.exp(-i / RATE / decay) for i, x in enumerate(tone)], 0.0005, 0.02)


def rim():
    n = int(0.14 * RATE)
    out = [(0.6 * math.sin(2 * math.pi * 1650 * i / RATE) + 0.4 * math.sin(2 * math.pi * 820 * i / RATE)) *
           math.exp(-i / RATE / 0.018) for i in range(n)]
    tick = highpass(noise(n), 2000)
    return fade([x + 0.3 * tick[i] * math.exp(-i / RATE / 0.006) for i, x in enumerate(out)], 0.0003, 0.03)


def vinyl(length=BAR + 0.05):
    n = int(length * RATE)
    hiss = lowpass(highpass(noise(n), 400), 3500)
    out = [0.05 * x for x in hiss]
    for _ in range(int(length * 9)):  # sparse pops and crackle
        at, size = rng.randrange(n - 400), rng.uniform(0.2, 1.0)
        for j in range(120):
            out[at + j] += size * rng.uniform(-1, 1) * math.exp(-j / 18)
    return fade(lowpass(out, 5000), 0.01, 0.05)


def main():
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    # Close voicings with common tones; roots stay in the bass (A minor).
    voicings = {
        "06-am9.wav": [57, 60, 64, 67, 71],   # A3 C4 E4 G4 B4
        "07-dm9.wav": [57, 60, 64, 65],       # A3 C4 E4 F4 (rootless)
        "08-g13.wav": [59, 64, 65, 69],       # B3 E4 F4 A4 (rootless)
        "09-cmaj9.wav": [59, 62, 64, 67],     # B3 D4 E4 G4
    }
    write(folder, "01-kick.wav", kick(), 0.80)
    write(folder, "02-snare.wav", snare(), 0.62)
    write(folder, "03-hat.wav", hat(0.12, 0.03), 0.30)
    write(folder, "04-openhat.wav", hat(0.55, 0.22), 0.24)
    write(folder, "05-rim.wav", rim(), 0.40)
    for name, notes in voicings.items():
        write(folder, name, rhodes(notes), 0.42)
    for name, note in (("10-bass-a.wav", 33), ("11-bass-d.wav", 38), ("12-bass-g.wav", 31),
                       ("13-bass-c.wav", 36), ("14-bass-e.wav", 40)):
        write(folder, name, bass(note), 0.52)
    write(folder, "15-vinyl.wav", vinyl(), 0.14)


if __name__ == "__main__":
    main()
