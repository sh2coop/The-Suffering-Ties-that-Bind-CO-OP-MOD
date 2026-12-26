"""Test: one of the test's own games gets no more memory for a while, as when all of a PC's memory is given out.

    python tools\\starve.py PID SECONDS [MB]

The process is put into a job of its own whose limit is what it uses at that moment (and MB more, 1 if not said);
after SECONDS the limit is lifted. Nothing else on the PC notices. Used by tools\\pair.ps1 (-StarveHost, -StarveJoin).
Only a Suffering2.exe in one of the pair tests' own folders (out\\pair...) is touched. Prints how much the process used.
"""
import ctypes
import sys
import time
from ctypes import wintypes

pid, seconds, more = int(sys.argv[1]), min(120.0, float(sys.argv[2])), float(sys.argv[3]) if len(sys.argv) > 3 else 1.0
kernel = ctypes.WinDLL("kernel32", use_last_error=True)
psapi = ctypes.WinDLL("psapi", use_last_error=True)


class Counters(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("faults", wintypes.DWORD)] + [(n, ctypes.c_size_t) for n in (
        "peak_ws", "ws", "a", "b", "c", "d", "pagefile", "peak_pagefile", "private")]


class Limits(ctypes.Structure):   # JOBOBJECT_EXTENDED_LIMIT_INFORMATION
    _fields_ = [("process_time", ctypes.c_int64), ("job_time", ctypes.c_int64), ("flags", wintypes.DWORD),
                ("min_ws", ctypes.c_size_t), ("max_ws", ctypes.c_size_t), ("processes", wintypes.DWORD),
                ("affinity", ctypes.c_size_t), ("priority", wintypes.DWORD), ("scheduling", wintypes.DWORD),
                ("io", ctypes.c_uint64 * 6), ("process_memory", ctypes.c_size_t), ("job_memory", ctypes.c_size_t),
                ("peak_process", ctypes.c_size_t), ("peak_job", ctypes.c_size_t)]


kernel.OpenProcess.restype = kernel.CreateJobObjectW.restype = wintypes.HANDLE
kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
kernel.CreateJobObjectW.argtypes = [ctypes.c_void_p, wintypes.LPCWSTR]
kernel.AssignProcessToJobObject.argtypes = [wintypes.HANDLE, wintypes.HANDLE]
kernel.SetInformationJobObject.argtypes = [wintypes.HANDLE, ctypes.c_int, ctypes.c_void_p, wintypes.DWORD]
psapi.GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.DWORD]
handle = kernel.OpenProcess(0x0100 | 0x0001 | 0x0400 | 0x0010, False, pid)  # (its quota, end it: both asked for by a job; look)
if not handle:
    sys.exit("process %d cannot be opened" % pid)
name, size = ctypes.create_unicode_buffer(1024), wintypes.DWORD(1024)
kernel.QueryFullProcessImageNameW(handle, 0, name, ctypes.byref(size))
path = name.value.lower().replace("/", "\\")
if "\\out\\pair" not in path or not path.endswith("\\suffering2.exe"):
    sys.exit("process %d is not a pair test's game" % pid)
job = kernel.CreateJobObjectW(None, None)
if not kernel.AssignProcessToJobObject(job, handle):
    sys.exit("the process cannot be put into a job (%d)" % ctypes.get_last_error())
used = Counters()
used.cb = ctypes.sizeof(used)
psapi.GetProcessMemoryInfo(handle, ctypes.byref(used), used.cb)


def limit(to):
    info = Limits()
    info.flags = 0x100 if to else 0
    info.process_memory = to
    if not kernel.SetInformationJobObject(job, 9, ctypes.byref(info), ctypes.sizeof(info)):
        print("the limit cannot be set (%d)" % ctypes.get_last_error())


limit(int(used.private + more * 1048576))
print("%s: process %d uses %.0f MB of its own and gets %.1f MB more for %.1f s" % (time.strftime("%H:%M:%S"), pid, used.private / 1048576, more, seconds), flush=True)
time.sleep(seconds)
limit(0)
print("%s: the limit is lifted" % time.strftime("%H:%M:%S"), flush=True)
time.sleep(1)
