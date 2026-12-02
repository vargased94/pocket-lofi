#!/usr/bin/env python3
"""Analyze a Pocket Lo-Fi session report (CON-06) against the S0-08 targets.

Reads informe.txt (written by pocket-lofi-e2e --report) and, when present, the
log.txt of the console launcher. Prints a verdict in Spanish and can write a
self-contained HTML page with per-second charts (no network, no dependencies).

Exit status: 0 the run meets the targets it covers, 1 it misses one, 2 the
report is incomplete or cannot be read.

    python3 tools/analyze_report.py ensayos/20261203-101500
    python3 tools/analyze_report.py informe.txt --log log.txt --html analisis.html
"""

import argparse
import html
import math
import re
import statistics
import sys
from dataclasses import dataclass, field
from pathlib import Path

# S0-08 (docs/architecture/SYSTEM.md): p99 of the callback under 50 % of the
# block and no missed deadlines in a representative 30 minute run.
P99_LIMIT_PERCENT = 50
SOAK_SECONDS = 30 * 60
# Guidance, not contracts: they raise warnings, never a failure.
LATE_WARN_RATIO = 0.001       # block starts more than 1.5 periods apart
FRAME_BUDGET_MS = 1000 / 60   # 60 FPS target of SYSTEM.md
LATENCY_WARN_P95_MS = 10.0    # observed upper bound, excludes pad and DAC
MEMORY_GROWTH_WARN = 0.10     # last quarter against the second quarter
SEC_GAP_WARN_S = 3.0          # main loop silent for this long

LINE = re.compile(r"^\[\s*(\d+(?:\.\d+)?)\] (\S+) ?(.*)$")
PAIR = re.compile(r"([A-Za-z_][A-Za-z0-9_]*)=(\S+)")


def number(text):
    """'12%' -> 12.0, '3.5ms' -> 3.5, '-' -> None."""
    text = text.rstrip("%x").removesuffix("ms")
    try:
        return float(text)
    except ValueError:
        return None


def pairs(text):
    return {key: value for key, value in PAIR.findall(text)}


@dataclass
class Second:
    time: float
    blocks: int
    p50: float
    p99: float
    max: float
    over: int
    late: int
    frames: int
    draw_avg: float
    draw_max: float
    rss_kb: int
    page: str


@dataclass
class Report:
    lines: int = 0
    unparsed: int = 0
    duration: float = 0.0
    command: str = ""
    exit_status: int = None
    system: list = field(default_factory=list)
    video: str = ""
    audio: str = ""
    rate: int = None
    block_frames: int = None
    input_mode: str = ""
    seconds: list = field(default_factory=list)
    steps: int = 0
    notes: list = field(default_factory=list)
    pages: list = field(default_factory=list)
    statuses: list = field(default_factory=list)
    latencies: list = field(default_factory=list)
    latency_summary: dict = field(default_factory=dict)
    summary_audio: dict = field(default_factory=dict)
    summary_video: dict = field(default_factory=dict)
    summary_memory: dict = field(default_factory=dict)
    events: list = field(default_factory=list)  # (time, kind, text) of STEP/NOTE

    def context(self, time):
        """Page and last action before a moment, to explain a bad second."""
        page = ""
        for when, name in self.pages:
            if when > time:
                break
            page = name
        action = ""
        for when, kind, text in self.events:
            if when > time:
                break
            action = f"{kind} {text}"
        return page, action


def parse_report(text):
    report = Report()
    page = ""
    for raw in text.splitlines():
        if not raw.strip():
            continue
        report.lines += 1
        match = LINE.match(raw)
        if not match:
            report.unparsed += 1
            continue
        time, kind, rest = float(match.group(1)), match.group(2), match.group(3)
        report.duration = max(report.duration, time)
        if kind == "RUN":
            if rest.startswith("exit status"):
                report.exit_status = int(rest.split()[-1])
            else:
                report.command = rest
        elif kind == "SYSTEM":
            report.system.append(rest)
        elif kind == "VIDEO":
            report.video = rest
        elif kind == "AUDIO":
            report.audio = rest
            rate = re.search(r"(\d+)Hz", rest)
            frames = re.search(r"\b(\d+)f\b", rest)
            report.rate = int(rate.group(1)) if rate else None
            report.block_frames = int(frames.group(1)) if frames else None
        elif kind == "INPUT":
            values = pairs(rest)
            if "mode" in values:
                report.input_mode = values["mode"]
        elif kind == "PAGE":
            page = rest
            report.pages.append((time, rest))
        elif kind == "STATUS":
            report.statuses.append((time, rest))
        elif kind == "STEP":
            report.steps += 1
            report.events.append((time, "STEP", rest))
        elif kind == "NOTE":
            report.notes.append((time, rest))
            report.events.append((time, "NOTE", rest))
        elif kind == "SEC":
            second = parse_second(time, rest, page)
            if second is None:
                report.unparsed += 1
            else:
                report.seconds.append(second)
        elif kind == "LATENCY":
            value = number(pairs(rest).get("observed_upper_ms", ""))
            if value is not None:
                report.latencies.append(value)
        elif kind == "LATENCY-SUMMARY":
            report.latency_summary = pairs(rest)
        elif kind == "SUMMARY":
            head, _, tail = rest.partition(" ")
            target = {"audio": report.summary_audio, "video": report.summary_video,
                      "memory": report.summary_memory}.get(head)
            if target is not None:
                target.update(pairs(tail))
    return report


