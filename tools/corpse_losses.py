#!/usr/bin/env python3
"""When and why did dead people leave the world? A table from the mod's logs (docs/CORPSE-LIFETIME.md).

    python tools/corpse_losses.py <log> [<log> ...]     (or folders holding tsushimavr*full*.log)

A loss is a line by which the mod noticed that a dead man was gone:
  ragdoll:  "<person> released (his palette is gone or moved)"
  decap:    "<person> gone after N s of the flying head"
  eweapon:  "<thing> (type t, of <person>) GONE", counted only when the thing was still held (its parent
            was he): a loose weapon leaves by its own clock.
The cause it names is only what the log shows at that moment:
  RELOAD    the player's own pawn was replaced within 1 s (a death's reload, a travel, a load)
  GROUP     the game ended his roster within 0.5 s
  LOAD      a menu, the map or a load had just ended (within 3 s): most likely a travel
  FAR       he was last seen 60 m or more from the player
  ?         none of these
Times of a RELOAD are upper bounds: the mod sleeps while the game loads, so it notices at the end.
"""
import glob
import os
import re
import sys

STAMP = re.compile(r"^\[(\d\d):(\d\d):(\d\d\.\d+)\] (.*)")
DEAD = re.compile(r"ragdoll: ([0-9A-F]{8,16}) dead \(life.*?(\d+) cm from Jin.*?the blow (.*?);")
DEAD2 = re.compile(r"suffering: ([0-9A-F]{8,16}) is truly dead")
RAG = re.compile(r"ragdoll: ([0-9A-F]{8,16}) released \(his palette is gone or moved\)")
HEAD = re.compile(r"decap: ([0-9A-F]{8,16}) gone after ([\d.]+) s of the flying head")
THING = re.compile(r"eweapon: ([0-9A-F]{8,16}) \(type \d+\) at [\d.]+ s: (still held|loose).*?parent ([0-9A-F]+).*?(\d+) cm from Jin")
OWNER = re.compile(r"eweapon: ([0-9A-F]{8,16}) of ([0-9A-F]{8,16}) \(archetype")
GONE = re.compile(r"eweapon: ([0-9A-F]{8,16}) \(type \d+, of ([0-9A-F]{8,16})\) GONE")
PAWN = re.compile(r"camlock: jin palette \S+ \(pawn (\S+), a new pawn; (\d+) old")
DIED = re.compile(r"real hit: Jin is dead")
ALIVE = re.compile(r"real hit: Jin is alive")
ROSTER = re.compile(r"spawn: roster (\S+) .*ended: \d+ of our \d+ person")
BACK = re.compile(r"floating ui: menu, map or loading .*-> play \(after ([\d.]+) s")
COUNT = re.compile(r"enemies: (?:pool|unspawn).*?(\d+) pawns\)")


def read(path):
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = STAMP.match(line)
            if m:
                out.append((int(m[1]) * 3600 + int(m[2]) * 60 + float(m[3]), m[0][1:13], m[4]))
    return out


def losses(rows):
    pawns, rosters, jin_died, backs = [], [], [], []
    for t, _, s in rows:
        m = PAWN.search(s)
        if m and int(m[2]) > 0:
            pawns.append(t)
        if ROSTER.search(s):
            rosters.append(t)
        m = BACK.search(s)
        if m and float(m[1]) > 3.0:
            backs.append(t)
        if DIED.search(s):
            jin_died.append(t)
        if ALIVE.search(s) and jin_died and (not pawns or t - pawns[-1] > 1.0):
            pawns.append(t)
    # near: his distance (m) and when it was read. A loose weapon of his lies within a few metres of him.
    dead, near, parent, owner, count = {}, {}, {}, {}, None
    found = {}
    for t, clock, s in rows:
        m = DEAD.search(s)
        if m:
            # An address is used again: a new death there is a new man.
            dead[m[1]] = (t, m[3])
            near[m[1]] = (int(m[2]) / 100.0, t)
            continue
        m = DEAD2.search(s)
        if m and (m[1] not in dead or t - dead[m[1]][0] > 5.0):
            dead[m[1]] = (t, "not read")
            continue
        m = OWNER.search(s)
        if m:
            owner[m[1]] = m[2]
            continue
        m = COUNT.search(s)
        if m:
            count = int(m[1])
            continue
        m = THING.search(s)
        if m:
            parent[m[1]] = m[3] if m[2] == "still held" else None
            his = m[3] if m[2] == "still held" else owner.get(m[1])
            if his:
                near[his] = (int(m[4]) / 100.0, t)
            continue
        who = how = None
        m = RAG.search(s)
        if m:
            who, how = m[1], "ragdoll"
        m = HEAD.search(s)
        if m:
            who, how = m[1], "head"
        m = GONE.search(s)
        if m and parent.get(m[1]) == m[2]:
            who, how = m[2], "held thing"
        if not who:
            continue
        key = (who, dead.get(who, (None,))[0])
        if key in found:
            found[key]["how"] += "+" + how if how not in found[key]["how"] else ""
            continue
        d, at = near.get(who, (None, 0.0))
        if d is not None and t - at > 3.0:
            d = None  # read too long ago to say where he was
        reload_ = any(abs(t - p) < 1.0 for p in pawns)
        group = any(-0.1 <= t - r < 0.5 for r in rosters)
        load = any(abs(t - b) < 3.0 for b in backs)
        cause = "RELOAD" if reload_ else "GROUP" if group else "LOAD" if load else "FAR" \
            if d is not None and d >= 60 else "?"
        found[key] = {
            "clock": clock, "t": t, "who": who, "how": how, "cause": cause, "near": d, "pawns": count,
            "since": t - dead[who][0] if who in dead else None,
            "blow": dead[who][1] if who in dead else "not read",
            "jin": next((round(t - j, 1) for j in reversed(jin_died) if 0 <= t - j < 300), None),
        }
    return list(found.values()), len(dead)


def paths(args):
    for a in args:
        if os.path.isdir(a):
            yield from sorted(glob.glob(os.path.join(a, "tsushimavr*full*.log")))
        else:
            yield a


def main():
    total = {}
    print("| Log | Seen gone | Person | Noticed by | Since death (s) | Last seen from the player (m) | "
          "Pawns | The blow | The player died (s before) | What the log shows |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    deaths = 0
    for p in paths(sys.argv[1:]):
        found, n = losses(read(p))
        deaths += n
        name = os.path.basename(os.path.dirname(p))
        for f in found:
            total.setdefault(f["cause"], []).append(f)
            show = lambda v, d=0: "-" if v is None else f"{v:.{d}f}"
            near = show(f["near"])
            print(f"| {name} | {f['clock']} | {f['who'][-6:]} | {f['how']} | {show(f['since'], 1)} | {near} | "
                  f"{'-' if f['pawns'] is None else f['pawns']} | {f['blow']} | {show(f['jin'], 1)} | {f['cause']} |")
    print(f"\n{deaths} deaths, {sum(map(len, total.values()))} losses noticed:")
    for cause, fs in sorted(total.items()):
        since = sorted(f["since"] for f in fs if f["since"] is not None)
        mid = f"{since[0]:.1f} to {since[-1]:.1f} s after death, middle {since[len(since) // 2]:.1f}" if since else "-"
        print(f"  {cause}: {len(fs)} ({mid})")


if __name__ == "__main__":
    main()
