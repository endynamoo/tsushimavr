"""Maps the game offsets used in the mod's source from one game build to another.

    python -I tools/port_offsets.py --old <old exe> --new <new exe> [--src src] [--out report.tsv]

Every hex constant in src/ that is an address in the old image is mapped:
- code: the function (its .pdata entry) that holds it is found again in the new build with the
  same bytes once rel32 branches and RIP-relative displacements are masked; the offset keeps
  its place in that function. A function that changed is reported, with the nearest match.
- data: an instruction in the old code that addresses it (or the nearest thing below it) is
  found in a function that matched, and the new build's instruction says where it went.
Nothing is written to the source; the report lists old, new, how and how sure.
"""
import argparse, bisect, collections, hashlib, os, re, struct, sys
import capstone, numpy, pefile

def load(path):
    pe = pefile.PE(path, fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY['IMAGE_DIRECTORY_ENTRY_EXCEPTION']])
    image = pe.get_memory_mapped_image()
    secs = [(s.Name.rstrip(b'\0').decode(), s.VirtualAddress, s.VirtualAddress + max(s.Misc_VirtualSize, s.SizeOfRawData)) for s in pe.sections]
    funcs = sorted({(e.struct.BeginAddress, e.struct.EndAddress) for e in pe.DIRECTORY_ENTRY_EXCEPTION})
    return {'pe': pe, 'img': image, 'secs': secs, 'funcs': funcs, 'begins': [f[0] for f in funcs]}

def section(b, rva):
    for name, lo, hi in b['secs']:
        if lo <= rva < hi:
            return name
    return None

def func_at(b, rva):
    i = bisect.bisect_right(b['begins'], rva) - 1
    if i >= 0 and b['funcs'][i][0] <= rva < b['funcs'][i][1]:
        return b['funcs'][i]
    return None

MD = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)
MD.detail = True
MD.skipdata = True
IMAGE_LO, IMAGE_HI = 0x1000, 0x3800000  # RVAs inside either build's image

def masked(b, f):
    """Bytes of function f with rel32 branch targets and RIP displacements zeroed, and the
    list of (insn rva, disp rva, target) for its RIP-relative references."""
    lo, hi = f
    code = bytearray(b['img'][lo:hi])
    refs = []
    for ins in MD.disasm(bytes(code), lo):
        off = ins.address - lo
        if ins.id == 0:  # skipped data
            continue
        rip = False
        for op in ins.operands:
            if op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP:
                rip = True
        if rip and ins.disp_size == 4:
            d = off + ins.disp_offset
            target = ins.address + ins.size + struct.unpack_from('<i', code, d)[0]
            refs.append((ins.address, lo + d, target, ins.size))
            code[d:d + 4] = b'\0\0\0\0'
        if (ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_CALL)) and ins.imm_size == 4 and ins.imm_offset:
            i = off + ins.imm_offset
            code[i:i + 4] = b'\0\0\0\0'
        if not rip and ins.disp_size == 4 and IMAGE_LO <= struct.unpack_from('<i', code, off + ins.disp_offset)[0] < IMAGE_HI:
            # [base + index*k + rva]: MSVC's image-relative tables (jump tables, data tables)
            d = off + ins.disp_offset
            code[d:d + 4] = bytes(4)
    return bytes(code), refs

