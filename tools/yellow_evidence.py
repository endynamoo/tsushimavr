#!/usr/bin/env python3
"""The yellow test sheet's log check (TEST-SHEET-YELLOW-2026-12-10, 66 items).

Usage: python tools/yellow_evidence.py <tsushimavr.log> [--from HH:MM:SS] [--to HH:MM:SS]
       [--lines N] [--only N,N-N]

For every item of the sheet it prints one of:
  PASS-EVIDENCE  every line the item needs is in the log (the feature ran and did its thing)
  NO-EVIDENCE    some or all of them are missing (not tried, or it did not happen)
  FAIL-SIGNAL    a line that says it went wrong (an error, a refusal, a fault) is in the log
and the matching lines with their timestamps. "VISUAL" marks items whose last word is the
recording's: the log proves the mechanism ran, the eyes judge how it looked.

The item -> pattern table is ITEMS below. Patterns are Python regexes matched (re.search)
against each line's text after its "[HH:MM:SS.mmm] " stamp. Reads the log only.
"""
import argparse
import re
import statistics
import sys

STAMP = re.compile(r"^\[(\d\d):(\d\d):(\d\d)\.(\d{3})\] (.*)$")

# Each item: n (the sheet's order), group, text, all (every one must match), any (one of them
# must match, if given), info (shown, not needed), fail (any match: FAIL-SIGNAL), visual,
# custom (a function name below: numbers the patterns alone cannot judge).
ITEMS = [
    # View/HUD
    dict(n=1, group="View/HUD", text="Jin's shadow nods and turns with the head",
         all=[r"headfollow: his head FOLLOWS the headset",
              r"headfollow: the headset vs his skull: .*?(?<![\d.])[1-9]\d* poses"],
         fail=[r"HEAD VIEW FALLBACK"], visual=True),
    dict(n=2, group="View/HUD", text="grass and flowers blend, no bands or popping, eyes match",
         all=[r"grass: hooked", r"foliage: foliage\.txt; .*align on"],
         info=[r"foliage: layer .* scale [\d.]+ -> [\d.]+ over"],
         fail=[r"grass: hooks NOT installed"], visual=True),
    dict(n=3, group="View/HUD", text="Sharpness: each eye sharp, both match",
         all=[r"upscale: .*sharpening [\d.]+"],
         any=[r"upscale: fsr per eye: the right eye's context made",
              r"upscale: fsr per eye: the first .* dispatch went to"],
         fail=[r"upscale: fsr per eye: the right eye's context was NOT made",
               r"upscale: upscale\.txt was not understood"], visual=True),
    dict(n=4, group="View/HUD", text="debug panel in a big fight: frame rate holds",
         all=[r"xr: the headset draws on its own queue", r"debug panel: shown \(L3\+R3\)"],
         fail=[r"xr: the headset's own queue could not be made"], custom="fps_panel"),
    dict(n=5, group="View/HUD", text="hit: red flash in the world only, HUD clean",
         all=[r"hud: hit tint kept out of the UI"], info=[r"hud: the hit tint is gone"],
         visual=True),
    dict(n=6, group="View/HUD", text="new item card on its own small panel, no flicker",
         all=[r"hud: a card held on its own quad"],
         fail=[r"hud: the card's probe failed", r"floating ui: flickering between play"],
         visual=True),
    dict(n=7, group="View/HUD", text="no flat progression card (unlock, reward, level-up)",
         any=[r"progression: the game put up a card: .*closed \(progression\.txt off\)",
              r"progression: screen \d+ .* gone after"],
         info=[r"progression: (off|on|probe)"],
         fail=[r"progression: screen \d+ .* would not close", r"progression: NOT this build's Hide"],
         visual=True),
    dict(n=8, group="View/HUD", text="fight start: dark-red edge pulse, no blur",
         all=[r"combat fx: a fight starts"],
         info=[r"fight blur: the game's radial blur starts .*held at 0"],
         fail=[r"combat fx: the fight flag rose, no pulse"], visual=True),
    # Body/movement
    dict(n=9, group="Body/movement", text="arm swing: walk, run, sprint, up to twice the sprint",
         all=[r"armsprint: the arms run: START", r"armsprint: x2 reached"], custom="arm_twice"),
    dict(n=10, group="Body/movement", text="squeeze gap / crawlspace taken by walking",
         any=[r"auto interact: (squeeze-through|crawlspace): (ACT|again)",
              r"auto traverse: interact \w+ taken by SetState\(2\)"],
         fail=[r"auto interact: door: (ACT|again)"], visual=True),
    dict(n=11, group="Body/movement", text="downed: the game has his body; dead: the sword flies",
         all=[r"real hit: Jin is DOWNED", r"real hit: Jin is no longer downed",
              r"drop: on his death the sword flies out of his hand"]),
    # Weapons
    dict(n=12, group="Weapons", text="forward and reverse grips, both hands as the main hand",
         all=[r"grip: the katana TAKEN by the right hand: forward",
              r"grip: the katana TAKEN by the right hand: reverse",
              r"grip: the katana TAKEN by the left hand: forward",
              r"grip: the katana TAKEN by the left hand: reverse"], visual=True),
    dict(n=13, group="Weapons", text="two-handed, leading hand swapped: no snap",
         all=[r"regrip: the katana: the (left|right) hand is the main hand now, the blade kept"],
         info=[r"two-hand: the katana"], visual=True),
    dict(n=14, group="Weapons", text="katana held, tanto pinched: both in one fist",
         all=[r"tanto: PINCHED by the (left|right) hand beside the katana"]),
    dict(n=15, group="Weapons", text="tanto sheath held like a hilt, drawn with the other hand",
         all=[r"tanto sheath: TAKEN in the (left|right) hand",
              r"tanto: (TAKEN|FREE, in the hand|SNATCHED)"],
         info=[r"tanto: sheathe refused: in a block/parry"], visual=True),
    dict(n=16, group="Weapons", text="blades stop at Jin, walls, rocks, trees; lifted out of the ground",
         all=[r"swordtouch: (the tanto: )?touching in [1-9]\d* of",
              r"swordbody: touching Jin in [1-9]\d* of",
              r"rescue: the .* rested .*: put on the ground there"], visual=True),
    dict(n=17, group="Weapons", text="dropped katana: orange marker, pulses within pull reach",
         all=[r"finder: the katana marked at", r"highlight: the dropped sword lit"], visual=True),
    dict(n=18, group="Weapons", text="force pull with either hand, any palm way",
         all=[r"pull: the left grip -> (?!no pull)", r"pull: the right grip -> (?!no pull)"],
         info=[r"drop: the sword is back \(PICKED UP", r"pull: the LEFT hand pulls the katana"],
         visual=True),
    dict(n=19, group="Weapons", text="force pull at odd wrist angles: aims by reach and pointing",
         all=[r"pull: the (left|right) grip -> (?!no pull)"], custom="pull_reach", visual=True),
    dict(n=20, group="Weapons", text="katana stuck in the ground: force pull brings it out",
         all=[r"drop: the katana is STUCK|drop: the \w+ is STUCK",
              r"pull: the (left|right) grip -> the katana \([^)]*stuck: pulled out"],
         info=[r"drop: the sword is back \(PICKED UP"]),
    dict(n=21, group="Weapons", text="enemy sword pulled in, follows the hand until let go",
         all=[r"foreign: TOOK ", r"foreign: LET GO "],
         info=[r"pull: the (left|right) grip takes enemy weapon"],
         fail=[r"foreign: could NOT take", r"foreign: .* is GONE from the"]),
    dict(n=22, group="Weapons", text="blood wiped with one pinched stroke",
         all=[r"wipe: DONE"], info=[r"wipe: STROKE", r"wipe: CANCELLED", r"gash: the wipe's clean"]),
    dict(n=23, group="Weapons", text="save, reload: gear as carried, tanto where it lay",
         all=[r"equipment: saved ", r"equipment: the game read .*record found",
              r"equipment: (the tanto lies .*put back where it lay|the tanto put back where it lay)"],
         fail=[r"equipment: .*BROKEN", r"equipment: .*could NOT be (put back|written)",
               r"equipment: the game's save of .* FAILED"]),
    # Combat
    dict(n=24, group="Combat", text="hits to kill: 5 / 6 / 8 / 9, head double",
         all=[r"hits to kill: [0-9A-F]+ \w+ \(.*\), N \d+",
              r"real hit: [0-9A-F]+ went from [\d.]+ to 0\.00 health"],
         info=[r"damage: power .* head at"], custom="hits_to_kill"),
    dict(n=25, group="Combat", text="a gash where each cut lands, blades bloodier",
         all=[r"gash: GASH: \d+ spot", r"gash: .*'s blood: \d+ spot\(s\) on its model"],
         fail=[r"gash: .*FAULTED"], visual=True),
    dict(n=26, group="Combat", text="tanto stab at the neck kills from any side, a boss too",
         any=[r"backstab: \w+ \(.*\): .*the game said YES to its assassination",
              r"backstab: \w+ \(.*most health .*\): .*into"],
         info=[r"backstab: swing \d+ at \w+: YES", r"backstab: .*REFUSED"]),
    dict(n=27, group="Combat", text="tanto perfect dodge: impale, or the mod's own counter",
         all=[r"tanto impale: a perfect dodge's counter window opened"],
         any=[r"tanto impale: dive ASKED", r"tanto impale: the own counter strike .* MADE"],
         fail=[r"tanto impale: the own counter strike at .* FAILED"]),
    dict(n=28, group="Combat", text="spear: still blade parries, flick = perfect, no damage",
         all=[r"parry: .*\(pole: the blade across its line\)", r"parry: .*\(pole: a flick into the shaft\)"],
         custom="pole_leak"),
    dict(n=29, group="Combat", text="killing cut at neck or limb takes it off",
         all=[r"dismember: \w+ .* cut by swing"],
         info=[r"dismember: not cut"], fail=[r"dismember: .*FAULTED"], visual=True),
    dict(n=30, group="Combat", text="incoming arrows swatted away",
         all=[r"parry: arrow from [\d.]+ m deflected"],
         fail=[r"parry: the arrow from [\d.]+ m HIT Jin"]),
    # Hand-to-hand
    dict(n=31, group="Hand-to-hand", text="grip + trigger = fist; open hand never hits",
         all=[r"hand-to-hand: the (left|right) hand is a FREE FIST"],
         info=[r"hand-to-hand: the (left|right) hand's punch .* REFUSED: the hand is open"]),
    dict(n=32, group="Hand-to-hand", text="katana in one hand, punch with the other",
         all=[r"hand-to-hand: the (left|right) hand is a FREE FIST .*keeps its weapon",
              r"punch: (left|right) hit \w+ at"]),
    dict(n=33, group="Hand-to-hand", text="forearm block and parry, the katana never drawn",
         all=[r"armguard: (left|right) (blocked|parried) "], visual=True),
    dict(n=34, group="Hand-to-hand", text="body punch: light damage, guard wears, stagger",
         all=[r"punch: (left|right) hit \w+ at .*guard [\d.]+ of [\d.]+, wear",
              r"punch: (left|right) hit .*STAGGERS"]),
    dict(n=35, group="Hand-to-hand", text="hard head punch: stun and knock-back",
         all=[r"head punch: (left|right) fist on "], info=[r"stun: \w+ gets"],
         fail=[r"head punch: .*FAILED"]),
    dict(n=36, group="Hand-to-hand", text="hard head punch: knocked down, gets up (elites stumble)",
         all=[r"head punch: .*the game's knock-down asked"],
         info=[r"head punch: .*the game's stumble asked"],
         fail=[r"knockdown: .*FAULTED", r"the head knock-down FAILED"], visual=True),
    # Skills/Jutsu
    dict(n=37, group="Skills/Jutsu", text="Iai Flash: draw at an enemy within 2.5 m, the cut lands",
         all=[r"Iai: FLASH by "], info=[r"Iai: not a flash by"]),
    dict(n=38, group="Skills/Jutsu", text="Mushin: twice the sprint, Resolve 1 per 3 s and per cut",
         all=[r"Mushin: BEGINS by ", r"Mushin: Resolve: .* by time \(1 per 3\.0 s"],
         info=[r"Mushin: move: ", r"Mushin: locomotion NATIVE"], visual=True,
         fail=[r"Mushin: the drain: spending .* FAILED", r"Mushin: locomotion: a FAULT"]),
    dict(n=39, group="Skills/Jutsu", text="Mushin ends when Resolve runs out",
         all=[r"Mushin: ENDS \(Resolve ran out\)"], info=[r"Mushin: ENDS"]),
    dict(n=40, group="Skills/Jutsu", text="Chi-Homura: scabbard + hilt, RT 0.5 s, burns 12 s, heals",
         all=[r"Chi-Homura: the right trigger held [\d.]+ s with the scabbard and the hilt gripped",
              r"Chi-Homura: BEGINS", r"Chi-Homura: drain \d+: ", r"Chi-Homura: ENDS"],
         info=[r"Chi-Homura: the click refused"]),
    dict(n=41, group="Skills/Jutsu", text="Kage-Kubi: blink, kill, smoke; chained",
         all=[r"Kage-Kubi: BEGINS on ", r"Kage-Kubi: the killing hit on \w+ \(.*\): [\d.]+ into (?!.*FAILED)"],
         info=[r"Kage-Kubi: smoke", r"Kage-Kubi: the click refused"],
         fail=[r"Kage-Kubi: the killing hit on .*the hit FAILED"], custom="kage_chain"),
    dict(n=42, group="Skills/Jutsu", text="seal stance: hum, Resolve spent, cooldown",
         all=[r"hand signs: CAST ", r"jutsu: .* CAST: the cost .*again in \d+ s"],
         info=[r"hand signs: sign \d+", r"hand signs: fizzle", r"jutsu: .* REFUSED"]),
    dict(n=43, group="Skills/Jutsu", text="Ghost Host: echoes of Jin fight on your side",
         all=[r"jutsu: Ghost Host CAST", r"Ghost Host: UP"],
         info=[r"Ghost Host: clone \w+ for \w+ appeared", r"Ghost Host: ENDS"],
         fail=[r"Ghost Host: refused"], visual=True),
    dict(n=44, group="Skills/Jutsu", text="sign Chi-Homura (left fwd) and Kemuri (right back)",
         all=[r"Chi-Homura: a sign asked for it \(no pose needed\)", r"jutsu: KEMURI: "],
         fail=[r"jutsu: (Chi-Homura|Kemuri) did not go"]),
    dict(n=45, group="Skills/Jutsu", text="Guide sign opens the VR menu",
         all=[r"jutsu: Guide CAST", r"vr menu: OPEN"]),
    dict(n=46, group="Skills/Jutsu", text="Hachiman's Fury: a chain of dash-cuts",
         all=[r"jutsu: Hachiman's Fury CAST", r"hachiman: cut \d+ of \d+"],
         fail=[r"jutsu: Hachiman's Fury did not go"]),
    dict(n=47, group="Skills/Jutsu", text="Spirit Dog fights for 20 s, then leaves",
         all=[r"spirit dog: CAST: the ", r"spirit dog: let go \(its time\)"],
         fail=[r"spirit dog: the .* was not made", r"spirit dog: it never appeared"], visual=True),
    # World/enemies
    dict(n=48, group="World/enemies", text="roads: up to 16 bodies about 30 m apart",
         all=[r"battlefield: dead pools opened up"], custom="dead_pool"),
    dict(n=49, group="World/enemies", text="hostile groups and camps three times bigger, no crash",
         all=[r"groups: systemic group, roster \w+: \+\d+ \(\d+ of \d+ added to the game's \d+, x"],
         info=[r"enemies: bigger groups: ", r"groups: garrison group"], custom="crash"),
    dict(n=50, group="World/enemies", text="two Oni groups of three beside the Mongols, separate sides",
         all=[r"oni: group \d+ starts", r"oni: group \d+: Oni \w+ appeared"],
         info=[r"oni: \d+ group\(s\) live"], visual=True, custom="oni_groups"),
    dict(n=51, group="World/enemies", text="Oni masks and Oni rules; Mongols as the game's",
         any=[r"legends: looks: \w+ \(.*\) spawned with the look .*oni",
              r"legends: looks: \w+ \(.*\) is one of the mod's Oni at its spawn"],
         info=[r"legends: phase \d+: looks", r"legends: costumes: "], visual=True),
    dict(n=52, group="World/enemies", text="red world near Oni camps, follows the Oni, fades",
         all=[r"legends_world: red (0\.[1-9]|[1-9])[\d.]* \(target",
              r"legends_world: red: (the last Oni near is down|no Oni near now)"],
         info=[r"legends_world: red: an Oni-held camp"], visual=True),
    dict(n=53, group="World/enemies", text="mod spawns (Oni, Ghost Host, dog) leave cleanly",
         all=[r"spawn: \d+ of the mod's members"],
         info=[r"Ghost Host: clone \w+ \(member", r"spirit dog: let go"], custom="spawn_clean",
         visual=True),
    # Gadgets/loot
    dict(n=54, group="Gadgets/loot", text="quiver shows the arrows Jin has, fewer after shots",
         info=[r"quiver: the half bow is set to .* arrows .*drawn in the quiver"], custom="quiver"),
    dict(n=55, group="Gadgets/loot", text="kunai and bomb leave the hand on release, along its line",
         all=[r"gadgets: (the )?kunai (let go|thrown) at", r"gadgets: (the )?(sticky|smoke) bomb (let go|thrown) at"],
         info=[r"gadgets: the .* ms after its launch: .* deg from the line"],
         fail=[r"gadgets: the .* was not made at the hand"]),
    dict(n=56, group="Gadgets/loot", text="new items never pause the game",
         any=[r"prompt stop: \d+ prompt stop\(s\) over", r"prompt stop: the game's time stopped for a prompt"],
         fail=[r"prompt stop: taking dilation \d+ away failed"], visual=True),
    dict(n=57, group="Gadgets/loot", text="kills drop loot, more from tougher ones, rarity colours",
         all=[r"gear: #\d+ .* lies at .*: dropped by "], info=[r"gear: \w+ died .*no drop"],
         visual=True),
    dict(n=58, group="Gadgets/loot", text="real enemy swords as katana loot, gadget pouches",
         all=[r"gear: #\d+ \w+ katana.* lies at", r"gear: #\d+ \w+ (kunai|smoke-bomb) pouch.* lies at"]),
    dict(n=59, group="Gadgets/loot", text="let go at its place on Jin: equipped; satchel holds more",
         all=[r"gear: EQUIPPED ", r"gear: STASHED .* in the satchel"],
         fail=[r"gear: equip REFUSED", r"tsushimavr_gear\.json is BROKEN", r"saving tsushimavr_gear\.json FAILED"]),
    # Riding/input
    dict(n=60, group="Riding/input", text="horse call, heal, assassinate asked directly, no stray press",
         all=[r"direct: the horse call asked by key .*TOOK",
              r"direct: the heal asked by key .*TOOK",
              r"direct: the assassination asked by key .*TOOK"],
         fail=[r"direct: the (horse call|heal|assassination).*NOT taken",
               r"direct: the (horse call|heal|assassination): no answer from the game"]),
    dict(n=61, group="Riding/input", text="either rein, anywhere, either hand; rope slides",
         all=[r"reins rope: LG took the (left|right) rein", r"reins rope: RG took the (left|right) rein"],
         fail=[r"reins rope: the \w+ rein went wrong"], custom="rein_slide", visual=True),
    dict(n=62, group="Riding/input", text="reins: push go, pull slow/stop, turn, whip faster",
         all=[r"reins: gesture NOW .*: the reins pushed forward: go",
              r"reins: gesture NOW .*: the reins pulled (back|to the stop)",
              r"reins: gesture NOW .*: a whip of the reins"],
         info=[r"ride: stick .*turning"], visual=True),
    dict(n=63, group="Riding/input", text="room scale in the saddle, no sliding after getting off",
         all=[r"room: saddle box: the head's lead held", r"room: he got off: the head's lead of .* zeroed"],
         visual=True),
    # Story/menus
    dict(n=64, group="Story/menus", text="launch: red realm, menu panel with lasers",
         all=[r"menu realm: first image in the headset", r"vr main menu: SHOWN",
              r"vr main menu: .* clicked with "],
         fail=[r"vr main menu: its panel could not be made", r"menu realm: .*(failed|NOT)"]),
    dict(n=65, group="Story/menus", text="after the spirit start: no flat skill/level-up/XP pop-ups",
         any=[r"progression: the game put up a card: .*closed", r"tutorials: \d+ of the game's tutorial pop-ups"],
         fail=[r"progression: screen \d+ .* would not close"], visual=True),
    dict(n=66, group="Story/menus", text="cutscene_skip on: hold A 2 s before the ride: it starts",
         all=[r"skip: A held [\d.]+ s: skipping the cutscene", r"skip: ended after [\d.]+ s"],
         info=[r"skip: settings"], fail=[r"skip: NOT available"], visual=True),
]

