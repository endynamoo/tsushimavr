"""Turns the grip presses in the mod's logs into the grab selftest's fixtures (docs/GRAB-SYSTEM.md).

    python tools/grab_fixtures.py [LOG ...] [--out tests/grab_fixtures.inc]
    python tools/grab_fixtures.py --selftest

With no LOG, reads the game folder's tsushimavr*.log (READ ONLY: nothing there is written).
Writes one C++ initializer row per recorded press or decision to --out (the default
tests/grab_fixtures.inc), which tests/grab_selftest.cpp includes. Rows are sorted by log time and
file, so a re-run on the same logs gives the same file.

What is a row (phase 0 of the grab system: "record the truth"). The logs keep, per press, what the
old choosers saw and what they did, but not the hands' frames (the shadow mode of phase 2 logs
those: its "grab shadow:" lines are read too, once there are any). So a row says:
  - `event`: press (one hand's grip: what it took, else nothing, with every old chooser's
    reason; the lines of one press within 0.3 s are merged), decision (what
    a grip WOULD take, logged when it changes: the right hand's AMBIGUOUS scores, the left hand's
    sheath-or-scabbard line, the gadgets' "the sword goes first"), way (the grip a blade was taken
    in, with the hand's way along its handle), fist (the left hand at the katana in its scabbard:
    its fist's place on the sword, hilt or mouth), catch, pickup, shadow (phase 2's own lines);
  - `side`: 0 the left hand, 1 the right, -1 not said;
  - `took`: katana, katana2 (the second hand on the drawn katana's hilt), rein, scabbard, tanto, sheath, gourd, kunai, sticky, smoke, bow, quiver, nothing;
  - the distances the old code measured (cm, -1 not known): from the WRIST to the hilt's grab
    place, the scabbard's, the tanto's handle, the sheath's middle, the bow on his back and the
    quiver; from the controller's GRIP to the nearest gadget (TorsoGadgets.h measures from there);
  - the palm's up (Jin's +Z; GrabChoice.h's palm term), crouched, the left fist's place along and
    off the katana's line, the wrist in the scabbard's space (the draw's lines), the hand's way
    along a handle at a take (DualWield.h ChooseGrip's dot) and the way it gave;
  - `how`: the log's own words for why (a refusal's reason, "drawn from its scabbard", ...).
"""

import argparse
import glob
import math
import os
import re
import sys

GAME_LOGS = r"C:\Program Files (x86)\Steam\steamapps\common\Ghost of Tsushima DIRECTOR'S CUT\tsushimavr*.log"
HERE = os.path.dirname(os.path.abspath(__file__))
DEFAULT_OUT = os.path.join(os.path.dirname(HERE), "tests", "grab_fixtures.inc")

NAN = float("nan")
GADGETS = {
    "the gourd": "gourd",
    "the kunai": "kunai",
    "the sticky bomb": "sticky",
    "the smoke bomb": "smoke",
}
KINDS = {"the katana": "katana", "the tanto": "tanto"}

TIME = re.compile(r"^\[(\d\d:\d\d:\d\d\.\d\d\d)\] (.*)$")
NUM = r"(-?\d+(?:\.\d+)?)"


def row(**kw):
    r = {
        "where": "",
        "time": "",
        "event": "",
        "side": -1,
        "took": "nothing",
        "hilt": -1.0,
        "scabbard": -1.0,
        "tanto": -1.0,
        "sheath": -1.0,
        "gadget": -1.0,
        "bow": -1.0,
        "quiver": -1.0,
        "palm_up": NAN,
        "crouched": -1,
        "fist_along": NAN,
        "fist_off": NAN,
        "at": (NAN, NAN, NAN),
        "dot": NAN,
        "way": "",
        "how": "",
    }
    r.update(kw)
    return r


