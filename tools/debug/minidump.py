"""A read-only minidump (.dmp) reader: the streams the crash report needs, parsed with struct
from the file's bytes. Nothing in a dump is run or loaded; every offset is bounds-checked, so a
damaged or hostile dump gives empty answers, not a crash. (From the session's mdmp*.py.)"""
import datetime
import struct

SIGNATURE = 0x504D444D  # 'MDMP'
THREADS, MODULES, MEMORY, EXCEPTION, SYSTEM, MEMORY64, UNLOADED, MISC, THREAD_NAMES = 3, 4, 5, 6, 7, 9, 14, 15, 24

# x64 CONTEXT: the general registers from +0x78, Rip at +0xF8.
REGISTERS = ['rax', 'rcx', 'rdx', 'rbx', 'rsp', 'rbp', 'rsi', 'rdi',
             'r8', 'r9', 'r10', 'r11', 'r12', 'r13', 'r14', 'r15', 'rip']

EXCEPTIONS = {
    0xC0000005: 'access violation',
    0xC0000409: 'stack buffer overrun / fail fast',
    0xC00000FD: 'stack overflow',
    0xC000001D: 'illegal instruction',
    0xC0000374: 'heap corruption',
    0xC0000094: 'integer divide by zero',
    0xC0000096: 'privileged instruction',
    0xC0000006: 'in-page error',
    0x80000003: 'breakpoint',
    0x80000004: 'single step',
    0xE06D7363: 'C++ exception',
    0xC000041D: 'exception in a callback (user callback failure)',
    0x40000015: 'abort (fatal app exit)',
}


