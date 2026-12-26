"""Test reader: one online test game (tools\\pair.ps1) in a few lines, for reading many of them one after another.

    python tools\\onlineread.py runs\\r01 [runs\\r02 ...]

For each run: how fast each copy ran, how many pictures of the friend's view the host sent in each five seconds and at
what sizes, how many reached his screen, his sound, the delays, what each screen was told (the banners), who joined
and left when, and what went wrong (exceptions, freezes, errors, long frames). Reads host_log.txt, join_log.txt
(and join1/join2 of a run with a second joining copy) and summary.txt.
"""
import os
import re
import statistics
import sys

STAMP = re.compile(r"^\[ *([0-9.]+)\] \[[a-z]*\] \[[a-z0-9]*\] (.*)$")


def lines_of(path):
    out = []
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                m = STAMP.match(line.rstrip("\n"))
                if m:
                    out.append((float(m.group(1)), m.group(2)))
    except OSError:
        pass
    return out


def spread(values, digits=0):
    if not values:
        return "none"
    fmt = "%%.%df" % digits
    lo, hi, mid = min(values), max(values), statistics.median(values)
    if lo == hi:
        return fmt % mid
    return (fmt + " (" + fmt + " to " + fmt + ")") % (mid, lo, hi)


def fps_of(lines, start, end):
    return [float(m.group(1)) for t, s in lines if start <= t <= end for m in [re.match(r"perf: ([0-9.]+) fps ", s)] if m]


def read(run):
    name = os.path.basename(run.rstrip("/\\"))
    host = lines_of(os.path.join(run, "host_log.txt"))
    joins = [(n, lines_of(os.path.join(run, n + "_log.txt"))) for n in ("join", "join1", "join2")]
    joins = [(n, l) for n, l in joins if l]
    print("== %s" % name)
    summary = os.path.join(run, "summary.txt")
    if os.path.exists(summary):
        for line in open(summary, encoding="utf-8", errors="replace"):
            if re.match(r"^(host|join\d?): exc", line):
                print("   " + line.strip()[:150])
    if host:
        came = [t for t, s in host if "coop: online: the joined player is in" in s]
        gone = [t for t, s in host if "coop: online: the joined player is gone" in s]
        start = came[0] + 6 if came else 0
        end = (gone[0] if gone else host[-1][0]) - 1
        fps = fps_of(host, start, end)
        sent, sizes, left_out, pack = [], [], 0, []
        for t, s in host:
            m = re.match(r"net: host, last ([0-9.]+) s: (\d+) pictures sent \((\d+) x (\d+), .*?([0-9.]+) ms to pack one, ([0-9.]+) at worst; (\d+) left out", s)
            if m and 4.5 < float(m.group(1)) < 5.6 and start <= t <= end + 1:
                sent.append(int(m.group(2)))
                size = "%sx%s" % (m.group(3), m.group(4))
                if size not in sizes:
                    sizes.append(size)
                left_out += int(m.group(7))
                pack.append(float(m.group(5)))
        long_frames = [s for t, s in host if re.match(r"pace: a frame took (\d+) ms", s) and int(re.match(r"pace: a frame took (\d+) ms", s).group(1)) >= 250 and t > start]
        print("   host: %s frames a second; sent in each 5 s %s at %s; %s ms to pack one; %d left out (packing busy); %d frames of 250 ms or more"
              % (spread(fps), spread(sent), ", ".join(sizes) or "no size", spread(pack, 1), left_out, len(long_frames)))
        for t, s in host:
            if re.search(r"coop: online: the joined player is (in|gone)|coop: the joined player \(|the screen says|Player 2's pause menu is|too long for sixty|picture may be|net: the joined player's picture is now|says that nothing|hears this PC again|net: nothing has come|exception|EXCEPTION|\[error\]", s):
                print("     host %7.1f  %s" % (t, s[:200]))
    for n, join in joins:
        first = [t for t, s in join if "coop: joined " in s]
        start = first[0] + 6 if first else 0
        end = join[-1][0] - 1
        left = [t for t, s in join if s.startswith("coop: left ")]
        if left:
            end = left[0] - 1
        fps = fps_of(join, start, end)
        shown, sound, dry, back, age, pad, lost = [], [], 0, [], [], [], []
        for t, s in join:
            m = re.match(r"net: joined, last 5 s: (\d+) pictures shown, .*?(\d+) sound packets .*?the sound ran dry (\d+) times.*?to the host and back ([0-9.]+) ms.*?a picture is (\d+) ms old.*?the controller is in the picture after (\d+) ms.*?(\d+)% of the pictures lost", s)
            if m and start <= t <= end + 1:
                shown.append(int(m.group(1))); sound.append(int(m.group(2))); dry += int(m.group(3))
                back.append(float(m.group(4))); age.append(int(m.group(5))); pad.append(int(m.group(6))); lost.append(int(m.group(7)))
        sizes = []
        for t, s in join:
            m = re.match(r"net: joined: \d+ pictures of (\d+) x (\d+) unpacked", s)
            if m and start <= t <= end + 1:
                size = "%sx%s" % (m.group(1), m.group(2))
                if size not in sizes:
                    sizes.append(size)
        print("   %s: %s frames a second; pictures on his screen in each 5 s %s at %s; sound packets %s, ran dry %d times; pictures lost %s%%; there and back %s ms; a picture is %s ms old; his controller is in the picture after %s ms"
              % (n, spread(fps), spread(shown), ", ".join(sizes) or "no size", spread(sound), dry, spread(lost), spread(back, 1), spread(age), spread(pad)))
        if shown:
            print("     %s pictures in each 5 s: %s" % (n, " ".join(str(v) for v in shown)))
        for t, s in join:
            if re.search(r"coop: joined |coop: left |the screen says|coop: .* answers from|no direct connection|coop: nothing came|ended the game|refused|net: nothing has come|exception|EXCEPTION|\[error\]", s):
                print("     %s %7.1f  %s" % (n, t, s[:200]))


for r in sys.argv[1:]:
    read(r)
