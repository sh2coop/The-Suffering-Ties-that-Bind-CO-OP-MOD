"""spinloops.py: loops in the game's code that only read memory and test it, again and again, until it changes:
waits for another thread that never pause (on the console's one processor the other thread cuts in; on a PC both
run, and where the title's threads take turns such a loop must give its turn up, kernel/gate.h).
A loop is listed when a conditional jump goes back at most 6 instructions and everything from its target to the jump
only loads, masks, tests and compares (no call, no store, no counter)."""
import glob
import os
import re

gen = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'generated', 'game')
plain = re.compile(r'^(mov|movzx|movsx) (e?[abcd]x|[abcd][lh]|e[sd]i|[sd]i), (byte ptr |word ptr |dword ptr )?\[|^(and|test|cmp) |^(mov) (e?[abcd]x|[abcd][lh]), (e?[abcd]x|[abcd][lh]|e[sd]i)$|^mov e[sd]i, e[sd]i$|^nop|^lea esp, \[esp\]')
found = []
for path in sorted(glob.glob(os.path.join(gen, 'x86_recomp.*.cpp'))):
    s = open(path, encoding='utf-8', errors='replace').read()
    for fm in re.finditer(r'^X86_FUNC\(__imp__sub_([0-9A-F]{8})\)', s, re.M):
        end = s.find('\nX86_FUNC(', fm.end())
        body = s[fm.end(): end if end > 0 else None]
        ins = [(int(m.group(1), 16), m.group(2)) for m in re.finditer(r'^\t// ([0-9A-F]{8}) (.*)', body, re.M)]
        index = {a: i for i, (a, t) in enumerate(ins)}
        for i, (a, t) in enumerate(ins):
            m = re.match(r'^j(?!mp)\w+ 0x([0-9A-F]{8})$', t)
            if not m:
                continue
            to = int(m.group(1), 16)
            if to > a or to not in index or i - index[to] > 6:
                continue
            loop = ins[index[to]: i]
            if not loop or not all(plain.match(x[1]) for x in loop):
                continue
            if not any('[' in x[1] for x in loop):
                continue
            # the tested value must come from memory every time round, not from a register set before the loop
            found.append((fm.group(1), to, a, '; '.join(x[1] for x in loop) + '; ' + t))
for func, to, a, text in found:
    print('%s  loop %06X..%06X  %s' % (func[2:], to, a, text))
print(len(found), 'loops')
