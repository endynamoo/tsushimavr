"""Byte signatures for every game offset in tools/signature_targets.txt.

The mod uses fixed offsets for one game build. A signature finds the same place again
after an update moves the code. For each target this script:

- finds the function around it in the exe's unwind table (.pdata), and checks that the
  offset is the start of an instruction there;
- for code, grows a pattern from the target (or from up to six instructions before it)
  until it matches exactly once in .text;
- for data (globals, tables, vtables), finds the instructions that reach it through a
  RIP-relative address, and grows a pattern from the best of them. The address is then
  read back from that instruction.

Branch targets and RIP-relative displacements are wildcards, because they change when
any code moves. Struct offsets and constants are kept, so a pattern stops matching when
the code it relies on really changes.

It also checks the GoTFix patterns in src/platform/PatternScan.cpp against this build.

  python -I tools/make_signatures.py                 # write the outputs
  python -I tools/make_signatures.py --exe OTHER.exe --verify
        # check the committed signatures against another build of the game

Outputs: build/signatures.json, src/core/Signatures.h and docs/SIGNATURES.md.
"""
import argparse
import bisect
import datetime
import json
import os
import re
import struct
import sys

import capstone as cs
import numpy as np
import pefile

DEFAULT_EXE = (r"C:\Program Files (x86)\Steam\steamapps\common"
               r"\Ghost of Tsushima DIRECTOR'S CUT\GhostOfTsushima.exe")
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MIN_BYTES = 12      # never shorter than this, so one small change does not make it common
MAX_BYTES = 96
BACK_STEPS = 6      # how many instructions before the target a pattern may start
MAX_REFS = 60       # code references tried for one data target

GOTFIX = [  # name, pattern, offset: kept in step with src/platform/PatternScan.cpp
    ("resolution", "89 ?? ?? ?? ?? ?? C1 ?? 03 89 ?? ?? ?? ?? ?? 41 ?? ?? C1 ?? 03", 0),
    ("letterbox", "83 ?? ?? ?? ?? ?? 00 7C ?? 48 ?? ?? 48 ?? ?? FF 90 ?? ?? ?? ?? 84 ??", 9),
    ("cutscene_fov", "0F 28 ?? E8 ?? ?? ?? ?? F6 ?? ?? ?? ?? ?? 01", 0),
    ("aspect_limit", "89 ?? ?? 84 ?? 74 ?? 84 ?? 74 ?? 48 ?? ?? ?? 48 ?? ?? ?? E8 ?? ?? ?? ??", 0),
    ("fov_limit", "74 ?? F3 0F ?? ?? ?? ?? ?? ?? 0F ?? ?? ?? 88 ?? ?? ?? ?? ?? 0F ?? ?? ??", 2),
    ("movie_name", "F7 ?? ?? ?? ?? ?? 48 ?? ?? ?? 48 ?? ?? ?? 01 00 00 00", 0),
    ("movie_player", "0F ?? ?? 0F ?? ?? ?? 0F ?? ?? 73 ?? 0F ?? ?? 89 ?? ?? F3 0F ?? ?? F3 0F ?? ??", 0),
]


