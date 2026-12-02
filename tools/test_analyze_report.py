import contextlib
import io
import tempfile
import unittest
from pathlib import Path

from analyze_report import judge, main, nice_step, parse_log, parse_report

HEADER = """[    0.000] RUN pocket-lofi-e2e ensayo/ensayo.txt --report informe.txt
[    0.003] SYSTEM pocket-lofi 0.9.0 SDL compiled=2.32.10 linked=2.32.10
[    0.003] VIDEO driver=x11 renderer=software output=640x480
[    0.003] AUDIO driver=alsa AUDIO 48000Hz F32 2ch 128f P:TONE V:WAV READY counter_hz=1000000000
[    0.003] INPUT controller=Pad mapped=yes
[    0.003] PAGE PERFORM
[    0.800] INPUT mode=events controller=Pad (a mapped controller is open; do not touch it)
"""


def second(time, p99=3, peak=6, over=0, late=0, draw=2.0, rss=20000):
    return (f"[{time:9.3f}] SEC audio blocks=375 p50=1% p99={p99}% max={peak}% over={over} late={late} | "
            f"video frames=30 draw_avg=1.00ms draw_max={draw:.2f}ms | rss_kb={rss}\n")


def session(seconds=10, overrun_at=None, p99=3, exit_status=0, steps=True, rss=lambda t: 20000,
            summary=True):
    text = HEADER
    for t in range(1, seconds + 1):
        if steps and t == 2:
            text += "[    2.100] NOTE Go to SEQ\n[    2.100] STEP sel b\n[    2.200] PAGE SEQ\n"
            text += "[    2.300] STATUS PATTERN 01\n"
        if steps and t == 5:
            text += "[    5.100] STEP btn a 45\n"
        over = 1 if t == overrun_at else 0
        text += second(t + 0.01, p99=p99, peak=200 if over else 6, over=over, rss=rss(t))
    if summary:
        blocks = 375 * seconds
        overs = 1 if overrun_at else 0
        text += (f"[{seconds + 0.5:9.3f}] LATENCY trigger=1 pad=0 frame=4800 observed_upper_ms=3.000 source=controller\n"
                 f"[{seconds + 0.5:9.3f}] LATENCY-SUMMARY n=1 p50=3.00ms p95=3.00ms max=3.00ms block_ms=2.67 "
                 "dropped=0 rejected=0\n"
                 f"[{seconds + 0.5:9.3f}] SUMMARY audio blocks={blocks} p50=1% p99={p99}% max={200 if overs else 6}% "
                 f"over={overs} late=0 peak={250.0 if overs else 6.5}% max_gap=1.10x\n"
                 f"[{seconds + 0.5:9.3f}] SUMMARY video frames={30 * seconds} draw_max=2.00ms\n"
                 f"[{seconds + 0.5:9.3f}] SUMMARY memory rss_kb=20000 peak_rss_kb=20000\n")
    if exit_status is not None:
        text += f"[{seconds + 0.6:9.3f}] RUN exit status {exit_status}\n"
    return text


