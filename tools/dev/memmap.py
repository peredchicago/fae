"""Where a process's memory goes (a small vmmap): python memmap.py <pid> [--modules N]
Prints private bytes, working set, handles, GDI / USER objects, then the committed and resident (working set) bytes by
kind: image (DLLs and the exe, by module), mapped files (by file), private memory (heaps, stacks, GPU driver buffers...).
Read only: VirtualQueryEx + QueryWorkingSetEx + GetMappedFileName on a process of the same user. Nothing is changed.
"""
import collections, ctypes, ctypes.wintypes as W, os, sys

k32, psapi, u32 = ctypes.windll.kernel32, ctypes.windll.psapi, ctypes.windll.user32


class MBI(ctypes.Structure):
    _fields_ = [('BaseAddress', ctypes.c_void_p), ('AllocationBase', ctypes.c_void_p), ('AllocationProtect', W.DWORD), ('PartitionId', W.WORD),
                ('RegionSize', ctypes.c_size_t), ('State', W.DWORD), ('Protect', W.DWORD), ('Type', W.DWORD)]


class PMC(ctypes.Structure):
    _fields_ = [('cb', W.DWORD), ('PageFaultCount', W.DWORD), ('PeakWorkingSetSize', ctypes.c_size_t), ('WorkingSetSize', ctypes.c_size_t),
                ('QuotaPeakPagedPoolUsage', ctypes.c_size_t), ('QuotaPagedPoolUsage', ctypes.c_size_t), ('QuotaPeakNonPagedPoolUsage', ctypes.c_size_t),
                ('QuotaNonPagedPoolUsage', ctypes.c_size_t), ('PagefileUsage', ctypes.c_size_t), ('PeakPagefileUsage', ctypes.c_size_t), ('PrivateUsage', ctypes.c_size_t)]


class WSX(ctypes.Structure):
    _fields_ = [('VirtualAddress', ctypes.c_void_p), ('Attributes', ctypes.c_size_t)]


MB = 1024 * 1024
MEM_COMMIT, MEM_IMAGE, MEM_MAPPED, MEM_PRIVATE = 0x1000, 0x1000000, 0x40000, 0x20000
k32.VirtualQueryEx.argtypes = [W.HANDLE, ctypes.c_void_p, ctypes.POINTER(MBI), ctypes.c_size_t]; k32.VirtualQueryEx.restype = ctypes.c_size_t
psapi.GetMappedFileNameW.argtypes = [W.HANDLE, ctypes.c_void_p, W.LPWSTR, W.DWORD]
psapi.QueryWorkingSetEx.argtypes = [W.HANDLE, ctypes.c_void_p, W.DWORD]


def counters(h):
    pmc = PMC(); pmc.cb = ctypes.sizeof(PMC); psapi.GetProcessMemoryInfo(h, ctypes.byref(pmc), pmc.cb)
    n = W.DWORD(); k32.GetProcessHandleCount(h, ctypes.byref(n))
    return {'private_mb': pmc.PrivateUsage / MB, 'ws_mb': pmc.WorkingSetSize / MB, 'peak_ws_mb': pmc.PeakWorkingSetSize / MB,
            'handles': n.value, 'gdi': u32.GetGuiResources(h, 0), 'user': u32.GetGuiResources(h, 1)}


def resident(h, base, size):
    pages = size // 4096
    if not pages: return 0
    arr = (WSX * pages)()
    for i in range(pages): arr[i].VirtualAddress = base + i * 4096
    if not psapi.QueryWorkingSetEx(h, arr, ctypes.sizeof(arr)): return 0
    return sum(4096 for e in arr if e.Attributes & 1)


def regions(h):
    addr, m = 0, MBI()
    while k32.VirtualQueryEx(h, addr, ctypes.byref(m), ctypes.sizeof(m)):
        if m.State == MEM_COMMIT: yield m.BaseAddress, m.RegionSize, m.Type, m.AllocationBase, m.Protect
        addr = (m.BaseAddress or 0) + m.RegionSize
        if addr >= 0x7FFFFFFF0000: break


def analyse(pid, top=12):
    h = k32.OpenProcess(0x0400 | 0x0010, False, pid)   # QUERY_INFORMATION | VM_READ
    if not h: raise SystemExit('cannot open %d' % pid)
    c = counters(h)
    kinds = collections.defaultdict(lambda: [0, 0]); files = collections.defaultdict(lambda: [0, 0]); priv = collections.Counter()
    for base, size, typ, alloc, prot in regions(h):
        ws = resident(h, base, size)
        kind = 'image' if typ == MEM_IMAGE else 'mapped' if typ == MEM_MAPPED else 'private'
        kinds[kind][0] += size; kinds[kind][1] += ws
        if kind != 'private':
            buf = ctypes.create_unicode_buffer(520); psapi.GetMappedFileNameW(h, ctypes.c_void_p(base), buf, 520)
            name = os.path.basename(buf.value) or '(anonymous section)'
            files[(kind, name)][0] += size; files[(kind, name)][1] += ws
        else:
            priv[alloc] += size
    k32.CloseHandle(h)
    return c, kinds, files, priv


if __name__ == '__main__':
    pid = int(sys.argv[1]); top = int(sys.argv[sys.argv.index('--modules') + 1]) if '--modules' in sys.argv else 12
    c, kinds, files, priv = analyse(pid, top)
    print('pid %d  private %.1f MB  working set %.1f MB (peak %.1f)  handles %d  GDI %d  USER %d' % (pid, c['private_mb'], c['ws_mb'], c['peak_ws_mb'], c['handles'], c['gdi'], c['user']))
    for k, (size, ws) in sorted(kinds.items(), key=lambda x: -x[1][1]): print('  %-8s committed %7.1f MB  resident %7.1f MB' % (k, size / MB, ws / MB))
    print('  biggest resident image / mapped:')
    for (k, n), (size, ws) in sorted(files.items(), key=lambda x: -x[1][1])[:top]: print('    %-7s %-40s committed %6.1f MB  resident %6.1f MB' % (k, n[:40], size / MB, ws / MB))
    print('  biggest private allocations (committed):')
    for a, size in priv.most_common(8): print('    0x%012x  %6.1f MB' % (a or 0, size / MB))
