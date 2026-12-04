"""Rewrites the game offsets in the source with a port table (old RVA -> new RVA), in one pass,
so that no value is mapped twice.

    python -I tools/port_apply.py docs/port/<table>.tsv src tools/signature_targets.txt ...
"""
import os, re, sys

def table(path):
    m = {}
    for line in open(path, encoding='utf-8'):
        if line.startswith('#') or not line.strip():
            continue
        old, new = line.split('\t')[:2]
        m[int(old, 16)] = int(new, 16)
    return m

def rewrite(path, mapping, counts):
    text = open(path, encoding='utf-8', newline='').read()
    def sub(m):
        value = int(m.group(2), 16)
        if value not in mapping:
            return m.group(0)
        counts[path] = counts.get(path, 0) + 1
        digits = m.group(2)
        new = '%X' % mapping[value] if not digits.islower() else '%x' % mapping[value]
        return m.group(1) + new
    out = re.sub(r'(0x)([0-9A-Fa-f]{5,7})\b', sub, text)
    if out != text:
        open(path, 'w', encoding='utf-8', newline='').write(out)

def main():
    mapping = table(sys.argv[1])
    counts = {}
    for target in sys.argv[2:]:
        if os.path.isdir(target):
            for root, _, files in os.walk(target):
                for name in files:
                    if name.endswith(('.cpp', '.h', '.hlsl', '.md')):
                        rewrite(os.path.join(root, name), mapping, counts)
        else:
            rewrite(target, mapping, counts)
    print('constants rewritten:', sum(counts.values()), 'in', len(counts), 'files')

if __name__ == '__main__':
    main()
