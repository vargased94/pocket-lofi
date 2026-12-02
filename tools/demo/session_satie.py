"""Gamepad-only session: lo-fi flip of Satie's Gymnopedie No. 1 (public domain).

Digs (PCM24, ADR-036): satie-intro.wav on B01 and satie-melody.wav on B11.
Chops (PITCH -3, profile VINTAGE): B02 Gmaj7 bar, B03 Dmaj7 bar (TAG 1), B04 two-bar
melody phrase, B05-B10 single melody notes F#, A, G, F#, C#, B (TAG 2).
KEYS PENTA: the B note on C01-C16 (TAG 3). MODE HITS: the melody dig auto-chopped
from bank D01 (TAG 4) (ADR-038/039).
Drums A01-A05 (synthesized): kick, snare, hat, open hat, rim.
FLATTEN bakes B04 (pitch and VINTAGE) into FLAT-001.wav.
PTN01 main, PTN02 flip (melody notes re-sequenced) plus a KEYS melody played live
and captured with RECALL (ADR-036), PTN03 intro.
Master FX lo-fi chain, per-channel EQ in MIX, chops on bus A ducked 50 % by the
kick (SIDECHAIN A01, 250 ms, ADR-039). SONG 03-01-02-01 with DJFX HALF TIME on the
last bar of PTN02, a ROLL 1/16 hat fill and TAPE STOP at the end (ADR-037/038).
SKIP-BACK takes the last 30 s into A06; SYSTEM shows AUDIO LOAD and MEMORY.
Saved as SATIE. Ends with a latency block: 40 pad hits on Perform (--latency-probe).
Samples: tools/demo/fetch_satie.sh and tools/demo/prep_satie.sh.

Modes: (none) rehearsal without pauses; "live" with listening pauses and a second
SONG pass (about 11 min); "console" for the automatic run on the console: short
pauses, one SONG pass (about 8 min). See docs/user-guide/BEAT_DEMOS.md.
Usage: python3 -I tools/demo/session_satie.py [live|console] > session.txt
"""
import sys

mode = sys.argv[1] if len(sys.argv) > 1 else "rehearsal"
if mode not in ("rehearsal", "live", "console"):
    sys.exit("mode must be live or console")
live = mode != "rehearsal"
console = mode == "console"


def listen(live_ms, console_ms, rehearsal_ms):
    """Pause to hear something: the length depends on the mode."""
    return console_ms if console else live_ms if live else rehearsal_ms
out = []
FAST = 45
# Driver time of each step (tests/e2e/window_driver.cpp): btn = press + 60 ms,
# sel = 40 + 80 + 40 + 60 ms, down/up = 60 ms. Used to place moves on the SONG grid.
clock = 0


def btn(name, n=1, ms=FAST):
    global clock
    for _ in range(n):
        out.append(f"btn {name} {ms}")
        clock += ms + 60


def sel(name):
    global clock
    out.append(f"sel {name}")
    clock += 220


def hold(name, down):
    global clock
    out.append(f"{'down' if down else 'up'} {name}")
    clock += 60


def wait(ms):
    global clock
    out.append(f"gwait {ms}")
    clock += ms


def at(start, ms):
    """Wait until ms after start (a clock value taken when the transport started)."""
    if clock - start < ms:
        wait(ms - (clock - start))


def show(ms):
    if live:
        wait(ms)


def shot():
    out.append("tap F12")
    out.append("gwait 150")


def note(text):
    out.append(f"# {text}")


pbank = 0  # Perform bank (A = 0); SEQ shows the rows of this bank too


def perform_bank(target):
    """On Perform: Select+Left/Right to the target bank."""
    global pbank
    while pbank != target:
        sel("right" if target > pbank else "left")
        pbank += 1 if target > pbank else -1
    wait(200)


# ---------------------------------------------------------------- drums A01-A05
note("Load the five drum sounds into A01-A05 from SELECT WAV")
selected = 0
for pad in range(5):
    group, column = divmod(pad, 4)
    g0, c0 = divmod(selected, 4)
    if group != g0:
        btn("down", group - g0, 80)
    if column != c0:
        btn("right" if column > c0 else "left", abs(column - c0), 80)
    selected = pad
    sel("l2")
    wait(600)
    btn("up", 8)
    btn("down", pad)
    btn("a", 1, 80)
    wait(700)

# ---------------------------------------------------------------- digs on B01 and B11
note("Dig 1: satie-intro.wav onto B01")
btn("up", 1, 80)          # A05 -> A01 (group 0)
perform_bank(1)           # bank B, selection B01


