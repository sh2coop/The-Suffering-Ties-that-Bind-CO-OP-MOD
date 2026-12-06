import gzip
import sys
# botthing.py <run folder> <from> <to> <handle>[,<handle>...] [<step>]: both players' places every <step> seconds
# (0.1 unless given) and every object line of the named things, from a run's detail record. Made for the doors of
# the computer partner's tests: the door of level 03c is the objects 11 and C7A, and the word after an object's
# handle in its line shows the door's use going on and ending.
#   python tools\botthing.py runs\y4_uses 135 142 11,C7A
run, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
things = set(x.strip().upper() for x in sys.argv[4].split(',') if x.strip())
step = float(sys.argv[5]) if len(sys.argv) > 5 else 0.1
last = -1e9
for l in gzip.open(run + '/detail.log.gz', 'rt', encoding='utf-8', errors='replace'):
    w = l.split()
    if len(w) < 3:
        continue
    try:
        t = float(w[0])
    except ValueError:
        continue
    if t < t0:
        continue
    if t > t1:
        break
    if w[1] == 'o' and w[2].upper() in things:
        print('      ', l.rstrip()[:120])
    elif w[1] == 'f' and t - last >= step:
        last = t
        parts = [x.strip() for x in l.split('|')]
        p = {}
        for x in parts[1:]:
            v = x.split()
            if v and v[0] in ('1', '2'):
                p[v[0]] = ' '.join(v[1:4])
        print('%8.2f  P1 %-22s  P2 %-22s' % (t, p.get('1', '-'), p.get('2', '-')))
