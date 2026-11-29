"""dumpthreads.py <dump> [--rel <release dir>]: every thread of a minidump: where it is, and the recompiled
functions whose return addresses lie on its stack (nearest first): the chain of game routines it is in."""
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
dll = [m for m in modules if m[2].lower() == 'suffering2.dll'][0]


def where(a):
    for base, msize, name in modules:
        if base <= a < base + msize:
            r = a - base
            if name.lower() == 'suffering2.dll':
                k = bisect.bisect_right(ex_at, r) - 1
                if k >= 0:
                    return '%s+0x%X' % (ex[k][1].replace('__imp__', ''), r - ex[k][0])
            return '%s+0x%X' % (name, r)
    return None


crash_tid = struct.unpack_from('<I', d, streams[6][0])[0] if 6 in streams else None
rva, size = streams[3]
count, = struct.unpack_from('<I', d, rva)
for n in range(count):
    tid, susp, pc, pri, teb, sstart, ssize, srva, csize, crva = struct.unpack_from('<IIIIQQIIII', d, rva + 4 + n * 48)
    rip, = struct.unpack_from('<Q', d, crva + 0xF8)
    rsp, = struct.unpack_from('<Q', d, crva + 0x98)
    chain = []
    seen = None
    for o in range(0, ssize - 7, 8):
        v, = struct.unpack_from('<Q', d, srva + o)
        if dll[0] <= v < dll[0] + dll[1]:
            w = where(v)
            name = w.split('+')[0]
            if name != seen and name.startswith('sub_'):
                chain.append(name[4:].lstrip('0') or '0')
                seen = name
    print('thread %d%s: at %s; stack %d bytes; game routines on its stack: %s' % (tid, ' (CRASHED)' if tid == crash_tid else '', where(rip) or hex(rip), ssize, ' '.join(chain[:40]) or '-'))
