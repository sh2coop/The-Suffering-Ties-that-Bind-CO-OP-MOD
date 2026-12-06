import gzip
import math
import sys
# A player's frames from a run's detail record (src/game/detail.cpp): place, facing, the words at +0xB0 and +0xBC
# (his states), metres this frame, metres a second, and the angle between where he goes and where his camera looks.
#   python tools/botframes.py runs/<run> <who: 1 or 2> <from s> <to s> [every n-th frame]
run, who, t0, t1 = sys.argv[1], sys.argv[2], float(sys.argv[3]), float(sys.argv[4])
every = int(sys.argv[5]) if len(sys.argv) > 5 else 1
prev = None
n = 0
for l in gzip.open(run + '/detail.log.gz', 'rt', encoding='utf-8', errors='replace'):
    if ' f ' not in l[:16]:
        continue
    parts = [x.strip() for x in l.split('|')]
    head = parts[0].split()
    if len(head) < 2 or head[1] != 'f':
        continue
    try:
        t = float(head[0])
    except ValueError:
        continue
    if t < t0:
        prev = None
    if t > t1:
        break
    me = cam = None
    for x in parts[1:]:
        w = x.split()
        if w and w[0] == who:
            me = w
        if w and w[0] == 'c' + who:
            cam = w
    if not me:
        continue
    try:
        x, y, z = float(me[1]), float(me[2]), float(me[3])
    except ValueError:
        continue
    cur = (t, x, y, z)
    if t >= t0 and prev:
        dt = t - prev[0]
        dx, dz = x - prev[1], z - prev[3]
        d = math.hypot(dx, dz)
        ang = ''
        if cam and d > 1e-3:
            cx, cz = float(cam[4]), float(cam[6])
            c = math.hypot(cx, cz)
            if c > 1e-3:
                a = math.degrees(math.atan2(dx * cz - dz * cx, dx * cx + dz * cz))
                ang = '%6.1f' % a
        n += 1
        if n % every == 0:
            print('%8.3f %7.2f %6.2f %7.2f  face %5s  %s %s  step %.3f  %5.2f m/s  dy %+.3f  cam %s %s' % (
                t, x, y, z, me[4], me[5], me[6], d, d / dt if dt > 0 else 0, y - prev[2], ang, ' '.join(cam[4:7]) if cam else ''))
    prev = cur
