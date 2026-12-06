# Enemies deciding to defend against real hits (2026-12-05)

The owner, 2026-12-05: "enemies take too many hits before deciding to defend. It sorta works
now though." (JANK-LIST.md item 4.) This is the research, the fix (`enemy_defend.txt`, on by
default) and what to check in the headset.

All addresses are of game build v1053.9.1110.1020 (Steam 26564530). Static RE on a copy of
the exe (Ghidra headless and capstone); nothing was run in the game. Confidence: **high** =
read from the code; **medium** = inferred from the code; **unknown** = in the game's data,
which only a live read shows (the new log lines read it).

## Short answer

- The game decides "defend now" in the enemy's melee behaviour node, with a **hit counter and
  a chance per response**, per class: the response picker `+0xA7DD30`. Each response has the
  tags it listens for, a threshold (hits) and a chance. When a hit on him meets its tags, its
  count goes up; at the threshold it fires with its chance, sets his stance or a **react
  mode** (the reactions his node then plays against incoming attacks: his guard, parries,
  evades), and its count goes back to 0. **High** confidence.
- Real hits reach that code (the game delivers them like its own and posts the same event),
  but **with the wrong tags**: a real hit is built like a weapon's passive contact, with only
  the blade's own tags. The game's own melee hit adds its attack's tag (the ability row's
  `+0x68`), which brings the tags the responses look for. So the counts keyed to Jin's attacks
  never moved for a real hit. **High** that the tags differ; **medium** that the responses to
  being hit are keyed to the attack tags (the only tags a game hit adds; the data is not
  read yet).
- Today (bouts 156 to 183): 35 enemies took 2 or more real hits before any guard was seen,
  and 23 of them never guarded (2 to 10 hits each). 471 of 516 evade requests found the
  enemy's node with **no reactions at all** (no react mode, no guard to play).
- The fix: each real hit now carries the tag of the game attack it stands for (Jin's light
  opener, or his heavy attack for a heavy swing), as the game's own hit adds it, with the
  mod's own damage kept. And a response to being hit whose threshold is higher fires after at
  most 2 real hits (`enemy_defend.txt`), with the game's own chance. Guards stay breakable:
  nothing about block points, guard breaks or the guard cut changes.

## What the game does

### 1. A hit is delivered: event 0x24 (high)

- `+0x85A960` walks the frame's hit records (next at `+0x1F8`) and delivers those with flags
  `& 0x9FFFFFFF` (the mod's hits with damage too) through **`+0x85ABE0(record)`**. It posts
  script events 0x16 (to the target) and 0x17 (to the attacker), then, unless the record has
  flag `0x40000000`, the global event **0x24** on the dispatcher `+0x4E5580(+0x1CF2A30, 0x24,
  {target as type 0xB, record as type 0x261})` (`+0x85ADE9`), then the target's vtable
  `+0x1D8` (the damage). Also called from `+0x858380`.
- The record comes from the request in `+0x84B610`: record `+0x30` the target, `+0x48` the
  attacker, **`+0x58` the tag list = the request's `+0xC0`** (pointer, count at `+0x60`;
  copied whatever the request's flags).

### 2. His melee node hears it: "he was hit" (high)

`+0xA7F7C0` is the melee node's event handler (its `this` is node `+0x100`; registered for
0x24, 0x98, 0x99, 0xD2):

