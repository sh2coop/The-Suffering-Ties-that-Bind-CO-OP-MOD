"""Reads the hidden games of "packets stop in the middle of a game" (tools\\pair.ps1) one line a game.

    python tools/dropread.py [--after FILE] runs/g01 runs/g02 ...

--after FILE: a game whose log is older than that file is an older run and is left out.

For each game, from the joined game's log: every time nothing came from the host for a second, how the two games met
again (on the port of before, by the call from a new port, after the call started over because the host had moved)
and how long the game stood still for the friend (from the last packet of the host's to the first one after); and
from both logs what must not be there: a friend put out, a lost connection, an exception, a freeze, an error.
"""
import re
import sys
import os

LINE = re.compile(r"^\[ *([0-9.]+)\] \[[a-z]+\] \[[a-z0-9]+\] (.*)$")


def lines(path):
    out = []
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for raw in f:
                m = LINE.match(raw.rstrip("\n"))
                if m:
                    out.append((float(m.group(1)), m.group(2)))
    except OSError:
        pass
    return out


def stalls(log):
    """[(seconds the friend's game stood still, how it came back, starts over)]"""
    out = []
    lost = None
    over = 0
    for t, s in log:
        if "nothing has come from the host's PC for" in s and lost is None and ("calls the host's game again" in s or "look for each other again" in s or "knocks on" in s):
            lost, over = t - 1.0, 0
        elif lost is not None and "the call starts over from a new port" in s:
            over += 1
        elif lost is not None and "answers the call from the new port" in s:
            out.append((t - lost, "new port", over))
            lost = None
        elif lost is not None and "is heard again on the port of before" in s:
            out.append((t - lost, "port of before", over))
            lost = None
        elif lost is not None and "the host's PC is heard again, after" in s:
            out.append((float(s.split("after")[1].split("s")[0]), "port of before", over))
            lost = None
        elif lost is not None and ("the host's game is back" in s or "packets come again" in s):
            out.append((t - lost, "same port", over))
            lost = None
        elif lost is not None and ("coop: left" in s or "THE CONNECTION TO" in s):
            out.append((t - lost, "NOT back: " + ("connection lost" if "CONNECTION" in s else "left"), over))
            lost = None
    if lost is not None:
        out.append((log[-1][0] - lost if log else 0.0, "NOT back when the test ended", over))
    return out


def count(log, *words):
    return sum(1 for _, s in log if any(w in s for w in words))


def main():
    rest = sys.argv[1:]
    after = 0.0
    if rest and rest[0] == "--after":
        after = os.path.getmtime(rest[1])
        rest = rest[2:]
    for run in rest:
        name = os.path.basename(run.rstrip("/\\"))
        h = os.path.join(run, "host_log.txt")
        if not os.path.exists(h) or os.path.getmtime(h) < after:
            continue
        host = lines(os.path.join(run, "host_log.txt"))
        joins = [(n, lines(os.path.join(run, n))) for n in ("join_log.txt", "join1_log.txt", "join2_log.txt") if os.path.exists(os.path.join(run, n))]
        parts = []
        for n, log in joins:
            st = stalls(log)
            tag = "" if n == "join_log.txt" else n.replace("_log.txt", "") + ": "
            if not st:
                parts.append(tag + "never lost the host")
            for secs, how, over in st:
                parts.append("%s%.1f s, %s%s" % (tag, secs, how, (", started over %d x" % over) if over else ""))
            bad = count(log, "EXCEPTION", "exception 0x", "[error]") 
            if bad:
                parts.append(tag + "%d bad lines" % bad)
            if count(log, "THE CONNECTION TO"):
                parts.append(tag + "CONNECTION LOST shown")
            if count(log, "NO DIRECT CONNECTION"):
                parts.append(tag + "NO DIRECT CONNECTION shown")
        out = count(host, "left: nothing came from his PC for ten seconds")
        moved = count(host, "packets come from another address now")
        rung = count(host, "names another place for the joined player's game")
        joined = count(host, "coop: online: the joined player is in")
        print("%-7s host: joined %d, put out %d, moved %d, rung at a new place %d | %s" % (name, joined, out, moved, rung, "; ".join(parts)))


if __name__ == "__main__":
    main()