# Lines that are wrong for the whole session, whatever the item (shown first).
SESSION_FAIL = [r"crash: minidump written", r"crash: rip=", r"gpu: DEVICE LOST"]


class Line:
    __slots__ = ("no", "t", "stamp", "text")

    def __init__(self, no, t, stamp, text):
        self.no, self.t, self.stamp, self.text = no, t, stamp, text


def read(path, start, end):
    out = []
    day = 0.0
    last = None
    with open(path, encoding="utf-8", errors="replace") as f:
        for no, raw in enumerate(f, 1):
            m = STAMP.match(raw.rstrip("\r\n"))
            if not m:
                continue
            t = int(m.group(1)) * 3600 + int(m.group(2)) * 60 + int(m.group(3)) + int(m.group(4)) / 1000
            if last is not None and t + day < last - 43200:
                day += 86400  # past midnight
            t += day
            last = t
            clock = t % 86400
            if start is not None and clock < start:
                continue
            if end is not None and clock > end:
                continue
            out.append(Line(no, t, raw[1:13], m.group(5)))
    return out


def find(lines, pattern):
    rx = re.compile(pattern)
    return [l for l in lines if rx.search(l.text)]


def show(l, width=220):
    text = l.text if len(l.text) <= width else l.text[: width - 3] + "..."
    return f"      [{l.stamp}] {text}"


