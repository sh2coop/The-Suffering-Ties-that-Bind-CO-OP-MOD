"""A long pad script of random play for a soak test: walking, running, turning, looking, firing, the second
attack, jumping, crouching, using and picking up, reloading, now and then a change of weapon. No START and no BACK
(no menus): the game runs on through deaths, scenes and loads by itself.

    python tools/monkey.py <out.txt> [--seconds 300] [--from 20] [--seed 1] [--white]

--white adds a press of the creature button now and then (a Player who can change form will change).
"""
import argparse
import random

p = argparse.ArgumentParser()
p.add_argument("out")
p.add_argument("--seconds", type=float, default=300)
p.add_argument("--from", dest="start", type=float, default=20)
p.add_argument("--seed", type=int, default=1)
p.add_argument("--white", action="store_true")
a = p.parse_args()
rng = random.Random(a.seed)
# (button, weight, shortest hold, longest hold)
moves = [
    ("LS", 14, 0.8, 3.0), ("LSL", 5, 0.4, 1.5), ("LSR", 5, 0.4, 1.5), ("LSD", 3, 0.4, 1.2),
    ("LS+RSL", 4, 0.5, 1.5), ("LS+RSR", 4, 0.5, 1.5), ("RSL", 4, 0.2, 1.0), ("RSR", 4, 0.2, 1.0),
    ("RSD", 1, 0.2, 0.5), ("RS", 1, 0.2, 0.5),
    ("RT", 8, 0.1, 1.5), ("LT", 3, 0.2, 1.0), ("LS+RT", 4, 0.5, 2.0),
    ("B", 3, 0.1, 0.2), ("A", 3, 0.1, 0.2), ("X", 3, 0.1, 0.3), ("Y", 2, 0.1, 1.2),
    ("BLACK", 1, 0.1, 0.2), ("L3", 1, 0.1, 0.2), ("UP", 1, 0.1, 0.2), ("LEFT", 1, 0.1, 0.2), ("RIGHT", 1, 0.1, 0.2),
]
if a.white:
    moves.append(("WHITE", 1, 0.2, 0.3))
total = sum(m[1] for m in moves)
t = a.start
lines = [f"# random play from {a.start:.0f} s for {a.seconds:.0f} s, seed {a.seed} (tools\\monkey.py)"]
while t < a.start + a.seconds:
    r = rng.uniform(0, total)
    for name, w, lo, hi in moves:
        r -= w
        if r <= 0:
            break
    hold = round(rng.uniform(lo, hi), 2)
    lines.append(f"{t:.1f} {name} {hold}")
    t += hold + rng.uniform(0.15, 0.6)
open(a.out, "w").write("\n".join(lines) + "\n")
print(f"{len(lines) - 1} presses to {t:.0f} s")