def load_selected(index):
    sel("l2")
    wait(800)
    btn("up", 8)
    btn("down", index)
    btn("a", 1, 80)
    wait(2500)


load_selected(5)
note("Dig 2: satie-melody.wav onto B11")
btn("down", 2, 80)        # B01 -> B09
btn("right", 2, 80)       # B11
load_selected(6)
btn("up", 2, 80)          # B11 -> B03
btn("left", 2, 80)        # B01


def open_chop(listen_ms, tag):
    """CHOP on the selected pad: pitch -3, VINTAGE, TAG, listen, STEP 100 ms.

    Parameters from PITCH: REV LOOP GATE CHOKE PRF SL ZOOM MODE KEYS TAG, then STEP
    (ADR-038 added MODE, KEYS and TAG after ZOOM).
    """
    sel("x")
    wait(500)
    btn("l2", 3, 80)      # PITCH -3
    wait(200)
    btn("a", 1, 80)       # preview the whole dig
    wait(listen(listen_ms, 4000, 1500))
    btn("b", 1, 80)
    btn("down", 5, 80)    # PRF
    btn("r2", 1, 80)      # VINTAGE
    btn("down", 5, 80)    # SL, ZOOM, MODE, KEYS, TAG
    btn("r2", tag, 80)    # colour of the pads this dig fills
    btn("down", 1, 80)    # STEP
    btn("r2", 1, 80)      # STEP 100 ms


