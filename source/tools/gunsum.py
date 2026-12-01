"""What happened in each run of a gun test matrix (tools/matrix.ps1 with scripts/gun/cases.txt), one block a run.
usage: python tools/gunsum.py PREFIX [case names...]   (reads runs/PREFIX_<case>/log.txt)   --lines: the lines behind it"""
import glob, os, re, sys

proj = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..')
args = [a for a in sys.argv[1:] if not a.startswith('--')]
show = '--lines' in sys.argv
prefix, only = args[0], args[1:]
T = re.compile(r'^\[\s*([\d.]+)\] \[(\w+)\] \[t\w+\] (.*)$')
keep = re.compile(r"spot:|uses a mounted|one view|views:|driver's view|is down|goes down|is back|teleport|is dead|dies|died|killed|"
                  r"level: a level|form|refused|cannot use|paused|resume|could not|bad read|freeze|exception|assert|trap|"
                  r"Player 2 is (out|gone|put)|put beside|comes back|is put|first person|carried", re.I)
drop = re.compile(r'starts a behaviour|hits:|flashlight|piece of the 2D|stand-in is handed|HD sound|picture over|^perf|^pace|^input|^open |^missing ')
for d in sorted(glob.glob(os.path.join(proj, 'runs', prefix + '_*'))):
    name = os.path.basename(d)[len(prefix) + 1:]
    log = os.path.join(d, 'log.txt')
    if (only and name not in only) or not os.path.isfile(log): continue
    lines, last_t = [], 0.0
    on = {1: None, 2: None}  # since when a player is in Interact
    spans = {1: [], 2: []}
    bad, states, end = [], {}, ''
    for raw in open(log, encoding='utf-8', errors='replace'):
        m = T.match(raw.rstrip('\n'))
        if not m: continue
        t, level, text = float(m.group(1)), m.group(2), m.group(3)
        last_t = t
        if level in ('error', 'warn', 'warning', 'critical') and not re.search(r'HD textures|dsound: exports', text): bad.append('%.1f %s: %s' % (t, level, text[:150]))
        f = re.match(r'flags: frame \d+: Player (\d) \+B0 \w+ \+BC (\w+) \w+ \[([^\]]*)\]', text)
        if f:
            who, names = int(f.group(1)), f.group(3)
            states[who] = names
            inter = 'Interact' in names
            if inter and on[who] is None: on[who] = t
            if not inter and on[who] is not None: spans[who].append((on[who], t)); on[who] = None
            continue
        if text.startswith('state: '): end = text[:150]; continue
        if drop.search(text): continue
        if not re.match(r'(coop|spot|level|put|menu|freeze report|crash)\b', text) or re.search(r'coop: (Player \w+ made|Player [0-9A-F]{8}:|second object|view camera|Camera object|the timer|a chain)', text): continue
        if keep.search(text): lines.append('%7.1f  %s' % (t, text[:170]))
    for who in (1, 2):
        if on[who] is not None: spans[who].append((on[who], last_t))
    span = lambda s: ', '.join('%.0f-%.0f' % x for x in s) or 'never'
    print('== %s (log to %.0f s)' % (name, last_t))
    print('   on a mount (Interact): Player 1 %s; Player 2 %s' % (span(spans[1]), span(spans[2])))
    print('   at the end: P1 [%s] P2 [%s] | %s' % (states.get(1, '?'), states.get(2, '?'), end[end.find(';', end.find('Player 2')) + 2:]))
    for b in bad[:6]: print('   !! ' + b)
    if show:
        for l in lines[:60]: print('   ' + l)