class Mapper:
    def __init__(self, old, new, anchors):
        self.old, self.new = old, new
        self.anchors = sorted(anchors)
        self.cache = {}
        self.newcache = {}

    def predict(self, rva):
        a = self.anchors
        if not a:
            return rva
        i = bisect.bisect_left([x for x, _ in a], rva)
        cands = [a[j] for j in (i - 1, i) if 0 <= j < len(a)]
        o, n = min(cands, key=lambda p: abs(p[0] - rva))
        return rva + (n - o)

    def new_masked(self, f):
        if f not in self.newcache:
            self.newcache[f] = masked(self.new, f)
        return self.newcache[f]

    def map_func(self, f):
        """New functions with the same masked bytes, nearest the predicted place first."""
        if f in self.cache:
            return self.cache[f]
        mb, _ = masked(self.old, f)
        size = f[1] - f[0]
        guess = self.predict(f[0])
        cands = [g for g in self.new['funcs'] if g[1] - g[0] == size and abs(g[0] - guess) < 0x100000]
        cands.sort(key=lambda g: abs(g[0] - guess))
        hits = [g for g in cands[:600] if self.new_masked(g)[0] == mb]
        self.cache[f] = hits
        return hits

    def window(self, rva, before=6, after=12):
        """A masked pattern of instructions around rva in the old code: (start, bytes, mask)."""
        f = func_at(self.old, rva)
        start = f[0] if f else max(rva - 0x200, 0x1000)
        end = (f[1] if f else rva + 0x200)
        insns = []
        for ins in MD.disasm(bytes(self.old['img'][start:end]), start):
            if ins.id == 0:
                continue
            insns.append(ins)
        idx = next((i for i, ins in enumerate(insns) if ins.address == rva), None)
        if idx is None:
            if f:
                return None
            insns = [ins for ins in MD.disasm(bytes(self.old['img'][rva:rva + 0x100]), rva) if ins.id]
            idx = 0
        sel = insns[max(0, idx - before): idx + after]
        lo = sel[0].address
        data = bytearray(self.old['img'][lo:sel[-1].address + sel[-1].size])
        mask = bytearray([0xFF]) * len(data)
        for ins in sel:
            o = ins.address - lo
            rip = any(op.type == capstone.x86.X86_OP_MEM and op.mem.base == capstone.x86.X86_REG_RIP for op in ins.operands)
            if rip and ins.disp_size == 4:
                mask[o + ins.disp_offset:o + ins.disp_offset + 4] = bytes(4)
            if (ins.group(capstone.CS_GRP_JUMP) or ins.group(capstone.CS_GRP_CALL)) and ins.imm_size == 4 and ins.imm_offset:
                mask[o + ins.imm_offset:o + ins.imm_offset + 4] = bytes(4)
            if not rip and ins.disp_size == 4 and IMAGE_LO <= struct.unpack_from('<i', data, o + ins.disp_offset)[0] < IMAGE_HI:
                mask[o + ins.disp_offset:o + ins.disp_offset + 4] = bytes(4)
        return lo, bytes(data), bytes(mask)

    def find_window(self, rva, span=0x80000):
        """New places where the masked window around rva matches, nearest the guess first."""
        w = self.window(rva)
        if not w:
            return []
        lo, data, mask = w
        guess = self.predict(lo)
        a = max(0x1000, guess - span)
        b = guess + span + len(data)
        hay = numpy.frombuffer(bytes(self.new['img'][a:b]), dtype=numpy.uint8)
        pat = numpy.frombuffer(data, dtype=numpy.uint8)
        msk = numpy.frombuffer(mask, dtype=numpy.uint8).astype(bool)
        # first byte that is not masked filters candidates
        k = int(numpy.argmax(msk))
        cand = numpy.nonzero(hay[k:len(hay) - len(pat) + k + 1] == pat[k])[0]
        hits = []
        for c in cand:
            seg = hay[c:c + len(pat)]
            if len(seg) == len(pat) and numpy.array_equal(seg[msk], pat[msk]):
                hits.append(a + int(c) + (rva - lo))
        hits.sort(key=lambda h: abs(h - self.predict(rva)))
        return hits

