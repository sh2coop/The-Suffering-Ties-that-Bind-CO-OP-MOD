"""Test reader: how fast the two players walk through a run, from the host's detail record.

    python tools\\walkspeed.py runs\\r09 [from] [to]

For each player: the distance he covered in each second in which he walked (more than 1 unit), as a median and a
range, and the frames the game drew in those seconds. A game that runs at the right speed walks the same distance in
a second at 60, at 120 and at any other frame rate; one whose speed follows its frame rate does not.
"""
import gzip
import math
import statistics
import sys

run = sys.argv[1]
t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
t1 = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
name = run + ("/host_detail.log.gz" if not run.endswith(".gz") else "")
last = {}
moved = {"1": {}, "2": {}}
frames = {}
with gzip.open(name, "rt", errors="replace") as f:
    for line in f:
        part = line.split(" ", 2)
        if len(part) < 3 or part[1] != "f" or part[2].startswith("fields"):
            continue
        t = float(part[0])
        if not t0 <= t <= t1:
            continue
        s = int(t)
        frames[s] = frames.get(s, 0) + 1
        for field in part[2].split(" | "):
            who = field[:1]
            if who not in moved or field[1:2] != " ":
                continue
            v = field.split()
            try:
                x, z = float(v[1]), float(v[3])
            except (IndexError, ValueError):
                continue
            if who in last:
                moved[who][s] = moved[who].get(s, 0.0) + math.hypot(x - last[who][0], z - last[who][1])
            last[who] = (x, z)
ends = (min(frames), max(frames)) if frames else (0, 0)
whole = [n for s, n in frames.items() if s not in ends]
if whole:
    print("frames drawn in a second: %d at the median (%d to %d) over %d s" % (statistics.median(whole), min(whole), max(whole), len(whole)))
for who in ("1", "2"):
    d = [v for s, v in moved[who].items() if v > 1.0 and s not in ends]
    if d:
        print("Player %s: %.2f units in a second at the median (%.2f to %.2f) over the %d s in which he walked" % (who, statistics.median(d), min(d), max(d), len(d)))
    else:
        print("Player %s: did not walk" % who)