class Cursor:
    ms = 0
    step = 100

    def to(self, target):
        d = target - self.ms
        coarse = int(d / 100)
        rest = d - coarse * 100
        if coarse:
            if self.step != 100:
                btn("r2")
                self.step = 100
            btn("right" if coarse > 0 else "left", abs(coarse))
        if rest:
            if self.step != 10:
                btn("l2")
                self.step = 10
            btn("right" if rest > 0 else "left", abs(rest) // 10)
        self.ms = target


def chop_all(source, chops):
    """chops: (start ms, end ms, label, target pad number in bank B)."""
    c = Cursor()
    for start, end, label, target in chops:
        note(f"Chop {label} -> B{target:02d}")
        c.to(start)
        btn("l1", 1, 80)  # START
        c.to(end)
        btn("r1", 1, 80)  # END
        btn("a", 1, 80)   # preview the chop
        heard = int((end - start) * 1.19) + 200
        wait(listen(heard, min(heard, 1500), 300))
        btn("b", 1, 80)
        btn("y", 1, 80)   # assign: target = source + 1
        move = target - (source + 1)
        if move:
            btn("right" if move > 0 else "left", abs(move), 80)
        btn("a", 1, 80)
        wait(700)
    return c


note("CHOP B01 (intro): the two chords, TAG 1")
open_chop(12000, 1)
chop_all(1, [(30, 2420, "Gmaj7", 2), (2420, 4950, "Dmaj7", 3)])
shot()
note("CHOP B11 (melody): the phrase and six notes, TAG 2")
sel("y")
wait(300)
btn("down", 2, 80)        # B01 -> B09
btn("right", 2, 80)       # B11
open_chop(6500, 2)
c = chop_all(11, [
    (10, 4960, "melody phrase", 4),
    (10, 690, "F#", 5),
    (690, 1390, "A", 6),
    (1390, 2170, "G", 7),
    (2170, 2850, "F#", 8),
    (2850, 3520, "C#", 9),
    (3520, 4220, "B", 10),
])
shot()

note("KEYS PENTA: the B note (still the region) on C01-C16, TAG 3")
btn("up", 1, 80)          # TAG
btn("r2", 1, 80)          # TAG 3
btn("up", 1, 80)          # KEYS
btn("r2", 5, 80)          # OFF CHROM MAJOR MINOR DORIAN PENTA
btn("y", 1, 80)           # assign: target B12
btn("right", 5, 80)       # C01 (16 pads, pitch -15 to +21)
btn("a", 1, 80)
wait(900)
shot()

note("MODE HITS: the whole melody dig auto-chopped from D01, TAG 4")
btn("r2", 1, 80)          # KEYS OFF
btn("up", 1, 80)          # MODE
btn("r2", 4, 80)          # EQUAL 1/4 1/8 1/16 HITS
btn("down", 2, 80)        # TAG
btn("r2", 1, 80)          # TAG 4
btn("down", 1, 80)        # STEP
c.to(10)
btn("l1", 1, 80)          # START
c.to(4960)
btn("r1", 1, 80)          # END: the attacks are detected again
wait(500)
btn("a", 1, 80)           # preview the region
wait(listen(6500, 3000, 600))
btn("b", 1, 80)
btn("y", 1, 80)           # assign: target B12
btn("down", 1, 80)        # C12
btn("right", 5, 80)       # D01
btn("a", 1, 80)
wait(1200)
shot()

# ---------------------------------------------------------------- jam
note("Jam on the chops in Perform")
sel("y")
wait(300)
for shoulder, presses in (("l1", "x b x b"), ("l2", "y x b a"), ("r1", "y x")):
    btn(shoulder, 1, 80)
    for b in presses.split():
        btn(b, 1, 80)
        wait(listen(1400 if shoulder == "l1" else 650, 450, 250))
wait(600)
note("Jam: the KEYS run on bank C, then the HITS slices on bank D")
perform_bank(2)
for shoulder, presses in (("l2", "x b a"), ("r1", "y x b a"), ("l2", "a b")):
    btn(shoulder, 1, 80)
    for b in presses.split():
        btn(b, 1, 80)
        wait(listen(550, 400, 200))
perform_bank(3)
for shoulder, presses in (("l1", "y x b a"), ("l2", "y x b a")):
    btn(shoulder, 1, 80)
    for b in presses.split():
        btn(b, 1, 80)
        wait(listen(800, 450, 250))
wait(600)

# ---------------------------------------------------------------- flatten B04
note("FLATTEN B04: the phrase with PITCH -3 and VINTAGE baked into FLAT-001.wav")
perform_bank(1)
btn("l1", 1, 80)          # group 1: selection B01
btn("right", 3, 80)       # B04, without playing it
sel("b")                  # FILE is reached from another page (from Perform it is
sel("l2")                 # the WAV picker), then Select+Right is F1 RECORD
wait(300)
sel("right")
wait(400)
shot()
btn("y", 1, 80)           # FLATTEN: the worker renders it and Perform opens
wait(2500)
shot()
btn("a", 1, 80)           # B04, now the flattened WAV
wait(listen(6500, 3000, 800))


# ---------------------------------------------------------------- SEQ helpers
class Seq:
    row = step = bar = 0

    def go(self, row, bar, step):
        if bar != self.bar:
            btn("r1" if bar > self.bar else "l1", abs(bar - self.bar))
            self.bar = bar
        if row != self.row:
            btn("down" if row > self.row else "up", abs(row - self.row))
            self.row = row
        right = (step - self.step) % 16
        if right:
            if right <= 8:
                btn("right", right)
            else:
                btn("left", 16 - right)
            self.step = step

    def hit(self, row, bar, step, velocity=100, nudge=0):
        self.go(row, bar, step)
        btn("a")
        delta = (velocity - 100) // 5
        if delta:
            btn("r2" if delta > 0 else "l2", abs(delta))
        if nudge:
            btn("x", 5)
            btn("right" if nudge > 0 else "left", abs(nudge) // 5)
            btn("up" if nudge > 0 else "down", abs(nudge) % 5)
            btn("b")

    def remove(self, row, bar, step):
        self.go(row, bar, step)
        btn("b")


def fields(bpm, swing, bars):
    btn("x")
    btn("left" if bpm < 85 else "right", abs(85 - bpm))
    btn("x")
    btn("right", swing - 50)
    btn("x")
    btn("x")
    btn("right", bars - 1)
    btn("b")


def ptn(delta):
    btn("x", 6)
    btn("right" if delta > 0 else "left", abs(delta))
    btn("b")


def copy_to(offset):
    """COPY the edited pattern to pattern + offset (target must be empty)."""
    btn("x", 7)
    btn("a")
    if offset > 1:
        btn("right", offset - 1)
    btn("a")
    btn("b")


def bank(target):
    """SEQ rows follow the Perform bank: switch it there and come back."""
    sel("y")
    wait(200)
    perform_bank(target)
    sel("b")
    wait(300)


KICK, SNARE, HAT, OHAT, RIM = range(5)          # bank A rows
G, D, PHRASE, FS, A, GN, FS2, CS, B = range(1, 10)  # bank B rows (B02-B10)
s = Seq()

# ---------------------------------------------------------------- PTN01
note("SEQ PTN01 main: 82 BPM, swing 56, four bars; chops on bank B")
sel("b")
wait(400)
fields(82, 56, 4)
s.hit(G, 0, 0)
s.hit(D, 1, 0)
s.hit(PHRASE, 2, 0, 95)
show(500)
note("Drums on bank A")
bank(0)
for bar in range(4):
    kicks = ((0, 110), (7, 85), (10, 100)) if bar < 3 else ((0, 110), (10, 100), (13, 80))
    for step, vel in kicks:
        s.hit(KICK, bar, step, vel)
show(300)
for bar in range(4):
    s.hit(SNARE, bar, 4, 100, nudge=6)
    s.hit(SNARE, bar, 12, 100, nudge=6)
s.hit(SNARE, 1, 15, 25)
s.hit(SNARE, 3, 14, 35)
s.hit(SNARE, 3, 15, 30)
show(300)
for bar in range(4):
    for step in range(0, 16, 2):
        if bar == 3 and step == 14:
            continue
        s.hit(HAT, bar, step, 70 if step % 4 == 0 else 40)
    if bar in (1, 3):
        s.hit(HAT, bar, 7, 30)
s.hit(OHAT, 3, 14, 60)
s.hit(RIM, 0, 11, 45)
s.hit(RIM, 2, 11, 45)
s.go(0, 0, 0)

note("Listen to PTN01 dry")
btn("start", 1, 80)
wait(listen(23500, 12000, 6000))
btn("start", 1, 80)
wait(500)

# ---------------------------------------------------------------- PTN02 flip
note("COPY PTN01 to PTN02, then flip the melody notes")
copy_to(1)
ptn(1)
bank(1)
s.remove(PHRASE, 2, 0)
s.hit(G, 2, 0)
s.hit(D, 3, 0)
FLIP = {
    0: ((A, 6, 85), (FS, 10, 80)),
    1: ((GN, 4, 85), (FS2, 8, 80), (CS, 12, 80)),
    2: ((A, 6, 85), (FS, 10, 80), (B, 14, 75)),
    3: ((CS, 4, 85), (B, 8, 80), (CS, 12, 75)),
}
for bar, hits in FLIP.items():
    for row, step, vel in hits:
        s.hit(row, bar, step, vel)
s.go(G, 0, 0)
shot()
note("Listen to PTN02")
btn("start", 1, 80)
wait(listen(12000, 6000, 4000))
btn("start", 1, 80)
wait(500)

# ---------------------------------------------------------------- RECALL into PTN02
BEAT = 60000 / 82
STEP = BEAT / 4
BAR = 4 * BEAT
# (bar, step, pad in bank C). KEYS PENTA after PITCH -3: C06 G#, C07 B, C08 C#,
# C09 D#, C10 F#, C11 G#, C12 B: B major pentatonic over Emaj7 / Bmaj7. Eighth notes
# only (swing moves the odd sixteenths), between the steps of the flip.
MELODY = [(0, 2, 9), (0, 8, 8), (0, 14, 6), (1, 2, 7), (1, 6, 8), (1, 10, 5),
          (2, 2, 10), (2, 8, 9), (2, 12, 8), (3, 2, 7), (3, 6, 6), (3, 14, 11)]
note("RECALL: a KEYS melody played on bank C over PTN02 with REC off")
sel("y")
wait(300)
perform_bank(2)
btn("start", 1, 80)
t0 = clock - 60            # the transport starts when Start is released
group = None
for bar, step, pad in MELODY:
    if pad // 4 != group:
        group = pad // 4
        btn(("l1", "l2", "r1", "r2")[group], 1, 80)
    at(t0, round(bar * BAR + step * STEP))
    btn(("y", "x", "b", "a")[pad % 4], 1, 120)
at(t0, 11900)              # one pass is 11.7 s: the last pass holds every note
btn("start", 1, 80)
wait(300)
note("SEQ: RECALL (nine X steps) puts the last pass into PTN02, quantized")
perform_bank(1)
sel("b")
wait(400)
btn("x", 9)
btn("a")
wait(400)
shot()
btn("b")
note("Listen to PTN02 with the recalled melody")
btn("start", 1, 80)
wait(listen(12000, 6000, 4000))
btn("start", 1, 80)
wait(500)

# ---------------------------------------------------------------- PTN03 intro
note("COPY PTN01 to PTN03: intro without kick, snare and rim in bars 1-2")
ptn(-1)
copy_to(2)
ptn(2)
bank(0)
for bar in (0, 1):
    for step in (0, 7, 10):
        s.remove(KICK, bar, step)
    s.remove(SNARE, bar, 4)
    s.remove(SNARE, bar, 12)
s.remove(SNARE, 1, 15)
s.remove(RIM, 0, 11)
s.go(0, 0, 0)
ptn(-2)                    # back to PTN01 for the mix

# ---------------------------------------------------------------- FX + MIX while PTN01 plays
note("PTN01 plays while the lo-fi chain and EQ go in")
btn("start", 1, 80)
wait(1500)
sel("a")
wait(500)
fx_row = 0
FX = [  # (row, right presses, r2 presses); negative = left / l2
    (5, 5, 1),     # VERB 15
    (7, 5, 3),     # VINYL 35
    (8, 5, 2),     # CRACKLE 25
    (9, 0, 3),     # TAPE 30
    (10, 0, 1),    # HISS 10
    (11, 5, 2),    # WOW 25
    (12, -4, 0),   # BITS 12
    (13, 1, 0),    # RATE /2
    (14, -3, -1),  # CUTOFF 87 (~8 kHz low-pass)
    (18, -3, 0),   # ISO HI -3 dB
    (19, 4, 0),    # GAIN +4 dB into the limiter
]
for row, fine, coarse in FX:
    btn("down", row - fx_row, 80)
    fx_row = row
    if coarse:
        btn("r2" if coarse > 0 else "l2", abs(coarse), 80)
    if fine:
        btn("right" if fine > 0 else "left", abs(fine), 80)
    if not console:
        show(900)
shot()

note("MIX: per-channel EQ (low cut), level and pan")
sel("l1")
wait(500)
CUT_HZ = [0, 30, 40, 60, 80, 100, 120, 150, 200, 250, 300, 400, 500, 600, 800]


class Mix:
    bank = 0   # 0 = A
    row = 0
    field = 0  # VOL, PAN, CUT, BUS

    def go(self, bank, row, field):
        if bank != self.bank:
            btn("r1", bank - self.bank, 80)
            self.bank = bank
        if row != self.row:
            d = (row - self.row) % 16
            if d <= 8:
                btn("down", d, 80)
            else:
                btn("up", 16 - d, 80)
            self.row = row
        if field != self.field:
            btn("y", (field - self.field) % 4, 80)
            self.field = field

    def set(self, bank, row, field, fine=0, coarse=0):
        self.go(bank, row, field)
        if coarse:
            btn("r2" if coarse > 0 else "l2", abs(coarse), 80)
        if fine:
            btn("right" if fine > 0 else "left", abs(fine), 80)
        if not console:
            show(250)


VOL, PAN, CUT = range(3)
m = Mix()
# bank A drums
m.set(0, SNARE, VOL, -1)
m.set(0, HAT, VOL, -4)
m.set(0, OHAT, VOL, -5)
m.set(0, RIM, VOL, -3)
m.set(0, HAT, PAN, 3)            # R15
m.set(0, OHAT, PAN, 3)           # R15
m.set(0, RIM, PAN, -4)           # L20
m.set(0, SNARE, CUT, 6)          # 120 Hz
m.set(0, HAT, CUT, 1, 3)         # 300 Hz
m.set(0, OHAT, CUT, 1, 3)        # 300 Hz
m.set(0, RIM, CUT, 2, 2)         # 200 Hz
# bank B chops
for row in range(G, B + 1):
    m.set(1, row, CUT, 1, 1)     # 80 Hz: room for the kick
m.set(1, PHRASE, VOL, -1)
for row in range(FS, B + 1):
    m.set(1, row, VOL, -2)
for i, row in enumerate(range(FS, B + 1)):
    m.set(1, row, PAN, -2 if i % 2 == 0 else 2)   # L10 / R10
BUS = 3
for row in range(G, B + 1):
    m.set(1, row, BUS, 1)        # bus A: ducked by the kick below
# bank C keys played in PTN02 (C06-C12)
for row in range(5, 12):
    m.set(2, row, CUT, 1, 1)     # 80 Hz
    m.set(2, row, VOL, -4)
    m.set(2, row, BUS, 1)
shot()

note("MIX buses: bus A DUCK 50 %, SIDECHAIN key A01 (kick), release 250 ms")
btn("r1", 2, 80)                 # bank C -> D -> buses view (the row stays, at most 3)
bus_row = min(m.row, 3)
btn("up", bus_row, 80)           # bus A
btn("y", 3, 80)                  # VOL, FILTER, DRIVE, DUCK
btn("right", 5, 80)              # DUCK 50
btn("up", 1, 80)                 # SIDECHAIN (Up from bus A wraps to it)
btn("right", 1, 80)              # KEY OFF -> A01
btn("y", 1, 80)                  # REL
btn("right", 1, 80)              # 200 -> 250 ms
shot()
wait(listen(6000, 3000, 3000))
btn("start", 1, 80)
wait(600)

# ---------------------------------------------------------------- SONG
note("DJFX HALF TIME ready on FX; ROLL 1/16 armed on Perform")
sel("a")
wait(300)
btn("up", 19, 60)                # GAIN -> DJFX
btn("right", 7, 80)              # OFF ... TAPE STOP, HALF TIME
sel("y")
wait(300)
perform_bank(0)
sel("down")
sel("down")                      # ROLL OFF -> 1/8 -> 1/16
wait(300)
note("SONG: PTN03, PTN01, PTN02, PTN01")
sel("b")
wait(300)
btn("x", 6)
btn("y")
wait(300)
btn("a"); btn("right", 2)          # [03]
btn("a"); btn("left", 2)           # [03, 01]
btn("a"); btn("right")             # [03, 01, 02]
btn("a"); btn("left")              # [03, 01, 02, 01]
wait(300)
shot()
PASS = 4 * BAR                     # 11.7 s: PTN03 0, PTN01 1, PTN02 2, PTN01 3
btn("start", 1, 80)
t0 = clock - 60
sel("a")
note("HALF TIME over the last bar of PTN02")
at(t0, round(3 * PASS - BAR))
btn("x", 1, round(BAR) - 40)
note("ROLL 1/16 on the hat (A03) for the last two beats of bar 2 in the last PTN01")
sel("y")
btn("l1", 1, 80)                   # first group: A01-A04
at(t0, round(3 * PASS + BAR + 2 * BEAT))
btn("b", 1, round(2 * BEAT))
note("TAPE STOP on the last beat, Start stops, a held Start is the panic")
sel("a")
btn("left", 1, 80)                 # HALF TIME -> TAPE STOP
at(t0, round(4 * PASS - BEAT))
hold("x", True)
at(t0, round(4 * PASS - BEAT / 2))
btn("start", 1, 60)                # stop before the chain wraps to PTN03
btn("start", 1, 800)               # panic: the ringing chops stop under the tape stop
hold("x", False)
wait(800)

# ---------------------------------------------------------------- skip-back
note("ROLL OFF, then SKIP-BACK: the last 30 s of the master onto A06")
sel("y")
wait(300)
sel("down")
sel("down")                        # 1/16 -> 1/32 -> OFF
perform_bank(0)
btn("l2", 1, 80)                   # group 2: selection A05
btn("right", 1, 80)                # A06, without playing it
sel("up")                          # SKIP-BACK
wait(3000)
shot()
btn("x", 1, 80)                    # play A06
wait(listen(14000, 6000, 2500))
btn("start", 1, 800)               # panic
wait(500)

# ---------------------------------------------------------------- SYSTEM
note("SETTINGS F1 SYSTEM: AUDIO LOAD and MEMORY")
sel("r2")
wait(300)
sel("right")
wait(2200)
shot()

# ---------------------------------------------------------------- save
note("Projects: save as SATIE")
sel("r1")
wait(500)
btn("y", 1, 80)
wait(300)
cur = (0, 0)
for ch in "SATIE":
    target = divmod(ord(ch) - ord("A"), 8)
    dr, dc = target[0] - cur[0], target[1] - cur[1]
    if dr:
        btn("down" if dr > 0 else "up", abs(dr))
    if dc:
        btn("right" if dc > 0 else "left", abs(dc))
    btn("a")
    cur = target
btn("start", 1, 80)
wait(300)
btn("x", 1, 80)
wait(1500)
shot()

# ---------------------------------------------------------------- latency block
note("Latency block: 40 pad hits on Perform, bank A drums")
sel("y")
wait(500)
btn("l1", 1, 80)          # group 1: A01-A04
wait(300)
for i in range(40):
    btn(("y", "x", "b", "a")[i % 4], 1, 60)
    wait(240)
wait(1500)
if live and not console:
    note("One more time from SONG")
    sel("b")
    wait(300)
    btn("b")
    btn("x", 6)
    btn("y")
    btn("start", 1, 80)
    wait(48000)
    btn("start", 1, 80)
    wait(1500)
out.append("quit")
print("\n".join(out))