# ---- the custom checks: each returns (status or None, [note lines]) ---------------------------

def fps_panel(lines):
    fps = re.compile(r"xr: loop frame avg=[\d.]+ ms \(([\d.]+) fps\)")
    shown = None
    inside, all_ = [], []
    for l in lines:
        if "debug panel: shown (L3+R3)" in l.text:
            shown = True
        elif "debug panel: hidden (L3+R3)" in l.text:
            shown = False
        m = fps.search(l.text)
        if m:
            v = float(m.group(1))
            all_.append(v)
            if shown:
                inside.append(v)
    notes = []
    if all_:
        notes.append(f"fps over the session: median {statistics.median(all_):.1f}, lowest {min(all_):.1f}")
    if inside:
        notes.append(f"fps with the debug panel up: median {statistics.median(inside):.1f}, "
                     f"lowest {min(inside):.1f} ({len(inside)} readings)")
    return None, notes


def arm_twice(lines):
    rx = re.compile(r"armsprint: step x[\d.]+ asked.*\(up to x([\d.]+)\)")
    most = max((float(m.group(1)) for l in lines for m in [rx.search(l.text)] if m), default=None)
    if most is None:
        return None, []
    note = [f"the arms' step scale reached x{most:.2f} the sprint at most"]
    started = find(lines, r"armsprint: the arms run: START")
    return ("PASS-EVIDENCE" if most >= 1.9 and started else None), note