class Context:
    """What the log said lately, for a press that names only part of it."""

    def __init__(self):
        self.gadgets = {0: {}, 1: {}}  # name -> cm, from the "gadgets: reach:" line
        self.bow = -1.0
        self.quiver = -1.0
        self.draw = None  # (state, hold0, hold1, L, R)


def side_of(word):
    w = word.lower()
    return 0 if w in ("left", "lg", "l") else 1 if w in ("right", "rg", "r") else -1


def parse_lines(name, lines):
    """Yields fixture rows from one log's lines."""
    ctx = Context()
    out = []
    for raw in lines:
        m = TIME.match(raw.rstrip("\r\n"))
        if not m:
            continue
        t, text = m.group(1), m.group(2)
        where = os.path.basename(name)

        def add(**kw):
            out.append(row(where=where, time=t, **kw))

        # --- context lines ---
        g = re.match(
            r"gadgets: reach: LG " + NUM + r" cm from the gourd, " + NUM + r" from the kunai, " + NUM
            + r" from the sticky bomb and " + NUM + r" from the smoke bomb(?:, in the sword's reach)?; RG "
            + NUM + ", " + NUM + ", " + NUM + " and " + NUM,
            text,
        )
        if g:
            v = [float(x) for x in g.groups()]
            ctx.gadgets[0] = dict(zip(["gourd", "kunai", "sticky", "smoke"], v[:4]))
            ctx.gadgets[1] = dict(zip(["gourd", "kunai", "sticky", "smoke"], v[4:]))
            continue
        g = re.match(r"bow: reach: left wrist " + NUM + r" cm from the bow on his back .*?; right wrist " + NUM
                     + r" cm from the quiver", text)
        if g:
            ctx.bow, ctx.quiver = float(g.group(1)), float(g.group(2))
            continue
        g = re.match(
            r"draw: ([A-Z ]+?)(?: \(in\))? hold=(\d)/(\d) .*? L at \(" + NUM + " " + NUM + " " + NUM
            + r"\) R at \(" + NUM + " " + NUM + " " + NUM + r"\)",
            text,
        )
        if g:
            state = g.group(1).strip()
            hold = (int(g.group(2)), int(g.group(3)))
            left = tuple(float(x) for x in g.group(4, 5, 6))
            right = tuple(float(x) for x in g.group(7, 8, 9))
            last = ctx.draw
            if last is not None:
                if hold[0] and not last[1]:
                    add(event="take", side=0, took="scabbard", at=left, how="draw: hold 0 (" + state + ")")
                if hold[1] and not last[2]:
                    # With the katana in the left hand its place is copied to the right's.
                    side = 0 if left == right and not hold[0] else 1
                    add(event="take", side=side, took="katana", at=left if side == 0 else right,
                        how="draw: hold 1 (" + state + ")")
            ctx.draw = (state, hold[0], hold[1], left, right)
            continue

        # --- presses and takes ---
        g = re.match(r"draw: (left|right) grip took nothing \(([A-Z ]+), hand (\w+)\) at \(" + NUM + " " + NUM
                     + " " + NUM + r"\)", text)
        if g:
            add(event="refuse", side=side_of(g.group(1)), at=tuple(float(x) for x in g.group(4, 5, 6)),
                how="draw: not the sword's (" + g.group(2) + ")")
            continue
        g = re.match(r"grip: (the katana|the tanto) TAKEN by the (left|right) hand: (forward|reverse) \((.*); (.*)\)$",
                     text)
        if g:
            why = g.group(4)
            dot = NAN
            dm = re.search(r"(-?\d+\.\d+)", why)
            if dm:
                dot = float(dm.group(1))
            add(event="way", side=side_of(g.group(2)), took=KINDS[g.group(1)], way=g.group(3), dot=dot,
                how=g.group(5) + ("; across: own grip" if "across" in why else ""))
            continue
        g = re.match(r"grip: (the katana|the tanto) TAKEN in the (left|right) hand (FORWARD|REVERSE) \(the hand's way "
                     r"along it " + NUM, text)
        if g:
            add(event="way", side=side_of(g.group(2)), took=KINDS[g.group(1)], way=g.group(3).lower(),
                dot=float(g.group(4)), how="drawn (old line)")
            continue
        g = re.match(r"dual: the LEFT hand takes the katana's hilt in its scabbard \(its fist " + NUM
                     + r" cm along the sword, " + NUM + " off its line", text)
        if g:
            add(event="fist", side=0, took="katana", fist_along=float(g.group(1)), fist_off=float(g.group(2)),
                how="LeftFistOnHilt: the hilt")
            continue
        g = re.match(r"dual: the left grip at the katana: its fist " + NUM + r" cm along the sword, " + NUM
                     + " off its line", text)
        if g:
            add(event="fist", side=0, took="scabbard", fist_along=float(g.group(1)), fist_off=float(g.group(2)),
                how="LeftFistOnHilt: not the hilt")
            continue
        g = re.match(r"tanto: TAKEN \((standing|crouched), the wrist " + NUM + r" cm from its handle, the katana's hilt "
                     + NUM + " cm", text)
        if g:
            add(event="take", side=1, took="tanto", tanto=float(g.group(2)), hilt=float(g.group(3)),
                crouched=1 if g.group(1) == "crouched" else 0, how="tanto: TAKEN")
            continue
        g = re.match(r"tanto: TAKEN by the left hand \(the wrist " + NUM + r" cm from its handle, " + NUM, text)
        if g:
            add(event="take", side=0, took="tanto", tanto=float(g.group(1)), sheath=float(g.group(2)),
                how="tanto: TAKEN by the left hand")
            continue
        g = re.match(r"tanto sheath: TAKEN in the (left|right) hand \(" + NUM + " cm from its middle", text)
        if g:
            add(event="take", side=side_of(g.group(1)), took="sheath", sheath=float(g.group(2)),
                how="tanto sheath: TAKEN")
            continue
        g = re.match(r"gadgets: (LG|RG) took (the gourd|the kunai|the sticky bomb|the smoke bomb) \(" + NUM, text)
        if g:
            side = side_of(g.group(1))
            add(event="take", side=side, took=GADGETS[g.group(2)], gadget=float(g.group(3)),
                how="gadgets: took")
            continue
        g = re.match(r"gadgets: (LG|RG) pressed " + NUM + r" cm from (the gourd|the kunai|the sticky bomb|the smoke bomb) "
                     r"\([^)]*\) and took nothing: (.*?) \(within", text)
        if g:
            add(event="refuse", side=side_of(g.group(1)), gadget=float(g.group(2)),
                how="gadgets: not " + GADGETS[g.group(3)] + ": " + g.group(4))
            continue
        g = re.match(r"bow: (LG|RG) pressed " + NUM + r" cm from (?:the bow on his back|the game's quiver) and " + NUM
                     + r" from its spot: left to the other thing \((.*)\); the sword (out|away)", text)
        if g:
            side = side_of(g.group(1))
            near = min(float(g.group(2)), float(g.group(3)))
            if g.group(2) == "-1" or g.group(3) == "-1":
                near = max(float(g.group(2)), float(g.group(3)))
            kw = {"bow": near} if side == 0 else {"quiver": near}
            add(event="refuse", side=side, how="bow: " + g.group(4) + "; the sword " + g.group(5), **kw)
            continue
        g = re.match(r"grab: right hand AMBIGUOUS: (.+?) " + NUM + ", (.+?) " + NUM + r" \(the palm's up " + NUM
                     + r"; the hilt " + NUM + r" cm, the tanto " + NUM + ", a gadget " + NUM
                     + r"; (standing|crouched)\): (.*)$", text)
        if g:
            pick = g.group(10).strip()
            took = {"the katana": "katana", "the tanto": "tanto", "a gadget": "gadget", "nothing": "nothing"}.get(
                pick, pick)
            add(event="decision", side=1, took=took, palm_up=float(g.group(5)), hilt=float(g.group(6)),
                tanto=float(g.group(7)), gadget=float(g.group(8)), crouched=1 if g.group(9) == "crouched" else 0,
                how="AMBIGUOUS %s %s, %s %s" % (g.group(1), g.group(2), g.group(3), g.group(4)))
            continue
        g = re.match(r"sheath: the left grip would take (the tanto's sheath|the katana's scabbard|the bow|a gadget|nothing) "
                     r"\(the sheath " + NUM + r" cm, the scabbard " + NUM + ", a gadget " + NUM, text)
        if g:
            took = {"the tanto's sheath": "sheath", "the katana's scabbard": "scabbard", "the bow": "bow",
                    "a gadget": "gadget", "nothing": "nothing"}[g.group(1)]
            add(event="decision", side=0, took=took, sheath=float(g.group(2)), scabbard=float(g.group(3)),
                gadget=float(g.group(4)), how="ChooseLeft")
            continue
        g = re.match(r"gadgets: (LG|RG) " + NUM + r" cm from the (hilt|scabbard), " + NUM
                     + r" from the nearest gadget: the sword goes first \(its reach " + NUM, text)
        if g:
            side = side_of(g.group(1))
            kw = {"hilt": float(g.group(2))} if g.group(3) == "hilt" else {"scabbard": float(g.group(2))}
            add(event="decision", side=side, took="katana" if side == 1 else "scabbard", gadget=float(g.group(4)),
                how="SwordFirst (its reach %s)" % g.group(5), **kw)
            continue
        g = re.match(r"anchor: the left hand TAKES the hilt, " + NUM + r" cm along it", text)
        if g:
            # The second hand on the drawn katana (HiltAnchor.h LeftHold): the press's take.
            add(event="take", side=0, took="katana2", how="second hand on the hilt, %s cm along it" % g.group(1))
            continue
        g = re.match(r"reins: the (left|right) hand TAKES the rein", text)
        if g:
            add(event="take", side=side_of(g.group(1)), took="rein", how="reins")
            continue
        g = re.match(r"toss: the katana from the (left|right) to the (left|right) hand: CAUGHT \(its handle " + NUM, text)
        if g:
            add(event="catch", side=side_of(g.group(2)), took="katana", hilt=float(g.group(3)),
                how="caught from the " + g.group(1) + " hand")
            continue
        g = re.match(r"drop: the sword is back \(PICKED UP, " + NUM + " cm from the hand", text)
        if g:
            add(event="pickup", took="katana", hilt=float(g.group(1)), how="picked up")
            continue
        g = re.match(r"tanto: PICKED UP, " + NUM + r" cm from the hand, in " + NUM + r" s \(force pull\)", text)
        if g:
            add(event="pickup", took="tanto", tanto=float(g.group(1)), how="force pull")
            continue
        # Phase 2's own lines (GrabShadow, CameraProbe.cpp): "grab shadow: <agree|DISAGREE>: the <side> hand: old
        # took <thing>, new would take <thing> (score <x>; ...)".
        g = re.match(r"grab shadow: (agree|DISAGREE): the (left|right) hand: old took (\S+), new would take (\S+) "
                     r"\(score " + NUM, text)
        if g:
            add(event="shadow", side=side_of(g.group(2)), took=g.group(3), how="new: " + g.group(4) +
                (" (agree)" if g.group(1) == "agree" else " (DISAGREE)"))
            continue
    return out


