"""heapwalk.py <dump> [--heap 4D0000] [--at ADDRESS] [--free] [--all]: walks the game's heap in the memory a crash
report keeps beside it (<dump>.game-memory.bin), block by block and free list by free list, and says what does not
fit. --at: the blocks round an address. --free: every free block. --all: every block.

The heap is XAPI's (in the game's code): a block's header is 16 bytes (size in 16s at +0, the size of the block
before it at +2, the segment's number at +4, flags at +5: 1 in use, 0x10 the last before memory that is not
committed; a free block's two list words at +8 and +0xC), what the game gets begins after it. The heap at 0x4D0000:
its segments at +0x60 (up to 64), the free lists' heads at +0x180 + 8 * (size in 16s) for sizes under 128 and list
0 for longer ones. A segment's record lies 16 bytes into it: the first block at +0x28 of the segment, the end at
+0x2C, the list of what is not committed at +0x38 (next, address, bytes)."""
import struct
import sys

args = sys.argv[1:]
dump = args[0]
heap = 0x4D0000
at_want = None
if '--heap' in args:
    heap = int(args[args.index('--heap') + 1], 16)
if '--at' in args:
    at_want = int(args[args.index('--at') + 1], 16)
gm = open(dump + '.game-memory.bin', 'rb').read() if not dump.endswith('.bin') else open(dump, 'rb').read()
assert gm[:6] == b'S2MEM1'
n, = struct.unpack_from('<I', gm, 8)
pieces = []
for k in range(n):
    gbase, gsize, goff = struct.unpack_from('<IIQ', gm, 12 + k * 16)
    pieces.append((gbase, gsize, goff))
pieces.sort()


def there(a, size=4):
    for gbase, gsize, goff in pieces:
        if gbase <= a and a + size <= gbase + gsize:
            return goff + a - gbase
    return None


def r32(a):
    o = there(a)
    return struct.unpack_from('<I', gm, o)[0] if o is not None else None


def r16(a):
    o = there(a, 2)
    return struct.unpack_from('<H', gm, o)[0] if o is not None else None


def r8(a):
    o = there(a, 1)
    return gm[o] if o is not None else None


problems = []
blocks = []  # (header, units, flags, segment)
print('heap %08X: signature %08X, flags %08X, force flags %08X' % (heap, r32(heap + 0x10) or 0, r32(heap + 0x14) or 0, r32(heap + 0x18) or 0))
for s in range(64):
    seg = r32(heap + 0x60 + s * 4)
    if not seg:
        continue
    first, end = r32(seg + 0x28), r32(seg + 0x2C)
    ucr = r32(seg + 0x38)
    gaps = {}
    k = 0
    while ucr and k < 1000:
        gaps[r32(ucr + 4)] = r32(ucr + 8)
        ucr = r32(ucr)
        k += 1
    print('segment %d at %08X: signature %08X, first block %08X, end %08X, %d pages not committed in %d ranges (%s)' % (
        s, seg, r32(seg + 0x10) or 0, first, end, r32(seg + 0x30) or 0, r32(seg + 0x34) or 0,
        ' '.join('%08X+%X' % (a, b) for a, b in sorted(gaps.items()))))
    e = first
    before = None
    count = 0
    while e < end:
        if e in gaps:
            e += gaps[e]
            before = None
            continue
        if there(e, 16) is None:
            problems.append('segment %d: the walk reached %08X, which is not in the memory kept' % (s, e))
            break
        units, prev, segn, flags = r16(e), r16(e + 2), r8(e + 4), r8(e + 5)
        if units == 0:
            problems.append('segment %d: a header with no length at %08X (%s)' % (s, e, gm[there(e, 16):there(e, 16) + 16].hex()))
            break
        if before is not None and prev != before:
            problems.append('segment %d: block %08X says the block before it has %X units, it has %X' % (s, e, prev, before))
        if segn != s:
            problems.append('segment %d: block %08X says segment %d' % (s, e, segn))
        blocks.append((e, units, flags, s))
        count += 1
        before = units
        if flags & 0x10:
            nxt = e + units * 16
            if nxt in gaps:
                e = nxt + gaps[nxt]
                before = None
                continue
            if nxt != end:
                problems.append('segment %d: block %08X is marked the last before a gap, and no gap or end follows at %08X' % (s, e, nxt))
                e = nxt
                continue
            break
        e += units * 16
    print('   %d blocks' % count)

by_header = {b[0]: b for b in blocks}
free_seen = set()
for i in range(128):
    head = heap + 0x180 + i * 8
    e = r32(head)
    k = 0
    back = head
    while e is not None and e != head and k < 100000:
        hdr = e - 8
        if there(hdr, 16) is None:
            problems.append('free list %d: an entry at %08X is not in the memory kept (reached from %08X)' % (i, e, back))
            break
        b = by_header.get(hdr)
        if b is None:
            problems.append('free list %d: %08X is in the list and no block begins there (header %s)' % (i, hdr, gm[there(hdr, 16):there(hdr, 16) + 16].hex()))
        else:
            if b[2] & 1:
                problems.append('free list %d: block %08X is in the list and marked in use' % (i, hdr))
            if i and b[1] != i:
                problems.append('free list %d: block %08X has %X units' % (i, hdr, b[1]))
            if not i and b[1] < 128:
                problems.append('free list 0: block %08X has only %X units' % (hdr, b[1]))
        if r32(e + 4) != back:
            problems.append('free list %d: block %08X points back to %08X, it was reached from %08X' % (i, hdr, r32(e + 4) or 0, back))
        free_seen.add(hdr)
        back = e
        e = r32(e)
        k += 1
    if e is None:
        problems.append('free list %d: a link from %08X leads out of the memory kept' % (i, back))
for b in blocks:
    if not (b[2] & 1) and b[0] not in free_seen:
        problems.append('block %08X (%X units) is free and in no free list (its list words: %08X %08X)' % (b[0], b[1], r32(b[0] + 8) or 0, r32(b[0] + 12) or 0))
used = sum(1 for b in blocks if b[2] & 1)
print('%d blocks in use, %d free (%d in the free lists)' % (used, len(blocks) - used, len(free_seen)))
print('%d things do not fit' % len(problems))
for p in problems[:60]:
    print('  ', p)
if '--free' in args or '--all' in args:
    for b in blocks:
        if '--all' in args or not (b[2] & 1):
            print('%08X %6X bytes %s flags %02X' % (b[0], b[1] * 16, 'in use' if b[2] & 1 else 'FREE  ', b[2]))
if at_want is not None:
    blocks.sort()
    for i, b in enumerate(blocks):
        if b[0] <= at_want < b[0] + b[1] * 16:
            for q in blocks[max(0, i - 3): i + 4]:
                mark = '  <-- holds %08X (+%X from its header)' % (at_want, at_want - q[0]) if q is b else ''
                o = there(q[0], 16)
                print('%08X %6X bytes %s flags %02X  header %s%s' % (q[0], q[1] * 16, 'in use' if q[2] & 1 else 'FREE  ', q[2], gm[o:o + 16].hex(), mark))
            break
    else:
        print('%08X lies in no block of the heap' % at_want)
