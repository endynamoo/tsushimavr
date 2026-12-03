"""Checks (and with --apply refreshes) the expected game bytes in the source against a port.

For every byte array the source checks against a game offset -- `{0xRVA, {0x.., ...}}`,
`Bytes(0xRVA or kConst, kArray)`, or an array kFooCode/kFoo next to kFooCodeAt/kFoo -- the
bytes must be the old exe's at the old RVA. They are refreshed to the new exe's at the new
RVA (same length) only then, so an array that describes something else is never touched.
Run it BEFORE tools/port_apply.py (it reads the old offsets in the source).

    python -I tools/port_bytes.py --old <old exe> --new <new exe> --table <tsv> [--apply] src
"""
import argparse, os, re, sys
import pefile

def image(path):
    return pefile.PE(path, fast_load=True).get_memory_mapped_image()

def table(path):
    m = {}
    for line in open(path, encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        a, b = line.split('\t')[:2]
        m[int(a, 16)] = int(b, 16)
    return m

BYTE = re.compile(r'0x([0-9A-Fa-f]{2})\b')

def parse_bytes(s):
    return bytes(int(x, 16) for x in BYTE.findall(s))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--old', required=True); ap.add_argument('--new', required=True)
    ap.add_argument('--table', required=True); ap.add_argument('--apply', action='store_true')
    ap.add_argument('src')
    a = ap.parse_args()
    old, new, mp = image(a.old), image(a.new), table(a.table)
    results = []
    for root, _, files in os.walk(a.src):
        for name in files:
            if not name.endswith(('.cpp', '.h')):
                continue
            path = os.path.join(root, name)
            text = open(path, encoding='utf-8', newline='').read()
            consts = {m.group(1): int(m.group(2), 16) for m in re.finditer(
                r'constexpr\s+(?:uintptr_t|uint32_t|uint64_t|int|unsigned)\s+(k\w+)\s*=\s*0x([0-9A-Fa-f]{5,7})\b', text)}
            for m in re.finditer(r'(?:constexpr\s+)?uintptr_t\s+(?:\w+\s*=\s*0x[0-9A-Fa-f]+,\s*)*(k\w+)\s*=\s*0x([0-9A-Fa-f]{5,7})\b', text):
                consts.setdefault(m.group(1), int(m.group(2), 16))
            arrays = {m.group(1): (m.start(2), m.end(2)) for m in re.finditer(
                r'constexpr\s+uint8_t\s+(k\w+)\s*\[\]\s*=\s*\{([^}]*)\}', text)}
            uses = []  # (rva, span of the bytes text, label)
            for m in re.finditer(r'\{\s*0x([0-9A-Fa-f]{5,7})\s*,\s*\{([^}]*)\}', text):
                uses.append((int(m.group(1), 16), (m.start(2), m.end(2)), 'inline'))
            for m in re.finditer(r'Bytes\(\s*(0x[0-9A-Fa-f]{5,7}|k\w+)\s*,\s*(k\w+)\s*\)', text):
                where, arr = m.group(1), m.group(2)
                rva = int(where, 16) if where.startswith('0x') else consts.get(where)
                if rva is not None and arr in arrays:
                    uses.append((rva, arrays[arr], f'Bytes({where}, {arr})'))
            for arr, span in arrays.items():
                for cand in (arr + 'At', arr[:-4] if arr.endswith('Code') else None, arr[:-4] + 'At' if arr.endswith('Code') else None):
                    if cand and cand in consts and not any(u[1] == span for u in uses):
                        uses.append((consts[cand], span, f'{arr} @ {cand}'))
            edits = []
            for rva, (s, e), label in uses:
                want = parse_bytes(text[s:e])
                if not want or rva not in mp:
                    results.append((path, label, rva, None, 'NOT IN TABLE' if want else 'empty')); continue
                n = mp[rva]
                old_ok = bytes(old[rva:rva + len(want)]) == want
                now = bytes(new[n:n + len(want)])
                if now == want:
                    results.append((path, label, rva, n, 'same')); continue
                if not old_ok:
                    results.append((path, label, rva, n, 'OLD BYTES DIFFER TOO (not a code check?)')); continue
                results.append((path, label, rva, n, 'refreshed' if a.apply else 'would refresh', want, now))
                edits.append((s, e, now))
            if a.apply and edits:
                for s, e, now in sorted(edits, reverse=True):
                    body = text[s:e]
                    it = iter(now)
                    body = BYTE.sub(lambda m: '0x%02X' % next(it), body)
                    text = text[:s] + body + text[e:]
                open(path, 'w', encoding='utf-8', newline='').write(text)
    from collections import Counter
    print(Counter(r[4] for r in results))
    for r in results:
        if r[4] not in ('same',):
            extra = ''
            if len(r) > 5:
                diff = [i for i in range(len(r[5])) if r[5][i] != r[6][i]]
                extra = f' differ at {diff[:8]}: old {r[5][diff[0]:diff[0]+4].hex()} new {r[6][diff[0]:diff[0]+4].hex()}'
            print(f'  {os.path.relpath(r[0], a.src)} {r[1]} {r[2]:X}->{(r[3] or 0):X}: {r[4]}{extra}')

if __name__ == '__main__':
    main()
