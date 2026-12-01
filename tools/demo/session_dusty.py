"""Gamepad-only session: dusty lo-fi beat in D minor from CC0 VCSL samples, 84 BPM, swing 58.

Pads (bank A): 0 kick, 1 snare, 2 rim, 3 hat, 4 open hat, 5 shaker, 6 Dm9, 7 Gm9,
8 C13, 9 Fmaj9, 10 bass D, 11 bass G, 12 bass C, 13 bass F, 14 bass A, 15 vinyl.
PTN01 main (4 bars), PTN02 intro, PTN03 break (copy of PTN01 without kick, bass
and hats in bars 1-2), PTN04 outro. SONG: PTN02, PTN01, PTN03, PTN01, PTN04.
Saved as DUSTY. Prints a pocket-lofi-e2e script; "live" adds pauses and replays.
Usage: python3 -I tools/demo/session_dusty.py [live] > session.txt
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


KICK, SNARE, RIM, HAT, OHAT, SHAKER, DM9, GM9, C13, FMAJ9, BD, BG, BC, BF, BA, VINYL = range(16)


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
note("Load the 16 sounds into A01-A16 from SELECT WAV")
selected = 0
for pad in range(16):
    group, column = divmod(pad, 4)
    g0, c0 = divmod(selected, 4)
    if group != g0:
        btn("down", group - g0, 80)
    if column != c0:
        btn("right" if column > c0 else "left", abs(column - c0), 80)
    selected = pad
    sel("l2")
    wait(450)
    btn("up", 18)
    btn("down", pad)
    btn("a", 1, 80)
    wait(500)

note("Jam: drums, then the four chords with their bass")
for shoulder, presses in (("l1", "y x a y b y x a"), ("l2", "x b a"), ("r1", "y x b a"), ("r2", "y x b")):
    btn(shoulder, 1, 80)
    for b in presses.split():
        btn(b, 1, 80)
        wait(560 if live else 250)
wait(400)

s = Seq()
CHORDS = (DM9, GM9, C13, FMAJ9)
BASS = ((BD, BA), (BG, BD), (BC, BG), (BF, BA))

note("SEQ, PTN01 main: 84 BPM, swing 58, four bars")
sel("b")
wait(400)
fields(84, 58, 4)
for bar in range(4):
    for step, vel in (((0, 110), (7, 85), (10, 100)) if bar < 3 else ((0, 110), (10, 95), (13, 80))):
        s.hit(KICK, bar, step, vel)
show(300)
for bar in range(4):
    s.hit(SNARE, bar, 4, 100, nudge=8)
    s.hit(SNARE, bar, 12, 100, nudge=8)
s.hit(SNARE, 0, 15, 25)
s.hit(SNARE, 2, 9, 20)
s.hit(SNARE, 3, 14, 35)
s.hit(SNARE, 3, 15, 30)
s.hit(RIM, 1, 6, 55)
s.hit(RIM, 3, 6, 50)
show(300)
for bar in range(4):
    for step in range(0, 16, 2):
        if bar == 3 and step == 14:
            continue
        s.hit(HAT, bar, step, 70 if step % 4 == 0 else 45)
s.hit(HAT, 1, 15, 35)
s.hit(OHAT, 3, 14, 55)
for bar in range(4):
    for step in (3, 7, 11, 15):
        s.hit(SHAKER, bar, step, 45)
show(300)
for bar, chord in enumerate(CHORDS):
    s.hit(chord, bar, 0, 95)
for bar, (root, fifth) in enumerate(BASS):
    s.hit(root, bar, 0, 100)
    s.hit(fifth, bar, 10, 80)
for bar in range(4):
    s.hit(VINYL, bar, 0, 100)
s.go(0, 0, 0)

note("Listen to PTN01")
btn("start", 1, 80)
wait(12000 if live else 6000)
btn("start", 1, 80)
wait(500)

note("COPY PTN01 to PTN03: break without kick, bass and hats in bars 1-2")
btn("x", 7)
btn("a")
btn("right")
btn("a")
btn("b")
ptn(2)
for bar in (0, 1):
    for step in (0, 7, 10):
        s.remove(KICK, bar, step)
    for step in range(0, 16, 2):
        s.remove(HAT, bar, step)
    root, fifth = BASS[bar]
    s.remove(root, bar, 0)
    s.remove(fifth, bar, 10)
s.remove(HAT, 1, 15)
s.go(0, 0, 0)

note("PTN02 intro: keys, vinyl and shaker; bass in bars 3-4; snare pickup")
ptn(-1)
fields(84, 58, 4)
for bar, chord in enumerate(CHORDS):
    s.hit(chord, bar, 0, 85)
    s.hit(VINYL, bar, 0, 100)
    s.hit(SHAKER, bar, 7, 35)
    s.hit(SHAKER, bar, 15, 35)
s.hit(BC, 2, 0, 90)
s.hit(BF, 3, 0, 90)
s.hit(SNARE, 3, 12, 70, nudge=8)
s.hit(SNARE, 3, 14, 30)
s.hit(SNARE, 3, 15, 25)
s.go(0, 0, 0)

note("PTN04 outro: keys fade, vinyl keeps spinning")
ptn(2)
fields(84, 58, 4)
for bar, chord in enumerate(CHORDS):
    s.hit(chord, bar, 0, 80 - 10 * bar)
    s.hit(VINYL, bar, 0, 100)
s.hit(BD, 0, 0, 85)
s.hit(RIM, 3, 12, 40)
s.go(0, 0, 0)

note("SONG: PTN02, PTN01, PTN03, PTN01, PTN04")
btn("x", 6)
btn("y")
wait(300)
btn("a"); btn("right")             # [02]
btn("a"); btn("left")              # [02, 01]
btn("a"); btn("right", 2)          # [02, 01, 03]
btn("a"); btn("left", 2)           # [02, 01, 03, 01]
btn("a"); btn("right", 3)          # [02, 01, 03, 01, 04]
wait(300)
btn("start", 1, 80)
wait(58500 if live else 30000)
btn("start", 1, 80)
wait(600)

note("Projects: save as DUSTY")
sel("r1")
wait(500)
btn("y", 1, 80)
wait(300)
btn("right", 3); btn("a")                # D  (3)
btn("down", 2); btn("right", 1); btn("a")  # U  (20)
btn("left", 2); btn("a")                 # S  (18)
btn("right", 1); btn("a")                # T  (19)
btn("down"); btn("left", 3); btn("a")    # Y  (24)
btn("start", 1, 80)
wait(300)
btn("x", 1, 80)
wait(1500)
if live:
    note("Play the song once more")
    sel("b")
    wait(300)
    btn("b")
    btn("x", 6)
    btn("y")
    btn("start", 1, 80)
    wait(58500)
    btn("start", 1, 80)
    wait(1500)
out.append("quit")
print("\n".join(out))