def parse_second(time, text, page):
    parts = [part.strip() for part in text.split("|")]
    values = {}
    for part in parts:
        values.update(pairs(part))
    try:
        return Second(
            time=time,
            blocks=int(values["blocks"]),
            p50=number(values["p50"]),
            p99=number(values["p99"]),
            max=number(values["max"]),
            over=int(values["over"]),
            late=int(values["late"]),
            frames=int(values.get("frames", 0)),
            draw_avg=number(values.get("draw_avg", "0")) or 0.0,
            draw_max=number(values.get("draw_max", "0")) or 0.0,
            rss_kb=int(values.get("rss_kb", 0)),
            page=page,
        )
    except (KeyError, ValueError):
        return None


@dataclass
class Log:
    header: str = ""
    kernel: str = ""
    libc: str = ""
    cpu: str = ""
    governors: list = field(default_factory=list)  # (cpu, governor, cur_khz, max_khz)
    memory: str = ""
    exit_status: int = None
    problems: list = field(default_factory=list)


def parse_log(text):
    log = Log()
    for raw in text.splitlines():
        line = raw.strip()
        if not line:
            continue
        lower = line.lower()
        if line.startswith("Pocket Lo-Fi ensayo:"):
            log.header = line.partition(":")[2].strip()
        elif line.startswith("Linux "):
            log.kernel = line
        elif lower.startswith("ldd "):
            log.libc = line
        elif lower.startswith(("model name", "hardware")):
            log.cpu = line.partition(":")[2].strip()
        elif "governor=" in line:
            cpu = line.partition(":")[0].rsplit("/", 1)[-1]
            values = pairs(line)
            log.governors.append((cpu, values.get("governor", ""), values.get("cur_khz", ""),
                                  values.get("max_khz", "")))
        elif line.startswith("Mem:"):
            log.memory = line
        elif line.startswith("exit status"):
            try:
                log.exit_status = int(line.split()[-1])
            except ValueError:
                pass
        elif "disk i/o audio driver" in lower or "writing to file" in lower:
            continue  # desktop rehearsals without a sound card
        elif re.search(r"error|fail|critical|segmentation|abort|killed|not found", lower):
            log.problems.append(line)
    return log


@dataclass
class Verdict:
    failures: list = field(default_factory=list)
    warnings: list = field(default_factory=list)
    incomplete: list = field(default_factory=list)
    facts: list = field(default_factory=list)

    @property
    def status(self):
        if self.incomplete:
            return 2
        return 1 if self.failures else 0


def percentile(values, q):
    ordered = sorted(values)
    if not ordered:
        return None
    index = min(len(ordered) - 1, max(0, round(q * (len(ordered) - 1))))
    return ordered[index]


