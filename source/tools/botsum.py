"""How the computer partner played, added up from the "partner numbers" lines of test runs (src\\game\\companion.cpp).

    python tools\\botsum.py <run name or log file> [more ...]      (a run name is a folder of runs\\: its log.txt)

One block per run: how near Player 1 it stayed, how long it pushed against something without getting anywhere, how
often it had to teleport, and how restless its stick and its camera were (per minute it played).
"""
import os, re, sys

LINE = re.compile(
    r"partner numbers \((?P<why>[^)]*)\): (?P<played>[\d.]+) s played, (?P<resting>[\d.]+) s resting; apart sum (?P<asum>[\d.]+) over (?P<an>\d+), "
    r"most (?P<most>[\d.]+), under 2 m (?P<b0>\d+), 4 m (?P<b1>\d+), 6 m (?P<b2>\d+), 8 m (?P<b3>\d+), 12 m (?P<b4>\d+), 20 m (?P<b5>\d+), beyond (?P<b6>\d+); "
    r"moving (?P<moving>[\d.]+) s, blocked (?P<blocked>[\d.]+) s in (?P<blocks>\d+) stretches, the longest (?P<longest>[\d.]+) s; teleports (?P<tele>\d+); "
    r"left stick: (?P<starts>\d+) starts, turned (?P<sturn>[\d.]+) degrees, (?P<sharp>\d+) sharp turns; "
    r"camera: turned (?P<cturn>[\d.]+) degrees, (?P<cstarts>\d+) starts, (?P<crev>\d+) reversals, variation (?P<cvar>[\d.]+)"
    r"(?:; in Player 1's way (?P<inway>[\d.]+) s)?")
WHILE = re.compile(r"^(.*) ([0-9.]+) s$")
STAMP = re.compile(r"^\[ *([0-9.]+)\]")
COUNTS = [("blocked", "partner: blocked at"), ("stuck: steps aside", "stuck: steps to"), ("stuck: jumps", "stuck: jumps"), ("stuck: steps back", "stuck: steps back"),
          ("stuck: waits", "of way from Player 1: waits a moment"), ("teleports (its own)", "teleports to him"), ("Player 2 down", "coop: Player 2 is down"),
          ("Player 2 put beside Player 1", "coop: Player 2 is put at"), ("fights begun", "partner: fights an object"), ("fights left for him", "leaves the fight"),
          ("targets given up", "does not go down where it is"), ("jumps as Player 1 jumped", "partner: jumps where"), ("ladders taken", "partner: takes the ladder"),
          ("ledges taken", "partner: takes the ledge"), ("ledges caught by a jump", "has hold of the ledge"), ("ladder or ledge not offered", "is not offered to it"),
          ("ladder or ledge would not take it", "does not take it from where"), ("a used thing said yes", "says yes to it"),
          ("straight line blocked: teleport", "cannot walk straight"), ("door would not open to it", "the door does not open to it"),
          ("jumps that never left the ground", "it never left the ground"),
          ("steps out of his way", "comes straight at it"), ("steps away from standing in him", "stands in Player 1"), ("crouches", "partner: crouches"),
          ("missed a jump of his", "missed the jump"), ("doors opened as he opened them", "opens the door Player 1 went through"),
          ("door not offered", "the door is not offered"), ("goes to a door of his", "goes to open it")]


