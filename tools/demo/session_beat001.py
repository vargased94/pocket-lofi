"""Gamepad-only Beat 001 (Design Kit v7, DR-001): 90 BPM, swing 56, two bars, saved as BEAT.

Uses the four samples of tools/make_test_samples.py (hat, keys, kick, snare).
Usage: python3 -I tools/demo/session_beat001.py [1] > session.txt   (1 adds pauses)
"""
import sys
out = []
def btn(name, n=1, ms=None):
    for _ in range(n):
        out.append(f"btn {name}" + (f" {ms}" if ms else ""))
def sel(name): out.append(f"sel {name}")
def wait(ms): out.append(f"gwait {ms}")
def note(text): out.append(f"# {text}")

pace = int(sys.argv[1]) if len(sys.argv) > 1 else 0   # extra pause for the live show
def beat_pause(ms=400):
    if pace: wait(ms)

note("1. Load the four sounds from SELECT WAV (list: hat, keys, kick, snare)")
for index, pad_moves in ((2, 0), (3, 1), (0, 1), (1, 1)):   # A01 kick, A02 snare, A03 hat, A04 keys
    btn("right", pad_moves)
    sel("l2"); wait(700)
    btn("up", 4)            # top of the list, whatever it remembered
    btn("down", index)
    btn("a"); wait(900)
note("audition the pads")
for b in ("y", "x", "b", "a"):
    btn(b); wait(450)
wait(600)

note("2. SEQ: 90 BPM, swing 56, two bars")
sel("b"); wait(500)
btn("x"); btn("right", 5); beat_pause()
btn("x"); btn("right", 6); beat_pause()
btn("x"); btn("x"); btn("right"); beat_pause()
btn("b")

def put(): btn("a")
def vel_down(n): btn("l2", n)

note("kick bar 1: steps 1 7 9 12")
put(); btn("right", 6); put(); btn("right", 2); put(); btn("right", 3); put()
note("kick bar 2: 12 9 7 1 and 15")
btn("r1"); put(); btn("left", 3); put(); btn("left", 2); put(); btn("left", 6); put(); btn("right", 14); put()
beat_pause()
note("snare: 5 and 13 in both bars, ghost on 16 of bar 1")
btn("down"); btn("left", 2); put(); btn("left", 8); put()
btn("l1"); put(); btn("right", 8); put(); btn("right", 3); put(); vel_down(14)
beat_pause()
note("hats on eighths: accents 65 on the beat, others 45")
btn("down"); btn("left", 15)
for bar in (0, 1):
    for step in range(0, 16, 2):
        put(); vel_down(7 if step % 4 == 0 else 11)
        if step != 14: btn("right", 2)
    if bar == 0:
        btn("r1"); btn("left", 14)
beat_pause()
note("keys chord on bar 1, velocity 80")
btn("l1"); btn("down"); btn("left", 14); put(); vel_down(4)
wait(300)

note("3. Play two loops")
btn("start"); wait(11000 + pace * 6)
btn("start"); wait(600)

note("4. Save as BEAT in Projects")
sel("r1"); wait(500)
btn("y"); wait(300)
btn("right"); btn("a")                  # B
btn("right", 3); btn("a")               # E
btn("left", 4); btn("a")                # A
btn("down", 2); btn("right", 3); btn("a")  # T
btn("start"); wait(300)
btn("x"); wait(1500)
note("5. Back to SEQ and one more loop")
sel("b"); wait(400)
btn("start"); wait(11000)
btn("start"); wait(1500)
out.append("quit")
print("\n".join(out))