def seconds(t):
    h, m, rest = t.split(":")
    return int(h) * 3600 + int(m) * 60 + float(rest)


def merge_presses(rows, window=0.3):
    """One press from the lines of one hand's grip: what was taken (a "take" line), else nothing,
    with the distances and reasons of every line of that press (each old chooser logs its own
    refusal: "draw: not the sword's", "gadgets: not the gourd", "bow: ..."), within `window` s."""
    keep, presses = [], []
    for r in rows:
        if r["event"] not in ("take", "refuse") or r["side"] < 0:
            keep.append(r)
            continue
        joined = False
        for p in reversed(presses[-6:]):
            if (p["where"] == r["where"] and p["side"] == r["side"] and
                    abs(seconds(p["time"]) - seconds(r["time"])) <= window):
                for k in ("hilt", "scabbard", "tanto", "sheath", "gadget", "bow", "quiver"):
                    if p[k] < 0 <= r[k]:
                        p[k] = r[k]
                for k in ("palm_up", "fist_along", "fist_off", "dot"):
                    if math.isnan(p[k]) and not math.isnan(r[k]):
                        p[k] = r[k]
                if p["crouched"] < 0:
                    p["crouched"] = r["crouched"]
                if math.isnan(p["at"][0]) and not math.isnan(r["at"][0]):
                    p["at"] = r["at"]
                if r["event"] == "take" and p["took"] == "nothing":
                    p["took"] = r["took"]
                p["how"] += "; " + r["how"]
                joined = True
                break
        if not joined:
            q = dict(r)
            q["event"] = "press"
            if r["event"] == "refuse":
                q["took"] = "nothing"
            presses.append(q)
    out = keep + presses
    out.sort(key=lambda r: (r["time"], r["where"], r["event"], r["side"], r["took"]))
    return out


