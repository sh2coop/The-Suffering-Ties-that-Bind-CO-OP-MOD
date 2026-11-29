"""dumpchain.py <dump> [--rel <release dir>]: the chain of recompiled game routines the crashed thread was in, from
the host stack at the exception (return addresses into Suffering2.dll, nearest first), with the offsets."""
import bisect
import os
import struct
import sys

args = sys.argv[1:]
rel = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'out', 'build', 'release')  # the build tree beside this folder
dump = None
i = 0
while i < len(args):
    if args[i] == '--rel':
        rel = args[i + 1]
        i += 2
    else:
        dump = args[i]
        i += 1
d = open(dump, 'rb').read()
sig, ver, nstreams, dir_rva = struct.unpack_from('<IIII', d, 0)
streams = {}
for n in range(nstreams):
    t, size, rva = struct.unpack_from('<III', d, dir_rva + n * 12)
    streams[t] = (rva, size)
print('streams:', sorted(streams))


def mdstring(rva):
    n, = struct.unpack_from('<I', d, rva)
    return d[rva + 4: rva + 4 + n].decode('utf-16le')


modules = []
rva, size = streams[4]
count, = struct.unpack_from('<I', d, rva)
for n in range(count):
    base, msize, chk, ts, name_rva = struct.unpack_from('<QIIII', d, rva + 4 + n * 108)
    modules.append((base, msize, os.path.basename(mdstring(name_rva))))


def exports(path):
    b = open(path, 'rb').read()
    pe = struct.unpack_from('<I', b, 0x3C)[0]
    nsec = struct.unpack_from('<H', b, pe + 6)[0]
    opt = pe + 24
    magic = struct.unpack_from('<H', b, opt)[0]
    ddir = opt + (112 if magic == 0x20B else 96)
    exp_rva = struct.unpack_from('<I', b, ddir)[0]
    secs = []
    so = opt + struct.unpack_from('<H', b, pe + 20)[0]
    for n in range(nsec):
        vsize, va, rsize, raw = struct.unpack_from('<IIII', b, so + n * 40 + 8)
        secs.append((va, max(vsize, rsize), raw))

    def off(r):
        for va, sz, raw in secs:
            if va <= r < va + sz:
                return raw + r - va
        raise ValueError(hex(r))
    e = off(exp_rva)
    nfunc, nname = struct.unpack_from('<II', b, e + 20)
    afunc, aname, aord = struct.unpack_from('<III', b, e + 28)
    out = []
    for n in range(nname):
        nr = struct.unpack_from('<I', b, off(aname) + n * 4)[0]
        o = struct.unpack_from('<H', b, off(aord) + n * 2)[0]
        fr = struct.unpack_from('<I', b, off(afunc) + o * 4)[0]
        s = off(nr)
        out.append((fr, b[s: b.index(b'\0', s)].decode()))
    out.sort()
    return out


ex = exports(os.path.join(rel, 'Suffering2.dll'))
ex_at = [e[0] for e in ex]


def where(a):
    for base, msize, name in modules:
        if base <= a < base + msize:
            r = a - base
            if name.lower() == 'suffering2.dll':
                k = bisect.bisect_right(ex_at, r) - 1
                if k >= 0:
                    return '%s+0x%X' % (ex[k][1].replace('__imp__', 'imp:'), r - ex[k][0])
            return '%s+0x%X' % (name, r)
    return None


# the memory ranges of the dump
ranges = []
if 9 in streams:
    rva, size = streams[9]
    n, base_rva = struct.unpack_from('<QQ', d, rva)
    at = base_rva
    for k in range(n):
        start, dsize = struct.unpack_from('<QQ', d, rva + 16 + k * 16)
        ranges.append((start, dsize, at))
        at += dsize
if 5 in streams:
    rva, size = streams[5]
    n, = struct.unpack_from('<I', d, rva)
    for k in range(n):
        start, dsize, drva = struct.unpack_from('<QII', d, rva + 4 + k * 16)
        ranges.append((start, dsize, drva))
print('memory ranges:', len(ranges))


def read(addr, n):
    for start, dsize, at in ranges:
        if start <= addr < start + dsize:
            n = min(n, start + dsize - addr)
            return d[at + addr - start: at + addr - start + n]
    return b''


rva, size = streams[6]
tid, _ = struct.unpack_from('<II', d, rva)
code, flags, rec, addr, nparam = struct.unpack_from('<IIQQI', d, rva + 8)
csize, crva = struct.unpack_from('<II', d, rva + 8 + 152)
rip, = struct.unpack_from('<Q', d, crva + 0xF8)
rsp, = struct.unpack_from('<Q', d, crva + 0x98)
regs = struct.unpack_from('<16Q', d, crva + 0x78)
print('exception %08X at %016X = %s; rsp %016X' % (code, addr, where(addr), rsp))
print('registers rax..r15:', ' '.join('%X' % r for r in regs))
stack = read(rsp, 0x40000)
print('stack bytes from rsp:', len(stack))
chain = []
for o in range(0, len(stack) - 7, 8):
    v, = struct.unpack_from('<Q', stack, o)
    w = where(v)
    if w and (w.startswith('sub_') or w.startswith('imp:') or 'Suffering2' in w):
        chain.append('+%X %s' % (o, w))
for c in chain[:70]:
    print(' ', c)
