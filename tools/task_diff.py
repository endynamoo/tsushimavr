"""Compare two task-graph dumps (task_dump_<n>.txt, from task_dump.txt; docs/CRUNCH-START-RESEARCH.md,
"The task dump").

    python tools/task_diff.py A B [--all] [--limit N]
    python tools/task_diff.py --selftest

Tasks are matched by their index (the word at +8; the slot when unreadable). It lists:
  1. the tasks whose state changed (the game's own state: unavailable 0, available 1, complete 2),
     grouped by the change (e.g. "1 -> 2": available to complete);
  2. the offsets that changed in many tasks, and which of them look like state (small ints that
     flip between a few values), for the task bytes and the state record;
  3. each changed task with its changed fields (old -> new), state-like fields first.
Pointers (8-byte values that look like heap or image addresses) differ between any two loads, so
they are left out unless --all.
"""

import collections
import re
import sys

TASK_RE = re.compile(r"^task (\d+) at 0x([0-9A-Fa-f]+) index (-?\d+) state (\S+) (\S+) (.*)$")
BAD_RE = re.compile(r"^task (\d+) at 0x([0-9A-Fa-f]+) unreadable")
HEX_RE = re.compile(r"^  (s?)([0-9A-Fa-f]{2,3}):((?: [0-9A-Fa-f]{2})+)\s*$")
STATE_NAMES = {0: "unavailable", 1: "available", 2: "complete"}


class Task:
    def __init__(self, slot, address, index, state, rest):
        self.slot = slot
        self.address = address
        self.index = index
        self.state = state
        self.rest = rest
        self.bytes = bytearray()
        self.state_bytes = bytearray()

    @property
    def key(self):
        return self.index if self.index >= 0 else ("slot", self.slot)

    def label(self):
        head = re.search(r"head (\S+)", self.rest)
        return f"index {self.index} (slot {self.slot}{', head ' + head.group(1) if head else ''})"


def parse(text):
    """Returns (header lines, graph bytes, {key: Task})."""
    header, graph, tasks = [], bytearray(), {}
    current = None
    for line in text.splitlines():
        m = TASK_RE.match(line)
        if m:
            state = int(m.group(4)) if m.group(4).lstrip("-").isdigit() else None
            current = Task(int(m.group(1)), int(m.group(2), 16), int(m.group(3)), state, m.group(6))
            tasks[current.key] = current
            continue
        m = BAD_RE.match(line)
        if m:
            current = Task(int(m.group(1)), int(m.group(2), 16), -1, None, "")
            tasks[current.key] = current
            continue
        m = HEX_RE.match(line)
        if m:
            data = bytes(int(x, 16) for x in m.group(3).split())
            if current is None:
                graph += data
            elif m.group(1):
                current.state_bytes += data
            else:
                current.bytes += data
            continue
        if line.startswith("#"):
            header.append(line)
    return header, graph, tasks


def looks_like_pointer(value):
    return 0x10000000000 <= value < 0x800000000000 or 0x140000000 <= value < 0x150000000


def fields(a, b):
    """The changed fields between two byte strings: (offset, size, old, new), state-like first.

    Each changed 8-byte-aligned qword that looks like a pointer on both sides is one field.
    Otherwise each changed 4-byte-aligned dword is one field."""
    out = []
    n = min(len(a), len(b))
    off = 0
    while off < n:
        if a[off:off + 8] == b[off:off + 8]:
            off += 8
            continue
        if off % 8 == 0 and off + 8 <= n:
            qa = int.from_bytes(a[off:off + 8], "little")
            qb = int.from_bytes(b[off:off + 8], "little")
            if looks_like_pointer(qa) and looks_like_pointer(qb):
                out.append((off, 8, qa, qb))
                off += 8
                continue
        for sub in (off, off + 4):
            if sub + 4 <= n and a[sub:sub + 4] != b[sub:sub + 4]:
                out.append((sub, 4, int.from_bytes(a[sub:sub + 4], "little"),
                            int.from_bytes(b[sub:sub + 4], "little")))
        off += 8
    return out


