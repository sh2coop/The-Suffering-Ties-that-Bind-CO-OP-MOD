"""heaphist.py <dump or history file> [--at ADDRESS] [--frames FIRST LAST] [--thread ID] [--tail N] [--who CODE]:
the history of the game's heap that the heap record (S2_HEAP_RECORD=1) writes beside a crash report
(<dump>.heap-history.bin): every block asked for (+), given back (-) and made longer (~), with the frame, the
milliseconds since the start, the thread and the code addresses on the stack.
  no option      how many calls, by thread and kind, and the findings
  --at ADDRESS   every block that held the address, from when it was asked for to when it was given back
  --frames A B   every call in those frames
  --thread ID    only that thread's calls (hex, as in the log)
  --who CODE     only calls with that code address on the stack (hex)
  --tail N       the last N calls"""
import struct
import sys

args = sys.argv[1:]
path = args[0]
if not path.endswith('.heap-history.bin'):
    path += '.heap-history.bin'


def opt(name, n=1):
    if name not in args:
        return None
    i = args.index(name)
    return args[i + 1:i + 1 + n]


d = open(path, 'rb').read()
assert d[:7] == b'S2HEAP1', 'not a heap history'
esize, ring = struct.unpack_from('<II', d, 8)
count, = struct.unpack_from('<Q', d, 16)
held = min(count, ring)
start = count % ring if count > ring else 0
KIND = {1: '+', 2: '-', 3: '~', 4: '!'}


def events():
    for k in range(held):
        i = (start + k) % ring
        at, size, other, frame, ms, thread, kind, flags = struct.unpack_from('<IIIIIHBB', d, 24 + i * esize)
        who = struct.unpack_from('<6I', d, 24 + i * esize + 24)
        yield count - held + k, at, size, other, frame, ms, thread, kind, flags, who


def line(e):
    n, at, size, other, frame, ms, thread, kind, flags, who = e
    what = {1: 'asked for   %08X  %6X bytes' % (at, size),
            2: 'given back  %08X  %6X bytes%s' % (at, size, ' (the heap refused)' if flags & 1 else ''),
            3: 'made longer %08X  %6X bytes, it was at %08X' % (at, size, other),
            4: 'A FINDING at %08X' % at}.get(kind, 'kind %d' % kind)
    return '%9d  frame %6d  %8.3f s  thread %2X  %s   from %s' % (n, frame, ms / 1000.0, thread, what, ' '.join('%06X' % w for w in who if w))


thread = int(opt('--thread')[0], 16) if opt('--thread') else None
who_want = int(opt('--who')[0], 16) if opt('--who') else None


def wanted(e):
    return (thread is None or e[6] == thread) and (who_want is None or who_want in e[9])


print('%d calls written down in all, the last %d are in the file' % (count, held))
if opt('--at'):
    addr = int(opt('--at')[0], 16)
    mine = set()
    for e in events():
        n, at, size, other, frame, ms, th, kind, flags, who = e
        if kind == 1 and at and at <= addr < at + max(size, 1):
            mine.add(at)
            print(line(e))
        elif kind == 2 and at in mine:
            mine.discard(at)
            print(line(e))
        elif kind == 3:
            holds = at and at <= addr < at + max(size, 1)
            if other in mine or holds:
                mine.discard(other)
                if holds:
                    mine.add(at)
                print(line(e))
        elif kind == 4 and at and abs(at - addr) < 0x400:
            print(line(e))
elif opt('--frames', 2):
    a, b = [int(x) for x in opt('--frames', 2)]
    for e in events():
        if a <= e[4] <= b and wanted(e):
            print(line(e))
elif opt('--tail'):
    n = int(opt('--tail')[0])
    out = [e for e in events() if wanted(e)]
    for e in out[-n:]:
        print(line(e))
else:
    by = {}
    first = last = None
    for e in events():
        if first is None:
            first = e
        last = e
        if not wanted(e):
            continue
        by[(e[6], e[7])] = by.get((e[6], e[7]), 0) + 1
        if e[7] == 4:
            print(line(e))
    if first:
        print('from frame %d (%.3f s) to frame %d (%.3f s)' % (first[4], first[5] / 1000.0, last[4], last[5] / 1000.0))
    for (th, kind), n in sorted(by.items()):
        print('thread %2X  %s  %d' % (th, {1: 'asked for', 2: 'given back', 3: 'made longer', 4: 'findings'}.get(kind, kind), n))
