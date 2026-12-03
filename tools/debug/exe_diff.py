"""What changed between two builds of the game (Markdown): the regions of code whose functions
changed or moved, named by the text they use, and which of the mod's known offsets are in them.

    python -I tools/debug/exe_diff.py <old GhostOfTsushima.exe> <new GhostOfTsushima.exe>
                                      [--detail OLD:NEW ...] [--most 60] [-o diff.md]

The old build's functions (.pdata) are walked in order with a running shift: one whose size is
the same at the shifted place is taken as unchanged; one found a little further on changes the
shift (code was added or removed before it); the rest changed or went, and are grouped into
regions. New functions that nothing old maps to are grouped the same way (added code). Each
region is named by the strings its functions refer to. The mod's offsets (Signatures.h, the
port table, src/ comments, RE-NOTES.md: the names of the build they were written for, usually
the old one) that fall in a changed region are listed: those need tools/port_offsets.py.
--detail OLD:NEW diffs two functions instruction by instruction (addresses masked).
Both exes are read as data (pefile, capstone); nothing is run.
"""
import argparse
import difflib
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(1, os.path.dirname(HERE))  # tools/, for port_offsets.py
import botlog  # noqa: E402

GAP = 0x2000  # functions this close make one region


def walk(old, new):
    """(unchanged count, shift changes [(old rva, shift before, after)], lost old functions,
    new function starts that something old maps to)."""
    newsize = {f[0]: f[1] - f[0] for f in new['funcs']}
    shift, same, moved, lost, hit = 0, 0, [], [], set()
    for f in old['funcs']:
        size = f[1] - f[0]
        if newsize.get(f[0] + shift) == size:
            same += 1
            hit.add(f[0] + shift)
            continue
        found = None
        for d in range(-0x400, 0x4000, 0x10):
            if newsize.get(f[0] + shift + d) == size:
                found = shift + d
                break
        if found is None:
            lost.append(f)
            continue
        moved.append((f[0], shift, found))
        shift = found
        same += 1
        hit.add(f[0] + shift)
    return same, moved, lost, hit


def cluster(funcs):
    regions = []
    for f in funcs:
        if regions and f[0] - regions[-1][1] < GAP:
            regions[-1][1] = max(regions[-1][1], f[1])
            regions[-1][2] += 1
        else:
            regions.append([f[0], f[1], 1])
    return regions


def text_at(img, rva):
    s = bytes(img[rva:rva + 96]).split(b'\0')[0]
    if len(s) >= 5 and all(32 <= c < 127 for c in s):
        return s.decode()
    w = bytes(img[rva:rva + 192])
    try:
        t = w.decode('utf-16-le').split('\0')[0]
        if len(t) >= 5 and all(32 <= ord(c) < 127 for c in t):
            return 'L"' + t + '"'
    except UnicodeDecodeError:
        pass
    return None


def strings_of(po, build, lo, hi, most=6, funcs=40):
    out = []
    for f in [f for f in build['funcs'] if lo <= f[0] < hi][:funcs]:
        _, refs = po.masked(build, f)
        for _, _, target, _ in refs:
            s = text_at(build['img'], target)
            if s and s not in out:
                out.append(s)
                if len(out) >= most:
                    return out
    return out


def norm(po, build, f):
    out = []
    for ins in po.MD.disasm(bytes(build['img'][f[0]:f[1]]), f[0]):
        if ins.id == 0:
            continue
        out.append(re.sub(r'0x[0-9a-f]{5,}', 'ADDR', f'{ins.mnemonic} {ins.op_str}'))
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('old')
    p.add_argument('new')
    p.add_argument('--detail', nargs='*', default=[], help='OLD:NEW function offsets (hex) to diff')
    p.add_argument('--most', type=int, default=60, help='regions listed (default 60)')
    p.add_argument('-o', '--out')
    args = p.parse_args()
    import port_offsets as po  # needs pefile, capstone, numpy

    old, new = po.load(args.old), po.load(args.new)
    same, moved, lost, hit = walk(old, new)
    added = [f for f in new['funcs'] if f[0] not in hit]
    changed = cluster(lost)
    grown = cluster(added)
    names = botlog.Names()
    out = []
    w = out.append
    w(f'# {os.path.basename(args.old)} -> {os.path.basename(args.new)}')
    w('')
    w(f'- Old: {args.old}: {len(old["funcs"])} functions; new: {args.new}: {len(new["funcs"])} functions')
    w(f'- Unchanged in size at the running shift: **{same}**; changed or gone: **{len(lost)}** in '
      f'{len(changed)} region(s); new code: {len(added)} function(s) in {len(grown)} region(s)')
    w(f'- Places where the shift changes (code added or removed before them): {len(moved)}')
    w('')
    w('## Shift changes')
    w('')
    w(botlog.md_table([(f'+0x{a:X}', f'{s0:+#x}', f'{s1:+#x}', f'{s1 - s0:+#x}') for a, s0, s1 in moved[:args.most]],
                      ['old offset', 'shift before', 'after', 'change']))
    if len(moved) > args.most:
        w(f'\n... and {len(moved) - args.most} more')
    w('')
    w('## Changed or gone (old build), by region')
    w('')
    rows = []
    for lo, hi, k in sorted(changed, key=lambda r: -r[2])[:args.most]:
        known = names.within(lo, hi)
        mod = '; '.join(f'+0x{a:X} {labels[0][:60]}' for a, labels in known[:3])
        rows.append((f'+0x{lo:X}-+0x{hi:X}', k, ' / '.join(s[:50] for s in strings_of(po, old, lo, hi)), mod))
    w(botlog.md_table(rows, ['region', 'functions', 'its text', "the mod's offsets in it"]))
    w('')
    w('## New code (new build), by region')
    w('')
    rows = [(f'+0x{lo:X}-+0x{hi:X}', k, ' / '.join(s[:50] for s in strings_of(po, new, lo, hi)))
            for lo, hi, k in sorted(grown, key=lambda r: -r[2])[:args.most]]
    w(botlog.md_table(rows, ['region', 'functions', 'its text']))
    w('')
    affected = []
    for lo, hi, _ in changed:
        for a, labels in names.within(lo, hi):
            affected.append((f'+0x{a:X}', labels[0][:110]))
    w(f"## The mod's known offsets in changed code: {len(affected)}")
    w('')
    w(botlog.md_table(affected, ['offset (old build)', 'what']) if affected else 'None: every known offset is in code '
      'that kept its size (it may still have moved: run tools/port_offsets.py).')
    for pair in args.detail:
        o, n = (int(x, 16) for x in pair.split(':'))
        fo, fn = po.func_at(old, o), po.func_at(new, n)
        if not fo or not fn:
            w(f'\n--detail {pair}: no function there')
            continue
        a, b = norm(po, old, fo), norm(po, new, fn)
        diff = [l for l in difflib.unified_diff(a, b, lineterm='', n=1) if not l.startswith(('---', '+++'))]
        w('')
        w(f'## +0x{fo[0]:X}-+0x{fo[1]:X} (old, {len(a)} instructions) -> +0x{fn[0]:X}-+0x{fn[1]:X} (new, {len(b)}): '
          f'{sum(1 for l in diff if l[:1] in "+-")} changed lines')
        w('')
        w('```diff')
        out.extend(diff[:80])
        w('```')
    text = '\n'.join(out)
    if args.out:
        with open(args.out, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text + '\n')
        print(f'wrote {args.out}')
    else:
        sys.stdout.reconfigure(encoding='utf-8')
        print(text)


if __name__ == '__main__':
    main()