def one(path):
    name = os.path.basename(os.path.dirname(path)) if os.path.basename(path) == "log.txt" else os.path.basename(path)
    tot = {}
    bins = [0] * 7
    most = longest = 0.0
    counts = {k: 0 for k, _ in COUNTS}
    ghost = []
    put_at = down_at = -100.0  # when the test last put its Player 1 back on his route; when Player 2 last went down
    while_ = {}  # seconds of pushing and getting nowhere, by what it was doing
    tele_put = tele_down = tele_own = 0
    with open(path, errors="replace") as f:
        for line in f:
            m = LINE.search(line)
            if m:
                d = m.groupdict()
                for k in ("played", "resting", "asum", "an", "moving", "blocked", "blocks", "tele", "starts", "sturn", "sharp", "cturn", "cstarts", "crev", "cvar"):
                    tot[k] = tot.get(k, 0.0) + float(d[k])
                if d["inway"] is not None:
                    tot["inway"] = tot.get("inway", 0.0) + float(d["inway"])
                for i in range(7):
                    bins[i] += int(d["b%d" % i])
                most, longest = max(most, float(d["most"])), max(longest, float(d["longest"]))
                continue
            if "it pushed and got nowhere while: " in line:
                for part in line.split("while: ", 1)[1].strip().split(", "):
                    w = WHILE.match(part)
                    if w:
                        while_[w.group(1)] = while_.get(w.group(1), 0.0) + float(w.group(2))
                continue
            for k, text in COUNTS:
                if text in line:
                    counts[k] += 1
            stamp = STAMP.match(line)
            if stamp:
                at = float(stamp.group(1))
                if "ghost:" in line and "put back on it" in line:
                    put_at = at
                elif "coop: Player 2 is down" in line:
                    down_at = at
                elif "teleports to him" in line:
                    # (a put of the test's Player 1 moves him as no player moves: a teleport that follows one within
                    # ten seconds is the test's doing; one after Player 2 came back from being down likewise)
                    if at - put_at < 10.0:
                        tele_put += 1
                    elif at - down_at < 12.0:
                        tele_down += 1
                    else:
                        tele_own += 1
            if "ghost: route" in line and "is over" in line:
                ghost.append(line.split("ghost: ", 1)[1].strip())
    print("== %s" % name)
    if not tot:
        print("   no partner numbers in it")
        return
    n = max(1.0, sum(bins))
    mins = max(tot["played"], 1.0) / 60.0
    moving = max(tot["moving"], 0.001)
    print("   played %.0f s (and rested %.0f s: scenes, down, pauses), moving %.0f s of it" % (tot["played"], tot["resting"], tot["moving"]))
    print("   from Player 1: %.1f m on average, at most %.1f m; within 4 m %.0f%% of the time, within 8 m %.0f%%, beyond 12 m %.1f%%" % (
        tot["asum"] / max(1.0, tot["an"]), most, 100 * (bins[0] + bins[1]) / n, 100 * sum(bins[:4]) / n, 100 * (bins[5] + bins[6]) / n))
    print("   pushing and getting nowhere: %.1f s (%.1f%% of its moving), %d stretches of half a second or more, the longest %.1f s" % (
        tot["blocked"], 100 * tot["blocked"] / moving, tot["blocks"], longest))
    if while_:
        print("      while: " + ", ".join("%s %.1f s" % (k, v) for k, v in sorted(while_.items(), key=lambda kv: -kv[1])[:6]))
    print("   teleports %d (%.2f a minute): %d of its own, %d within 10 s of the test putting its Player 1 back on his route, %d after it had been down" % (
        tot["tele"], tot["tele"] / mins, tele_own, tele_put, tele_down))
    if "inway" in tot:
        print("   in Player 1's way (he pushes toward it from under a metre and makes no way): %.1f s" % tot["inway"])
    print("   left stick: sets off %.1f times a minute, its direction turns %.0f degrees a second while moving, %.1f sharp turns a minute" % (
        tot["starts"] / mins, tot["sturn"] / moving, tot["sharp"] / mins))
    print("   camera: turns %.0f degrees a minute in %.1f pushes of the stick a minute, %.1f reversals a minute, unevenness %.0f a minute" % (
        tot["cturn"] / mins, tot["cstarts"] / mins, tot["crev"] / mins, tot["cvar"] / mins))
    said = ", ".join("%s %d" % (k, v) for k, v in counts.items() if v)
    if said:
        print("   lines: " + said)
    for g in ghost:
        print("   " + g)


def main():
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "runs")
    for a in sys.argv[1:]:
        path = a if os.path.isfile(a) else os.path.join(here, a, "log.txt")
        if os.path.isfile(path):
            one(path)
        else:
            print("== %s: no log" % a)


main()
