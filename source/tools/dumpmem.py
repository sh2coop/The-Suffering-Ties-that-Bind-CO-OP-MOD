"""dumpmem.py <dump> <guest address hex> <bytes hex> [--words]: guest memory from a minidump (the guest's memory is
mapped at host 0x100000000 + address), as hex lines with ASCII, or as dwords with floats."""
import struct
import sys

dump, addr, size = sys.argv[1], int(sys.argv[2], 16), int(sys.argv[3], 16)
words = '--words' in sys.argv
d = open(dump, 'rb').read()
sig, ver, nstreams, dir_rva = struct.unpack_from('<IIII', d, 0)
streams = {}
for n in range(nstreams):
    t, sz, rva = struct.unpack_from('<III', d, dir_rva + n * 12)
    streams[t] = (rva, sz)
ranges = []
if 9 in streams:
    rva, sz = streams[9]
    n, base_rva = struct.unpack_from('<QQ', d, rva)
    at = base_rva
    for k in range(n):
        start, dsize = struct.unpack_from('<QQ', d, rva + 16 + k * 16)
        ranges.append((start, dsize, at))
        at += dsize
if 5 in streams:
    rva, sz = streams[5]
    n, = struct.unpack_from('<I', d, rva)
    for k in range(n):
        start, dsize, drva = struct.unpack_from('<QII', d, rva + 4 + k * 16)
        ranges.append((start, dsize, drva))


# the game's own memory, written beside the dump since 2026-11-29 (<dump>.game-memory.bin: "S2MEM1", the number of
# pieces, then guest address, length and file offset of each)
import os
gm = None
gm_ranges = []
if os.path.exists(dump + '.game-memory.bin'):
    gm = open(dump + '.game-memory.bin', 'rb').read()
    if gm[:6] == b'S2MEM1':
        n, = struct.unpack_from('<I', gm, 8)
        for k in range(n):
            gbase, gsize, goff = struct.unpack_from('<IIQ', gm, 12 + k * 16)
            gm_ranges.append((gbase, gsize, goff))


def read(a, n):
    for gbase, gsize, goff in gm_ranges:
        if gbase <= a < gbase + gsize:
            n = min(n, gbase + gsize - a)
            return gm[goff + a - gbase: goff + a - gbase + n]
    host = 0x100000000 + a
    for start, dsize, at in ranges:
        if start <= host < start + dsize:
            n = min(n, start + dsize - host)
            return d[at + host - start: at + host - start + n]
    return b''


if '--ranges' in sys.argv:
    for gbase, gsize, goff in gm_ranges:
        print('game memory file: guest %08X + %X' % (gbase, gsize))
    for start, dsize, at in sorted(ranges):
        if 0x100000000 <= start < 0x200000000:
            print('guest %08X + %X' % (start - 0x100000000, dsize))
    sys.exit(0)
b = read(addr, size)
print('read', len(b), 'bytes at guest %08X' % addr)
if words:
    for o in range(0, len(b) - 3, 4):
        v, = struct.unpack_from('<I', b, o)
        f, = struct.unpack_from('<f', b, o)
        print('%08X: %08X  %12.4f' % (addr + o, v, f if abs(f) < 1e9 else 0.0))
else:
    for o in range(0, len(b), 16):
        row = b[o:o + 16]
        print('%08X: %-48s %s' % (addr + o, ' '.join('%02X' % c for c in row), ''.join(chr(c) if 32 <= c < 127 else '.' for c in row)))
