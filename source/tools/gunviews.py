"""The views of a run over time, from its detail record (runs/PREFIX_<case>/detail.log.gz): spans of the views letter
(A one player, S split, C split with the seat view, O one view; p paused, m stopped), with whether Player 1 was on a
mount (his state word's bit 0x200000) in each. On the truck ride of 04a an "S" span with Player 1 mounted means
Player 2 was in the street with his own view.   usage: python tools/gunviews.py PREFIX [case...]"""
import glob, gzip, os, sys

proj = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
prefix, only = sys.argv[1], sys.argv[2:]
for d in sorted(glob.glob(os.path.join(proj, 'runs', prefix + '_*'))):
    name = os.path.basename(d)[len(prefix) + 1:]
    det = os.path.join(d, 'detail.log.gz')
    if (only and name not in only) or not os.path.isfile(det): continue
    spans, cur = [], None
    try:
        with gzip.open(det, 'rt', errors='replace') as f:
            for line in f:
                q = line.split(' | ')
                h = q[0].split()
                if len(h) < 5 or h[1] != 'f' or not h[2].isdigit(): continue
                t = float(h[0])
                p1 = q[1].split() if len(q) > 1 else []
                mounted = len(p1) > 6 and p1[0] == '1' and (int(p1[6], 16) & 0x200000) != 0
                key = (h[4][0], 'on a mount' if mounted else 'on foot')
                if cur is None or cur[0] != key:
                    if cur: spans.append(cur)
                    cur = [key, t, t]
                cur[2] = t
    except (EOFError, OSError):
        pass
    if cur: spans.append(cur)
    # short spans are joined to the text only when they matter: all are shown, the shortest ones marked
    print('== ' + name)
    print('   ' + '; '.join('%s %s %.0f-%.0f%s' % (k[0], k[1], a, b, ' (%.2f s)' % (b - a) if b - a < 1 else '') for k, a, b in spans))
