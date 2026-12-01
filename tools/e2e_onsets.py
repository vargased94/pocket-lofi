import sys, struct, math
raw = open(sys.argv[1], 'rb').read()
n = len(raw) // 8
data = struct.unpack('<%df' % (n * 2), raw[:n * 8])
L = data[0::2]; R = data[1::2]
bad = sum(1 for v in data if not math.isfinite(v) or abs(v) > 1.0)
diff = sum(1 for a, b in zip(L, R) if a != b)
print(f"frames={n} secs={n/48000:.2f} nonfinite_or_clip={bad} lr_diff={diff} peak={max(abs(v) for v in data):.3f}")
# onset = first nonzero frame after >= 2000 silent frames, or sharp energy jump
on = []
silent = 10**9
for i, v in enumerate(L):
    if abs(v) > 1e-4:
        if silent >= 2000:
            on.append(i)
        silent = 0
    else:
        silent += 1
print("onsets(frames):", on)
if on:
    b = on[0]
    print("relative:", [o - b for o in on])
