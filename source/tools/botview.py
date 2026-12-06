import gzip
import math
import os
import sys
# How a player's view turns, from a detail record (src/game/detail.cpp): to put the computer partner's view beside
# a person's. Read at twenty places a second, so that uneven frames do not count as turning.
#   python tools/botview.py <run folder or detail.log.gz> <who: 1 or 2> [<from s> <to s>]
#   python tools/botview.py <...> <who> at <x> <y> <z> <seconds>     (from the first frame he stands at that place)
#   ... list     (as the last word: each change of direction of 15 degrees or more both ways, with its second)
# It prints: the seconds read, how much of them the view turned (10 degrees a second or more), the degrees turned in
# all, how often a minute it began to turn, how often a minute it changed direction (a turn of 3 degrees or more one
# way, and within 0.6 s one of 3 degrees or more the other way), how many of those were turns of 15 degrees or more
# both ways, and the mean change of its rate from one twentieth of a second to the next (degrees a second); and of
# those larger changes of direction, how many had a turn he made standing.
listing = sys.argv[-1] == 'list'
if listing:
    sys.argv.pop()
src, who = sys.argv[1], sys.argv[2]
if os.path.isdir(src):
    src = os.path.join(src, 'detail.log.gz')
t0, t1, place, length = 0.0, 1e9, None, 0.0
if len(sys.argv) > 3 and sys.argv[3] == 'at':
    place = tuple(float(v) for v in sys.argv[4:7])
    length = float(sys.argv[7])
elif len(sys.argv) > 4:
    t0, t1 = float(sys.argv[3]), float(sys.argv[4])

frames = []  # (seconds, yaw in degrees, x, z)
for l in gzip.open(src, 'rt', encoding='utf-8', errors='replace'):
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
    if frames and t < frames[-1][0] - 1.0 and place is None:
        frames = []  # (the record began anew)
    me = cam = None
    for x in parts[1:]:
        w = x.split()
        if w and w[0] == who:
            me = w
        elif w and w[0] == 'c' + who:
            cam = w
    if not me or not cam or len(cam) < 7:
        continue
    try:
        x, y, z = float(me[1]), float(me[2]), float(me[3])
        cx, cz = float(cam[4]), float(cam[6])
    except ValueError:
        continue
    if place is not None and t1 > 1e8:
        if math.dist((x, y, z), place) < 0.05:
            t0, t1 = t, t + length
        else:
            continue
    if t < t0:
        continue
    if t > t1:
        break
    if math.hypot(cx, cz) < 1e-3:
        continue
    frames.append((t, math.degrees(math.atan2(cx, cz)), x, z))

if len(frames) < 40:
    print(src, ': no frames of player', who, 'there')
    sys.exit(0)

# the yaw unwrapped, and the frames in which he was put somewhere (the view jumps with him: not a turn)
step = 0.05
yaw_sum, last_yaw = frames[0][1], frames[0][1]
unwrapped = []
for f in frames:
    d = (f[1] - last_yaw + 180.0) % 360.0 - 180.0
    yaw_sum += d
    last_yaw = f[1]
    unwrapped.append(yaw_sum)
t = frames[0][0]
puts = set()
for k in range(1, len(frames)):
    if math.hypot(frames[k][2] - frames[k - 1][2], frames[k][3] - frames[k - 1][3]) > 1.0 or frames[k][0] - frames[k - 1][0] > 0.5:
        puts.add(k)
samples = []
k = 0
while t <= frames[-1][0]:
    while k + 1 < len(frames) and frames[k + 1][0] <= t:
        k += 1
    if k + 1 < len(frames):
        a, b = frames[k], frames[k + 1]
        u = (t - a[0]) / (b[0] - a[0]) if b[0] > a[0] else 0.0
        samples.append((unwrapped[k] + (unwrapped[k + 1] - unwrapped[k]) * u, (k + 1) in puts, a[2] + (b[2] - a[2]) * u, a[3] + (b[3] - a[3]) * u))
    t += step

rates = []
for n in range(1, len(samples)):
    if samples[n][1] or samples[n - 1][1]:
        rates.append(None)
    else:
        rates.append((samples[n][0] - samples[n - 1][0]) / step)
seconds = sum(1 for r in rates if r is not None) * step
turning = sum(1 for r in rates if r is not None and abs(r) >= 10.0) * step
turned = sum(abs(r) * step for r in rates if r is not None)
change = [abs(rates[n] - rates[n - 1]) for n in range(1, len(rates)) if rates[n] is not None and rates[n - 1] is not None]
# turns: runs of the same direction at 10 degrees a second or more
turns = []  # (begin index, end index, degrees with its sign)
n = 0
while n < len(rates):
    r = rates[n]
    if r is None or abs(r) < 10.0:
        n += 1
        continue
    s = 1 if r > 0 else -1
    m, deg = n, 0.0
    while m < len(rates) and rates[m] is not None and abs(rates[m]) >= 10.0 and (rates[m] > 0) == (s > 0):
        deg += rates[m] * step
        m += 1
    turns.append((n, m, deg))
    n = m
starts = sum(1 for a in turns if abs(a[2]) >= 3.0)


def standing(turn):
    # (for more than half of the turn he made less than half a metre a second, taken over a fifth of a second)
    still = 0
    for i in range(turn[0], turn[1]):
        i0, i1 = max(0, i - 2), min(len(samples) - 1, i + 2)
        if math.hypot(samples[i1][2] - samples[i0][2], samples[i1][3] - samples[i0][3]) < 0.5 * (i1 - i0) * step:
            still += 1
    return still * 2 > turn[1] - turn[0]


reversals = big = 0
kinds = {'both on the move': 0, 'the first standing, the second on the move': 0, 'the first on the move, the second standing': 0, 'both standing': 0}
for a, b in zip(turns, turns[1:]):
    if (a[2] > 0) != (b[2] > 0) and (b[0] - a[1]) * step < 0.6 and abs(a[2]) >= 3.0 and abs(b[2]) >= 3.0:
        if all(r is not None for r in rates[a[1]:b[0]]):
            reversals += 1
            if abs(a[2]) >= 15.0 and abs(b[2]) >= 15.0:
                big += 1
                sa, sb = standing(a), standing(b)
                kinds['both standing' if sa and sb else 'the first standing, the second on the move' if sa else 'the first on the move, the second standing' if sb else 'both on the move'] += 1
                if listing:
                    print('  %8.2f s: %+6.1f degrees in %.2f s (%s), then %+6.1f in %.2f s (%s)' % (frames[0][0] + (a[0] + 1) * step, a[2], (a[1] - a[0]) * step,
                                                                                            'standing' if sa else 'on the move', b[2], (b[1] - b[0]) * step, 'standing' if sb else 'on the move'))
mins = seconds / 60.0 if seconds > 0 else 1.0
print('%s, player %s, %.0f to %.0f s: %.0f s read; the view turned in %.0f%% of them, %.0f degrees in all (%.0f a minute); '
      'it began a turn %.1f times a minute and changed direction %.1f times a minute (%.1f of them with 15 degrees or more both ways); '
      'its rate changed by %.1f degrees a second from one twentieth of a second to the next, on average'
      % (os.path.basename(os.path.dirname(src)) or src, who, frames[0][0], frames[-1][0], seconds, 100.0 * turning / seconds if seconds else 0,
         turned, turned / mins, starts / mins, reversals / mins, big / mins, sum(change) / len(change) if change else 0))
print('   of the %d changes of direction with 15 degrees or more both ways: %s' % (big, ', '.join('%d %s' % (v, k) for k, v in kinds.items())))
