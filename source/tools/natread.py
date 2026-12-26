"""Test: what a run of tools\\pair.ps1 with routers came to, in a few lines for each run.
    python natread.py runs\\n01 runs\\n02 ...
For each: when the joining began, when the host's game answered and from where, when the first picture was in, what
either game said about the connection (lost, found again, given up), and the routers' count of packets."""
import glob
import os
import re
import sys

KEEP = re.compile(r"coop: joining with|coop: joining the game|answers from|the first picture is in|look for each other again|answers from another address|come from another address|"
                  r"coop: no answer|never answered|was lost|ended the game|refused|does not know the code|gave no answer about|says the code|coop: left|joined from|left:|"
                  r"meet: this game's invite code|meet: no invite code|ran out|address from outside changed|net: internet:|a game calls from|calls this PC from|"
                  r"showed the invite code|the meeting point knows|is at .*calling it|exception C0000005|unhandled exception|freeze report")


def stamp(line):
    m = re.match(r"\[\s*([\d.]+)\]", line)
    return float(m.group(1)) if m else None


def read(run):
    out = ["== " + os.path.basename(run.rstrip("\\/"))]
    for side in ("host", "join"):
        for path in sorted(glob.glob(os.path.join(run, side + "*_log.txt"))):
            lines = open(path, encoding="utf-8", errors="replace").read().splitlines()
            began = answered = first = None
            for line in lines:
                t = stamp(line)
                if t is None:
                    continue
                if began is None and re.search(r"coop: joining ", line):
                    began = t
                if answered is None and "answers from" in line and "another" not in line:
                    answered = t
                if first is None and "the first picture is in" in line:
                    first = t
            if side == "join":
                out.append("  %s: joining began at %s, the host answered after %s, the first picture after %s" % (
                    os.path.basename(path)[:-8], "%.1f s" % began if began is not None else "never",
                    "%.1f s" % (answered - began) if answered is not None and began is not None else "never",
                    "%.1f s" % (first - began) if first is not None and began is not None else "never"))
            last = None
            for line in lines:
                if KEEP.search(line):
                    text = re.sub(r"^\[\s*([\d.]+)\] \[\w+\] \[\w+\] ", lambda m: "%7.1f  " % float(m.group(1)), line)[:210]
                    key = re.sub(r"[\d.]+", "", text)
                    if key != last:
                        out.append("    %s %s" % (side, text))
                    last = key
            pics = [l for l in lines if "pictures shown" in l]
            if side == "join" and pics:
                shown = [int(m.group(1)) for m in (re.search(r"(\d+) pictures shown", l) for l in pics) if m]
                out.append("    join pictures shown in each 5 s: " + " ".join(str(n) for n in shown))
    nat = os.path.join(run, "natsim.txt")
    if os.path.exists(nat):
        lines = open(nat, encoding="utf-8", errors="replace").read().splitlines()
        for line in lines:
            if "first packet gets through" in line or "forgets" in line or "reached each other" in line:
                out.append("    routers " + line.strip()[:200])
        far = [l for l in lines if "so far:" in l]
        if far:
            out.append("    routers at the end: " + far[-1].split("so far: ", 1)[1])
    return "\n".join(out)


if __name__ == "__main__":
    for run in sys.argv[1:]:
        print(read(run))
