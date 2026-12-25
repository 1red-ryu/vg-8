"""hidden.py <exe> args... : runs a program on its own invisible desktop, so that its windows never appear or take the focus."""
import ctypes, subprocess, sys, os, tempfile
from ctypes import wintypes as w
u, k = ctypes.WinDLL('user32', use_last_error=True), ctypes.WinDLL('kernel32', use_last_error=True)
u.CreateDesktopW.restype = w.HANDLE
name = 'vg8test%d' % os.getpid()
desk = u.CreateDesktopW(name, None, None, 0, 0x10000000, None)
if not desk: sys.exit('no desktop: %d' % ctypes.get_last_error())
class SI(ctypes.Structure):
    _fields_ = [('cb', w.DWORD), ('r', w.LPWSTR), ('desk', w.LPWSTR), ('title', w.LPWSTR)] + [(n, w.DWORD) for n in ('x', 'y', 'xs', 'ys', 'xc', 'yc', 'fill', 'flags')] + [('show', w.WORD), ('cb2', w.WORD), ('r2', ctypes.c_void_p), ('i', w.HANDLE), ('o', w.HANDLE), ('e', w.HANDLE)]
class PI(ctypes.Structure): _fields_ = [('p', w.HANDLE), ('t', w.HANDLE), ('pid', w.DWORD), ('tid', w.DWORD)]
import msvcrt
f = tempfile.TemporaryFile()
h = msvcrt.get_osfhandle(f.fileno()); k.SetHandleInformation(w.HANDLE(h), 1, 1)
si, pi = SI(), PI(); si.cb = ctypes.sizeof(SI); si.desk = 'winsta0\\' + name; si.flags = 0x100; si.o = si.e = h
if not k.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline([os.path.abspath(sys.argv[1])] + sys.argv[2:])), None, None, True, 0, None, None, ctypes.byref(si), ctypes.byref(pi)): sys.exit('start: %d' % ctypes.get_last_error())
k.WaitForSingleObject(w.HANDLE(pi.p), 55000)
c = w.DWORD(); k.GetExitCodeProcess(w.HANDLE(pi.p), ctypes.byref(c))
if c.value == 259: k.TerminateProcess(w.HANDLE(pi.p), 1); print('timeout')
f.seek(0); sys.stdout.write(f.read().decode('utf8', 'replace')); sys.exit(c.value & 0xff)