def pull_reach(lines):
    rx = re.compile(r"pull: the (left|right) grip -> (?!no pull).*?pointing (-?\d+), reach (-?\d+)")
    odd = []
    for l in lines:
        m = rx.search(l.text)
        if m and int(m.group(2)) > int(m.group(3)) + 10 and int(m.group(3)) >= 0:
            odd.append(l)
    if not odd:
        return None, ["no pull yet that the reach aimed (pointing wide, reach close)"]
    return "PASS-EVIDENCE", [f"{len(odd)} pull(s) aimed by the reach (pointing wider than reach):"] + [
        show(l) for l in odd[:3]]


def hits_to_kill(lines):
    strike = re.compile(r"hits to kill: ([0-9A-F]+) (\w+) \(([^)]*)\), N (\d+)")
    dead = re.compile(r"real hit: ([0-9A-F]+) went from [\d.]+ to 0\.00 health")
    count, kind = {}, {}
    notes = []
    for l in lines:
        m = strike.search(l.text)
        if m:
            who = m.group(1)
            count[who] = count.get(who, 0) + 1
            kind[who] = (m.group(2), m.group(3), int(m.group(4)))
            continue
        m = dead.search(l.text)
        if m and m.group(1) in count:
            who = m.group(1)
            k, arch, n = kind[who]
            got = count.pop(who)
            mark = "as set" if got == n else ("fewer (a head hit counts double?)" if got < n else "MORE")
            notes.append(f"[{l.stamp}] {who} {k} ({arch}): killed by strike {got}, N {n}: {mark}")
    if not notes:
        return None, []
    return None, ["kills, strikes counted per enemy:"] + ["      " + n for n in notes[:12]]