def judge(report, log=None):
    verdict = Verdict()
    facts = verdict.facts
    if report.lines == 0:
        verdict.incomplete.append("El informe está vacío.")
        return verdict
    if report.exit_status is None:
        verdict.incomplete.append(
            "Falta «RUN exit status»: la sesión se cortó (apagado, cierre forzado o fallo).")
    elif report.exit_status != 0:
        verdict.failures.append(f"El guion terminó con estado {report.exit_status}.")
    if not report.seconds:
        verdict.incomplete.append("No hay líneas SEC: no se midió la carga de audio.")
    if not report.summary_audio:
        verdict.incomplete.append("Falta el SUMMARY de audio.")
    if report.unparsed:
        verdict.warnings.append(f"{report.unparsed} líneas no se pudieron leer.")

    facts.append(f"Duración {report.duration / 60:.1f} min, {report.steps} pasos, "
                 f"{len(report.pages)} cambios de página, {len(report.statuses)} mensajes de estado.")
    if report.rate and report.block_frames:
        block_ms = 1000 * report.block_frames / report.rate
        facts.append(f"Audio {report.rate} Hz, bloque {report.block_frames} frames ({block_ms:.2f} ms).")

    # Input: synthetic presses that never reach the app leave the page untouched.
    if report.steps >= 20 and len(report.pages) <= 1 and not report.statuses:
        verdict.failures.append(
            "Los pasos no cambiaron de página ni produjeron estados: las pulsaciones inyectadas "
            "no llegaron a la app (revisar INPUT y el mando abierto).")
    if report.input_mode:
        facts.append(f"Entrada: modo {report.input_mode}.")

    audio = report.summary_audio
    if audio:
        p99 = number(audio.get("p99", "-"))
        over = int(audio.get("over", "0"))
        late = int(audio.get("late", "0"))
        blocks = int(audio.get("blocks", "0"))
        facts.append(f"Callback: {blocks} bloques, p50 {audio.get('p50')}, p99 {audio.get('p99')}, "
                     f"máximo {audio.get('max')} (pico exacto {audio.get('peak', '-')}).")
        if p99 is None:
            verdict.incomplete.append("El SUMMARY de audio no tiene p99.")
        elif p99 >= P99_LIMIT_PERCENT:
            verdict.failures.append(f"p99 del callback {p99:.0f} % ≥ {P99_LIMIT_PERCENT} % del bloque.")
        if over:
            bad = [second for second in report.seconds if second.over]
            verdict.failures.append(f"{over} bloques pasaron su plazo (objetivo: cero).")
            verdict.failures.extend("  " + describe(report, second) for second in bad[:8])
            if len(bad) > 8:
                verdict.failures.append(f"  … y {len(bad) - 8} segundos más (ver la tabla por segundo).")
        if blocks and late / blocks > LATE_WARN_RATIO:
            verdict.warnings.append(
                f"{late} arranques de bloque tardíos ({100 * late / blocks:.2f} %), hueco máximo "
                f"{audio.get('max_gap', '-')}: el driver o el sistema no llamó a tiempo.")
    if report.duration < SOAK_SECONDS:
        verdict.warnings.append(
            f"S0-08 pide 30 min; esta sesión dura {report.duration / 60:.1f} min. "
            "Sirve como ensayo, no cierra S0-08.")

    gaps = [(a.time, b.time) for a, b in zip(report.seconds, report.seconds[1:])
            if b.time - a.time > SEC_GAP_WARN_S]
    if gaps:
        listed = ", ".join(f"{start:.0f}–{end:.0f} s" for start, end in gaps[:5])
        verdict.warnings.append(f"El hilo principal estuvo sin medir más de {SEC_GAP_WARN_S:.0f} s: {listed}.")

    draw_max = number(report.summary_video.get("draw_max", "-"))
    if draw_max is not None:
        facts.append(f"Video: {report.summary_video.get('frames')} frames, dibujo máximo {draw_max:.2f} ms.")
        if draw_max > FRAME_BUDGET_MS:
            slow = max(report.seconds, key=lambda second: second.draw_max, default=None)
            where = f" (peor segundo {slow.time:.0f} s en {slow.page})" if slow else ""
            verdict.warnings.append(
                f"Un frame tardó {draw_max:.2f} ms, más que {FRAME_BUDGET_MS:.1f} ms de 60 FPS{where}.")

    memory_check(report, verdict)
    latency_check(report, verdict)
    if log is not None:
        log_check(log, report, verdict)
    return verdict


def describe(report, second):
    page, action = report.context(second.time)
    return (f"{second.time:.0f} s: {second.over} fuera de plazo, máximo {second.max:.0f} %, "
            f"página {page or '?'}, tras «{action or '-'}»")


def memory_check(report, verdict):
    values = [second.rss_kb for second in report.seconds if second.rss_kb]
    if not values:
        return
    peak = report.summary_memory.get("peak_rss_kb", max(values))
    verdict.facts.append(f"Memoria: inicio {values[0] / 1024:.1f} MiB, final {values[-1] / 1024:.1f} MiB, "
                         f"pico {int(peak) / 1024:.1f} MiB.")
    quarter = len(values) // 4
    if quarter >= 5:
        second_quarter = statistics.mean(values[quarter:2 * quarter])
        last_quarter = statistics.mean(values[3 * quarter:])
        if last_quarter > second_quarter * (1 + MEMORY_GROWTH_WARN):
            verdict.warnings.append(
                f"La memoria siguió creciendo: {second_quarter / 1024:.1f} → {last_quarter / 1024:.1f} MiB "
                "entre el segundo y el último cuarto (¿fuga?).")


