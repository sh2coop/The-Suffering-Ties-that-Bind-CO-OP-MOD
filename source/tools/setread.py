"""Reads the games of a test set (tools/lane.sh, scripts/online/cases_*.txt) one line a game.

    python tools/setread.py scripts/online/cases_connect.txt [--after FILE] [name ...]

--after FILE: a game whose log is older than that file is an older run, and counts as not played.

For every case of the file that has been played (runs\\<name>): what the comment above the case says must come
out, then from the two logs: exceptions, freezes, errors and heap faults (must be 0), how often a friend got in and
was put out or left, whether he had a picture, and every message either game put on the screen. A game that is not
there yet is "not played".
"""
import os
import re
import sys

LINE = re.compile(r"^\[ *([0-9.]+)\] \[([a-z]+)\] \[[a-z0-9]+\] (.*)$")
# (the same words tools\pair.ps1 counts)
EXC = re.compile(r"exception C0000005|unhandled exception")
ERR = re.compile(r"game assert|guest trap")


def read(path):
    out = []
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for raw in f:
                m = LINE.match(raw.rstrip("\n"))
                if m:
                    out.append((float(m.group(1)), m.group(2), m.group(3)))
    except OSError:
        return None
    return out


def bad(log):
    exc = sum(1 for _, _, s in log if EXC.search(s))
    frz = sum(1 for _, _, s in log if "freeze report: no frame" in s)
    err = sum(1 for _, lvl, s in log if (lvl == "error" or ERR.search(s)) and "priority watch" not in s)
    heap = sum(1 for _, _, s in log if "heap guard: frame" in s or "heap record: frame" in s)
    total = exc + frz + err + heap
    return "clean" if not total else "EXC %d FREEZE %d ERR %d HEAP %d" % (exc, frz, err, heap)


def screens(log):
    seen = []
    for _, _, s in log:
        m = re.search(r'the screen says "([^"]+)"', s)
        if m and m.group(1) not in seen:
            seen.append(m.group(1))
    return seen


def main():
    cases = sys.argv[1]
    rest = sys.argv[2:]
    after = 0.0
    if "--after" in rest:
        i = rest.index("--after")
        after = os.path.getmtime(rest[i + 1])
        rest = rest[:i] + rest[i + 2:]
    only = set(rest)
    note = ""
    for raw in open(cases, encoding="utf-8"):
        raw = raw.rstrip("\n")
        if raw.startswith("#"):
            note = raw[1:].strip() if not note.endswith(",") else note + " " + raw[1:].strip()
            continue
        if "|" not in raw:
            continue
        name = raw.split("|")[0].strip()
        if only and name not in only:
            note = ""
            continue
        run = os.path.join("runs", name)
        host = read(os.path.join(run, "host_log.txt"))
        if host is not None and os.path.getmtime(os.path.join(run, "host_log.txt")) < after:
            host = None
        if host is None:
            print("%-16s not played" % name)
            note = ""
            continue
        parts = ["host: %s, friend in %d x, put out or left %d x" % (
            bad(host), sum(1 for _, _, s in host if "coop: online: the joined player is in" in s),
            sum(1 for _, _, s in host if "coop: online: the joined player is gone" in s))]
        sc = screens(host)
        if sc:
            parts.append("host's screen: " + " / ".join(sc))
        for n in ("join_log.txt", "join1_log.txt", "join2_log.txt"):
            log = read(os.path.join(run, n))
            if log is None:
                continue
            tag = "friend" if n == "join_log.txt" else n.replace("_log.txt", "").replace("join", "friend ")
            pic = sum(1 for _, _, s in log if "the first picture is in" in s)
            left = sum(1 for _, _, s in log if s.startswith("coop: left"))
            parts.append("%s: %s, picture %s, left %d x" % (tag, bad(log), "yes" if pic else "NO", left))
            sc = screens(log)
            if sc:
                parts.append("%s's screen: %s" % (tag, " / ".join(sc)))
        print("%-16s %s" % (name, " | ".join(parts)))
        if note:
            print("%-16s   (%s)" % ("", note[:200]))
        note = ""


if __name__ == "__main__":
    main()