def pole_leak(lines):
    pole = re.compile(r"parry: .*\(pole: ")
    after = re.compile(r"block: 0\.3 s later, health ([\d.]+) \(it was ([\d.]+)\)")
    last = None
    leaks = []
    for l in lines:
        if pole.search(l.text):
            last = l.t
            continue
        m = after.search(l.text)
        if m and last is not None and l.t - last <= 2.0 and float(m.group(1)) < float(m.group(2)) - 0.05:
            leaks.append(l)
    if leaks:
        return "FAIL-SIGNAL", ["health lost within 2 s of a pole parry:"] + [show(l) for l in leaks[:3]]
    return None, []


def kage_chain(lines):
    n = len(find(lines, r"Kage-Kubi: BEGINS on "))
    return None, [f"{n} blink(s); a chain needs 2 or more"] if n else []


def dead_pool(lines):
    rx = re.compile(r"battlefield: dead pool \d+: live (\d+) of (\d+)")
    most = max((int(m.group(1)) for l in lines for m in [rx.search(l.text)] if m), default=None)
    if most is None:
        return None, []
    return None, [f"the most bodies live in one dead pool: {most} (the game's own: 2)"]


def crash(lines):
    bad = [l for l in lines if re.search(r"crash: minidump written|gpu: DEVICE LOST", l.text)]
    if bad:
        return "FAIL-SIGNAL", ["the game crashed this session:"] + [show(l) for l in bad[:3]]
    return None, []