def collect(src):
    found = collections.defaultdict(list)
    pat = re.compile(r'0x([0-9A-Fa-f]{5,7})\b')
    for root, _, files in os.walk(src):
        for name in files:
            if not name.endswith(('.cpp', '.h')):
                continue
            path = os.path.join(root, name)
            for n, line in enumerate(open(path, encoding='utf-8', errors='replace'), 1):
                for m in pat.finditer(line):
                    found[int(m.group(1), 16)].append((path, n, line.strip()))
    return found

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--old', required=True)
    ap.add_argument('--new', required=True)
    ap.add_argument('--src', default='src')
    ap.add_argument('--anchors', help='tsv of old\tnew rvas (from make_signatures --verify)')
    ap.add_argument('--out', default='port_report.tsv')
    args = ap.parse_args()
    old, new = load(args.old), load(args.new)
    anchors = []
    if args.anchors:
        for line in open(args.anchors):
            o, n = line.split()[:2]
            anchors.append((int(o, 16), int(n, 16)))
    mp = Mapper(old, new, anchors)
    offsets = collect(args.src)
    rows = []
    # Data references of the old code, by target, built lazily from the functions we map.
    for rva in sorted(offsets):
        sec = section(old, rva)
        if sec is None or rva < 0x1000:
            continue
        uses = offsets[rva]
        if sec == '.text':
            f = func_at(old, rva)
            g = mp.map_func(f) if f else []
            if len(g) == 1:
                rows.append((rva, g[0][0] + (rva - f[0]), sec, 'same function', f'{f[0]:X}->{g[0][0]:X} size {f[1]-f[0]:X}', uses))
                continue
            hits = mp.find_window(rva)
            twin = f' ({len(g)} identical functions)' if len(g) > 1 else ''
            if len(hits) == 1:
                how = 'local window' + (' in CHANGED function' if f and not g else '') + twin
                rows.append((rva, hits[0], sec, how, f'fn {f[0]:X}-{f[1]:X}' if f else 'no pdata', uses))
            elif len(hits) > 1:
                rows.append((rva, hits[0], sec, f'AMBIGUOUS window x{len(hits)}{twin}', 'nearest of ' + ','.join(f'{h:X}' for h in hits[:4]), uses))
            else:
                rows.append((rva, None, sec, 'NOT FOUND' + (' (function changed)' if f and not g else ''), f'guess {mp.predict(rva):X}', uses))
        else:
            rows.append((rva, None, sec, 'data', '', uses))
    # Data: find old code that references each data offset (exact, or a base below it).
    data = [r for r in rows if r[3] == 'data']
    if data:
        text = next(s for s in old['pe'].sections if s.Name.startswith(b'.text'))
        lo = text.VirtualAddress
        buf = numpy.frombuffer(old['img'][lo:lo + text.Misc_VirtualSize], dtype=numpy.uint8)
        n = len(buf) - 8
        disp = (buf[0:n].astype(numpy.int64) | (buf[1:n+1].astype(numpy.int64) << 8) |
                (buf[2:n+2].astype(numpy.int64) << 16) | (buf[3:n+3].astype(numpy.int64) << 24))
        disp = numpy.where(disp >= 2**31, disp - 2**32, disp)
        pos = numpy.arange(n, dtype=numpy.int64) + lo
        out = []
        for row in rows:
            if row[3] != 'data':
                out.append(row); continue
            rva = row[0]
            votes = collections.Counter()
            seen = 0
            for tail in (0, 1, 4, 2):  # bytes of immediate after the displacement
                hits = numpy.nonzero(pos + 4 + tail + disp == rva)[0]
                for h in hits[:60]:
                    p = int(pos[h])
                    f = func_at(old, p)
                    if not f:
                        continue
                    g = mp.map_func(f)
                    if len(g) != 1:
                        continue
                    _, orefs = masked(old, f)
                    _, nrefs = mp.new_masked(g[0])
                    for (oa, od, ot, _), (na, nd, nt, _) in zip(orefs, nrefs):
                        if od == p and ot == rva:
                            votes[nt] += 1
                            seen += 1
            if not votes:
                # Image-relative tables: [base + index*k + rva] with base = the image (MSVC);
                # the 32-bit rva is in the instruction as it is.
                for h in numpy.nonzero(disp == rva)[0][:60]:
                    p = int(pos[h])
                    f = func_at(old, p)
                    if not f:
                        continue
                    g = mp.map_func(f)
                    if len(g) == 1:
                        q = g[0][0] + (p - f[0])
                        votes[struct.unpack_from('<i', mp.new['img'], q)[0]] += 1
                        seen += 1
                        continue
                    for q in mp.find_window(p)[:1]:
                        votes[struct.unpack_from('<i', mp.new['img'], q)[0]] += 1
                        seen += 1
            done = None
            if votes:
                (best, n), = votes.most_common(1)
                done = (best, f'{n} of {seen} references agree' + ('' if len(votes) == 1 else f'; OTHERS {dict((hex(k), v) for k, v in votes.items() if k != best)}'))
            if done:
                out.append((rva, done[0], row[2], 'data ref' if 'OTHERS' not in done[1] else 'DATA REFS DISAGREE', done[1], row[5]))
            else:
                out.append((rva, None, row[2], 'DATA: NO DIRECT REF', f'guess {mp.predict(rva):X}', row[5]))
        rows = out
    with open(args.out, 'w', encoding='utf-8') as f:
        for rva, new_rva, sec, how, note, uses in rows:
            where = '; '.join(f'{os.path.relpath(p, args.src)}:{n}' for p, n, _ in uses[:6])
            f.write(f'{rva:X}\t{new_rva:X}\t' if new_rva is not None else f'{rva:X}\t-\t')
            f.write(f'{sec}\t{how}\t{note}\t{len(uses)}\t{where}\n')
    c = collections.Counter(r[3] for r in rows)
    print('offsets:', len(rows), dict(c))

if __name__ == '__main__':
    main()
