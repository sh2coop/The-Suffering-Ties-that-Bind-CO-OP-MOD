import re
import sys
# botfights.py <runs folder> <run name> ...: what the computer partner did in a fight test (scripts/bot_cases.txt),
# from its session log: fights begun, how often its target's health was lower than in its line before, how often it
# went down, its teleports, its "stuck" lines and the exceptions. The same reading for every build's runs.
#   python tools/botfights.py runs f3_b03c f3_b05b
runs = sys.argv[1]
line_re = re.compile(r'^\[\s*([0-9.]+)\] \[(\w+)\] \[\w+\] (.*)$')
target_re = re.compile(r'target ([0-9A-F]{8}) \(health (-?[0-9.]+) of (-?[0-9.]+), ([0-9.]+) m\)')
for name in sys.argv[2:]:
    path = runs + '/' + name + '/log.txt'
    try:
        lines = open(path, encoding='utf-8', errors='replace').read().split(chr(10))
    except OSError:
        print(name, ': no log')
        continue
    fights = left = down = teleports = own_tp = stuck = exceptions = made = fires = 0
    last_target, last_health, taken, hurt_lines, target_lines = None, 0.0, 0.0, 0, 0
    first = last = None
    blocked = 0
    for raw in lines:
        m = line_re.match(raw)
        if not m:
            continue
        t, level, text = float(m.group(1)), m.group(2), m.group(3)
        if 'exception C0' in text:
            exceptions += 1
        if text.startswith('coop: Player 2 teleports to Player 1'):
            teleports += 1
        if not text.startswith('partner'):
            continue
        if first is None:
            first = t
        last = t
        if text.startswith('partner: fights an object of class'):
            fights += 1
        elif 'does not go down where it is' in text:
            left += 1
        elif text == 'partner: down: waits to come back':
            down += 1
        elif text.startswith('partner: stuck') or (text.startswith('partner: blocked') and ';' not in text):
            stuck += 1
        elif text == 'partner: fires at an enemy':
            fires += 1
        if 'teleport' in text and ';' not in text and 'numbers' not in text:
            own_tp += 1
        tm = target_re.search(text)
        if tm and tm.group(1) != '00000000':
            target_lines += 1
            cls, health = tm.group(1), float(tm.group(2))
            if cls == last_target and health < last_health - 0.5:
                taken += last_health - health
                hurt_lines += 1
            last_target, last_health = cls, health
        elif tm:
            last_target = None
    span = (last - first) if first is not None else 0
    print('%-10s partner lines over %3.0f s | fights begun %2d | "fires at an enemy" begun %2d | lines with a target %3d, in %2d of them its health was lower than in the one before (%.0f taken off in all) | '
          'targets left alone %d | down %d | teleports %d (%d lines of its own) | stuck or blocked lines %d | exceptions %d'
          % (name, span, fights, fires, target_lines, hurt_lines, taken, left, down, teleports, own_tp, stuck, exceptions))
