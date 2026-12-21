"""Ticket 5142: provoke an unhandled exception in a running 32-bit game EXE on a TEST INSTANCE, from outside, so that the
proxy's chained filter writes <run>/exe-crash.txt with the code addresses of a real stack (the live smoke of the record's
"stack:", "return:" and "frame:" lines).

    python -I proxy/tests/provoke_fault.py --pid <EXE pid> [--tid <thread id>] [--dry]

How: the target thread (default: the process's oldest thread, the EXE's main thread, which runs the message loop and
the frame) is suspended, its WOW64 context read, its eip set to 0x10 (an address in no module), and it is resumed. The
thread then faults with "execution at 0x00000010" on its own, untouched stack: esp, ebp and every stack slot are the
game's. No byte of the EXE or of any module is written (D228: no code write; only the thread's eip register changes),
and nothing is injected. The fault ends the game like any crash: use it only on a test instance that is not
autosaving, with the claim and the coordinator's GO; close a crash box as its owner (D155).

--dry only names the thread it would pick (id, creation order); nothing is changed.
Prints one line per step. Exit 0 when the context was set and the thread resumed, 2 on a usage or access error.
Python 3 standard library only (ctypes). Written 2026-12-02 for this repository (GPL-3.0-or-later).
"""
import argparse
import ctypes
import sys
from ctypes import wintypes

k32 = ctypes.WinDLL('kernel32', use_last_error=True)

TH32CS_SNAPTHREAD = 0x00000004
THREAD_SUSPEND_RESUME = 0x0002
THREAD_GET_CONTEXT = 0x0008
THREAD_SET_CONTEXT = 0x0010
THREAD_QUERY_INFORMATION = 0x0040
WOW64_CONTEXT_CONTROL = 0x00010001       # WOW64_CONTEXT_i386 | CONTROL (ebp, eip, cs, eflags, esp, ss)
WOW64_CONTEXT_SIZE = 716
OFF_EIP = 184                            # WOW64_CONTEXT: ContextFlags, Dr0-3/6/7, FloatSave (112), 4 segs, 6 regs, Ebp, Eip
INVALID_HANDLE = ctypes.c_void_p(-1).value


class THREADENTRY32(ctypes.Structure):
    _fields_ = [('dwSize', wintypes.DWORD), ('cntUsage', wintypes.DWORD), ('th32ThreadID', wintypes.DWORD),
                ('th32OwnerProcessID', wintypes.DWORD), ('tpBasePri', wintypes.LONG), ('tpDeltaPri', wintypes.LONG),
                ('dwFlags', wintypes.DWORD)]


k32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
k32.CreateToolhelp32Snapshot.argtypes = [wintypes.DWORD, wintypes.DWORD]
k32.Thread32First.argtypes = [wintypes.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.Thread32Next.argtypes = [wintypes.HANDLE, ctypes.POINTER(THREADENTRY32)]
k32.OpenThread.restype = wintypes.HANDLE
k32.OpenThread.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
k32.GetThreadTimes.argtypes = [wintypes.HANDLE] + [ctypes.POINTER(wintypes.FILETIME)] * 4
k32.SuspendThread.argtypes = [wintypes.HANDLE]
k32.SuspendThread.restype = wintypes.DWORD
k32.ResumeThread.argtypes = [wintypes.HANDLE]
k32.ResumeThread.restype = wintypes.DWORD
k32.Wow64GetThreadContext.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.Wow64SetThreadContext.argtypes = [wintypes.HANDLE, ctypes.c_void_p]
k32.CloseHandle.argtypes = [wintypes.HANDLE]


def threads_of(pid):
    snap = k32.CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0)
    if not snap or snap == INVALID_HANDLE:
        raise OSError('CreateToolhelp32Snapshot failed (%d)' % ctypes.get_last_error())
    out = []
    try:
        te = THREADENTRY32()
        te.dwSize = ctypes.sizeof(te)
        ok = k32.Thread32First(snap, ctypes.byref(te))
        while ok:
            if te.th32OwnerProcessID == pid:
                out.append(te.th32ThreadID)
            ok = k32.Thread32Next(snap, ctypes.byref(te))
    finally:
        k32.CloseHandle(snap)
    return out


def creation(tid):
    h = k32.OpenThread(THREAD_QUERY_INFORMATION, False, tid)
    if not h:
        return None
    try:
        c, e, k, u = (wintypes.FILETIME() for _ in range(4))
        if not k32.GetThreadTimes(h, ctypes.byref(c), ctypes.byref(e), ctypes.byref(k), ctypes.byref(u)):
            return None
        return (c.dwHighDateTime << 32) | c.dwLowDateTime
    finally:
        k32.CloseHandle(h)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--pid', type=int, required=True)
    ap.add_argument('--tid', type=int, default=0, help='the thread to fault (default: the oldest thread)')
    ap.add_argument('--dry', action='store_true')
    a = ap.parse_args()
    tids = threads_of(a.pid)
    if not tids:
        print('provoke: no thread of pid %d' % a.pid)
        return 2
    if a.tid:
        if a.tid not in tids:
            print('provoke: thread %d is not in pid %d' % (a.tid, a.pid))
            return 2
        tid = a.tid
    else:
        ages = sorted((creation(t) or (1 << 63), t) for t in tids)
        tid = ages[0][1]
    print('provoke: pid %d has %d threads; the target is thread %d%s' % (a.pid, len(tids), tid,
                                                                        '' if a.tid else ' (the oldest: the main thread)'))
    if a.dry:
        print('provoke: --dry: nothing changed')
        return 0
    h = k32.OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_SET_CONTEXT | THREAD_QUERY_INFORMATION, False,
                       tid)
    if not h:
        print('provoke: OpenThread failed (%d)' % ctypes.get_last_error())
        return 2
    try:
        if k32.SuspendThread(h) == 0xFFFFFFFF:
            print('provoke: SuspendThread failed (%d)' % ctypes.get_last_error())
            return 2
        buf = (ctypes.c_ubyte * WOW64_CONTEXT_SIZE)()
        ctypes.c_uint32.from_buffer(buf, 0).value = WOW64_CONTEXT_CONTROL
        set_ok = False
        if k32.Wow64GetThreadContext(h, ctypes.byref(buf)):
            ctypes.c_uint32.from_buffer(buf, OFF_EIP).value = 0x10
            set_ok = bool(k32.Wow64SetThreadContext(h, ctypes.byref(buf)))
            if not set_ok:
                print('provoke: Wow64SetThreadContext failed (%d)' % ctypes.get_last_error())
        else:
            print('provoke: Wow64GetThreadContext failed (%d)' % ctypes.get_last_error())
        k32.ResumeThread(h)
        print('provoke: %s; thread %d resumed' % ('eip set to 0x00000010' if set_ok else 'context NOT changed', tid))
        return 0 if set_ok else 2
    finally:
        k32.CloseHandle(h)


if __name__ == '__main__':
    sys.exit(main())
