"""Gamepad-only session: lo-fi jazz beat in A minor, 78 BPM, swing 59.

Pads (bank A): 0 kick, 1 snare, 2 hat, 3 open hat, 4 rim, 5 Am9, 6 Dm9, 7 G13,
8 Cmaj9, 9 bass A, 10 bass D, 11 bass G, 12 bass C, 13 bass E, 14 vinyl.
PTN01 main groove (4 bars), PTN02 intro, PTN03 break (copy of PTN01 without
kick and bass in bars 1-2). SONG: PTN02, PTN01, PTN03, PTN01. Saved as JAZZ.
Prints a pocket-lofi-e2e script; "live" adds pauses and replays.
Usage: python3 -I tools/demo/session_jazz.py [live] > session.txt
"""
import sys

live = len(sys.argv) > 1
out = []
FAST = 45  # press length for long edit runs


def btn(name, n=1, ms=FAST):
    for _ in range(n):
        out.append(f"btn {name} {ms}")


def sel(name):
    out.append(f"sel {name}")


def wait(ms):
    out.append(f"gwait {ms}")


def show(ms):
    if live:
        wait(ms)


def note(text):
    out.append(f"# {text}")


KICK, SNARE, HAT, OHAT, RIM, AM9, DM9, G13, CMAJ9, BA, BD, BG, BC, BE, VINYL = range(15)


class Seq:
    """Mirror of the SEQ cursor (row, step, bar) to emit the shortest moves."""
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
            btn("x", 5)                      # BPM, SWING, Q, BARS, NUDGE
            btn("right" if nudge > 0 else "left", abs(nudge) // 5)
            btn("up" if nudge > 0 else "down", abs(nudge) % 5)
            btn("b")

    def remove(self, row, bar, step):
        self.go(row, bar, step)
        btn("b")


def fields(bpm, swing, bars):
    """From the grid: set BPM, swing and bars of the pattern being edited."""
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


# ---------------------------------------------------------------- pads
note("Load the 15 sounds into A01-A15 from SELECT WAV")
selected = 0
for pad in range(15):
    group, column = divmod(pad, 4)
    g0, c0 = divmod(selected, 4)
    if group != g0:
        btn("down", group - g0, 80)
        c0 = column if False else c0
        # moving down keeps the column; then fix it
    if column != c0:
        btn("right" if column > c0 else "left", abs(column - c0), 80)
    selected = pad
    sel("l2")
    wait(450)
    btn("up", 16)
    btn("down", pad)
    btn("a", 1, 80)
    wait(500)

note("Jam on the pads: drums, chords and bass")
for shoulder, presses in (("l1", "y x b a y x"), ("l2", "x b a"), ("r1", "y x b a")):
    btn(shoulder, 1, 80)
    for b in presses.split():
        btn(b, 1, 80)
        wait(520 if live else 250)
wait(400)

# ---------------------------------------------------------------- PTN01
note("SEQ, PTN01 main groove: 78 BPM, swing 59, four bars")
sel("b")
wait(400)
fields(78, 59, 4)
s = Seq()
hats = {0: 75, 3: 50, 6: 45, 8: 70, 11: 55, 14: 45}  # DR-010 with accents
for bar in range(4):
    for step, vel in ((0, 110), (7, 90), (10, 100)) if bar < 3 else ((0, 110), (10, 100), (13, 80)):
        s.hit(KICK, bar, step, vel)
show(300)
for bar in range(4):
    s.hit(SNARE, bar, 4, 105, nudge=7)      # lazy backbeat
    s.hit(SNARE, bar, 12, 100, nudge=7)
    if bar in (0, 2):
        s.hit(SNARE, bar, 15, 30)            # ghost
    if bar == 3:
        s.hit(SNARE, bar, 14, 35)
        s.hit(SNARE, bar, 15, 25)
show(300)
for bar in range(4):
    for step, vel in hats.items():
        if bar == 3 and step == 14:
            continue
        s.hit(HAT, bar, step, vel)
s.hit(OHAT, 3, 14, 65)
s.hit(RIM, 1, 10, 60)
s.hit(RIM, 3, 6, 55)
show(300)
for bar, chord in enumerate((AM9, DM9, G13, CMAJ9)):
    s.hit(chord, bar, 0, 95)
show(300)
for bar, (root, fifth, at) in enumerate(((BA, BE, 10), (BD, BA, 10), (BG, BD, 10), (BC, BE, 10))):
    s.hit(root, bar, 0, 100)
    s.hit(fifth, bar, at, 80)
for bar in range(4):
    s.hit(VINYL, bar, 0, 100)
s.go(0, 0, 0)

note("Listen to PTN01")
btn("start", 1, 80)
wait(13000 if live else 6500)
btn("start", 1, 80)
wait(500)

# ---------------------------------------------------------------- PTN03
note("COPY PTN01 to PTN03, then a break without kick and bass in bars 1-2")
btn("x", 7)
btn("a")          # destination PTN02
btn("right")      # PTN03
btn("a")
btn("b")
ptn(2)
for bar in (0, 1):
    for step in ((0, 7, 10)):
        s.remove(KICK, bar, step)
s.remove(BA, 0, 0)
s.remove(BE, 0, 10)
s.remove(BD, 1, 0)
s.remove(BA, 1, 10)

# ---------------------------------------------------------------- PTN02
note("PTN02 intro: chords, vinyl, soft hats; bass enters in bar 3")
ptn(-1)
fields(78, 59, 4)
for bar, chord in enumerate((AM9, DM9, G13, CMAJ9)):
    s.hit(chord, bar, 0, 90)
    s.hit(VINYL, bar, 0, 100)
    s.hit(HAT, bar, 0, 45)
    s.hit(HAT, bar, 8, 40)
s.hit(BG, 2, 0, 90)
s.hit(BC, 3, 0, 90)
s.hit(SNARE, 3, 12, 75, nudge=7)
s.hit(SNARE, 3, 14, 35)
s.hit(SNARE, 3, 15, 30)
s.go(0, 0, 0)

# ---------------------------------------------------------------- SONG
note("SONG: PTN02, PTN01, PTN03, PTN01")
btn("x", 6)
btn("y")          # SONG from the PTN field
wait(300)
btn("a"); btn("right")             # [02]
btn("a"); btn("left")              # [02, 01]
btn("a"); btn("right", 2)          # [02, 01, 03]
btn("a"); btn("left", 2)           # [02, 01, 03, 01]
wait(300)
btn("start", 1, 80)
wait(52000 if live else 26000)
btn("start", 1, 80)
wait(600)

# ---------------------------------------------------------------- save
note("Projects: save as JAZZ")
sel("r1")
wait(500)
btn("y", 1, 80)
wait(300)
btn("down"); btn("right"); btn("a")      # J
btn("up"); btn("left"); btn("a")         # A
btn("down", 3); btn("right"); btn("a")   # Z
btn("a")                                 # Z
btn("start", 1, 80)
wait(300)
btn("x", 1, 80)
wait(1500)
if live:
    note("One more time from SONG")
    sel("b")
    wait(300)
    btn("b")          # leave any edit field first
    btn("x", 6)
    btn("y")
    btn("start", 1, 80)
    wait(50000)
    btn("start", 1, 80)
    wait(1500)
out.append("quit")
print("\n".join(out))
