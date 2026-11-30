#!/usr/bin/env python3
"""Measure contact-to-output latency from a common-clock stereo PCM16 WAV."""

import argparse
import bisect
import statistics
import sys
import wave
from array import array
from dataclasses import dataclass
from math import ceil, floor, isfinite
from pathlib import Path


@dataclass
class Onsets:
    threshold: float
    quiet_frames: int
    quiet: int = 0
    armed: bool = False

    def update(self, magnitude: int) -> bool:
        if magnitude <= self.threshold / 2:
            self.quiet = min(self.quiet + 1, self.quiet_frames)
            if self.quiet == self.quiet_frames:
                self.armed = True
        else:
            self.quiet = 0
        if self.armed and magnitude >= self.threshold:
            self.armed = False
            return True
        return False


def read_onsets(path: Path, contact_level: float, audio_level: float, quiet_ms: float):
    contact_frames = []
    audio_frames = []
    with wave.open(str(path), "rb") as wav:
        if wav.getnchannels() != 2 or wav.getsampwidth() != 2 or wav.getcomptype() != "NONE":
            raise ValueError("expected stereo PCM16 WAV (left contact, right audio)")
        rate = wav.getframerate()
        if rate <= 0:
            raise ValueError("sample rate must be positive")
        quiet_frames = max(1, ceil(quiet_ms * rate / 1000))
        contact = Onsets(contact_level * 32768, quiet_frames)
        audio = Onsets(audio_level * 32768, quiet_frames)
        frame = 0
        while data := wav.readframes(4096):
            if len(data) % 4:
                raise ValueError("incomplete stereo frame")
            samples = array("h", data)
            if sys.byteorder == "big":
                samples.byteswap()
            for left, right in zip(samples[::2], samples[1::2]):
                if contact.update(abs(left)):
                    contact_frames.append(frame)
                if audio.update(abs(right)):
                    audio_frames.append(frame)
                frame += 1
        if frame != wav.getnframes():
            raise ValueError("truncated WAV data")
    return rate, frame, contact_frames, audio_frames


def match_onsets(contacts, audio, max_frames, capture_frames):
    """Only pair a contact with one onset in its complete, isolated window."""
    claimed = set()
    pairs = []
    issues = []
    for i, contact in enumerate(contacts):
        end = contact + max_frames
        if end >= capture_frames:
            issues.append((contact, "incomplete window"))
            continue
        if (i > 0 and contacts[i - 1] + max_frames >= contact) or (
            i + 1 < len(contacts) and contacts[i + 1] <= end
        ):
            issues.append((contact, "overlapping windows"))
            continue
        first = bisect.bisect_left(audio, contact)
        last = bisect.bisect_right(audio, end, lo=first)
        if last - first != 1:
            issues.append((contact, "missing onset" if last == first else "ambiguous onsets"))
            continue
        pairs.append((contact, audio[first]))
        claimed.add(first)
    return pairs, issues, [frame for i, frame in enumerate(audio) if i not in claimed]


def positive(value):
    result = float(value)
    if not isfinite(result) or result <= 0:
        raise argparse.ArgumentTypeError("expected a positive finite number")
    return result


def threshold(value):
    result = positive(value)
    if result >= 1:
        raise argparse.ArgumentTypeError("expected a fraction of full scale below 1")
    return result


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("wav", type=Path)
    parser.add_argument("--contact-level", type=threshold, default=0.20)
    parser.add_argument("--audio-level", type=threshold, default=0.05)
    parser.add_argument("--quiet-ms", type=positive, default=5.0)
    parser.add_argument("--max-ms", type=positive, default=100.0)
    parser.add_argument("--min-hits", type=int, default=30)
    args = parser.parse_args(argv)
    if args.min_hits < 1:
        parser.error("--min-hits must be at least 1")
    try:
        rate, frames, contacts, audio = read_onsets(
            args.wav, args.contact_level, args.audio_level, args.quiet_ms
        )
        pairs, issues, unmatched = match_onsets(contacts, audio, floor(args.max_ms * rate / 1000), frames)
    except (OSError, EOFError, ValueError, OverflowError, wave.Error) as error:
        parser.exit(2, f"{parser.prog}: {error}\n")

    print(f"{rate} Hz | {len(pairs)} pairs, {len(issues)} rejected contacts, {len(unmatched)} unpaired audio onsets")
    print(f"Thresholds: contact={args.contact_level:g}, audio={args.audio_level:g}, quiet={args.quiet_ms:g} ms, "
          f"window={args.max_ms:g} ms")
    for contact, onset in pairs:
        delay = onset - contact
        print(f"contact={contact} audio={onset} delay={delay} frames ({delay * 1000 / rate:.3f} ms)")
    for frame, issue in issues:
        print(f"contact={frame}: {issue}")
    for frame in unmatched:
        print(f"audio={frame}: unpaired onset")
    if pairs:
        delays = sorted(onset - contact for contact, onset in pairs)
        median = statistics.median(delays)
        p95 = delays[ceil(0.95 * len(delays)) - 1]
        low, high = delays[0], delays[-1]
        print(f"Median {median:g} frames ({median * 1000 / rate:.3f} ms) | "
              f"p95 {p95} frames ({p95 * 1000 / rate:.3f} ms) | "
              f"range {low}–{high} frames ({low * 1000 / rate:.3f}–{high * 1000 / rate:.3f} ms)")
    if len(pairs) < args.min_hits:
        print(f"Need at least {args.min_hits} valid pairs")
    return int(len(pairs) < args.min_hits or bool(issues) or bool(unmatched))


if __name__ == "__main__":
    sys.exit(main())
