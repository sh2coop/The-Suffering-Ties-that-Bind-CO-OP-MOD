"""Compares two runs made with S2_MEASURE_OBJECTS=1 (measure.cpp), one at 60 and one at 120 frames a second: for
every object the two runs share (same handle and class), how far it travelled and how far apart the two copies are
at the same game time. Objects that move the same way at both rates are frame-rate independent; a class whose
path length or speed differs in every object of it is a lead.
    usage: python objectrate.py runs/a/log.txt runs/b/log.txt [--from 15] [--to 60] [--classes riot_classes.tsv]"""
import argparse, collections, math, os, re

MO = re.compile(r'\] mo ([\d.]+) ([0-9A-F]+) ([0-9A-F]{8}) ([-\d.]+) ([-\d.]+) ([-\d.]+)')
LEVEL = re.compile(r'\] mo level')


def load(path, t0, t1):
    """handle -> (class, [(t, x, y, z)]) for the LAST level of the run"""
    objs = {}
    for line in open(path, encoding='utf-8', errors='replace'):
        if LEVEL.search(line):
            objs = {}
            continue
        m = MO.search(line)
        if not m: continue
        t = float(m.group(1))
        if t < t0 or t > t1: continue
        h, c = m.group(2), m.group(3)
        rec = objs.setdefault(h, [c, []])
        if rec[0] != c: rec[0], rec[1] = c, []  # the handle was used again for another object
        rec[1].append((t, float(m.group(4)), float(m.group(5)), float(m.group(6))))
    return objs


def path_len(pts):
    # (a step of more than 5 m in a tenth of a second is a jump to a new place, not movement: left out)
    return sum(d for d in (math.dist(a[1:], b[1:]) for a, b in zip(pts, pts[1:])) if d < 5)


def at(pts, t):
    """place at game time t (the last sample at or before it: samples are only written when the object moved)"""
    best = None
    for p in pts:
        if p[0] <= t + 1e-6: best = p
        else: break
    return best


def names(path):
    out = {}
    if path and os.path.exists(path):
        for line in open(path, encoding='utf-8', errors='replace'):
            f = line.rstrip('\n').split('\t')
            if len(f) >= 4 and f[1].startswith('0x'):
                out[f[1][2:].upper().zfill(8)] = f[3]
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a'); ap.add_argument('b')
    ap.add_argument('--from', dest='t0', type=float, default=0)
    ap.add_argument('--to', dest='t1', type=float, default=1e9)
    ap.add_argument('--classes', default=os.path.join(os.path.dirname(__file__), '..', '..', '..', 'work', 're', 'riot_classes.tsv'))
    ap.add_argument('--all', action='store_true')
    a = ap.parse_args()
    A, B = load(a.a, a.t0, a.t1), load(a.b, a.t0, a.t1)
    cls = names(a.classes)
    per = collections.defaultdict(list)
    for h, (c, pa) in A.items():
        if h not in B or B[h][0] != c: continue
        pb = B[h][1]
        la, lb = path_len(pa), path_len(pb)
        if la < 0.05 and lb < 0.05: continue
        # the two copies' distance at shared game times (every 0.5 s)
        t_end = min(pa[-1][0], pb[-1][0])
        gaps = []
        t = max(pa[0][0], pb[0][0])
        while t <= t_end:
            p, q = at(pa, t), at(pb, t)
            if p and q: gaps.append(math.dist(p[1:], q[1:]))
            t += 0.5
        per[c].append((h, la, lb, max(gaps) if gaps else float('nan'), len(pa), len(pb), pa[0][0], pa[-1][0]))
    print(f'{"class":10} {"name":28} {"n":>3} {"path A":>9} {"path B":>9} {"B/A":>6} {"max gap":>8}')
    rows = []
    for c, lst in per.items():
        la = sum(x[1] for x in lst); lb = sum(x[2] for x in lst)
        rows.append((abs(math.log((lb + 1e-3) / (la + 1e-3))), c, lst, la, lb))
    for _, c, lst, la, lb in sorted(rows, reverse=True):
        print(f'{c:10} {cls.get(c, "?")[:28]:28} {len(lst):3} {la:9.2f} {lb:9.2f} {lb / la if la else float("inf"):6.2f} {max(x[3] for x in lst):8.2f}')
        if a.all:
            for h, x, y, g, na, nb, s, e in lst:
                print(f'      {h:>5} {x:9.2f} {y:9.2f} {y / x if x else float("inf"):6.2f} {g:8.2f}  samples {na}/{nb}  t {s:.1f}-{e:.1f}')
    onlya = [h for h in A if h not in B]; onlyb = [h for h in B if h not in A]
    print(f'objects that moved: {len(A)} in A, {len(B)} in B; only in A {len(onlya)}, only in B {len(onlyb)}')
    births(a.a, a.b, a.t0, a.t1, cls)


BIRTH = re.compile(r'\] mo([+-]) ([\d.]+) ([0-9A-F]+) ([0-9A-F]{8})')


def lives(path, t0, t1):
    """class -> (births, [lifetimes of those born and ended in the window]) for the last level of the run"""
    born, out = {}, collections.defaultdict(lambda: [0, []])
    span = [1e9, 0]
    for line in open(path, encoding='utf-8', errors='replace'):
        if LEVEL.search(line):
            born, out, span = {}, collections.defaultdict(lambda: [0, []]), [1e9, 0]
            continue
        m = BIRTH.search(line)
        if not m: continue
        t = float(m.group(2))
        if t < t0 or t > t1: continue
        span = [min(span[0], t), max(span[1], t)]
        key = (m.group(3), m.group(4))
        if m.group(1) == '+':
            born[key] = t
            out[m.group(4)][0] += 1
        elif key in born:
            out[m.group(4)][1].append(t - born.pop(key))
    return out, max(span[1] - span[0], 1e-3)


def births(a, b, t0, t1, cls):
    A, sa = lives(a, t0, t1)
    B, sb = lives(b, t0, t1)
    print('\nnew objects per game second and how long they lasted (game seconds; sampled ten times a second)')
    print(f'{"class":10} {"name":28} {"new/s A":>8} {"new/s B":>8} {"B/A":>6} {"life A":>7} {"life B":>7} {"B/A":>6}')
    rows = []
    for c in set(A) | set(B):
        na, nb = A[c][0] / sa, B[c][0] / sb
        la = sum(A[c][1]) / len(A[c][1]) if A[c][1] else float('nan')
        lb = sum(B[c][1]) / len(B[c][1]) if B[c][1] else float('nan')
        if A[c][0] + B[c][0] < 6: continue
        rows.append((-(A[c][0] + B[c][0]), c, na, nb, la, lb))
    for _, c, na, nb, la, lb in sorted(rows):
        print(f'{c:10} {cls.get(c, "?")[:28]:28} {na:8.2f} {nb:8.2f} {nb / na if na else float("inf"):6.2f} {la:7.2f} {lb:7.2f} {lb / la if la else float("nan"):6.2f}')


if __name__ == '__main__':
    main()
