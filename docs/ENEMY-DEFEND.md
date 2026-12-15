# Enemies deciding to defend against real hits (2026-12-05)

> **Status (2026-12-10):** ✅ confirmed in the headset (README: enemies block, sidestep and parry you).

The owner, 2026-12-05: "enemies take too many hits before deciding to defend. It sorta works
now though." (JANK-LIST.md item 4.) This is the research, the fix (`enemy_defend.txt`, on by
default) and what to check in the headset.

All addresses are of game build v1053.9.1110.1020 (Steam 26564530). Static RE on a copy of
the exe (Ghidra headless and capstone); nothing was run in the game. Confidence: **high** =
read from the code; **medium** = inferred from the code; **unknown** = in the game's data,
which only a live read shows (the new log lines read it).

**Update 2026-12-06: the first fix was inert in the headset (bout 206).** Why, and the second
fix (the response to Jin's attack ending, and a react-mode fallback, with a route per enemy in
the log): [below](#bout-206-inert-and-the-second-fix-2026-12-06).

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

Log lines (`defend:`) of the first fix (the second fix's are [below](#log-lines-defend)):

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

## Bout 206: inert, and the second fix (2026-12-06)

Bout 206 (the new game's beach fight, `tsushimavr.log` 01:30 to 01:33) and bout 203 (the
first fix's earlier run) logged:

```
defend: weapon 360EE079600 ability 522BABA1B8C7943C: hit tag 0000000000000000 (none: ...)
defend: class 32: 3 response(s), 0 to being hit; a real hit's tags: 00000108370F7D3C 00000002AA56E558
defend: real hit on 360EF19F000 (class 32, stance -1): none of his 3 response(s) meets its tags
defend: weapon ... ability 790CCCB07CE20218: hit tag 0000000000000000
```

### Why (static RE on the same exe, and the logs)

1. **Class 32 is the Sniper** (an archer: `AnimalKind.h`), the one enemy at 2.5 m. It is no
   scripted intro class. Bout 206's other real hits were on Elite Swordsmen and Pikemen, bout
   203's on Halberdmen and an Elite Swordsman (6 real hits): **none of them produced any
   `defend: class` or `defend: real hit` line.** (High: the log.)
2. **Their melee node never hears a hit.** The node registers for event 0x24 only when it starts
   (`+0xA843CC..+0xA84421`, after 0x98, 0x99, 0xD2) and only if its data's flags `+0x198` have
   bit 18, or the node's byte `+0x4F8` is set, or **one of its responses is of context 1 or 2**.
   The Sniper's node heard the hit (so one of the three holds for it) but has no response to
   being hit; the melee classes' nodes did not even hear it. So for those classes "being hit"
   is not a trigger at all, whatever the tags: their defence after hits is driven by the
   responses to **Jin's attack ending on them** (context 0, event 0x99, keyed by the outcome:
   Damage `617B78F8081F`, Blocked `2668B370F`, Reversed `6F09A449B038`; the picker also has
   fixed code for `7B4C67FAB32CFE1E`, `F71579959F` and `7222B72`), by the always-on set (data
   `+0x148`, 0x30 each, count `+0x150`, by stance and the roll `+0x318`), and by stance changes.
   High for the registration (read from the code); medium that this is why each class was
   silent (the 0x24 path has no other gate: `+0xA7F81E` only checks that he is the target).
3. **The tag.** The game's melee hit `+0x871150` takes the ability key from its hit's `+0x80`
   (= its request's `+0x50`, set by `+0x859A70(request, weapon, key)` with the weapon at
   `+0x48`), looks up `[weapon+0x28]+0x350` (`+0x876A60` is the same lookup) and reads `+0x68`,
   then lets the weapon's script change it (event 0x6E). The mod's lookup is the same, so a
   0 means the row of the light opener `790CCCB07CE20218` and of the heavy attack
   `522BABA1B8C7943C` hold no tag (-1 or 0; the old line folded "no row" into 0 too). These
   keys are the ones the fake attack tells (FakeAttack.cpp: the opener is a transition the
   input reasons lead to); the strikes that hit are likely other rows, or the script gives the
   tag. Medium: the data is read only live. The tag matters only for classes that hear hits.

### The second fix (`enemy_defend.txt`, unchanged words)

1. **The tag, from where the game has it.** `HitTag` reads the row (and says whether it was
   found and what it holds), and a mid hook at **`+0x871433`** (`mov rdx, [rsp+0x68]`: the tag
   after the row and the script; 5 bytes, no jump lands inside) sees the tag each of the game's
   own melee hits of **Jin's katana** carries (the weapon's comp `+0x5A8` is Jin's `+0x9C8`),
   per ability. A real hit carries the row's tag, else the tag the game's hit of that ability
   carried, else the last tag any game hit of his katana carried (logged as BORROWED), else
   none (`ChooseTag`). Jin's own game hits on an enemy that hears hits are logged with their
   tags, to compare with a real hit's.
2. **The class lines for every class.** EnemyDodge's hook on the node's reaction update
   (`+0xA87C00`, every frame per melee node) now calls a watcher (`SetNodeWatcher`). Once per
   class it logs the node's data: its responses by context, whether it hears hits and why not,
   its react sets (`+0x98`), react rules (`+0x130`) and standing set (`+0x150`), then each
   response (context, keys, stance, flags, threshold, chance, state, stance it sets).
3. **The responses to Jin's attack ending** (context 0) are raised like those to being hit,
   for the event 0x99 that comes within 2.5 s of a real hit on him (`fake_events.txt` sends it
   at the end of each VR swing, on by default): one that would need more than `most` fires
   after at most `most`, with the game's own chance.
4. **The fallback.** The watcher keeps each struck enemy's count of real hits. When a raised
   response's count went back (it fired), or his node has a react set (`+0x310`) or any
   reaction in its list (`+0x330`), he defends: logged with the route. When `most` real hits
   (default 2) and a grace of 700 ms (the swing's 0x99 first) found neither, the mod starts
   **his class's own react mode**, as a response of state 6 does: `+0xA81770(node, Jin)` picks
   the set from his data, `+0xA85000(node, Jin, set)` puts its reactions (guard, parry, evade)
   in his list, and his node's own update plays them against the next told swing; an evade
   request of `enemy_dodge.txt` (rule type 0) can then play its evades. After 4 s the mod takes
   it back (`+0xA85000(node, 0, 0)`, as `+0xA842D0` does when a node leaves state 6), only if
   the set is still the mod's and his node is not in the game's react mode (6). A class whose
   data gives no set is logged as having no route. Never unbreakable: his block points, the
   guard break, the guard cut (`no_guard_cut.txt` absent, the default) and the paired deflect
   are untouched; the count starts again after each decision. `game` has no fallback and no
   context-0 raise.

New byte checks: `+0x871433` (16 bytes), `+0xA81770` (12), `+0xA85000` (16); the fallback
needs the picker hook and EnemyDodge's hook too.

### Log lines (`defend:`)

- At start: `defend: the game's melee hit tag of Jin's katana: watched; the enemies' node
  updates: watched; the react-mode fallback: ready` (or which one is NOT).
- `defend: class N (Name): R response(s): a to Jin's attack ending (0x99), b to his hit
  landing, c to being hit; hears hits (0x24): yes / NO ...; react sets S, react rules Q,
  standing set T`, then `defend: class N response i: <context>; k key(s) ...; after h hit(s),
  chance p; sets state s, stance t`: **once per class met, whatever the route.**
- `defend: weapon W: n of its R ability row(s) have a hit tag (+0x68); the first (key>tag): ...`
  and `defend: weapon W ability K: its row found/NOT found (tag T); the game's own hit of it
  seen with S; a real hit carries X (<source>)`.
- `defend: Jin's game attack on his katana W: ability K carries hit tag T` (an X, a finisher).
- `defend: real hit on E (class N, Name): response i to he was hit (0x24) ...: this is a of t
  (raised from b): it may fire now (chance c)` and `defend: Jin's swing ended on E (class N,
  Name): response i to Jin's attack on him ended (0x99) ...`.
- **Per enemy, the route:** `defend: E (class N, Name) defends after K real hit(s): by
  <route>`, the route one of: the game's response to being hit (event 0x24) (response i); the
  game's response to Jin's attack ending on him (event 0x99, fake_events.txt) (response i); his
  own reactions (a react mode or his standing set); the mod's fallback: his class's react mode
  (+0xA81770, +0xA85000) ... set S, R reaction(s) in his list now, for 4000 ms. Or `defend: E
  ...: K real hit(s) and NO route made him defend: ...`.
- `defend: E ...: one update into the mod's react mode: still set / GONE ..., R reaction(s)`
  and `defend: E ...: the mod's react mode taken back after N ms`.

## Headset check

Record, then fight a group of skirmishers and one shield or dual-sword enemy with real swings
only (no X), as in bout 174. After bout 206 (second fix), first look for:

- one `defend: class N (Name): ... hears hits (0x24): ...` line per class met, with its
  responses (send the log either way: it is the data the static RE could not see);
- after the second real hit on an enemy, within about a second, one `defend: E (class N, Name)
  defends after K real hit(s): by ...` line, and then his guard (`guard: swing ... last seen
  open N ms ago` with N >= 0, `dodge: ... evades` instead of "no reactions at all");
- does a struck enemy guard or evade on the next swing or two, and stop again after a few
  seconds? Does a heavy two-hand swing still break his guard with `no_guard_cut.txt`?

The first fix's checks, still valid:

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
  code's, not the classes'. The class lines of the second fix log it for every class met.
- Which rows of Jin's katana carry the tags of the strikes (the light opener's and heavy
  attack's rows hold none): the `+0x871433` lines show them once Jin makes a game attack
  (X, a finisher, a counter).
- The group combat director (the squad, `+0xAED3E0`, which a response may tell) and stance
  changes outside the responses are not driven by the mod.
- Whether the game keeps the mod's react mode when the node is not in state 6: the "one update
  into the mod's react mode" line tells.
- The weapon's script override of the tag (event 0x6E) is not run for real hits.
- Responses of context 0 (`fake_events.txt`, an attack on him ended) and the standing set
  (`+0xA88A80`) are untouched.
- Enemy evades (JANK-LIST.md 5) come from the same reaction list: a react mode set by these
  responses may bring evade rules too.

## The guard rework (2026-12-15)

The owner, headset, 2026-12-15 ~12:55: "The enemies are guarding unrealistically, between two
states. We need to revert the guarding change and rework it to be better implemented."

### What flipped (the log of 12:42 to 12:49, and tsushimavr.1.log of 11:59)

The difficulty change (c2437563) shipped `enemy_guards.txt` with `cut 1.0` and
`guard_break.txt`. No VR swing in the session reached power x1 (they were x0.47 to x0.95), so
every contact with his weapon or his guard window was now a stop. Two things made each stop:

1. **His weapon, outside any guard of his.** `guard: swing 44 at ...: power x0.74 is under the
   cut's x1.00 ...: his guard (a thing of type 8) holds`, then `reaction: guard of swing 44:
   ... does not play his Blocked reaction (9): he is in a move of his own`: the blade stopped
   on a sword he was swinging or carrying, with sparks and recoil and no guard pose at all; or
   the mod forced his one-segment Blocked reaction on him (`PLAYS his Blocked reaction (9)`).
2. **His guard window for one moment.** After each VR swing, `fake_events.txt` tells him Jin's
   attack ended (0x99), and his class's own response (threshold 0, chance 1.00: `this is 1 of
   0`) puts him in his react mode: `defends after 1 real hit(s): by the game's response ...;
   react set yes, 0 reaction(s) in his list`. His guard window then opens for a moment; when
   the next swing met him then, the mod started the **paired deflect**: `fake attack: pair:
   ... PLAYS his planned reaction`, `combat: body: a pair of ours (9 Blocked) holds Jin: the
   game has his body for at most 800 ms`. The next contacts found the window closed again
   (`not blocked by his guard window: it is closed`, 11 times).

So each enemy went: his own move (attack, idle) -> a forced guard pose or pair for one swing
-> his own move, every swing; and the paired deflect took Jin's body too. Before c2437563 the
guard cut let these contacts land, so neither pose played. The react-mode hold (`kHoldMs`)
was not involved: the fallback never fired in these logs.

### The revert

`enemy_guards.txt` and `guard_break.txt` no longer ship (developer switches again), `cut`
defaults to 0 (every swing cuts through, as before), and the defend hold is 4.0 s again.

### What the game does (from the research above, nothing new run in the game)

The game's enemy guards from his melee node: a reaction from his list (node `+0x328`, played
by `+0xA87C00` when an incoming attack's time comes, the told swing's ring entry), filled from
a react mode a response set (type 0), his standing set by class, stance and his "defend
chance" roll (type 1), or a stance gadget (type 2). His guard window (the animation tag
0x25BD552CE3D14B, `+0x86F0F0`) is open while such a guard animation plays. That window is the
game's own "his guard is up". Open: the list for the skirmishers was empty after the response
(`0 reaction(s) in his list`), so their guard came from the told swing's evaluation, not from
a reaction; filling it needs a live read of `+0xA81770`'s set rows.

### The rework: `enemy_guards.txt` `ai` (shipped on)

`EnemyGuard.h` (`Parse`, `AiUp`, `DecideAi`, selftested), `RealHit.cpp` `Meet`,
`EnemyDefend.h` `TakeBackThreat`.

1. **His guard is the game's.** A swing is stopped only when his guard window is up (the
   game's guard animation) **and** the blade meets his weapon or shield (the collision rays
   `WeaponBetween` / `ShieldBetween`) from in front. His weapon outside a guard (attacking,
   idle) never stops the blade; a blade that goes round his guard lands.
2. **No flicker.** A window seen open stays up for `kAiHoldMs` (400 ms) after it was last seen,
   so a frame or two of a closed tag does not flip the decision.
3. **No forced pose.** No paired deflect (it took Jin's body) and no forced Blocked reaction:
   his own guard animation is already playing. The stop is sparks, recoil and the haptics; he
   is still told the swing was Blocked (0x99), so his own response to it follows.
4. **Firm swings cut through.** With `ai`, `cut` is 1.0 unless given: a swing of power x1 or
   more (two hands, the heavy swing) cuts through his raised guard. Heavy swings still wear and
   break it the game's way.
5. **Held while threatened.** When the mod's react-mode fallback is on him, it is taken back
   only after 4 s **and** 1.5 s with no blade on him (at most 12 s), not mid-fight.

Words: `ai` (the rework; drop it for the old geometry guard), `cut <power>` (0 to 3).
Delete the file for no enemy guards (every swing lands, as before 2026-12-15).

Log: at start `guard: shields and weapons stop swings: ON; ai: only his raised guard ...`; per
contact `guard: swing N at E: ai: the blade met his thing of type T; his guard window W (seen
open A ms ago): his raised guard stops it | it cuts through his raised guard | his guard is
down: it lands (power xP, the cut's xC)`; then `reaction: ... his own guard is up
(enemy_guards.txt ai: no forced pose)`; `defend: E ...: the mod's react mode held while
threatened` / `taken back after N ms`.

Shipped on (`enemy_guards.txt` `ai`); ShippedHistory has the `cut 1.0` text, so a folder that
kept it is migrated to `ai`. Untested in the headset.
