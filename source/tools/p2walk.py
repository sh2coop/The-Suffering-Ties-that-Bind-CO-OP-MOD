"""Test reader: where Player 2 stood through a run, from the host's detail record.

    python tools\\p2walk.py runs\\x04 [from] [to]

One line a second: Player 2's place and how far he came in that second. A joined player whose controller is let go
(his PC hears nothing of this one any more) stands still; one whose last stick position is played on walks on.
"""
import gzip
import math
import sys

run = sys.argv[1]
t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
t1 = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
name = run + ("/host_detail.log.gz" if not run.endswith(".gz") else "")
last = None
sec = None
moved = 0.0
with gzip.open(name, "rt", errors="replace") as f:
    for line in f:
        part = line.split(" ", 2)
        if len(part) < 3 or part[1] != "f" or part[2].startswith("fields"):
            continue
        t = float(part[0])
        fields = part[2].split(" | ")
        two = [x for x in fields if x.startswith("2 ")]
        if not two:
            continue
        v = two[0].split()
        try:
            x, y, z = float(v[1]), float(v[2]), float(v[3])
        except (IndexError, ValueError):
            continue
        if last is not None:
            moved += math.hypot(x - last[0], z - last[2])
        last = (x, y, z)
        s = int(t)
        if sec is None:
            sec = s
        if s != sec:
            if t0 <= sec <= t1:
                print("%5d s  Player 2 at %8.2f %7.2f %8.2f   %5.2f in this second" % (sec, x, y, z, moved))
            sec = s
            moved = 0.0