def state_like(old, new):
    """A small int that flips: both sides small, or only the low bits differ (packed flags)."""
    if old < 16 and new < 16:
        return True
    return (old ^ new) < 16 and (old ^ new) != 0


def is_pointer_field(f):
    return f[1] == 8


def describe(f, prefix=""):
    off, size, old, new = f
    bits = ""
    if size == 4 and (old ^ new) < 0x100:
        bits = f" (bits {old ^ new:#x}; low 4 signed {((old & 0xF) ^ 8) - 8} -> {((new & 0xF) ^ 8) - 8})"
    return f"{prefix}+0x{off:X}: 0x{old:X} -> 0x{new:X}{bits}"


def diff(text_a, text_b, show_all=False, limit=400, out=print):
    head_a, graph_a, a = parse(text_a)
    head_b, graph_b, b = parse(text_b)
    out(f"A: {head_a[0] if head_a else '(no header)'}")
    out(f"B: {head_b[0] if head_b else '(no header)'}")
    only_a = [k for k in a if k not in b]
    only_b = [k for k in b if k not in a]
    out(f"tasks: A {len(a)}, B {len(b)}; only in A {len(only_a)}, only in B {len(only_b)}")
    for name, keys, side in (("only in A", only_a, a), ("only in B", only_b, b)):
        for k in keys[:20]:
            out(f"  {name}: {side[k].label()} state {side[k].state}")
        if len(keys) > 20:
            out(f"  {name}: ... {len(keys) - 20} more")

    # 1. The game's state.
    moves = collections.defaultdict(list)
    for k, ta in a.items():
        tb = b.get(k)
        if tb is not None and ta.state != tb.state:
            moves[(ta.state, tb.state)].append(tb)
    out("")
    out("== state changes (the game's query: 0 unavailable, 1 available, 2 complete)")
    if not moves:
        out("  none")
    for (sa, sb), ts in sorted(moves.items(), key=lambda kv: -len(kv[1])):
        out(f"  {sa} {STATE_NAMES.get(sa, '?')} -> {sb} {STATE_NAMES.get(sb, '?')}: {len(ts)} tasks")
        out("    indexes: " + " ".join(str(t.index) for t in sorted(ts, key=lambda t: t.index)[:limit]))

    # 2. Offsets that change across tasks.
    changed = []  # (task B, [task fields], [state fields])
    per_offset = collections.Counter()
    per_offset_like = collections.Counter()
    values = collections.defaultdict(collections.Counter)
    for k, ta in a.items():
        tb = b.get(k)
        if tb is None:
            continue
        tf = [f for f in fields(ta.bytes, tb.bytes) if show_all or not is_pointer_field(f)]
        sf = [f for f in fields(ta.state_bytes, tb.state_bytes) if show_all or not is_pointer_field(f)]
        for where, fs in (("", tf), ("s", sf)):
            for f in fs:
                key = (where, f[0])
                per_offset[key] += 1
                if state_like(f[2], f[3]):
                    per_offset_like[key] += 1
                    values[key][(f[2], f[3])] += 1
        if tf or sf:
            changed.append((tb, tf, sf))
    out("")
    out("== offsets that changed (task bytes +0x.., state record s+0x..), most tasks first")
    for (where, off), count in per_offset.most_common(40):
        like = per_offset_like[(where, off)]
        top = ", ".join(f"{o:#x}->{n:#x} x{c}" for (o, n), c in values[(where, off)].most_common(4))
        flag = "  STATE-LIKE" if like and like * 2 >= count else ""
        out(f"  {where}+0x{off:X}: {count} tasks, {like} small-int flips{flag}{'  [' + top + ']' if top else ''}")

    # 3. Each changed task.
    out("")
    out(f"== changed tasks: {len(changed)}" + ("" if show_all else " (pointers left out; --all shows them)"))
    changed.sort(key=lambda c: (-(sum(state_like(f[2], f[3]) for f in c[1] + c[2])), c[0].index))
    for tb, tf, sf in changed[:limit]:
        ta = a[tb.key]
        state = f"state {ta.state} -> {tb.state}" if ta.state != tb.state else f"state {tb.state}"
        out(f"  {tb.label()} {state}")
        for f in sorted(sf, key=lambda f: not state_like(f[2], f[3])):
            out("    " + describe(f, "s") + ("  *" if state_like(f[2], f[3]) else ""))
        for f in sorted(tf, key=lambda f: not state_like(f[2], f[3])):
            out("    " + describe(f) + ("  *" if state_like(f[2], f[3]) else ""))
    if len(changed) > limit:
        out(f"  ... {len(changed) - limit} more (--limit)")

    # The graph's head.
    gf = [f for f in fields(graph_a, graph_b) if show_all or not is_pointer_field(f)]
    out("")
    out(f"== the graph's head: {len(gf)} changed fields")
    for f in gf[:40]:
        out("    " + describe(f, "graph"))
    return moves, changed