def oni_groups(lines):
    starts = find(lines, r"oni: group \d+ starts")
    return None, [f"{len(starts)} Oni group(s) started"] if starts else []


def spawn_clean(lines):
    rx = re.compile(r"spawn: .*Ally (\d+) alive (\d+) waiting")
    last = [l for l in lines if rx.search(l.text)]
    if not last:
        return None, []
    m = rx.search(last[-1].text)
    return None, [f"the last spawn summary: Ally {m.group(1)} alive, {m.group(2)} waiting"
                  f" (0 and 0 once the Ghost Host and the dog are gone)"]


def quiver(lines):
    rx = re.compile(r"quiver: .*: (-?\d+) left .*; (\d+) drawn in the quiver")
    seen = []
    for l in lines:
        m = rx.search(l.text)
        if m:
            seen.append((int(m.group(1)), int(m.group(2))))
    if not seen:
        return None, []
    drawn = [d for _, d in seen]
    note = ["arrows left -> drawn: " + ", ".join(f"{a}->{d}" for a, d in seen[:12])]
    return ("PASS-EVIDENCE" if len(set(drawn)) >= 2 else None), note


def rein_slide(lines):
    rx = re.compile(r"reins rope: free reins posed; left [\d.]+ cm long, (\d+) grabs, taut [\d.]+, "
                    r"slid ([\d.]+) cm.*?; right [\d.]+, (\d+), [\d.]+, ([\d.]+),")
    most = [0.0, 0.0]
    for l in lines:
        m = rx.search(l.text)
        if m:
            most[0] = max(most[0], float(m.group(2)))
            most[1] = max(most[1], float(m.group(4)))
    return None, [f"the most the rope slid through the fist: left {most[0]:.1f} cm, right {most[1]:.1f} cm"]