def f(v):
    if isinstance(v, float) and math.isnan(v):
        return "kNan"
    s = ("%.2f" % v).rstrip("0").rstrip(".")
    if "." not in s:
        s += ".0"
    return s + "f"


def c_str(s):
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"') + '"'


def render(rows, sources):
    lines = [
        "// Generated by tools/grab_fixtures.py from the mod's own logs: do not edit by hand.",
        "// Sources: " + ", ".join(sorted(sources)),
        "// One row per recorded press or decision (docs/GRAB-SYSTEM.md, phase 0). Fields as Fixture in",
        "// tests/grab_selftest.cpp: where, time, event, side, took, hilt, scabbard, tanto, sheath,",
        "// gadget, bow, quiver (cm, -1 not known), palm up, crouched, fist along, fist off, the wrist",
        "// in the scabbard's space, the dot along a handle at a take, the way, how.",
    ]
    for r in rows:
        at = r["at"]
        lines.append(
            "{%s, %s, %s, %d, %s, %s, %s, %s, %s, %s, %s, %s, %s, %d, %s, %s, {%s, %s, %s}, %s, %s, %s},"
            % (
                c_str(r["where"]), c_str(r["time"]), c_str(r["event"]), r["side"], c_str(r["took"]),
                f(r["hilt"]), f(r["scabbard"]), f(r["tanto"]), f(r["sheath"]), f(r["gadget"]), f(r["bow"]),
                f(r["quiver"]), f(r["palm_up"]), r["crouched"], f(r["fist_along"]), f(r["fist_off"]),
                f(at[0]), f(at[1]), f(at[2]), f(r["dot"]), c_str(r["way"]), c_str(r["how"]),
            )
        )
    return "\n".join(lines) + "\n"


