import contextlib
import io
import struct
import tempfile
import unittest
import wave
from pathlib import Path

from measure_latency import main, match_onsets, read_onsets


class LatencyTest(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.wav = Path(scratch.name) / "capture.wav"

    def write_capture(self, contacts, audio, frames=9000, channels=2):
        with wave.open(str(self.wav), "wb") as wav:
            wav.setparams((channels, 2, 48000, 0, "NONE", "not compressed"))
            wav.writeframes(b"".join(
                struct.pack("<hh" if channels == 2 else "<h", *(
                    (contacts.get(i, 0), audio.get(i, 0)) if channels == 2 else (contacts.get(i, 0),)
                ))
                for i in range(frames)
            ))

    def test_known_delays_across_read_boundary_and_negative_polarity(self):
        self.write_capture({1000: 20000, 4000: -32768}, {1240: 8000, 4241: -8000, 4243: 9000})
        rate, frames, contacts, audio = read_onsets(self.wav, 0.2, 0.05, 5)
        self.assertEqual((rate, frames, contacts, audio), (48000, 9000, [1000, 4000], [1240, 4241]))
        stdout = io.StringIO()
        with contextlib.redirect_stdout(stdout):
            status = main([str(self.wav), "--max-ms", "20", "--min-hits", "2"])
        self.assertEqual(status, 0)
        self.assertIn("Median 240.5 frames (5.010 ms)", stdout.getvalue())
        self.assertIn("p95 241 frames", stdout.getvalue())

    def test_rejects_overlap_missing_ambiguous_and_truncated_windows(self):
        contacts = [100, 150, 400, 600, 950]
        audio = [135, 410, 420, 980]
        self.assertEqual(match_onsets(contacts, audio, 75, 1000), (
            [],
            [(100, "overlapping windows"), (150, "overlapping windows"),
             (400, "ambiguous onsets"), (600, "missing onset"), (950, "incomplete window")],
            audio,
        ))

    def test_rejects_wrong_channels_and_truncated_data(self):
        self.write_capture({}, {}, channels=1)
        with self.assertRaisesRegex(ValueError, "stereo PCM16"):
            read_onsets(self.wav, 0.2, 0.05, 5)
        self.write_capture({}, {})
        data = self.wav.read_bytes()
        self.wav.write_bytes(data[:-4])
        with self.assertRaisesRegex(ValueError, "truncated WAV"):
            read_onsets(self.wav, 0.2, 0.05, 5)

    def test_requires_valid_pair_count_and_flags_unpaired_audio(self):
        self.write_capture({1000: 20000}, {1200: 8000, 3000: 8000})
        stdout = io.StringIO()
        with contextlib.redirect_stdout(stdout):
            status = main([str(self.wav), "--max-ms", "20"])
        self.assertEqual(status, 1)
        self.assertIn("1 unpaired audio onsets", stdout.getvalue())
        self.assertIn("Need at least 30 valid pairs", stdout.getvalue())


if __name__ == "__main__":
    unittest.main()
