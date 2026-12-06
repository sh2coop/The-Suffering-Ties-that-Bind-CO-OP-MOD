# botjumps.py <runs folder> <run> [<run> ...] [-n <most events>]
# One line a run: what the computer partner did at the jumps of Player 1, in short (from the "partner:" lines of its log).
import re
import sys

args = sys.argv[1:]
most = 8
if "-n" in args:
    i = args.index("-n")
    most = int(args[i + 1])
    del args[i : i + 2]
folder, runs = args[0], args[1:]
STAMP = re.compile(r"^\[ *([0-9.]+)\] \[[a-z]+\] \[[a-z0-9]+\] (.*)$")
RULES = [
    (re.compile(r"coop: Player 2 is put at .*where Player 1 has just walked"), lambda m, t: "PUT %.2f" % t),
    (re.compile(r"partner: test: its jump \d+ that is not in its stride"), lambda m, t: "TEST PULL %.2f" % t),
    (re.compile(r"partner: test: its view is turned"), lambda m, t: "TEST VIEW %.2f" % t),
    (re.compile(r"partner: at a jump of Player 1's \(.*waits to see where his jump goes"), lambda m, t: "WAITS %.2f" % t),
    (re.compile(r"partner: at a jump of Player 1's \(([^,]*), he went ([0-9.]+) m/s\) and not in its stride \(it is ([0-9.]+) m from the place and goes ([0-9.]+) m/s, its view ([0-9.]+) degrees off[^)]*\): takes it from the place"),
     lambda m, t: "FROM THE PLACE %.2f (his %s m/s; %s m off, %s m/s, view %s off)" % (t, m.group(2), m.group(3), m.group(4), m.group(5))),
    (re.compile(r"partner: at a jump of Player 1's \(.*takes a run of ([0-9.]+) m"), lambda m, t: "RUN-UP %.2f (%s m)" % (t, m.group(1))),
    (re.compile(r"partner: its run at a jump.* is given up after ([0-9.]+) s: ([^(]*)\(it is ([0-9.]+) m ([a-z]+)"),
     lambda m, t: "GIVEN UP %.2f (after %s s, %s m %s: %s)" % (t, m.group(1), m.group(3), m.group(4), m.group(2).strip())),
    (re.compile(r"partner: stops at a jump of Player 1's$"), lambda m, t: "stops %.2f" % t),
    (re.compile(r"partner: steps to the place of Player 1's jump$"), lambda m, t: "steps %.2f" % t),
    (re.compile(r"partner: turns to where Player 1 jumped to$"), lambda m, t: "turns %.2f" % t),
    (re.compile(r"partner: holds its stick forward before its jump$"), lambda m, t: "holds %.2f" % t),
    (re.compile(r"partner: stands still before its jump$"), lambda m, t: "stands %.2f" % t),
    (re.compile(r"partner: comes to rest before its jump$"), lambda m, t: "rests %.2f" % t),
    (re.compile(r"partner: its jump came down short \(([-0-9.]+) m(?:; his went| of the) ([0-9.]+) m.*it takes the jump again \((\d+)\)"), lambda m, t: "SHORT %.2f (%s of %s m): AGAIN %s" % (t, m.group(1), m.group(2), m.group(3))),
    (re.compile(r"partner: its jump came down short \(([-0-9.]+) m(?:; his went| of the) ([0-9.]+) m.*it goes on as it is"), lambda m, t: "SHORT %.2f (%s of %s m): GOES ON" % (t, m.group(1), m.group(2))),
    (re.compile(r"partner: makes for Player 1's way"), lambda m, t: "to his way %.2f" % t),
    (re.compile(r"partner: missed the jump Player 1 made"), lambda m, t: "MISSED %.2f" % t),
    (re.compile(r"partner: jumps where Player 1 jumped \(([^,]*), he went ([0-9.]+) m/s; it is ([0-9.]+) m from there and goes ([-0-9.]+) m/s his way(; he is still in the air)?, states ([0-9A-F]+)"),
     lambda m, t: "PRESS %.2f (his %s m/s; %s m off, %s m/s%s, %s)" % (t, m.group(2), m.group(3), m.group(4), ", he in the air" if m.group(5) else "", m.group(6))),
    (re.compile(r"partner: the jump is over after ([0-9.]+) s: it left the ground and came down; it is at ([0-9. ]+), ([0-9.]+) m from where"),
     lambda m, t: "OVER %s s %s m (at %s)" % (m.group(1), m.group(3), m.group(2))),
    (re.compile(r"partner: the jump is over after ([0-9.]+) s: (it never left the ground[^;]*)"), lambda m, t: "OVER %s s NEVER LEFT THE GROUND" % m.group(1)),
    (re.compile(r"partner: .*teleports to him"), lambda m, t: "TELEPORT %.2f" % t),
    (re.compile(r"partner: blocked at"), lambda m, t: "blocked %.2f" % t),
    (re.compile(r"partner: stuck"), lambda m, t: "stuck %.2f" % t),
    (re.compile(r"coop: Player 2 is down"), lambda m, t: "DOWN %.2f" % t),
]
for run in runs:
    out = []
    last = ""
    try:
        with open("%s/%s/log.txt" % (folder, run), encoding="utf-8", errors="replace") as f:
            for line in f:
                m = STAMP.match(line.rstrip("\n"))
                if not m:
                    continue
                t, text = float(m.group(1)), m.group(2)
                if "; at " in text or "partner numbers" in text:
                    continue
                for rule, show in RULES:
                    hit = rule.search(text)
                    if hit:
                        word = show(hit, t)
                        key = word.split(" ")[0]
                        if key in ("stops", "steps", "turns", "holds", "stands", "rests") and key == last:
                            break
                        last = key
                        out.append(word)
                        break
    except OSError:
        print("%s: no log yet" % run)
        continue
    print("%s: %s" % (run, " | ".join(out[:most]) + (" | ... %d more" % (len(out) - most) if len(out) > most else "")))