CUSTOM = dict(fps_panel=fps_panel, arm_twice=arm_twice, pull_reach=pull_reach,
              hits_to_kill=hits_to_kill, pole_leak=pole_leak, kage_chain=kage_chain,
              dead_pool=dead_pool, crash=crash, oni_groups=oni_groups, spawn_clean=spawn_clean,
              quiver=quiver, rein_slide=rein_slide)


def judge(item, lines, per):
    out = []
    needed = item.get("all", [])
    got_all = [(p, find(lines, p)) for p in needed]
    any_ = item.get("any", [])
    got_any = [(p, find(lines, p)) for p in any_]
    fails = [(p, find(lines, p)) for p in item.get("fail", [])]
    infos = [(p, find(lines, p)) for p in item.get("info", [])]
    have_all = all(m for _, m in got_all)
    have_any = not any_ or any(m for _, m in got_any)
    status = "PASS-EVIDENCE" if (needed or any_) and have_all and have_any else "NO-EVIDENCE"
    notes = []
    if item.get("custom"):
        override, notes = CUSTOM[item["custom"]](lines)
        if override == "FAIL-SIGNAL" or (override == "PASS-EVIDENCE" and status != "FAIL-SIGNAL"):
            status = override
    if any(m for _, m in fails):
        status = "FAIL-SIGNAL"
    found = sum(1 for _, m in got_all if m) + (1 if any_ and any(m for _, m in got_any) else 0)
    wanted = len(needed) + (1 if any_ else 0)
    tag = " VISUAL" if item.get("visual") else ""
    part = f" ({found}/{wanted})" if status == "NO-EVIDENCE" and found else ""
    out.append(f"[{item['n']:02d}] {status}{part}{tag}  {item['group']}: {item['text']}")
    for label, group in (("needs", got_all), ("one of", got_any), ("FAIL", fails), ("also", infos)):
        for p, m in group:
            mark = "ok " if m else "-- "
            if label == "FAIL":
                if not m:
                    continue
                mark = "!! "
            if label == "also" and not m:
                continue
            out.append(f"   {mark}{label}: /{p}/  ({len(m)} line(s))")
            for l in m[:per]:
                out.append(show(l))
    for n in notes:
        out.append(n if n.startswith("      ") else "   .. " + n)
    return status, out


