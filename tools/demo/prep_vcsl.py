"""Prepares a dusty lo-fi kit from CC0 VCSL samples (sgossner/VCSL).

Reads the raw VCSL WAVs, builds chords and bass notes by varispeed transposition
(at most 2 semitones), and applies an original lo-fi chain: tape wow/flutter,
low-pass, soft saturation, 12-bit and 24 kHz sample-and-hold. Adds an original
vinyl layer. Writes 16 PCM16 mono 48 kHz WAVs (NN-name.wav, pad order) plus a
provenance list (PROVENANCE.txt).
Usage: python3 -I tools/demo/prep_vcsl.py RAW_DIR OUT_DIR   (RAW_DIR from fetch_vcsl.sh)
"""
import math
import random
import struct
import sys
import wave
from pathlib import Path

RATE = 48000
BPM = 84
BAR = 4 * 60 / BPM
rng = random.Random(404)


def read(path):
    w = wave.open(str(path))
    n, ch, sw, sr = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
    raw = w.readframes(n)
    step = ch * sw
    out = []
    for i in range(0, n * step, step):
        total = 0.0
        for c in range(ch):
            b = raw[i + c * sw:i + (c + 1) * sw]
            total += (int.from_bytes(b, "little", signed=True) / 8388608) if sw == 3 else struct.unpack("<h", b)[0] / 32768
        out.append(total / ch)
    return out, sr


def resample(data, ratio, wow=0.0, flutter=0.0, length=None):
    """Hermite read at `ratio` input samples per output sample, with pitch modulation."""
    n = int(length * RATE) if length else int((len(data) - 4) / ratio)
    out, pos = [], 1.0
    for i in range(n):
        t = i / RATE
        mod = 1 + wow * math.sin(2 * math.pi * 0.5 * t) + flutter * math.sin(2 * math.pi * 6.3 * t)
        k = int(pos)
        if k + 2 >= len(data):
            out.append(0.0)
            continue
        f = pos - k
        y0, y1, y2, y3 = data[k - 1], data[k], data[k + 1], data[k + 2]
        c1 = 0.5 * (y2 - y0)
        c2 = y0 - 2.5 * y1 + 2 * y2 - 0.5 * y3
        c3 = 0.5 * (y3 - y0) + 1.5 * (y1 - y2)
        out.append(((c3 * f + c2) * f + c1) * f + y1)
        pos += ratio * mod
    return out


def lowpass(data, cutoff, poles=2):
    a = 1 - math.exp(-2 * math.pi * cutoff / RATE)
    for _ in range(poles):
        y, res = 0.0, []
        for x in data:
            y += a * (x - y)
            res.append(y)
        data = res
    return data


def highpass(data, cutoff):
    low = lowpass(data, cutoff, 1)
    return [x - l for x, l in zip(data, low)]


def saturate(data, drive):
    norm = math.tanh(drive)
    return [math.tanh(drive * x) / norm for x in data]


def crush(data, bits=12, hold=2):
    """12-bit quantization and sample-and-hold at RATE/hold (24 kHz): sampler grit."""
    q = 2 ** (bits - 1)
    out, held = [], 0.0
    for i, x in enumerate(data):
        if i % hold == 0:
            held = round(x * q) / q
        out.append(held)
    return out


def shape(data, length, attack=0.001, release=0.06):
    n = int(length * RATE)
    data = (data + [0.0] * n)[:n]
    a, r = int(attack * RATE), int(release * RATE)
    return [x * min(1.0, i / max(1, a)) * min(1.0, (n - 1 - i) / max(1, r)) for i, x in enumerate(data)]


def normalize(data, peak):
    top = max(1e-9, max(abs(x) for x in data))
    return [x * peak / top for x in data]


def trim_lead(data, keep=0.001):
    """Cuts pre-attack silence from the recording, keeping 1 ms with a short fade-in."""
    peak = max(abs(x) for x in data)
    onset = next(i for i, x in enumerate(data) if abs(x) > 0.1 * peak)
    start = max(0, onset - int(keep * RATE))
    data = data[start:]
    ramp = int(0.0005 * RATE)
    return [x * min(1.0, i / ramp) for i, x in enumerate(data)]