def latency_check(report, verdict):
    summary = report.latency_summary
    if not report.latencies and not summary:
        verdict.facts.append("Latencia: no medida en esta sesión.")
        return
    values = report.latencies
    # The probe's own figures win, so both tools agree; recompute when missing.
    count = int(summary.get("n", len(values)) or 0)
    p50 = number(summary.get("p50", "-")) if "p50" in summary else percentile(values, 0.50)
    p95 = number(summary.get("p95", "-")) if "p95" in summary else percentile(values, 0.95)
    peak = number(summary.get("max", "-")) if "max" in summary else (max(values) if values else None)
    if count and None not in (p50, p95, peak):
        verdict.facts.append(
            f"Latencia observada (cota superior, sin mando ni DAC): {count} golpes, "
            f"p50 {p50:.2f} ms, p95 {p95:.2f} ms, máximo {peak:.2f} ms.")
    for key in ("dropped", "rejected"):
        if summary.get(key, "0") != "0":
            verdict.warnings.append(f"Sonda de latencia: {key}={summary[key]}.")
    if p95 is not None and p95 > LATENCY_WARN_P95_MS:
        verdict.warnings.append(f"Latencia p95 {p95:.2f} ms supera la guía de {LATENCY_WARN_P95_MS:.0f} ms.")


def log_check(log, report, verdict):
    for label, value in (("Lanzador", log.header), ("Kernel", log.kernel), ("glibc", log.libc),
                         ("CPU", log.cpu), ("RAM", log.memory)):
        if value:
            verdict.facts.append(f"{label}: {value}")
    governors = sorted({governor for _, governor, _, _ in log.governors if governor})
    if governors:
        verdict.facts.append("Gobernador de CPU: " + ", ".join(governors) + ".")
        if report.summary_audio.get("over", "0") != "0" and governors != ["performance"]:
            verdict.warnings.append(
                "Hubo bloques fuera de plazo con escalado de frecuencia activo: repetir con el "
                "gobernador «performance» o con AUDIO_FRAMES más alto.")
    if log.exit_status is not None and log.exit_status != 0:
        verdict.failures.append(f"log.txt: el programa terminó con estado {log.exit_status}.")
    for problem in log.problems[:10]:
        verdict.warnings.append(f"log.txt: {problem}")


def render_text(report, verdict):
    status = {0: "PASA", 1: "FALLA", 2: "INCOMPLETO"}[verdict.status]
    out = [f"Veredicto: {status}"]
    scope = "objetivos de S0-08 cubiertos por la sesión" if verdict.status == 0 else ""
    if scope:
        out[0] += f" ({scope})"
    for title, items in (("Incompleto", verdict.incomplete), ("Fallos", verdict.failures),
                         ("Avisos", verdict.warnings), ("Datos", verdict.facts)):
        if items:
            out.append("")
            out.append(f"{title}:")
            out.extend(f"- {item}" for item in items)
    worst = sorted(report.seconds, key=lambda second: (second.over, second.max), reverse=True)[:5]
    if worst:
        out.append("")
        out.append("Segundos con más carga:")
        for second in worst:
            page, action = report.context(second.time)
            out.append(f"- {second.time:7.1f} s  p99 {second.p99 or 0:.0f} %  máx {second.max or 0:.0f} %  "
                       f"fuera {second.over}  tarde {second.late}  {page}  «{action}»")
    return "\n".join(out) + "\n"


# --- HTML charts ---------------------------------------------------------------