def selftest():
    def dump(states, flip):
        lines = ["# task_dump 1: test", "graph +0x33C9CF0 (16 bytes)", "  000:" + " 00" * 16]
        for i, s in enumerate(states):
            lines.append(f"task {i} at 0x2000000{i:04X} index {i} state {s} x parent -1 children [0,0) kids 0+0 flag54 0 head 0x0000000000000001")
            body = bytearray(0x20)
            body[8] = i
            body[0x10:0x18] = (0x20000001000 + (0x100 if flip else 0)).to_bytes(8, "little")
            body[0x1C] = 3 if (flip and i == 1) else 1
            for row in range(0, 0x20, 16):
                lines.append(f"  {row:03X}:" + "".join(f" {x:02X}" for x in body[row:row + 16]))
            lines.append("  state record")
            rec = bytearray(0x30)
            rec[0x20] = s
            for row in range(0, 0x30, 16):
                lines.append(f"  s{row:02X}:" + "".join(f" {x:02X}" for x in rec[row:row + 16]))
        lines.append("task 9 at 0x10 unreadable (0 bytes)")
        return "\n".join(lines) + "\n"
    a, b = dump([1, 1, 0], False), dump([2, 1, 0], True)
    _, graph, tasks = parse(a)
    ok = len(tasks) == 4 and len(graph) == 16 and tasks[0].state == 1 and len(tasks[0].state_bytes) == 0x30
    ok = ok and len(tasks[0].bytes) == 0x20 and ("slot", 9) in tasks
    sink = []
    moves, changed = diff(a, b, out=sink.append)
    ok = ok and list(moves.keys()) == [(1, 2)] and moves[(1, 2)][0].index == 0
    # Task 0: its state record; task 1: +0x1C 1 -> 3 (state-like); the pointer at +0x10 is left out.
    ok = ok and sorted(t.index for t, _, _ in changed) == [0, 1]
    text = "\n".join(sink)
    ok = ok and "+0x1C: 0x1 -> 0x3" in text and "+0x10:" not in text and "STATE-LIKE" in text
    sink2 = []
    diff(a, b, show_all=True, out=sink2.append)
    ok = ok and "+0x10: 0x20000001000 -> 0x20000001100" in "\n".join(sink2)
    print("task_diff selftest:", "passed" if ok else "FAILED")
    if not ok:
        print(text)
    return 0 if ok else 1


def main(argv):
    if "--selftest" in argv:
        return selftest()
    show_all = "--all" in argv
    limit = 400
    args = []
    i = 0
    while i < len(argv):
        if argv[i] == "--limit" and i + 1 < len(argv):
            limit = int(argv[i + 1])
            i += 2
            continue
        if not argv[i].startswith("--"):
            args.append(argv[i])
        i += 1
    if len(args) != 2:
        print(__doc__)
        return 2
    with open(args[0], encoding="utf-8", errors="replace") as fa, open(args[1], encoding="utf-8", errors="replace") as fb:
        diff(fa.read(), fb.read(), show_all=show_all, limit=limit)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