def write(folder, name, data, peak, trim=True):
    if trim:
        data = trim_lead(data)
    data = normalize(data, peak)
    with wave.open(str(folder / name), "wb") as out:
        out.setnchannels(1)
        out.setsampwidth(2)
        out.setframerate(RATE)
        out.writeframes(b"".join(struct.pack("<h", int(max(-1.0, min(1.0, x)) * 32767)) for x in data))


def lofi(data, cutoff, drive=1.5):
    return crush(saturate(lowpass(data, cutoff), drive))


def main():
    raw, out = Path(sys.argv[1]), Path(sys.argv[2])
    out.mkdir(parents=True, exist_ok=True)
    cache = {}

    def source(name):
        if name not in cache:
            cache[name] = read(raw / name)
        return cache[name]

    def note(sample, semis, length, wow=0.0025, flutter=0.0006):
        data, sr = source(sample)
        return resample(data, sr / RATE * 2 ** (semis / 12), wow, flutter, length)

    provenance = []

    # ---- drums
    cajon, sr = source("Cajon_hit1_f_rr1.wav")
    boom, sr2 = source("BDrumNew_hit_v5_rr1_Sum.wav")
    body = resample(cajon, sr / RATE * 2 ** (-2 / 12), length=0.45)        # 2 semitones down: rounder
    sub = lowpass(resample(boom, sr2 / RATE, length=0.45), 140)              # orchestral drum as sub layer
    kick = [b + 1.6 * s for b, s in zip(normalize(body, 1.0), normalize(sub, 1.0))]
    write(out, "01-kick.wav", shape(lofi(kick, 4500, 2.0), 0.45, 0.0005, 0.08), 0.82)
    provenance.append(("01-kick.wav", "Cajon_hit1_f_rr1.wav + BDrumNew_hit_v5_rr1_Sum.wav", "-2 st, sub low-pass 140 Hz, LP 4.5 kHz, sat, 12-bit/24 kHz"))

    snare, sr = source("Snare2_HitSN_v6_rr1_Mid.wav")
    write(out, "02-snare.wav", shape(lofi(resample(snare, sr / RATE * 2 ** (-1 / 12), length=0.5), 8000, 1.8), 0.5, 0.0005, 0.1), 0.62)
    provenance.append(("02-snare.wav", "Snare2_HitSN_v6_rr1_Mid.wav", "-1 st, LP 8 kHz, sat, 12-bit/24 kHz"))
    rim, sr = source("Snare2_stick_v1_rr1_Mid.wav")
    write(out, "03-rim.wav", shape(lofi(resample(rim, sr / RATE, length=0.25), 9000, 1.4), 0.25, 0.0003, 0.05), 0.40)
    provenance.append(("03-rim.wav", "Snare2_stick_v1_rr1_Mid.wav", "LP 9 kHz, sat, 12-bit/24 kHz"))
    hat, sr = source("HiHat_HitC_v2_rr1_Mid.wav")
    write(out, "04-hat.wav", shape(lofi(highpass(resample(hat, sr / RATE, length=0.16), 400), 9500, 1.3), 0.16, 0.0003, 0.05), 0.32)
    provenance.append(("04-hat.wav", "HiHat_HitC_v2_rr1_Mid.wav", "HP 400 Hz, LP 9.5 kHz, sat, 12-bit/24 kHz"))
    ohat, sr = source("HiHat_HitO_rr1_Mid.wav")
    write(out, "05-openhat.wav", shape(lofi(highpass(resample(ohat, sr / RATE, length=0.7), 400), 8500, 1.3), 0.7, 0.0003, 0.25), 0.26)
    provenance.append(("05-openhat.wav", "HiHat_HitO_rr1_Mid.wav", "HP 400 Hz, LP 8.5 kHz, sat, 12-bit/24 kHz"))
    shaker, sr = source("Mid_ShakerDouble_Down_rr1.wav")
    write(out, "06-shaker.wav", shape(lofi(resample(shaker, sr / RATE), 8000, 1.2), 0.26, 0.001, 0.05), 0.22)
    provenance.append(("06-shaker.wav", "Mid_ShakerDouble_Down_rr1.wav", "LP 8 kHz, sat, 12-bit/24 kHz"))

    # ---- chords: nearest FM piano sample, at most +-2 semitones (MIDI C4 = 60)
    samples = {56: "FMPiano_G#3_vl2.wav", 60: "FMPiano_C4_vl2.wav", 64: "FMPiano_E4_vl2.wav",
               68: "FMPiano_G#4_vl2.wav", 72: "FMPiano_C5_vl2.wav", 32: "FMPiano_G#1_vl2.wav",
               36: "FMPiano_C2_vl2.wav", 40: "FMPiano_E2_vl2.wav"}

    def nearest(midi, pool):
        base = min(pool, key=lambda m: abs(m - midi))
        return samples[base], midi - base

    chords = (("07-dm9.wav", [60, 64, 65, 69]),     # C4 E4 F4 A4 (rootless Dm9)
              ("08-gm9.wav", [58, 62, 65, 69]),     # Bb3 D4 F4 A4
              ("09-c13.wav", [58, 62, 64, 69]),     # Bb3 D4 E4 A4 (rootless C13)
              ("10-fmaj9.wav", [57, 60, 64, 67]))   # A3 C4 E4 G4
    length = BAR + 0.15
    for name, notes in chords:
        mix = [0.0] * int(length * RATE)
        used = []
        for midi in notes:
            sample, semis = nearest(midi, (56, 60, 64, 68, 72))
            used.append(f"{sample} {semis:+d} st")
            voice = note(sample, semis, length)
            mix = [m + v / len(notes) for m, v in zip(mix, voice)]
        write(out, name, shape(lofi(mix, 3800, 1.6), length, 0.004, 0.2), 0.42)
        provenance.append((name, "; ".join(used), "wow 0.25 %, flutter 0.06 %, LP 3.8 kHz, sat, 12-bit/24 kHz"))

    # ---- bass: roots and fifths, low-passed
    for name, midi in (("11-bass-d.wav", 38), ("12-bass-g.wav", 31), ("13-bass-c.wav", 36),
                       ("14-bass-f.wav", 41), ("15-bass-a.wav", 33)):
        sample, semis = nearest(midi, (32, 36, 40))
        tone = note(sample, semis, 1.6, 0.001, 0.0)
        write(out, name, shape(lofi(tone, 700, 1.8), 1.6, 0.004, 0.15), 0.55)
        provenance.append((name, f"{sample} {semis:+d} st", "LP 700 Hz, sat, 12-bit/24 kHz"))

    # ---- vinyl layer (original): hiss, rumble-free crackle and pops, one bar
    n = int((BAR + 0.05) * RATE)
    hiss = lowpass(highpass([rng.uniform(-1, 1) for _ in range(n)], 500), 4000)
    vinyl = [0.05 * x for x in hiss]
    for _ in range(int(BAR * 14)):
        at, size = rng.randrange(n - 300), rng.uniform(0.15, 1.0) ** 2
        for j in range(160):
            vinyl[at + j] += size * rng.uniform(-1, 1) * math.exp(-j / 14)
    write(out, "16-vinyl.wav", shape(lowpass(vinyl, 6000, 1), BAR + 0.05, 0.01, 0.04), 0.16, trim=False)
    provenance.append(("16-vinyl.wav", "original (generated, seed 404)", "hiss + crackle"))

    with open(out / "PROVENANCE.txt", "w") as doc:
        doc.write("Source: Versilian Community Sample Library (VCSL), https://github.com/sgossner/VCSL, CC0 1.0.\n")
        doc.write("Files verified against the repository git blob SHA-1 at download (2026-11-30).\n\n")
        for name, origin, process in provenance:
            doc.write(f"{name}: {origin} | {process}\n")


if __name__ == "__main__":
    main()