class Minidump:
    def __init__(self, data):
        self.d = data
        self.streams = {}
        self.valid = False
        self.time = 0
        self.flags = 0
        hdr = self._unpack('<IIIIIIQ', 0)
        if not hdr or hdr[0] != SIGNATURE:
            return
        _, _, count, rva, _, self.time, self.flags = hdr
        for i in range(min(count, 4096)):
            e = self._unpack('<III', rva + i * 12)
            if not e:
                break
            self.streams.setdefault(e[0], []).append((e[1], e[2]))
        self.valid = True
        self.modules = self._modules()
        self.ranges = self._ranges()
        self.names = self._thread_names()

    @classmethod
    def open(cls, path):
        with open(path, 'rb') as f:
            return cls(f.read())

    # --- raw reading ---
    def _unpack(self, fmt, off):
        size = struct.calcsize(fmt)
        if off < 0 or off + size > len(self.d):
            return None
        return struct.unpack_from(fmt, self.d, off)

    def _stream(self, kind):
        s = self.streams.get(kind)
        return s[0] if s else (0, 0)

    def string(self, rva):
        n = self._unpack('<I', rva)
        if not n or n[0] > 4096 or rva + 4 + n[0] > len(self.d):
            return ''
        return self.d[rva + 4:rva + 4 + n[0]].decode('utf-16-le', 'replace')

    # --- streams ---
    def system(self):
        size, r = self._stream(SYSTEM)
        v = self._unpack('<HHHBBIIIII', r) if size else None
        if not v:
            return None
        # The CPU's vendor is there for x86 dumps; an x64 dump may hold feature bits instead.
        vendor = self.d[r + 32:r + 44] if r + 44 <= len(self.d) else b''
        vendor = vendor.decode('ascii') if vendor and all(32 <= c < 127 for c in vendor) else ''
        return {'arch': v[0], 'cpus': v[3], 'product': v[4], 'windows': f'{v[5]}.{v[6]}.{v[7]}',
                'build': v[7], 'service_pack': self.string(v[9]), 'cpu_vendor': vendor}

    def misc(self):
        size, r = self._stream(MISC)
        v = self._unpack('<IIIIII', r) if size >= 24 else None
        if not v:
            return None
        out = {'flags': v[1]}
        if v[1] & 1:
            out['pid'] = v[2]
        if v[1] & 2:
            out['created'] = v[3]
            out['user_s'] = v[4]
            out['kernel_s'] = v[5]
        return out

    def _modules(self):
        size, r = self._stream(MODULES)
        n = self._unpack('<I', r) if size else None
        mods = []
        for i in range(min(n[0], 2048) if n else 0):
            o = r + 4 + i * 108
            v = self._unpack('<QIIII', o)
            fi = self._unpack('<13I', o + 24)
            if not v or not fi:
                break
            version = None
            if fi[0] == 0xFEEF04BD:
                version = f'{fi[2] >> 16}.{fi[2] & 0xFFFF}.{fi[3] >> 16}.{fi[3] & 0xFFFF}'
            path = self.string(v[4])
            mods.append({'base': v[0], 'size': v[1], 'checksum': v[2], 'timestamp': v[3], 'path': path,
                         'name': path.replace('/', '\\').split('\\')[-1], 'version': version})
        mods.sort(key=lambda m: m['base'])
        return mods

    def unloaded(self):
        size, r = self._stream(UNLOADED)
        h = self._unpack('<III', r) if size else None
        out = []
        if not h or h[1] < 24:
            return out
        for i in range(min(h[2], 1024)):
            v = self._unpack('<QIIII', r + h[0] + i * h[1])
            if not v:
                break
            out.append({'base': v[0], 'size': v[1], 'timestamp': v[3], 'name': self.string(v[4]).split('\\')[-1]})
        return out

    def _ranges(self):
        out = []
        size, r = self._stream(MEMORY)
        n = self._unpack('<I', r) if size else None
        for i in range(min(n[0], 1 << 20) if n else 0):
            v = self._unpack('<QII', r + 4 + i * 16)
            if not v:
                break
            out.append((v[0], v[1], v[2]))
        size, r = self._stream(MEMORY64)
        h = self._unpack('<QQ', r) if size else None
        if h:
            off = h[1]
            for i in range(min(h[0], 1 << 20)):
                v = self._unpack('<QQ', r + 16 + i * 16)
                if not v:
                    break
                out.append((v[0], v[1], off))
                off += v[1]
        return out

    def _thread_names(self):
        size, r = self._stream(THREAD_NAMES)
        n = self._unpack('<I', r) if size else None
        names = {}
        for i in range(min(n[0], 8192) if n else 0):
            v = self._unpack('<IQ', r + 4 + i * 12)
            if not v:
                break
            names[v[0]] = self.string(v[1]) if v[1] < len(self.d) else ''
        return names

    def threads(self):
        size, r = self._stream(THREADS)
        n = self._unpack('<I', r) if size else None
        out = []
        for i in range(min(n[0], 8192) if n else 0):
            v = self._unpack('<IIIIQQIIII', r + 4 + i * 48)
            if not v:
                break
            tid, suspend, pclass, prio, teb, stack, stack_size, stack_rva, ctx_size, ctx_rva = v
            out.append({'tid': tid, 'suspend': suspend, 'priority': prio, 'teb': teb,
                        'stack': stack, 'stack_size': stack_size, 'stack_rva': stack_rva,
                        'context': self.context(ctx_rva, ctx_size), 'name': self.names.get(tid, '')})
        return out

    def context(self, rva, size=0x4D0):
        if size and size < 0x100:
            return {}
        v = self._unpack('<17Q', rva + 0x78)
        return dict(zip(REGISTERS, v)) if v else {}

    def exception(self):
        size, r = self._stream(EXCEPTION)
        v = self._unpack('<II', r) if size else None
        rec = self._unpack('<IIQQI', r + 8) if v else None
        if not rec:
            return None
        params = self._unpack('<15Q', r + 40) or ()
        loc = self._unpack('<II', r + 160) or (0, 0)
        code = rec[0]
        return {'tid': v[0], 'code': code, 'name': EXCEPTIONS.get(code, 'unknown'), 'flags': rec[1],
                'address': rec[3], 'params': list(params[:min(rec[4], 15)]),
                'context': self.context(loc[1], loc[0])}

    # --- addresses ---
    def where(self, address):
        """(module dict, offset) for an address inside a loaded module, or None."""
        lo, hi = 0, len(self.modules)
        while lo < hi:
            mid = (lo + hi) // 2
            if self.modules[mid]['base'] <= address:
                lo = mid + 1
            else:
                hi = mid
        if lo:
            m = self.modules[lo - 1]
            if address < m['base'] + m['size']:
                return m, address - m['base']
        return None

    def read(self, address, size):
        for start, length, rva in self.ranges:
            if start <= address and address + size <= start + length:
                off = rva + (address - start)
                return self.d[off:off + size] if off + size <= len(self.d) else None
        return None

    def stack_scan(self, thread, most=60, start=None):
        """Values on a thread's captured stack that point into a module: candidate return
        addresses, from the stack pointer up (consecutive repeats once)."""
        base, size, rva = thread['stack'], thread['stack_size'], thread['stack_rva']
        if not size or rva + size > len(self.d):
            return []
        sp = start if start is not None and base <= start < base + size else base
        out = []
        for a in range(sp - base, size - 7, 8):
            value = struct.unpack_from('<Q', self.d, rva + a)[0]
            w = self.where(value)
            if w:
                key = (w[0]['name'], w[1])
                if not out or out[-1][1:] != key:
                    out.append((base + a, w[0]['name'], w[1]))
                if len(out) >= most:
                    break
        return out

    def dump_time(self):
        return datetime.datetime.fromtimestamp(self.time) if self.time else None
