"""A walking route for a test's Player 1 (src\\game\\ghost.cpp, S2_TEST_GHOST) out of a session's detail record.

    python tools\\route.py <..._detail.log.gz> [--stretch N] [--out route.txt] [--list] [--events]

A detail record has one stretch per "level in" (a level started, a save loaded, a checkpoint reloaded).
  --list     what stretches the record has: how long, how far Player 1 walked, where from and to
  --stretch  which one to take (0 is the first)
  --events   print what Player 1 did on the way (jumps, falls, what he used), and how far apart the two players were
  --out      the route file: fifteen rows a second of
                 seconds since the stretch began, x y z, facing, state (+BC, hex), class of what he uses (hex, 0 none),
                 views (S split, A alone, O one view: a scene; p paused, m the game's time stopped)
"""
import argparse, gzip, math

STATES = {8: "Jump", 9: "Fall", 14: "Roll", 15: "FirstPerson", 26: "LadderClimb"}


def frames(path):
    """(stretch number, seconds, views, Player 1 fields, Player 2 fields or None) for every frame line"""
    n = -1
    with gzip.open(path, "rt", errors="replace") as f:
        for line in f:
            parts = line.split(" ", 2)
            if len(parts) < 2:
                continue
            kind = parts[1].strip()
            if kind == "level":
                n += 1
                yield n, None, None, None, None
                continue
            if n < 0 or kind != "f" or "fields:" in line:
                continue
            cols = [c.strip() for c in line.split("|")]
            head, p1, p2 = cols[0].split(), cols[1].split(), cols[3].split()
            if len(p1) < 10 or p1[1] == "-":
                continue
            yield n, float(parts[0]), head[4] if len(head) > 4 else "?", p1, (p2 if len(p2) > 4 and p2[1] != "-" else None)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("record")
    ap.add_argument("--stretch", type=int, default=0)
    ap.add_argument("--out")
    ap.add_argument("--list", action="store_true")
    ap.add_argument("--events", action="store_true")
    a = ap.parse_args()
    stretches = {}
    rows = []
    for n, t, view, p1, p2 in frames(a.record):
        if t is None:
            stretches[n] = {"t0": None, "t1": 0.0, "frames": 0, "walk": 0.0, "first": None, "last": None, "two": 0}
            continue
        s = stretches[n]
        at = (float(p1[1]), float(p1[2]), float(p1[3]))
        if s["t0"] is None:
            s["t0"], s["first"] = t, at
        if s["last"] is not None and math.dist(at, s["last"]) < 3.0:
            s["walk"] += math.dist(at, s["last"])
        s["last"], s["t1"] = at, t
        s["frames"] += 1
        s["two"] += 1 if p2 else 0
        if n == a.stretch:
            two = tuple(float(v) for v in p2[1:4]) if p2 else None
            rows.append((t - s["t0"], at, float(p1[4]), int(p1[6], 16), int(p1[9], 16), view, two))
    if a.list or not rows:
        for n, s in sorted(stretches.items()):
            if not s["frames"]:
                continue
            print("stretch %d: %.0f s, Player 1 walked %.0f m from %.0f %.0f %.0f to %.0f %.0f %.0f, Player 2 there %.0f%% of it" % (
                (n, s["t1"] - s["t0"], s["walk"]) + s["first"] + s["last"] + (100.0 * s["two"] / s["frames"],)))
        if not rows:
            return
    if a.events:
        state0, use0, view0, apart = 0, 0, "", []
        for t, at, facing, state, use, view, two in rows:
            if two:
                apart.append(math.dist(at, two))
            for bit, name in STATES.items():
                if (state ^ state0) >> bit & 1:
                    print("%7.1f  %-12s %s at %.1f %.1f %.1f" % ((t, name, "begins" if state >> bit & 1 else "ends") + at))
            if use != use0 and use:
                print("%7.1f  uses %08X at %.1f %.1f %.1f facing %.0f" % ((t, use) + at + (facing,)))
            if view != view0:
                print("%7.1f  views %s" % (t, view))
            state0, use0, view0 = state, use, view
        if apart:
            apart.sort()
            q = lambda p: apart[min(len(apart) - 1, int(p * len(apart)))]
            print("the two players apart: half the time under %.1f m, 90%% under %.1f m, at most %.1f m" % (q(0.5), q(0.9), apart[-1]))
    if a.out:
        last, n = -1.0, 0
        with open(a.out, "w") as o:
            o.write("# a route for S2_TEST_GHOST (tools\\route.py): seconds, x y z, facing, state +BC, class of what he uses, views\n")
            for t, at, facing, state, use, view, two in rows:
                if t - last < 1.0 / 15 - 1e-4:
                    continue
                last, n = t, n + 1
                o.write("%.3f %.2f %.2f %.2f %.0f %08X %X %s\n" % ((t,) + at + (facing, state, use, view)))
        print("%d rows, %.0f s, written to %s" % (n, rows[-1][0], a.out))


main()