STYLE = """
:root { --surface:#ffffff; --page:#f9f9f9; --ink:#191919; --ink2:#666666; --grid:#e6e6e6;
        --s1:#257de0; --s2:#f47230; --critical:#dc3c3d; --warning:#fbb315; }
@media (prefers-color-scheme: dark) {
  :root { --surface:#191919; --page:#0b0b0b; --ink:#efefef; --ink2:#9c9c9c; --grid:#333333;
          --s1:#338ced; --s2:#e76624; }
}
body { margin:0; padding:24px; background:var(--page); color:var(--ink);
       font:14px/1.45 system-ui, sans-serif; }
h1 { font-size:20px; margin:0 0 4px; } h2 { font-size:15px; margin:0 0 8px; }
.card { background:var(--surface); border-radius:8px; padding:16px; margin:0 0 16px; max-width:1040px; }
.status { font-weight:600; } ul { margin:4px 0 0 18px; padding:0; }
svg text { fill:var(--ink2); font-size:11px; } .legend { color:var(--ink2); font-size:12px; margin:0 0 4px; }
.key { display:inline-block; width:12px; height:3px; border-radius:2px; vertical-align:middle; margin:0 4px 0 12px; }
.hit { fill:transparent; } .hit:hover { fill:var(--grid); fill-opacity:.5; }
table { border-collapse:collapse; font-size:12px; } td, th { padding:2px 8px; text-align:right; }
th { color:var(--ink2); font-weight:500; } td:last-child, th:last-child { text-align:left; }
"""

WIDTH, HEIGHT, LEFT, RIGHT, TOP, BOTTOM = 1000, 150, 48, 12, 10, 22


def nice_step(raw):
    """Smallest 1, 2, 2.5 or 5 times a power of ten that is at least raw."""
    if raw <= 0:
        return 1
    power = 10 ** math.floor(math.log10(raw))
    return next(power * factor for factor in (1, 2, 2.5, 5, 10) if power * factor >= raw)


def chart(report, title, series, unit, limit=None, ceiling=None, markers=None):
    """One panel, one y axis. series: list of (label, css var, getter)."""
    seconds = report.seconds
    if not seconds:
        return ""
    end = max(report.duration, seconds[-1].time, 1.0)
    values = [getter(second) or 0 for _, _, getter in series for second in seconds]
    peak = max(values + [limit or 0])
    if ceiling:
        peak = min(peak, ceiling)
    step = nice_step(peak / 4)
    top = step * 4
    plot_w, plot_h = WIDTH - LEFT - RIGHT, HEIGHT - TOP - BOTTOM

    def x(time):
        return LEFT + plot_w * time / end

    def y(value):
        return TOP + plot_h * (1 - min(value, top) / top)

    parts = [f'<svg viewBox="0 0 {WIDTH} {HEIGHT}" width="100%" role="img" aria-label="{html.escape(title)}">']
    for index in range(5):
        value = step * index
        parts.append(f'<line x1="{LEFT}" x2="{WIDTH - RIGHT}" y1="{y(value):.1f}" y2="{y(value):.1f}" '
                     f'stroke="var(--grid)" stroke-width="1"/>')
        parts.append(f'<text x="{LEFT - 6}" y="{y(value) + 4:.1f}" text-anchor="end">{value:g}{unit}</text>')
    spacing = 60 if end > 240 else 30 if end > 60 else 10
    for tick in range(0, int(end) + 1, spacing):
        parts.append(f'<text x="{x(tick):.1f}" y="{HEIGHT - 6}" text-anchor="middle">{tick // 60}:{tick % 60:02d}</text>')
    if limit is not None:
        parts.append(f'<line x1="{LEFT}" x2="{WIDTH - RIGHT}" y1="{y(limit):.1f}" y2="{y(limit):.1f}" '
                     f'stroke="var(--critical)" stroke-width="1" stroke-dasharray="4 3"/>')
        parts.append(f'<text x="{WIDTH - RIGHT}" y="{y(limit) - 4:.1f}" text-anchor="end">límite {limit:.3g}{unit}</text>')
    for _, color, getter in series:
        points = " ".join(f"{x(second.time):.1f},{y(getter(second) or 0):.1f}" for second in seconds)
        parts.append(f'<polyline points="{points}" fill="none" stroke="var({color})" stroke-width="2" '
                     'stroke-linejoin="round"/>')
    for second in markers or []:
        cx, cy = x(second.time), y(series[-1][2](second) or 0)
        parts.append(f'<circle cx="{cx:.1f}" cy="{cy:.1f}" r="5" fill="var(--critical)" '
                     'stroke="var(--surface)" stroke-width="2"/>')
    # Hover layer: one hit band per second with every value of that second.
    band = max(plot_w / len(seconds), 2)
    for second in seconds:
        page, action = report.context(second.time)
        tip = (f"{second.time:.0f} s · {page}\n"
               + "\n".join(f"{label}: {getter(second) if getter(second) is not None else '-'}{unit}"
                           for label, _, getter in series)
               + (f"\nfuera de plazo: {second.over}" if second.over else "")
               + f"\n{action}")
        parts.append(f'<rect class="hit" x="{x(second.time) - band / 2:.1f}" y="{TOP}" width="{band:.1f}" '
                     f'height="{plot_h}"><title>{html.escape(tip)}</title></rect>')
    parts.append("</svg>")
    legend = "".join(f'<span class="key" style="background:var({color})"></span>{html.escape(label)}'
                     for label, color, _ in series) if len(series) > 1 else ""
    return (f'<div class="card"><h2>{html.escape(title)}</h2>'
            + (f'<div class="legend">{legend}</div>' if legend else "") + "".join(parts) + "</div>")