def parse_clock(s):
    if s is None:
        return None
    h, m, sec = (s.split(":") + ["0", "0"])[:3]
    return int(h) * 3600 + int(m) * 60 + float(sec)


def parse_only(s):
    if not s:
        return None
    keep = set()
    for part in s.split(","):
        if "-" in part:
            a, b = part.split("-")
            keep.update(range(int(a), int(b) + 1))
        else:
            keep.add(int(part))
    return keep


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--from", dest="start", help="only lines from this clock time (HH:MM:SS)")
    ap.add_argument("--to", dest="end", help="only lines up to this clock time (HH:MM:SS)")
    ap.add_argument("--lines", type=int, default=2, help="matching lines shown per pattern (2)")
    ap.add_argument("--only", help="items to check, e.g. 1,4,9-12")
    a = ap.parse_args()
    lines = read(a.log, parse_clock(a.start), parse_clock(a.end))
    only = parse_only(a.only)
    if not lines:
        print(f"{a.log}: no stamped lines (in that window)")
        return 1
    print(f"{a.log}: {len(lines)} lines, {lines[0].stamp} to {lines[-1].stamp}")
    bad = [l for l in lines if any(re.search(p, l.text) for p in SESSION_FAIL)]
    if bad:
        print("SESSION: crash or device-lost lines:")
        for l in bad[:5]:
            print(show(l))
    totals = {}
    for item in ITEMS:
        if only and item["n"] not in only:
            continue
        status, out = judge(item, lines, a.lines)
        totals[status] = totals.get(status, 0) + 1
        print("\n".join(out))
    print("\n" + ", ".join(f"{k} {v}" for k, v in sorted(totals.items())))
    return 0


if __name__ == "__main__":
    sys.exit(main())