| Event | When | Then |
|---|---|---|
| 0x24 | the hit's target is him | `+0xA7DD30(node, 2, record+0x58, record)`: **he was hit**, keys = the hit's tags |
| 0x24 | the hit's attacker is him, on his target | `+0xA7DD30(node, 1, ...)`: his hit landed (node `+0x264` = now) |
| 0x99 | his pair partner's move state became 4 | `+0xA7DD30(node, 0, {hash of the outcome on the partner's weapon})`: an attack on him ended; then node `+0x458` re-rolled |
| 0x98 / 0xD2 | | `+0xA7FA70` / `+0xA79950` |

### 3. The response picker `+0xA7DD30(node, context, keys, hit)` (high)

The node's data (node `+0x28`) has its responses at **`+0x70`** (entries of `0x30`, count
`+0x78`); the node keeps one count per response at **`[node+0x2F0]`** (ints). For each
response (`+0xA7DE50..`):

| Offset | Meaning |
|---|---|
| `+0x00`, `+0x08` | its keys (uint64 list, count) |
| `+0x10` | context: 0 an attack on him ended, 1 his hit landed, 2 he was hit |
| `+0x14` | his node state to set (`[r13+0x50]`; **6 = a react mode**: `+0xA85000(node, target, +0xA81770(node))`) |
| `+0x18` | his stance to set (`+0xA85590`; node `+0x2A0`) |
| `+0x1C` | node `+0x2B0` (with its time at `+0x2B4`) |
| `+0x20` | the stance it needs (-1 any) |
| `+0x24` | flags: 1 needs a test on `[person+0x3E90]` (`+0x945630`), 2 `+0xA83D80`, 4 an animation tag 0x62928F5F8F2E, 8 `+0xA84A90`, 0x10 `+0xA836D0` |
| **`+0x28`** | **threshold**: the count is incremented (`+0xA7DEF0`) and the response fires only at or past it |
| **`+0x2C`** | **chance**: a roll in [0, 1) (`+0x4D3570`) must be at most it |

When it fires its count goes back to 0 (`+0xA7DF39`); when the chance fails the count stays
at or past the threshold, so every later hit rolls again. The first response that fires ends
the search. So "takes N hits before he defends" is the threshold and chance of the responses
his class has to being hit. Per class and difficulty: the node's data is the class's; the
threshold and chance are not scaled by difficulty here (only one response of context 0, key
`7B4C67FAB32CFE1E`, takes a time from a per-difficulty table, `+0x122D360` by `+0x51F3A0`;
the hit's damage scales by difficulty in `+0x8594A0`).

### 4. What makes him guard (high)

- His guard is a reaction his node plays from its list at node `+0x328` (0x40 each, count
  `+0x330`) when an incoming attack's time comes (`+0xA87C00`, called each frame by the node
  update `+0xA80DA0`). An empty list plays nothing (`+0xA87C00` returns at once).
- The list is filled from three places: type 0, **the react mode** a response set
  (`+0xA85000`: node `+0x308`/`+0x310`, rows from the set at `+0x310`); type 1, the always-on
  set `+0xA88A80` (data `+0x148`, 0x30 each: by his class mask `+0x20` against
  `+0xB3E4B0(archetype)`, his tilt mask `+0x24` (node `+0x45C`/`+0x460`), his stance `+0x28`,
  and a roll, node `+0x318`, against the entry's thresholds `+0x10`; the sets at data
  `+0x138`, rows at data `+0x80`); type 2, a stance gadget (`+0xA85770`).
- The roll `+0x318` is drawn again only when a type-1 reaction plays (`+0xA8868B`) and at
  `+0xA777E7`: a "defend chance" kept until he uses it. Stances (node `+0x2A0`) change by the
  responses (`+0x18`) and `+0xA85590`.
- So the responses to being hit are the game's "after N hits, defend" (react mode, stance),
  and the always-on set is its standing guard chance per class and stance.

### 5. The game's hit carries its attack's tag; a real hit did not (high)

- The game's melee hit `+0x871150(weapon, melee hit)`: the tag is the weapon's ability row of
  the move's key (`[weapon+0x28]+0x350`, 0xE0 each, count `+0x358`; key at `+0`) at **`+0x68`**
  (`+0x8713E6`); the weapon's script may change it (event 0x6E, `+0x7E06B0`/`+0x7E0A60`); for
  Jin with behaviour tag 0x103 against one special target it is `6F11B0162262F703` or
  `30C3695BC0616864`. It is added at **`+0x871442`** with `+0x8594A0(request, tag)`.
- **`+0x8594A0` is more than "add a tag"**: it looks the tag up in the game's hit table (global
  `+0x34D81C0`: hash `+0x964`/`+0x970`, rows of 0xC0 at `+0x930`; unknown tags use the row at
  `+0x180ADC0`), sets the request's **amount** (`+0xB0`, flag 0x40) and **block amount**
  (`+0xB8`, flag 0x400) from the row (by difficulty, times the class's `+0x980[+0x3680]`, and
  1.25 in one case), and **appends the row's tags** (up to 4, inline, count `+0x20`) to the
  request's tags (`+0xC0`, count `+0xC8`).
- `+0x8599B0(request, list)` replaces the request's tags (flag 0x1000) when every tag is a
  known one (`[+0x34D81C0]+0xF0`).
- A real hit (`RealHit.cpp` Ask) is built as `+0x875510` builds a weapon's passive contact: the
  blade part's tags (`part info +0x90`, count `+0x98`) through `+0x8599B0`, and no attack tag.
  The mod's hits are delivered (they do damage), so event 0x24 runs for them, with only the
  blade's tags as keys.

### Earlier notes this builds on

RE-NOTES.md "The guard after X" (the 0x99 event, `fake_events.txt`), "Enemy guard: the attack
target, the script's cancel, incoming attacks", "Enemy evades" (EnemyDodge.h), and
COMBAT-DESIGN.md 2.6 (the combat arbiter).

## Today, measured (bouts 156 to 183)

From the logs `bout156` to `bout183` (`build/clips`; 159, 179 and 180 are copies of 158 and
178 and were left out). A guard is "seen" when the mod saw his guard window open (the tag
0x25BD552CE3D14B, `guard: ... last seen open N ms ago`, a deflect, or a block by it). The
mod looks only during a told swing and at the blade's contact, so this is a lower bound.

| | |
|---|---|
| Real hits landed | 272 |
| Enemies hit or seen guarding | 95 |
| Guard ever seen open | 42 |
| Real hits before the first guard seen (those 42) | 0: 14, 1: 16, 2: 4, 3: 4, 4: 2, 5: 1, 7: 1 |
| Enemies with 2 or more real hits before any guard | 35: 12 guarded later, **23 never** (2 to 10 hits) |
| Contacts with his guard window closed | 202 (the line is logged at most every 200 ms) |
| Evade requests: his node had no reactions at all | **471 of 516** |
| Swings told as Damage through event 0x99 (`fake_events.txt`) | 136 |

The guards seen at 0 hits are the told swing's ring entry meeting a reaction he already had
(type 1, his standing set). The guards after 1 to 7 hits came from responses that did count:
context 0 (the 136 told Damage outcomes) or blade tags some class listens for. Those that
never guarded had no react mode at all (the empty lists). By class (hits before the first
guard; "never" with hits taken): IntroSkirmisher 9 guarded (0 to 2), 12 never (1 to 5);
IntroShieldman 6 (0 to 5), 5 never (1 to 10); DualSword 2 (3, 7); Skirmisher 3 (3, 3, 4), 5
never; Halberdman, HeavyAxeman, EliteSwordman never (1 to 3).

The script that measured it: a parse of `real hit: swing N id .. target T`, `guard: swing N
at T ... last seen open X ms ago`, `is stopped by ... (his guard window`, and `fake attack:
deflect: the blade met T`, with the class from the census rows.

## The fix: `enemy_defend.txt` (on by default)

`src/game/EnemyDefend.h` (rules, selftested), `EnemyDefendGame.h` / `EnemyDefend.cpp` (the
game side), `RealHit.cpp` (the hit).

1. **The attack's tag on every real hit.** For the plain landed real hit (not the guard's
   stopped or worn hits, not the game's moves), `HitTag(Jin's weapon, key)` reads the hit tag
   of the ability the swing stands for: the light opener `790CCCB07CE20218`, or the heavy
   attack `522BABA1B8C7943C` for a heavy swing (HeavySwing.h, the same key the fake attack
   tells). It is added after the blade's tags with `+0x8594A0`, as `+0x871442` does; the
   request's amounts and their flags (`+0xB0..+0xBF`, bits 0x40, 0x400, 0x800) are put back
   as they were, so the damage, the block damage and every other rule of the mod's hits are
   unchanged. The tanto has no such row: no tag.
2. **At most `most` real hits** (default 2). A mid hook in the response picker at
   `+0xA7DD5B` (after its empty-keys test, before its loop; the 40 bytes around it and the
   count at `+0xA7DEE9` are checked first), only for "he was hit" (context 2), only for a hit
   by Jin whose real hit is waiting to be delivered on this enemy (1 s): for each response to
   being hit that his stance allows and whose keys meet the hit's tags, its count is raised to
   `threshold - most` (never lowered, never to the threshold). The game then counts the hit
   and fires it itself, with its own chance, and resets it. So a response that would need 4
   hits fires after 2 real hits (every second real hit), one that needs 1 or 2 is left alone.
   Each fire still needs the response's chance, and nothing about block points, guard breaks,
   the guard cut (`no_guard_cut.txt`) or the paired deflect changes: never unbreakable.

`enemy_defend.txt`: no file, on, at most 2. `off` (or `0`): off, real hits as before. `game`:
the tag only, the game's own counts. `1` to `9`: at most that many real hits.

Log lines (`defend:`):

- `defend: the enemies' response to being hit found ...` at start (or NOT as expected: the tag
  is still added, no count raised).
- `defend: weapon W ability K: hit tag T` (the first 8): the tag real hits now carry.
- `defend: class N: R response(s), M to being hit; a real hit's tags: ...`, then one line per
  response to being hit, once per class: its keys, the stance it needs, flags, **after how
  many hits, its chance**, the state and stance it sets, and whether a real hit MEETS it. This
  is the data the static RE could not see.
- `defend: real hit on E (class N): response i to being hit (state S, stance T): this hit is
  a of t (raised from b): it may fire now (chance c)`.
- `defend: real hit on E (class N, stance T): none of his R response(s) meets its tags (...)`:
  the tag did not help for this class (then its keys in the class lines say what it listens
  for).

Selftest: `build\bin\enemy_defend_selftest.exe` (the file's words, the raise against a
simulated game count for 1 to 3 hits, which responses a hit meets, the waiting time).

## Headset check

Record, then fight a group of skirmishers and one shield or dual-sword enemy with real swings
only (no X), as in bout 174:

1. In the log: `defend: weapon ... ability 790CCCB07CE20218: hit tag` with a tag other than 0,
   and for each class fought `defend: class N: ... to being hit` with its responses.
2. `defend: real hit on ...: this hit is 2 of t ... it may fire now` lines, and after them his
   guard: `guard: swing ... last seen open N ms ago` with N >= 0, `dodge: ... his node had
   reactions` instead of "no reactions at all".
3. Ask: do enemies start guarding after the first one or two real hits? Do they still take
   hits when the guard is cut (`no_guard_cut.txt` absent, the default: a guard does not stop
   the blade)? With `no_guard_cut.txt`, do heavy two-hand swings still break a guard
   (`guard: ... his guard is broken`)? Is the damage per hit as before (`damage:` lines, the
   health each hit takes)?
4. If every class says `none of his ... meets its tags`, the responses are not keyed to the
   attack's tags: the class lines then show the keys they want (send the log).
5. `enemy_defend.txt` with `off` must bring back the old behaviour; `1` makes them respond to
   every real hit (expect them to guard nearly always; the guard cut still lets hits in).

## Not done / open

- The response data (thresholds, chances, keys) is read only live; the numbers above are the
  code's, not the classes'.
- The weapon's script override of the tag (event 0x6E) is not run for real hits.
- Responses of context 0 (`fake_events.txt`, an attack on him ended) and the standing set
  (`+0xA88A80`) are untouched.
- Enemy evades (JANK-LIST.md 5) come from the same reaction list: a react mode set by these
  responses may bring evade rules too.
