"""Test: one of the test's own games stands still for a while, as when its PC goes to sleep or its program hangs.

    python tools\\freeze.py PID SECONDS

Every thread of the process stops where it is and goes on that many seconds later; the packets that come meanwhile
wait in its socket, as many as fit. Used by tools\\pair.ps1 (-FreezeHost, -FreezeJoin). Only a Suffering2.exe in one of
the pair tests' own folders (out\\pair...) is touched.
"""
import ctypes
import sys
import time
from ctypes import wintypes

pid, seconds = int(sys.argv[1]), min(300.0, float(sys.argv[2]))
kernel = ctypes.WinDLL("kernel32", use_last_error=True)
native = ctypes.WinDLL("ntdll")
kernel.OpenProcess.restype = wintypes.HANDLE
kernel.QueryFullProcessImageNameW.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]
native.NtSuspendProcess.argtypes = native.NtResumeProcess.argtypes = [wintypes.HANDLE]
handle = kernel.OpenProcess(0x0800 | 0x1000, False, pid)  # (suspend and resume, and ask for its path)
if not handle:
    sys.exit("process %d cannot be opened" % pid)
name, size = ctypes.create_unicode_buffer(1024), wintypes.DWORD(1024)
kernel.QueryFullProcessImageNameW(handle, 0, name, ctypes.byref(size))
path = name.value.lower().replace("/", "\\")
if "\\out\\pair" not in path or not path.endswith("\\suffering2.exe"):
    sys.exit("process %d is not a pair test's game" % pid)
native.NtSuspendProcess(handle)
time.sleep(seconds)
native.NtResumeProcess(handle)