class Image:
    def __init__(self, path):
        pe = pefile.PE(path, fast_load=True)
        raw = pe.__data__
        self.path = path
        self.size = len(raw)
        self.sections = []
        for s in pe.sections:
            name = s.Name.rstrip(b"\0").decode()
            self.sections.append((name, s.VirtualAddress, s.Misc_VirtualSize))
            if name == ".text":
                n = min(s.SizeOfRawData, s.Misc_VirtualSize)
                self.text = bytes(raw[s.PointerToRawData:s.PointerToRawData + n])
                self.text_rva = s.VirtualAddress
            if name == ".pdata":
                pdata = bytes(raw[s.PointerToRawData:s.PointerToRawData + s.Misc_VirtualSize])
        self.arr = np.frombuffer(self.text, dtype=np.uint8)
        triples = struct.iter_unpack("<III", pdata[:len(pdata) // 12 * 12])
        chunks = sorted((b, e) for b, e, _ in triples if b and e > b)
        self.begins = [b for b, _ in chunks]
        self.ends = [e for _, e in chunks]
        self.md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_64)
        self.md.detail = True
        self._cache = {}

    def section_of(self, rva):
        for name, va, size in self.sections:
            if va <= rva < va + size:
                return name
        return "?"

    def chunk(self, rva):
        i = bisect.bisect_right(self.begins, rva) - 1
        if i >= 0 and self.begins[i] <= rva < self.ends[i]:
            return self.begins[i], self.ends[i]
        return None

    def disasm(self, start, end):
        key = (start, end)
        if key not in self._cache:
            lo, hi = start - self.text_rva, end - self.text_rva
            self._cache[key] = list(self.md.disasm(self.text[lo:hi], start))
        return self._cache[key]

    def insns_around(self, rva):
        """The instructions of the chunk holding rva, and the index of the one at rva.
        None when rva is not an instruction start."""
        ch = self.chunk(rva)
        if not ch:
            return None, None, False
        return self.insns_in(ch, rva)

    def insns_in(self, ch, rva):
        ins = self.disasm(*ch)
        addrs = [i.address for i in ins]
        k = bisect.bisect_left(addrs, rva)
        if k < len(addrs) and addrs[k] == rva:
            # Let a pattern run on past the chunk's end if it needs to.
            tail = list(self.md.disasm(self.text[ch[1] - self.text_rva:ch[1] - self.text_rva + MAX_BYTES], ch[1]))
            return ins + tail, k, True
        return ins, None, True


def insn_bytes(insn):
    """The instruction's bytes, and a mask with 0 over what moves between builds."""
    b = list(insn.bytes)
    m = [1] * len(b)
    wild = []
    for op in insn.operands:
        if op.type == cs.x86.X86_OP_MEM and op.mem.base == cs.x86.X86_REG_RIP:
            wild.append((insn.disp_offset, 4))  # always 4 in x64; capstone says 2 for some SSE
    if (insn.group(cs.CS_GRP_JUMP) or insn.group(cs.CS_GRP_CALL)) and insn.imm_size:
        if any(op.type == cs.x86.X86_OP_IMM for op in insn.operands):
            wild.append((insn.imm_offset, insn.imm_size))
    for off, size in wild:
        for j in range(off, off + size):
            m[j] = 0
    return b, m


def rip_target(insn):
    for op in insn.operands:
        if op.type == cs.x86.X86_OP_MEM and op.mem.base == cs.x86.X86_REG_RIP:
            return insn.address + insn.size + op.mem.disp
    return None


def grow(img, insns, start, must_reach):
    """Grow a pattern from insns[start] until it is unique in .text and covers
    must_reach (an index into insns). Returns (bytes, mask) or None."""
    arr, n = img.arr, len(img.arr)
    b, m, pos = [], [], None
    for k in range(start, len(insns)):
        ib, im = insn_bytes(insns[k])
        for j, (byte, keep) in enumerate(zip(ib, im)):
            if not keep:
                continue
            at = len(b) + j
            if pos is None:
                pos = np.flatnonzero(arr == byte) - at
                pos = pos[pos >= 0]
            else:
                p = pos + at
                pos = pos[p < n]
                pos = pos[arr[pos + at] == byte]
        b += ib
        m += im
        if len(b) > MAX_BYTES:
            return None
        if k >= must_reach and len(b) >= MIN_BYTES and pos is not None and len(pos) == 1:
            return b, m
    return None


def best_pattern(img, insns, idx):
    """The shortest unique pattern that holds insns[idx]; prefers starting at it."""
    best = None
    for back in range(0, BACK_STEPS + 1):
        s = idx - back
        if s < 0:
            break
        got = grow(img, insns, s, idx)
        if got:
            at = insns[idx].address - insns[s].address
            score = len(got[0]) + 2 * back
            if best is None or score < best[0]:
                best = (score, got[0], got[1], at)
    return best


def text_of(b, m):
    return " ".join(f"{x:02X}" if k else "??" for x, k in zip(b, m))


def code_target(img, t):
    insns, idx, has_chunk = img.insns_around(t["rva"])
    leaf = False
    if not has_chunk:
        # A leaf function has no unwind data. Take the target as its start, as the mod
        # does, when padding or a return comes right before it.
        prev = img.text[t["rva"] - img.text_rva - 1]
        if prev not in (0xCC, 0xC3, 0x90):
            return {"error": "not in .pdata, and not after padding or a return"}
        insns, idx, _ = img.insns_in((t["rva"], t["rva"] + MAX_BYTES), t["rva"])
        leaf = True
    if idx is None:
        return {"error": "not the start of an instruction"}
    best = best_pattern(img, insns, idx)
    if not best:
        return {"error": "no unique pattern within %d bytes" % MAX_BYTES}
    _, b, m, at = best
    ch = img.chunk(t["rva"])
    r = {"pattern": text_of(b, m), "at": at, "resolve": "direct",
         "function": ch[0] if ch else t["rva"],
         "insn": f"{insns[idx].mnemonic} {insns[idx].op_str}".strip()}
    if leaf:
        r["leaf"] = True
    return r


def data_refs(img, target):
    """RVAs of instructions in .text whose RIP-relative operand is target."""
    found = set()
    n = len(img.text)
    for a in range(4):
        cnt = (n - a) // 4
        d = np.frombuffer(img.text, dtype="<i4", count=cnt, offset=a).astype(np.int64)
        pos = a + 4 * np.arange(cnt, dtype=np.int64)
        base = target - img.text_rva - pos - 4
        for k in range(0, 5):  # trailing immediate of 0 to 4 bytes
            for p in np.flatnonzero(d == base - k):
                found.add(int(pos[p]) + img.text_rva)
    refs = []
    for drva in sorted(found):
        ch = img.chunk(drva)
        if not ch:
            continue
        for insn in img.disasm(*ch):
            if insn.address <= drva < insn.address + insn.size:
                if insn.address + insn.disp_offset == drva and rip_target(insn) == target:
                    refs.append(insn.address)
                break
        if len(refs) >= MAX_REFS:
            break
    return refs


def data_target(img, t):
    # Only exact references: one to a nearby address could be a different object.
    refs = data_refs(img, t["rva"])
    if not refs:
        return {"error": "no code reaches it directly"}
    best = None
    for r in refs:
        insns, idx, _ = img.insns_around(r)
        if idx is None:
            continue
        got = best_pattern(img, insns, idx)
        if got and (best is None or got[0] < best[0]):
            best = (got[0], got[1], got[2], got[3], insns[idx], r)
    if not best:
        return {"error": "%d references, none with a unique pattern" % len(refs)}
    _, b, m, at, insn, r = best
    return {"pattern": text_of(b, m), "at": at, "resolve": "rip",
            "disp_offset": insn.disp_offset, "insn_size": insn.size,
            "function": img.chunk(r)[0], "refs": len(refs),
            "insn": f"{insn.mnemonic} {insn.op_str}".strip()}


def compile_pattern(text):
    b, m = [], []
    for tok in text.split():
        if tok == "??":
            b.append(0)
            m.append(0)
        else:
            b.append(int(tok, 16))
            m.append(1)
    return b, m


def find_all(img, text, limit=50):
    b, m = compile_pattern(text)
    arr, n = img.arr, len(img.arr)
    pos = None
    for j, (byte, keep) in enumerate(zip(b, m)):
        if not keep:
            continue
        if pos is None:
            pos = np.flatnonzero(arr == byte) - j
            pos = pos[(pos >= 0) & (pos + len(b) <= n)]
        else:
            pos = pos[arr[pos + j] == byte]
    return [int(p) + img.text_rva for p in pos[:limit]]


def resolve(img, match, sig):
    if sig["resolve"] == "direct":
        return match + sig["at"]
    insn = match + sig["at"] - img.text_rva
    disp = struct.unpack_from("<i", img.text, insn + sig["disp_offset"])[0]
    return match + sig["at"] + sig["insn_size"] + disp


def read_targets(path):
    out = []
    for line in open(path, encoding="utf-8"):
        line = line.strip()
        if not line or line.startswith("#"):
            continue
        name, rva, kind, source, desc = re.split(r"\s+", line, maxsplit=4)
        out.append({"name": name, "rva": int(rva, 16), "kind": kind,
                    "source": source, "desc": desc})
    return out


def gotfix(img):
    res = []
    for name, text, off in GOTFIX:
        hits = find_all(img, text)
        entry = {"name": name, "pattern": text, "offset": off, "matches": len(hits),
                 "at": [h + off for h in hits[:8]]}
        if len(hits) == 1:
            h = hits[0] + off
            ch = img.chunk(h)
            entry["function"] = ch[0] if ch else None
            entry["insns"] = [f"{i.address:X}: {i.mnemonic} {i.op_str}" for i in
                              list(img.md.disasm(img.text[h - img.text_rva:h - img.text_rva + 48], h))[:6]]
        res.append(entry)
    return res


def write_header(sigs, label, path):
    lines = [
        "#pragma once",
        "",
        "// Generated by tools/make_signatures.py from tools/signature_targets.txt. Do not",
        f"// edit by hand: run the script again. Game build {label}.",
        "//",
        "// Each entry finds one game offset again after an update moves the code. Search",
        "// .text for the pattern (?? = any byte). It must match exactly once. Then:",
        "//   Direct:      the offset is match + at.",
        "//   RipRelative: the instruction is at match + at, and the offset is",
        "//                insn + insnSize + the int32 at insn + dispOffset.",
        "// `rva` is the offset on the build above, for checking.",
        "",
        "#include <cstdint>",
        "",
        "namespace tsv::sigs {",
        "",
        "enum class Resolve : uint8_t { Direct, RipRelative };",
        "",
        "struct Signature {",
        "    const char* name;",
        "    uint32_t rva;",
        "    const char* pattern;",
        "    int32_t at;",
        "    Resolve resolve;",
        "    uint8_t dispOffset;",
        "    uint8_t insnSize;",
        "};",
        "",
        "inline constexpr Signature kSignatures[] = {",
    ]
    for s in sigs:
        if "pattern" not in s:
            continue
        kind = "Resolve::Direct" if s["resolve"] == "direct" else "Resolve::RipRelative"
        lines.append(f'    {{"{s["name"]}", 0x{s["rva"]:X}, "{s["pattern"]}", {s["at"]}, {kind}, '
                     f'{s.get("disp_offset", 0)}, {s.get("insn_size", 0)}}},')
    lines += ["};", "", "}  // namespace tsv::sigs", ""]
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(lines))