def collect(paths):
    rows = []
    for p in paths:
        with open(p, "r", encoding="utf-8", errors="replace") as fh:
            rows.extend(parse_lines(p, fh))
    rows.sort(key=lambda r: (r["where"], r["time"]))
    return merge_presses(rows)


def selftest():
    lines = [
        "[22:39:34.910] draw: SHEATHED hold=0/0 pull=0 (was 0) out=0 back=0 cm, axis (0 0 1), game=1, grips=0/0 L at (2 9 3) R at (5 6 1)",
        "[22:39:34.920] dual: the LEFT hand takes the katana's hilt in its scabbard (its fist 2.2 cm along the sword, 1.2 off its line; the scabbard's mouth is past 9), 0.0 cm along the hilt",
        "[22:39:34.930] draw: SHEATHED hold=0/1 pull=0 (was 0) out=0 back=0 cm, axis (0 0 1), game=1, grips=0/1 L at (2 9 3) R at (2 9 3)",
        "[22:39:34.940] grip: the katana TAKEN by the left hand: reverse (the thumb toward its pommel, -0.90; drawn from its scabbard)",
        "[21:56:08.487] tanto: TAKEN (standing, the wrist 9 cm from its handle, the katana's hilt 15 cm; its joint 594, its place learnt)",
        "[21:55:28.844] grab: right hand AMBIGUOUS: a gadget 1.43, the katana 1.58 (the palm's up -0.56; the hilt 29 cm, the tanto 15, a gadget 17; standing): a gadget",
        "[18:26:15.140] sheath: the left grip would take the tanto's sheath (the sheath 10 cm, the scabbard 19, a gadget -1)",
        "[18:26:04.722] gadgets: RG pressed 18 cm from the sticky bomb (on his right chest) and took nothing: the sword goes first (the hilt or the scabbard is in reach or nearer) (within 12 takes)",
        "[21:55:33.982] bow: LG pressed 39 cm from the bow on his back and 31 from its spot: left to the other thing (the scabbard is in reach and goes first); the sword away",
        "[19:01:02.702] gadgets: RG took the gourd (16 cm from its place low on his right hip); the grip does not reach the game while it is held",
        "[22:00:00.000] grip: the katana TAKEN by the right hand: forward (across the handle, -0.45: the right hand's own grip; picked up)",
    ]
    rows = parse_lines("test.log", lines)
    events = [(r["event"], r["side"], r["took"]) for r in rows]
    want = [
        ("fist", 0, "katana"),
        ("take", 0, "katana"),
        ("way", 0, "katana"),
        ("take", 1, "tanto"),
        ("decision", 1, "gadget"),
        ("decision", 0, "sheath"),
        ("refuse", 1, "nothing"),
        ("refuse", 0, "nothing"),
        ("take", 1, "gourd"),
        ("way", 1, "katana"),
    ]
    assert events == want, events
    assert rows[0]["fist_along"] == 2.2 and rows[0]["fist_off"] == 1.2
    assert rows[1]["at"] == (2.0, 9.0, 3.0)
    assert rows[2]["dot"] == -0.9 and rows[2]["way"] == "reverse"
    assert rows[3]["tanto"] == 9.0 and rows[3]["hilt"] == 15.0 and rows[3]["crouched"] == 0
    assert rows[4]["palm_up"] == -0.56 and rows[4]["gadget"] == 17.0
    assert rows[7]["bow"] == 31.0
    assert rows[9]["dot"] == -0.45 and "across" in rows[9]["how"]
    text = render(rows, ["test.log"])
    assert text.count("\n{") == len(rows), text
    print("grab_fixtures selftest: OK (%d rows)" % len(rows))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("logs", nargs="*")
    ap.add_argument("--out", default=DEFAULT_OUT)
    ap.add_argument("--selftest", action="store_true")
    a = ap.parse_args()
    if a.selftest:
        selftest()
        return 0
    paths = a.logs or sorted(glob.glob(GAME_LOGS))
    if not paths:
        print("no logs found", file=sys.stderr)
        return 1
    rows = collect(paths)
    text = render(rows, [os.path.basename(p) for p in paths])
    with open(a.out, "w", encoding="utf-8", newline="\n") as fh:
        fh.write(text)
    counts = {}
    for r in rows:
        counts[r["event"]] = counts.get(r["event"], 0) + 1
    print("%d rows from %d logs to %s: %s" % (len(rows), len(paths), a.out,
                                            ", ".join("%s %d" % kv for kv in sorted(counts.items()))))
    return 0


if __name__ == "__main__":
    sys.exit(main())
