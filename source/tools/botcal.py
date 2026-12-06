import gzip
import math
import re
import sys
# What the partner's second measuring of the sticks found (S2_BOT_CAL=2, the case cal2 of scripts/bot_routes.txt): for
# each step the speed he went, the way he went against his view, and where his body faced against his view; the
# sweeps sample by sample; the jumps from the frame record.
#   python tools/botcal.py runs/<run>
run = sys.argv[1]
steps = {}
order = []
begin = {}
for l in open(run + '/log.txt', encoding='utf-8', errors='replace'):
    m = re.match(r'\[ *([0-9.]+)\].*cal: step (\d+): (\w) (-?[0-9.]+) for', l)
    if m:
        begin[int(m.group(2))] = (float(m.group(1)), m.group(3), float(m.group(4)))
        continue
    m = re.search(r'cal: (\d+) (\w) (-?[0-9.]+) t ([0-9.]+) turned (-?[0-9.]+) pitch (-?[0-9.]+) moved ([0-9.]+) \((-?[0-9.]+) (-?[0-9.]+) (-?[0-9.]+)\) body faces (-?[0-9.]+) view (-?[0-9.]+)', l)
    if not m:
        continue
    k = int(m.group(1))
    if k not in steps:
        steps[k] = []
        order.append((k, m.group(2)))
    steps[k].append((float(m.group(4)), float(m.group(3)), float(m.group(8)), float(m.group(10)), float(m.group(11)), float(m.group(12))))


def wrap(a):
    while a > 180:
        a -= 360
    while a < -180:
        a += 360
    return a


def rows(r):
    out = []
    for i in range(1, len(r)):
        dt = r[i][0] - r[i - 1][0]
        dx, dz = r[i][2] - r[i - 1][2], r[i][3] - r[i - 1][3]
        sp = math.hypot(dx, dz) / dt if dt > 1e-3 else 0
        # the view's yaw is atan2(way.x, way.z); the way he goes by the same measure
        go = math.degrees(math.atan2(dx, dz)) if sp > 0.2 else None
        out.append((r[i][0], r[i][1], sp, None if go is None else wrap(go - r[i][5]), wrap(r[i][4] - r[i][5])))
    return out


for k, kind in order:
    r = steps[k]
    if kind in 'de':
        rr = rows(r)
        last = [x for x in rr if x[0] >= rr[-1][0] - 0.36]
        sp = sum(x[2] for x in last) / len(last)
        gos = [x[3] for x in last if x[3] is not None]
        print('step %2d %s stick %6.0f: last third of a second %.2f m/s, goes %s to his view, body %4.0f to his view; by twentieths: %s' % (
            k, 'run ' if kind == 'd' else 'walk', r[0][1], sp, ('%4.0f' % (sum(gos) / len(gos))) if gos else '   ?', last[-1][4], ' '.join('%.1f' % x[2] for x in rr)))
for k, kind in order:
    if kind in 'st':
        print('step %d, a sweep at a %s:' % (k, 'run' if kind == 's' else 'walk'))
        for x in rows(steps[k]):
            print('   t %.2f stick %6.1f  %.2f m/s  goes %s  body %5.0f' % (x[0], x[1], x[2], ('%5.0f' % x[3]) if x[3] is not None else '    ?', x[4]))

# the jumps, from the frame record
frames = []
for l in gzip.open(run + '/detail.log.gz', 'rt', encoding='utf-8', errors='replace'):
    parts = [x.strip() for x in l.split('|')]
    h = parts[0].split()
    if len(h) < 2 or h[1] != 'f':
        continue
    try:
        t = float(h[0])
    except ValueError:
        continue
    for x in parts[1:]:
        w = x.split()
        if w and w[0] == '2' and len(w) > 6:
            try:
                frames.append((t, float(w[1]), float(w[2]), float(w[3]), int(w[6], 16), float(w[4])))
            except ValueError:
                pass
for k, (t0, kind, val) in sorted(begin.items()):
    if kind != 'j':
        continue
    fr = [f for f in frames if t0 - 0.05 <= f[0] <= t0 + 2.2]
    press = lift = land = None
    for i in range(1, len(fr)):
        if press is None and (fr[i][4] & 0x100) and not (fr[i - 1][4] & 0x100):
            press = i
        if press is not None and lift is None and fr[i][2] > fr[press][2] + 0.03:
            lift = i - 1
        if lift is not None and land is None and ((fr[i][4] & 0x1000) or not (fr[i][4] & 0x300)):
            land = i
    if press is None or lift is None or land is None:
        print('step %d jump with the stick at %.0f: not found in the frames (press %s lift %s land %s)' % (k, val, press, lift, land))
        continue
    d = lambda a, b: math.hypot(fr[b][1] - fr[a][1], fr[b][3] - fr[a][3])
    before = d(max(0, press - 6), press) / max(1e-3, fr[press][0] - fr[max(0, press - 6)][0])
    print('step %d jump with the stick at %4.0f: %.2f m/s before it; from the jump state to the ground again %.2f m in %d frames, of that %.2f m in the air (%d frames); '
          'height at the ends %.2f %.2f; body faced %.0f then %.0f' % (k, val, before, d(press, land), land - press, d(lift, land), land - lift, fr[lift][2], fr[land][2], fr[press][5], fr[land][5]))