def render_html(report, verdict, source):
    status = {0: "PASA", 1: "FALLA", 2: "INCOMPLETO"}[verdict.status]
    color = {0: "var(--s1)", 1: "var(--critical)", 2: "var(--warning)"}[verdict.status]
    lists = []
    for title, items in (("Incompleto", verdict.incomplete), ("Fallos", verdict.failures),
                         ("Avisos", verdict.warnings), ("Datos", verdict.facts)):
        if items:
            lists.append(f"<h2>{title}</h2><ul>" + "".join(f"<li>{html.escape(item)}</li>" for item in items)
                         + "</ul>")
    overruns = [second for second in report.seconds if second.over]
    rows = "".join(
        f"<tr><td>{second.time:.1f}</td><td>{second.blocks}</td><td>{second.p99}</td><td>{second.max}</td>"
        f"<td>{second.over}</td><td>{second.late}</td><td>{second.draw_max:.2f}</td>"
        f"<td>{second.rss_kb}</td><td>{html.escape(second.page)}</td></tr>" for second in report.seconds)
    body = [
        f'<div class="card"><h1>Análisis del ensayo</h1><div class="legend">{html.escape(source)}</div>'
        f'<p class="status" style="color:{color}">Veredicto: {status}</p>{"".join(lists)}</div>',
        chart(report, "Carga del callback por segundo (% del plazo del bloque)",
              [("p99", "--s1", lambda s: s.p99), ("máximo", "--s2", lambda s: s.max)],
              "%", limit=P99_LIMIT_PERCENT, ceiling=210, markers=overruns),
        chart(report, "Arranques de bloque tardíos por segundo", [("tarde", "--s1", lambda s: s.late)], ""),
        chart(report, "Coste de dibujo del frame más lento por segundo (ms)",
              [("dibujo máx.", "--s1", lambda s: s.draw_max)], " ms", limit=round(FRAME_BUDGET_MS, 1)),
        chart(report, "Memoria residente (MiB)",
              [("RSS", "--s1", lambda s: round(s.rss_kb / 1024, 1) if s.rss_kb else None)], " MiB"),
        '<div class="card"><details><summary>Tabla por segundo</summary><table><tr><th>s</th><th>bloques</th>'
        '<th>p99 %</th><th>máx %</th><th>fuera</th><th>tarde</th><th>dibujo ms</th><th>rss KiB</th>'
        f'<th>página</th></tr>{rows}</table></details></div>',
    ]
    return ("<!DOCTYPE html><html lang=\"es\"><head><meta charset=\"utf-8\">"
            "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
            f"<title>Pocket Lo-Fi · análisis del ensayo</title><style>{STYLE}</style></head><body>"
            + "".join(body) + "</body></html>\n")


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("report", type=Path, help="informe.txt or the run folder that holds it")
    parser.add_argument("--log", type=Path, help="launcher log.txt (default: next to the report)")
    parser.add_argument("--html", type=Path, help="write per-second charts to this HTML file")
    args = parser.parse_args(argv)

    path = args.report / "informe.txt" if args.report.is_dir() else args.report
    try:
        text = path.read_text(encoding="utf-8", errors="replace")
    except OSError as error:
        print(f"No se puede leer {path}: {error}", file=sys.stderr)
        return 2
    report = parse_report(text)
    log_path = args.log or path.with_name("log.txt")
    log = None
    if log_path.is_file():
        log = parse_log(log_path.read_text(encoding="utf-8", errors="replace"))
    verdict = judge(report, log)
    sys.stdout.write(render_text(report, verdict))
    if args.html:
        args.html.write_text(render_html(report, verdict, str(path.name)), encoding="utf-8")
        print(f"\nGráficas: {args.html}")
    return verdict.status


if __name__ == "__main__":
    sys.exit(main())
