"""Who opened files while the game was played (S2_TEST_FILES=1, src\\game\\filewatch.cpp).

    python tools\\filewatch.py LOG [FROM-SECOND] [FOLDER WITH Suffering2.exe AND ITS PDB]

Counts the log's "files:" lines from that second on by thread (the renderer's, the game's own, the title's others, every
other one by its first own call), kind, file name (digits as #) and the named calls.
"""
import collections
import ctypes
import os
import re
import sys
from ctypes import wintypes

log, since = sys.argv[1], float(sys.argv[2]) if len(sys.argv) > 2 else 0.0
folder = sys.argv[3] if len(sys.argv) > 3 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out", "build", "release")
dbg, me, base = ctypes.WinDLL("dbghelp"), ctypes.c_void_p(0x4321), 0x140000000
dbg.SymInitializeW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR, wintypes.BOOL]
dbg.SymLoadModuleExW.argtypes = [ctypes.c_void_p, ctypes.c_void_p, wintypes.LPCWSTR, wintypes.LPCWSTR, ctypes.c_uint64, wintypes.DWORD, ctypes.c_void_p, wintypes.DWORD]
dbg.SymFromAddr.argtypes = [ctypes.c_void_p, ctypes.c_uint64, ctypes.POINTER(ctypes.c_uint64), ctypes.c_void_p]
dbg.SymSetOptions(0x2 | 0x10)
dbg.SymInitializeW(me, folder, False)
dbg.SymLoadModuleExW(me, None, os.path.join(folder, "Suffering2.exe"), None, base, 0x10000000, None, 0)


def named(off):
    b = ctypes.create_string_buffer(88 + 1024)
    ctypes.c_uint32.from_buffer(b, 0).value, ctypes.c_uint32.from_buffer(b, 80).value = 88, 1000
    d = ctypes.c_uint64()
    if not dbg.SymFromAddr(me, base + off, ctypes.byref(d), b):
        return "%X" % off
    s = b[84:].split(b"\0")[0].decode(errors="replace")
    s = re.sub(r"`anonymous namespace'::|std::|<[^<>]*>", "", s)
    return s[:60]


text = open(log, encoding="utf-8", errors="replace").read()
role = {}
for tag in re.findall(r"\[(t[0-9a-f]+)\] perf: ", text)[:1]:
    role[tag] = "THE RENDERER"
for tag in re.findall(r"\[(t[0-9a-f]+)\] pace: ", text)[:1]:
    role[tag] = "THE GAME'S OWN THREAD"
seen = collections.Counter()
first = {}
for m in re.finditer(r"\[\s*([\d.]+)\] \[\w+\] \[(t[0-9a-f]+)\] files: (\w[\w ]*?) \"(.*?)\" by thread \d+( \(the title's\))?, calls(.*)", text):
    at, tag, what, path, title, calls = m.groups()
    if float(at) < since:
        continue
    names = [named(int(c, 16)) for c in calls.split()][:5]
    who = role.get(tag) or ("a thread of the title's" if title else "another thread")
    key = (who, what, re.sub(r"\d", "#", os.path.basename(path))[:50], " < ".join(names))
    seen[key] += 1
    first.setdefault(key, float(at))
order = {"THE RENDERER": 0, "THE GAME'S OWN THREAD": 1, "a thread of the title's": 2}
for key, n in sorted(seen.items(), key=lambda kv: (order.get(kv[0][0], 3), -kv[1])):
    print("%5d x %s %s %s (first at %.1f s)\n        %s" % (n, key[0], key[1], key[2], first[key], key[3]))
