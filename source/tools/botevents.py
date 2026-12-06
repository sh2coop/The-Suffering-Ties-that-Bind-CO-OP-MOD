import re
import sys
# The computer partner's decisions in a test run (src/game/companion.cpp), without its periodic lines; the same
# line in a row is folded. With them: what the test's Player 1 did (ghost.cpp), saves, and Player 2 taken out or put.
#   python tools/botevents.py runs/<run>/log.txt [<from s> <to s>] [more words to keep ...]
path = sys.argv[1]
t0 = float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
t1 = float(sys.argv[3]) if len(sys.argv) > 3 else 1e9
more = sys.argv[4:]
skip = ('; at ', 'partner: at a thing Player 1 used', 'partner numbers', 'use trace', 'partner: follows Player 1', 'partner: stands by Player 1', 'partner: steps out of Player 1',
        'partner: Player 1 comes straight', 'partner: is blocked: tries', 'partner: jumps as Player 1 jumped', 'partner: goes to a door Player 1 went through',
        'partner: climbs a ladder', 'partner: at the foot of', 'partner: makes for Player 1', 'partner: waits a moment', 'partner: opens a door Player 1')
keep = ('partner:', 'ghost: ', 'exception', 'Checkpoint', "use of a thing is ended", 'is taken off the thing', 'no longer in the world', 'Player 2 is put', 'Player 2 is back',
        'Player 2 is down') + tuple(more)
drop = ('ghost: peace', 'ghost: ', )
last = None
n = 0
for l in open(path, encoding='utf-8', errors='replace'):
    m = re.match(r'\[ *([0-9.]+)\]', l)
    if not m:
        continue
    t = float(m.group(1))
    if t < t0 or t > t1:
        continue
    if not any(k in l for k in keep) or any(k in l for k in skip):
        continue
    if 'ghost: ' in l and (' on route ' in l or not any(k in l for k in ('put back', 'did not get', 'has the object', 'is over', 'is put') + tuple(more))):
        continue
    body = re.sub(r'^\[ *[0-9.]+\] \[\w+\] \[\w+\] ', '', l.rstrip())
    key = re.sub(r'[0-9.\-]+', '#', body)[:70]
    if key == last:
        n += 1
        continue
    if n:
        print('      (and %d more like it)' % n)
    n = 0
    last = key
    print('%8.2f %s' % (t, body[:300]))
if n:
    print('      (and %d more like it)' % n)