def write_doc(sigs, gf, label, path):
    ok = sum(1 for s in sigs if "pattern" in s)
    L = [
        "# Signatures",
        "",
        f"Generated by `tools/make_signatures.py` for game build `{label}` from",
        "[`tools/signature_targets.txt`](../tools/signature_targets.txt). Do not edit by hand.",
        "",
        "The mod still uses fixed offsets for the pinned build. These patterns find the same",
        "places again after a game update moves the code: they are in",
        "`src/core/Signatures.h`, and `signatures_selftest` checks that each one matches",
        "exactly once in the pinned exe and gives back the same offset.",
        "",
        "How to get from these places to the game's data, such as Jin, his horse and the",
        "camera: [POINTER-CHAINS.md](POINTER-CHAINS.md).",
        "",
        "To check a new build: `python -I tools/make_signatures.py --exe <new exe> --verify`.",
        "A pattern that no longer matches, or matches more than once, marks code that",
        "changed. Look at that place again before moving the mod to the new build.",
        "",
        "`??` is any byte: branch targets and RIP-relative addresses, which change whenever",
        "code moves. **Direct** means the offset is the match plus *at*. **RIP** means the",
        "instruction at the match plus *at* reaches the offset through its address (for",
        "globals, tables and vtables).",
        "",
        f"**{ok} of {len(sigs)}** offsets have a unique pattern.",
        "",
        "| Name | Offset | Kind | Pattern | At | What | Used in |",
        "|---|---|---|---|---|---|---|",
    ]
    for s in sigs:
        if "pattern" in s:
            kind = "Direct" if s["resolve"] == "direct" else f"RIP ({s['refs']} uses)"
            pat = f"`{s['pattern']}`"
            at = str(s["at"])
        else:
            kind, pat, at = s["kind"], f"**none:** {s['error']}", ""
        L.append(f"| {s['name']} | `+0x{s['rva']:X}` | {kind} | {pat} | {at} | {s['desc']} | `{s['source']}` |")
    L += [
        "",
        "## The GoTFix patterns on this build",
        "",
        "`src/platform/PatternScan.cpp` carries GoTFix's patterns from the 2024 build. On",
        f"`{label}`:",
        "",
        "| Name | Matches | Where (offset applied) |",
        "|---|---|---|",
    ]
    for g in gf:
        where = ", ".join(f"`+0x{a:X}`" for a in g["at"]) if g["at"] else "none"
        if g["matches"] > len(g["at"]):
            where += ", ..."
        L.append(f"| {g['name']} | {g['matches']} | {where} |")
    for g in gf:
        if g.get("insns"):
            L += ["", f"`{g['name']}` at `+0x{g['at'][0]:X}`"
                  + (f", in the function at `+0x{g['function']:X}`" if g.get("function") else "") + ":",
                  "", "```", *g["insns"], "```"]
    L.append("")
    open(path, "w", encoding="utf-8", newline="\n").write("\n".join(L))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=DEFAULT_EXE)
    ap.add_argument("--targets", default=os.path.join(ROOT, "tools", "signature_targets.txt"))
    ap.add_argument("--verify", action="store_true",
                    help="check build/signatures.json against --exe instead of writing")
    ap.add_argument("--label", default="v1053.9.0623.1807")
    a = ap.parse_args()
    img = Image(a.exe)
    js = os.path.join(ROOT, "build", "signatures.json")

    if a.verify:
        sigs = json.load(open(js, encoding="utf-8"))["signatures"]
        good = 0
        for s in sigs:
            if "pattern" not in s:
                continue
            hits = find_all(img, s["pattern"])
            if len(hits) == 1:
                got = resolve(img, hits[0], s)
                same = "same" if got == s["rva"] else f"was +0x{s['rva']:X}"
                print(f"  ok    {s['name']:22} +0x{got:X} ({same})")
                good += 1
            else:
                print(f"  LOST  {s['name']:22} {len(hits)} matches")
        print(f"{good} of {sum(1 for s in sigs if 'pattern' in s)} found once")
        return 0 if good else 1

    targets = read_targets(a.targets)
    out = []
    for t in targets:
        sec = img.section_of(t["rva"])
        if t["kind"] == "code" and sec != ".text":
            r = {"error": f"in {sec}, not .text"}
        elif t["kind"] == "code":
            r = code_target(img, t)
        else:
            r = data_target(img, t)
        if "pattern" in r:  # check it the way the mod will use it
            hits = find_all(img, r["pattern"])
            assert len(hits) == 1, (t["name"], hits)
            got = resolve(img, hits[0], r)
            assert got == t["rva"], (t["name"], hex(got))
        t.update(r)
        out.append(t)
        state = "ok  " if "pattern" in r else "NONE"
        print(f"{state} {t['name']:22} +0x{t['rva']:<8X} {r.get('pattern', r.get('error'))[:70]}")
    gf = gotfix(img)
    for g in gf:
        print(f"gotfix {g['name']:14} {g['matches']} match(es) {[hex(x) for x in g['at']]}")

    os.makedirs(os.path.dirname(js), exist_ok=True)
    json.dump({"exe_size": img.size, "label": a.label, "signatures": out, "gotfix": gf},
              open(js, "w", encoding="utf-8"), indent=1)
    write_header(out, a.label, os.path.join(ROOT, "src", "core", "Signatures.h"))
    write_doc(out, gf, a.label, os.path.join(ROOT, "docs", "SIGNATURES.md"))
    print(f"{sum(1 for s in out if 'pattern' in s)} of {len(out)} have a unique pattern")
    return 0


if __name__ == "__main__":
    sys.exit(main())
