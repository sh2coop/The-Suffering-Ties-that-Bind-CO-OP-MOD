"""Reads session logs for first person that did not give the camera back: for each "Player N leaves first person" the
mode his camera has after it (3 = it follows him again, 0 = it was left where it stood), and whose hit was logged in
the same moment. usage: python fpstuck.py LOG [LOG ...] [--all]   (--all: the good ones too)"""
import re, sys

everything = '--all' in sys.argv
for path in [a for a in sys.argv[1:] if a != '--all']:
    lines = open(path, encoding='utf-8', errors='replace').read().split('\n')
    mode, leaves, stuck = {1: (3, 1), 2: (3, 1)}, 0, 0
    events = []
    for line in lines:
        m = re.match(r'\[\s*([\d.]+)\] \[\w+\] \[\w+\] (.*)', line)
        if not m: continue
        t, s = float(m.group(1)), m.group(2)
        if (g := re.match(r"coop: the game camera's mode is (\d+) \(was \d+; (\d+) on", s)): events.append((t, 'mode', 1, int(g.group(1)), int(g.group(2))))
        elif (g := re.match(r"coop: Player 2's camera: mode (\d+) \((\d+) on", s)): events.append((t, 'mode', 2, int(g.group(1)), int(g.group(2))))
        elif (g := re.match(r'coop: Player (\d) leaves first person \(state (\w+)', s)): events.append((t, 'leaves', int(g.group(1)), g.group(2), 0))
        elif 'hurt by' in s: events.append((t, 'hurt', 0, s[12:], 0))
    for i, (t, kind, who, a, b) in enumerate(events):
        if kind == 'mode': mode[who] = (a, b)
        if kind != 'leaves': continue
        leaves += 1
        now = mode[who]
        for t2, k2, w2, a2, b2 in events[i:]:  # (the mode's line can come a moment after)
            if t2 > t + 0.1: break
            if k2 == 'mode' and w2 == who: now = (a2, b2)
        near = '; '.join(a2 for t2, k2, _, a2, _ in events if k2 == 'hurt' and abs(t2 - t) < 0.05 and 'Player' in a2)
        if now[0] != 3: stuck += 1
        if now[0] != 3 or everything:
            print('  %9.3f Player %d leaves (state %s): mode %d, %d on its stack%s' % (t, who, a, *now, '  | ' + near if near else ''))
    if leaves: print('%s: %d times out of first person, %d without the camera back' % (path, leaves, stuck))