class AnalyzeReportTest(unittest.TestCase):
    def test_clean_short_run_passes_but_does_not_close_the_soak(self):
        report = parse_report(session())
        self.assertEqual((report.rate, report.block_frames, report.input_mode), (48000, 128, "events"))
        self.assertEqual((len(report.seconds), report.steps, report.unparsed), (10, 2, 0))
        verdict = judge(report)
        self.assertEqual(verdict.status, 0)
        self.assertEqual(verdict.failures, [])
        self.assertTrue(any("no cierra S0-08" in warning for warning in verdict.warnings))
        self.assertTrue(any("p50 3.00 ms" in fact for fact in verdict.facts))

    def test_overrun_fails_and_names_page_and_last_action(self):
        verdict = judge(parse_report(session(overrun_at=7)))
        self.assertEqual(verdict.status, 1)
        self.assertIn("1 bloques pasaron su plazo", verdict.failures[0])
        self.assertIn("7 s: 1 fuera de plazo, máximo 200 %, página SEQ, tras «STEP btn a 45»",
                      verdict.failures[1])

    def test_p99_at_the_limit_fails(self):
        self.assertEqual(judge(parse_report(session(p99=49))).status, 0)
        verdict = judge(parse_report(session(p99=50)))
        self.assertEqual(verdict.status, 1)
        self.assertIn("p99 del callback 50 %", verdict.failures[0])

    def test_truncated_and_empty_reports_are_incomplete(self):
        cut = judge(parse_report(session(exit_status=None, summary=False)))
        self.assertEqual(cut.status, 2)
        self.assertTrue(any("RUN exit status" in item for item in cut.incomplete))
        self.assertTrue(any("SUMMARY de audio" in item for item in cut.incomplete))
        self.assertEqual(judge(parse_report("")).status, 2)
        garbage = parse_report("not a report\n[ 1.000] SEC audio blocks=x\n")
        self.assertEqual(garbage.unparsed, 2)
        self.assertEqual(judge(garbage).status, 2)

    def test_failed_script_and_undelivered_input_fail(self):
        self.assertEqual(judge(parse_report(session(exit_status=3))).status, 1)
        text = HEADER + "".join(f"[{i:9.3f}] STEP btn a 45\n" for i in range(1, 25))
        text += second(25.0) + session(seconds=0, steps=False).replace(HEADER, "")
        verdict = judge(parse_report(text))
        self.assertEqual(verdict.status, 1)
        self.assertTrue(any("no llegaron a la app" in failure for failure in verdict.failures))

    def test_soak_length_memory_growth_and_gaps(self):
        text = session(seconds=SOAK, rss=lambda t: 20000 if t < SOAK // 2 else 30000)
        text = text.replace(second(1000.01, rss=30000), "")  # main loop silent around 1000 s
        verdict = judge(parse_report(text))
        self.assertEqual(verdict.status, 0)
        self.assertFalse(any("S0-08 pide" in warning for warning in verdict.warnings))
        self.assertTrue(any("memoria siguió creciendo" in warning for warning in verdict.warnings))
        self.assertFalse(any("sin medir" in warning for warning in verdict.warnings))
        text = text.replace(second(1001.01, rss=30000), "").replace(second(1002.01, rss=30000), "")
        verdict = judge(parse_report(text))
        self.assertTrue(any("sin medir más de 3 s: 999–1003 s" in warning for warning in verdict.warnings))

    def test_console_log(self):
        log = parse_log("""Pocket Lo-Fi ensayo: CFW=muOS arch=aarch64 display=640x480 frames=128
Linux RG35XXPro 4.9.170 #1 SMP PREEMPT aarch64 GNU/Linux
ldd (GNU libc) 2.35
Hardware	: sun50iw9
/sys/devices/system/cpu/cpu0: governor=ondemand cur_khz=1008000 max_khz=1512000
Mem:  1012000 300000 700000
CRITICAL: You are using the SDL disk i/o audio driver!
CRITICAL:  Writing to file [out.raw].
ALSA lib pcm.c: underrun occurred, error -32
exit status 0
""")
        self.assertEqual(log.cpu, "sun50iw9")
        self.assertEqual(log.governors, [("cpu0", "ondemand", "1008000", "1512000")])
        self.assertEqual(log.problems, ["ALSA lib pcm.c: underrun occurred, error -32"])
        verdict = judge(parse_report(session(overrun_at=4)), log)
        self.assertTrue(any("gobernador «performance»" in warning for warning in verdict.warnings))
        self.assertTrue(any("underrun" in warning for warning in verdict.warnings))
        self.assertTrue(any(fact == "glibc: ldd (GNU libc) 2.35" for fact in verdict.facts))
        failed = parse_log("exit status 139\n")
        self.assertEqual(judge(parse_report(session()), failed).status, 1)

    def test_main_reads_a_run_folder_and_writes_charts(self):
        with tempfile.TemporaryDirectory() as scratch:
            run = Path(scratch)
            (run / "informe.txt").write_text(session(overrun_at=3), encoding="utf-8")
            (run / "log.txt").write_text("exit status 0\n", encoding="utf-8")
            page = run / "analisis.html"
            stdout = io.StringIO()
            with contextlib.redirect_stdout(stdout):
                status = main([str(run), "--html", str(page)])
            self.assertEqual(status, 1)
            self.assertTrue(stdout.getvalue().startswith("Veredicto: FALLA"))
            document = page.read_text(encoding="utf-8")
            self.assertEqual(document.count("<svg"), 4)
            self.assertIn("<circle", document)  # the overrun is marked
            self.assertIn("<title>3 s · SEQ", document)
            with contextlib.redirect_stdout(io.StringIO()), contextlib.redirect_stderr(io.StringIO()):
                self.assertEqual(main([str(run / "missing.txt")]), 2)

    def test_nice_step(self):
        self.assertEqual([nice_step(value) for value in (0, 0.3, 1, 3, 4.2, 12.5, 52.5, 70)],
                         [1, 0.5, 1, 5, 5, 20, 100, 100])


SOAK = 30 * 60 + 5

if __name__ == "__main__":
    unittest.main()
