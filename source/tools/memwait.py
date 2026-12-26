"""Tests: waits until nobody is playing on this PC, and until it has room for another pair of games.

    python tools\\memwait.py GIGABYTES SECONDS

First: out\\hold_while.txt (this PC's own, not in the repository) names the programs the tests give way to, one a line: an
exe's name, or, with a backslash in it, a part of its path. While one of them runs no test game is started; after twelve
hours of it this ends with 3 and nothing is run. (tools\\pair.ps1 also stops a test that is running when one of them comes
up.) Then: room is the memory Windows can still give out (RAM and page file together, less what every program has asked
for): at its end the next program that asks ends, whoever it belongs to (2026-12-24: a test copy, and two emulators
beside it). Waits at most SECONDS for that. Two test lanes do not go through at the same moment: whoever does leaves the
time in out\\memwait.txt, and the other waits until 25 seconds after it, when the first one's games have taken theirs.
"""
import ctypes
import os
import sys
import time
from ctypes import wintypes

K = ctypes.WinDLL("kernel32", use_last_error=True)
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "out")


class Status(ctypes.Structure):
    _fields_ = [("length", wintypes.DWORD), ("load", wintypes.DWORD)] + [(n, ctypes.c_uint64) for n in ("ram", "ram_free", "all", "all_free", "v", "v_free", "x")]


class Entry(ctypes.Structure):
    _fields_ = [("size", wintypes.DWORD), ("usage", wintypes.DWORD), ("pid", wintypes.DWORD), ("heap", ctypes.c_size_t), ("module", wintypes.DWORD),
                ("threads", wintypes.DWORD), ("parent", wintypes.DWORD), ("pri", ctypes.c_long), ("flags", wintypes.DWORD), ("exe", ctypes.c_wchar * 260)]


K.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
K.Process32FirstW.argtypes = K.Process32NextW.argtypes = [wintypes.HANDLE, ctypes.POINTER(Entry)]
K.OpenProcess.restype = wintypes.HANDLE
K.CloseHandle.argtypes = [wintypes.HANDLE]
K.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]


def free():
    s = Status()
    s.length = ctypes.sizeof(s)
    K.GlobalMemoryStatusEx(ctypes.byref(s))
    return s.all_free / 2 ** 30


def path_of(pid):
    h = K.OpenProcess(0x1000, False, pid)  # PROCESS_QUERY_LIMITED_INFORMATION
    if not h:
        return ""
    name, n = ctypes.create_unicode_buffer(1024), wintypes.DWORD(1024)
    ok = K.QueryFullProcessImageNameW(h, 0, name, ctypes.byref(n))
    K.CloseHandle(h)
    return name.value if ok else ""


def playing():
    """the first of the programs of hold_while.txt that runs, or None"""
    try:
        with open(os.path.join(OUT, "hold_while.txt"), encoding="utf-8") as f:
            names = [n.strip().lower() for n in f if n.strip()]
    except OSError:
        return None
    exes, parts = {n for n in names if "\\" not in n}, [n for n in names if "\\" in n]
    snap = K.CreateToolhelp32Snapshot(2, 0)
    e = Entry()
    e.size = ctypes.sizeof(e)
    found = None
    more = K.Process32FirstW(snap, ctypes.byref(e))
    while more and not found:
        exe = e.exe.lower()
        if exe in exes or (parts and "suffering" in exe and any(p in path_of(e.pid).lower() for p in parts)):
            found = e.exe
        more = K.Process32NextW(snap, ctypes.byref(e))
    K.CloseHandle(snap)
    return found


def main():
    need, patience = float(sys.argv[1]), float(sys.argv[2])
    stamp = os.path.join(OUT, "memwait.txt")
    begun = time.time()
    who = playing()
    if who:
        print("memwait: %s runs: the tests wait until it is closed" % who, flush=True)
        while playing():
            if time.time() - begun > 12 * 3600:
                print("memwait: nothing is run: %s has been running for twelve hours" % who)
                return 3
            time.sleep(15)
        time.sleep(30)  # (he may only be restarting it)
        if playing():
            return main()
        print("memwait: goes on after %.0f minutes" % ((time.time() - begun) / 60), flush=True)
        begun = time.time()
    while time.time() - begun < patience:
        try:
            last = float(open(stamp).read())
        except (OSError, ValueError):
            last = 0.0
        if free() >= need and time.time() - last > 25:
            break
        time.sleep(2)
    with open(stamp, "w") as f:
        f.write("%.1f" % time.time())
    if time.time() - begun > 3:
        print("memwait: waited %.0f s; %.1f GB can still be given out" % (time.time() - begun, free()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
