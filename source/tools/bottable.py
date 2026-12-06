import os
import re
import subprocess
import sys
# bottable.py <run> [<run> ...]: one row per run of the computer partner's tests with the numbers that are compared
# between builds, as a table for the notes. It reads them out of tools/botsum.py and tools/botview.py (Player 2's
# view), so a number here is the number those print.
#   python tools/bottable.py before2_building x2_building z1_building
here = os.path.dirname(os.path.abspath(__file__))
proj = os.path.dirname(here)


def out_of(args):
    r = subprocess.run([sys.executable] + args, cwd=proj, capture_output=True, text=True, encoding='utf-8', errors='replace')
    return r.stdout + r.stderr


def find(pattern, text, default='?'):
    m = re.search(pattern, text)
    return m.group(1) if m else default


print('| run | from Player 1 (average, most) | within 4 m, 8 m | pushing, of its moving (longest) | teleports (its own) '
      '| in his way | sharp turns a minute | view: changes of direction a minute (larger) |')
print('|---|---|---|---|---|---|---|---|')
for run in sys.argv[1:]:
    s = out_of([os.path.join(here, 'botsum.py'), run])
    v = out_of([os.path.join(here, 'botview.py'), os.path.join('runs', run), '2'])
    print('| %s | %s m, %s m | %s%%, %s%% | %s%% (%s s) | %s (%s) | %s s | %s | %s (%s) |' % (
        run,
        find(r'from Player 1: ([0-9.]+) m on average', s), find(r'at most ([0-9.]+) m', s),
        find(r'within 4 m ([0-9]+)%', s), find(r'within 8 m ([0-9]+)%', s),
        find(r'\(([0-9.]+)% of its moving\)', s), find(r'the longest ([0-9.]+) s', s),
        find(r'teleports ([0-9]+) \(', s), find(r'([0-9]+) of its own', s),
        find(r'makes no way\): ([0-9.]+) s', s),
        find(r'([0-9.]+) sharp turns a minute', s),
        find(r'changed direction ([0-9.]+) times a minute', v), find(r'\(([0-9.]+) of them with 15 degrees', v)))
