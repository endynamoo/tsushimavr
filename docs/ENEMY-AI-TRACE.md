# Enemy AI trace: how the game decides a defence, and why ours was wrong (2026-12-18)

The owner, beta day evening: "Enemy AI class is not correct we need to trace the games AI and
understand it better look at the footage they just want to get hit or dodge like crazy or an archer
does an invisible guard. Spend more effort on this."

Sources: static reading of a read-only copy of the exe (build v1053.9.1110.1020, pefile and
capstone); the class data the mod's node watcher logs live (`defend: class N ...`, bouts 2xx to
399); the logs of bouts 388 to 399 (`captures/bout3*/tsushimavr-full.log`); and frames from their
desktop recordings (`C:/Apps/tsushimavr-recordings/boutN_partK.mp4`, aligned by `_start.txt`).
The frame sheets are outside git, in `C:/Apps/tsushimavr-recordings/ai-trace-2026-12-18/`. Earlier
findings this builds on: RE-NOTES.md "Enemy guard: the attack target, the script's cancel,
incoming attacks", "The guard after X", "Enemy sidesteps", "An enemy plays one of his own
reactions"; ENEMY-DEFEND.md; ENEMY-REACTIONS.md. No outside code. [static] read from the exe,
[live] seen in a log, [frame] seen in a recording, [guess] not checked.

## 1. How the game's own melee defence works

The order of events when Jin attacks an enemy in the flat game:

1. Jin's move starts. His target gets an **incoming attack entry** in his ring (comp `+0x18B0`,
   12 entries of 0x30, pushed by `+0xB164A0`) with a predicted impact from Jin's real animation
   (`+0xB20D00`). [static]
2. **Every frame, the enemy's melee node runs `+0xA87C00`** (its reaction update). For a new
   attack id (`+0x873810` on the attacker's weapon, `+0xB16B70` finds it) it walks his **reaction
   list** (node `+0x328`, entries of 0x40, count `+0x330`), and for each entry whose ability
   lists match the attacker's current ability (`+0x872220`: the row's `+0` list must match, `+0x10`
   must not) it **schedules the reaction at the predicted impact minus a random 1/6 to 1/3 s**:
   `+0xA87EFE` impact (`+0xB20EB0`, 1/1440 s units), `+0xA87F03` the range {0.1667, 0.3333},
   `+0xA87F1C` the roll (`+0x4D3570`), stored at entry `+0x2C`. [static]
3. The reaction **plays only in the 1/6 s after that time** (`+0xA87EB5`: not before;
   `+0xA87ECF..+0xA88034`: entry `+0x2C` + 240.5/1440 s, past it the entry is skipped). It is
   refused when the attack's outcome on Jin's weapon is already Blocked or Reversed (`+0xA87E0B`).
   It plays an ability of his weapon (`+0xA7AF40` -> `+0xA7B0D0` -> `+0x873320`): his guard, a
   parry, an evade (`+0xA88445..`: the side of an evade is rolled when the row's `+0x5C` is set).
   [static]
4. His guard animation carries the **guard window tag `0x25BD552CE3D14B`**. Jin's attack, when it
   is described, gets **Blocked (9)** when the defender's animation has that tag now and the
   ability is blockable (`+0x86F0F0`, `+0x87AA70`); Reversed (10) and PerfectReversed (11) by the
   time in the guard (RE-NOTES "How LB becomes the guard"). The paired block plays. [static]
5. With **nothing in his list**, nothing plays: the attack lands (Damage, 0).
6. When Jin's move ends, the target hears **event 0x99** with the outcome; his melee node's
   **response picker** `+0xA7DD30` runs the responses of context 0 (ENEMY-DEFEND.md section 3):
   a response sets his node state (6 = **react mode**), his stance, his squad. [static]

Where the list (node `+0x328`) comes from:

| Type | Filled by | Lasts | Picked by |
|---|---|---|---|
| 0 react mode | `+0xA85000(node, target, set)`: drops the old type-0 entries, adds the set's rows (`set+0` indices, count `set+8`, rows at data `+0x80`, 0x60 each) through `+0xA78540` | **row `+0x58` seconds** (`+0xA785A4..+0xA785E5`: now + it x 1440) | `+0xA81770`: with no rules, a random one of the data's sets (`+0x90`, 0x20 each, count `+0x98`); with rules (data `+0x128`, 0x30 each, count `+0x130`): a rule's mask `+0x28` by the target's class (vtable `+0x20` 0xF or not), `+0x2C` a test of `[person+0x3E90]` (`+0x945630`), `+0x2D` the target in front of him, `+0x20` a condition on his node's blackboard (`+0xACC4D0`); then a set from the rule's list, uniform (`+0`, `+8`) or weighted (`+0x10`, `+0x18`) |
| 1 standing | `+0xA88A80`: data `+0x148` (0x30 each, count `+0x150`): a class mask `+0x20` against the flags of his target's archetype (`+0xB3E4B0`), a tilt mask `+0x24` (node `+0x45C`/`+0x460`, tables `+0x181A698`/`+0x181A6A8`), a stance `+0x28` (node `+0x2A0`, -1 any); the roll node `+0x318` against the entry's thresholds (`+0x10`, count `+0x18`) picks the set (data `+0x138`, 0x38 each) | never expires (0x7FFFFFFF); replaced when the set changes (node `+0x320`) | his stance and his "defend roll" `+0x318` |
| 2 stance gadget | `+0xA85770` (a weapon of type 0x3A) | never | his stance |

All [static]. The rows' content (which ability: guard, parry or evade) and their durations are game
data, readable only live.

### 1.1 Each class's data [live]

Logged once per class by the node watcher (`defend: class N (Name): ...`, bouts 2xx to 399):

| Class | React sets | React rules | Standing set | Responses to Jin's attack ending (0x99) |
|---|---|---|---|---|
| Skirmisher 0, DualSword 25, EliteSwordman 41 | 6 | 2 | **0** | Damage -> state 6 (react mode), stance 1; Blocked/966CA28212F019D2 -> state 6; misses -> state 1 |
| Shieldman 1, SpikeShieldman 59 | 6 | 2 | **0** | Damage/Blocked -> state 6 or 7 |
| Spearman 2, Halberdman 27, Pikeman 42 | 6-7 | 2-3 | **0** | as the shields |
| BanditSkirmisher 47, BanditSpearman 49 | 1 | 0 | 0 | Damage -> state 6 |
| Archer 3, Eaglemaster 34, BanditArcher 50 | 1 | 0 | **1** | Damage -> state 6 or 7 |
| Brute 10, HeavyShieldman 28, HeavyAxeman 44 | 0 | 0 | 1 | Damage -> no state (flags 2) |

Every response has chance 1.00 and threshold 0: it fires every time.

**So the game's rhythm for swords, spears and shields:** a man not yet fought has nothing in his
list (no standing set): **Jin's first blow lands**. That attack's end puts him in his react mode,
whose rows (his class's guards, parries, evades) last `+0x58` seconds each: **the next attacks are
defended**. Archers have one standing reaction and one react set, no rules; heavies only a standing
reaction. How often an alerted man defends, and with what, is in the rows: not readable statically.

### 1.2 What archers can do [live, frame]

- **No archer's guard window was seen open** in bouts 388 to 399: 33 told swings at Eaglemasters,
  0 `answers guard: his guard is up`, 0 GUARDED.
- **An archer has no parry of his own.** The outcome table's lookup (`+0xB4ED70`, the person's set
  `+0x1720`) gives the Eaglemaster's Reversed (10) as resource **`3085C082E91FC119`**: the same
  resource a DualSword and an Archer play as their **Blocked (9)** (DualSwords: bout 375
  12:23:35.489, bout 384 09:23:49.712, bout 399 15:46:55.469; Archers: bout 370 09:56:05.609). A DualSword's Reversed is his own, `7249C15E51E08C35`.
- Frame (bout 395, 98.0 s, `bout395_98s_archer_parry_invisible.jpg`): at the soft parry of swing
  37 (log 14:50:48.237) the sparks fly off the Eaglemaster's chest while he stands with his bow
  down at his side; the "parry" clip (a recoil: he hunches over) starts after the sparks.

## 2. What the mod did with a VR swing (before this change)

1. RealHit's combat arbiter **tells** a swing to every foe within **450 cm** whose chest the tip
   approaches at **150 cm/s** or more (`kAimReach`, `arbiter::kApproachSpeed`), once per swing number,
   with a predicted impact of 0.15 to 0.4 s (`arbiter::ImpactSeconds`).
2. `react::AtSwing` decided his answer by the mod's coins: the game's guard only when his window
   was already open; else a soft parry (0.15 + 0.15 an identical swing in a row, chance 1 after
   one dodge "caught"), else a **sidestep at enemy_dodge.txt's chance**, else none.
3. At the contact, `react::Decide` kept one outcome: dodged in the dodge's first 700 ms ("safe"),
   the shield's board, caught in a dodge, his planned parry (his Reversed started AT the contact),
   the blade on his raised guard, his guard pose covering his front, else hurt. Then the ring entry
   was closed (`fakeattack::Drop`).

## 3. The root causes, with evidence

Counts are over the 7 bouts with answers (388, 389, 390, 394, 395, 397, 399): 183 answers, 125
contact outcomes. Script: a parse of the `react:` lines (`answers`, outcomes) and `sidestep:`.

### 3.1 "They dodge like crazy"

1. **The chance is 0.93 for every light kind, archers included.** The owner's folder has
   `enemy_dodge.txt` = `0.93 900 0` (the log: `dodge: enemy_dodge.txt: ON (chance 0.93 a swing,
   cooldown 900 ms an enemy ...) ... the others x1.00`, every bout). The React part's `Plan` asked
   EnemyDodge's chance for his kind (`ChanceFor`: brutes and shields x0.05, everyone else x1): 50
   dodges in 183 answers, **37 of 87 DualSword answers and 13 of 33 Eaglemaster answers**.
2. **Swings that could not reach him.** Dodges were asked at a **median 380 cm** from Jin, **38 of
   50 at 300 cm or more** (the hits that landed were told at a median 185 cm, at most 325). E.g.
   bout 389 13:00:55.083 `answers dodge: a sidestep (chance 0.93 ...) (383 cm from Jin, a thrust)`,
   13:00:55.822 (439 cm), 13:00:56.944 (307 cm); bout 397 15:01:06.437 (428 cm) [frame
   `bout397_204s_dodge_at_428cm.jpg`: the DualSword far off rolls across the sand, the roll ends in
   reach and swing 170 catches him: `HURT (caught late in his dodge ...)` 15:01:07.496].
3. **Back to back.** The cooldown (900 ms) is shorter than a dodge (1.0 to 1.5 s: `sidestep: ...
   dodge ran 1500 ms`), so a man could be asked again as he came out of the last one.

### 3.2 "They just want to get hit"

1. **The game's guard cannot come in time for a told VR swing.** The game raises a reaction 1/6 to
   1/3 s before the predicted impact and drops it if it is more than 1/6 s late (section 1, step
   2-3). The told swing reaches him a **median 104 ms (none) to 228 ms (dodge)** after it is told
   (answer line to outcome line, same swing; p25 72 ms). So his guard comes after the blade, or
   never, and since this morning his ring entry is closed at the contact (`fake attack: ... ring
   entry closed at the blade's contact`): the game's own defence of a VR swing is in practice gone.
2. **With no dodge, the mod gave him nothing.** `answers none: the chances said no: he takes what
   comes` (16), `his sidestep's cooldown` (4), and the dodge's cooldown made the next swings land.
   The game's react mode after a hit does not help either: after the fake 0x99 the response fires
   (`defend: ... defends after 1 real hit(s): by the game's response to Jin's attack ending on him
   (event 0x99 ...) (response 1); react set yes, 0 reaction(s) in his list`), and **his list stays
   empty in all 84 such lines of bouts 380 to 399** [live]. Why is open (section 6).
3. **The answer was lost on the next swing number.** The swing counter splits a VR swing into its
   wind-up and its cut (bout 93), and the arbiter tells only the first (`kAnnounceGapMs` 400). Of
   the contacts that had an answer near, **34 of 85 came on the swing after the told one**, and found
   `his answer at its start: none`: 11 guards, 6 soft parries and 7 dodges planned and then not
   used. E.g. bout 397 15:01:07.697 `react: swing 171 ... answers soft parry: chased ...`, then
   15:01:08.036 `react: swing 172 ...: HURT (the blade got past his guard); his answer at its start:
   none`; 15:01:08.144 swing 174 `soft parry`, 15:01:09.141 swing 175 `HURT ... none`.
4. **Not told at all.** 40 of the 125 contacts had no answer near: the swing was never told to
   him. Part of it is GuardStagger's own rule for shield bearers (guard_stagger.txt `reads 0.7`,
   `hold 2500`): `does not read swing N: he has guarded long enough` 83 times, `he misses this one`
   15, `his guard is knocked down` 12. That is the owner's earlier "shields are not unbreakable"
   design; it is left as it is (its words tune it).

### 3.3 "An archer does an invisible guard"

1. **Archers got the soft parry.** `ParryShare` gave archers 0.5, and **the chase rule gave them a
   parry at chance 1 after one dodge**: 18 of 33 Eaglemaster answers were `soft parry`, 15 of them
   `chased: 1 dodge(s) in 5 s and ... he parries out of it`. 4 became PARRIED: the blade stops with
   sparks and recoil on a man who has no parry clip (section 1.2); bout 395 14:50:48.237, 14:50:51.740,
   14:50:56.696; bout 399 15:47:32.043. [frame `bout395_98s_archer_parry_invisible.jpg`]
2. **Every soft parry started at the contact.** `SoftParry` played his Reversed when the blade
   was already on him: even the DualSword's real parry put the sparks on a man whose swords were
   still down (bout 399 15:46:53.323, frame `bout399_175s_dualsword_parry_at_contact.jpg`: sparks at
   175.0 s, the whirl after).
3. **The dodge's "safe" 700 ms made the blade pass through bodies.** Bout 399 15:47:23.192 `react:
   swing 99 at 2F7AE0B6000: DODGED (in his dodge: the blade misses him)`, then 15:47:23.342 `blade in
   body: the katana: a press on 2F7AE0B6000's chest (he came to the blade) ... no blow`. [frame
   `bout399_204s_archer_dodged_blade_in_body.jpg`: the archer leans in his sidestep with the katana
   through his chest, no hurt, then draws his bow at point blank.] 18 DODGED outcomes in the 7 bouts.

## 4. The fix: EnemyAI's React part follows the game's rhythm (src/game/EnemyAIReact.h)

**The principle:** the game decides what it can see (his guard window: his own guard pose); for the
rest the mod maps the game's rhythm from his class's own data, shows every guard or parry of its
own before the blade comes, and never answers with a defence his class has no clip for.

1. **His style** (`StyleOf`): sword, two swords, spear, shield (by the class name), bow, bombs,
   heavy (by the game's role flags), none (animals, villagers). `CanOf(style)`: what an alerted man
   of that style does with a swing he defends (shares of guard, soft parry, sidestep): sword
   0.55/0.30/0.15, two swords 0.30/0.35/0.35, spear 0.45/0.25/0.30, shield 1/0/0, bow and bombs
   0/0/1 (a step back), heavy nothing (BrutePress). [guess, tunable: the real mix is in the react
   set rows]
2. **The answer at the swing's start** (`Plan`), in order: dead, bound, his guard broken
   (GuardStagger: he is open), attacking (not counting a reaction the mod started), in a pair, from
   behind: none. **His guard window open: the game's
   guard** (source "the game's"). A heavy or no style: none. **Out of reach** (Jin more than `reach`
   300 cm away): none. He guarded the last swing within 800 ms: his guard again. **The chase**
   (swords and spears only): his parry. **Alerted** (the blade met him within `alert` 4 s: the
   game's react mode) he defends with chance `defend` 0.8 (bow and bombs `archer` 0.4), choosing by
   his style's shares; a sidestep only `dodge_gap` 3 s after his last one, and only if
   enemy_dodge.txt is on (its chance scales the sidestep's share). **Not alerted** (the game's
   melee classes have no standing reaction): the first blow lands, unless the soft parry's own
   chance (0.15 + 0.15 an identical swing in a row, swords and spears) or an elite's 0.3 or a boss's
   0.5 says otherwise.
3. **Shown at once** (`EnemyAIReactGame.cpp AtSwing`): a guard of the mod's starts his own Blocked
   (9) reaction, a soft parry his own Reversed (10), **at the swing's start**, 0.1 to 0.2 s before
   the blade, and that foe is not told the swing (no game guard beside it). When it does not start,
   his answer is none, unless his Blocked from the last swing still plays (within 900 ms): then that
   guard, still up where the player sees it, is this swing's guard too. GuardStagger's light Blocked at the contact is not started again over it;
   SoftParry does not start the Reversed again. **A soft parry only where his class has a parry clip
   of its own**: once per class the game's own lookup (`+0xB4ED70`, EnemyReactionGame `ReactionId`)
   gives his Reversed (10) and Blocked (9); a Reversed that is his Blocked or the shared recoil
   `3085C082E91FC119` is no parry (`OwnParry`): his guard instead, or none (`react: class N (Name):
   his Reversed (10) is ..., his Blocked (9) ...: a parry of his own | NO parry of his own`).
4. **The outcome at the contact** (`Decide`): a guard or a parry of the mod's counts only if it was
   shown; the answer **carries to the next swing number or two within 800 ms** when the told swing
   met nobody (`PlanApplies`, spent by its first contact); `safe` is 0: a blade that reaches him in
   his dodge hurts him and ends the dodge. The game's own window rules, the shield's board, the cut
   through for a firm swing, and the guard stagger's refinement are unchanged.
5. **Logs with the source**: `react: swing N at E (melee, DualSword, normal, two swords): answers
   soft parry (the mod's): alerted (the blade on him 1200 ms ago), he defends (chance 0.80): his soft
   parry (a two swords man: guard 0.30, parry 0.35, sidestep 0.33); his Reversed reaction (10)
   STARTED now, before the blade (180 cm from Jin, a thrust)`, or `answers guard (the game's): his
   guard window is open ...`, or `answers none (nobody's): out of reach (380 cm, reach 300) ...`,
   or `... did NOT start (the reaction: line says why): he takes what comes instead`. The outcome
   line says `his answer at its start: soft parry (the mod's)`. Every 10 s: `react: the last 10 s:
   ... guard G (g of them the game's own), dodge D, soft parry P (c chased), none N (r out of reach,
   u not shown)`.

Words (`enemy_react.txt`, live): `reach 300` (0: no gate), `alert 4000`, `defend 0.8`, `archer 0.4`,
`dodge_gap 3000`, `first 0`, `safe 0`, and the old `parry`, `repeat`, `most`, `chase`, `dodge_cm`,
`front`, `off`.

## 5. What to see in the headset

- A swordsman, two swords, a spear man: the first swing on a fresh one lands; the next ones within
  4 s are mostly defended, and you **see the guard or the parry start as you swing**, not after the
  sparks.
- A shield man: guards (his own pose or the mod's Blocked); a firm swing (power x1, two hands)
  cuts through; GuardStagger still breaks his guard.
- An archer up close: **no guard, no parry, ever**; after a hit he may step back (0.4); otherwise
  he takes it. No blade passing through him.
- Nobody dodges a swing made from 3 m or more away; no two dodges of one man within 3 s.

## 6. Open, guessed

- The shares in `CanOf` and `defend`/`archer` are guesses: the game's react set rows hold the real
  mix. A live read of the rows (`+0xA81770`'s set, its row indices into data `+0x80`, each row's
  ability key and `+0x58`) would give the real guard/parry/evade mix and durations per class.
- Why the react mode leaves his list empty after the fake 0x99 (84 of 84 lines, bouts 380 to 399) is not known: the rows
  may be expiring at once (`+0x58` zero for a fake attack's target?), the chosen set may be empty
  for this target, or the node may refill the list only in state 6 updates. Not needed by the fix
  (the mod keeps its own "alerted").
- Whether his Blocked (9) clip started 0.1 to 0.2 s before the blade reads as a guard raised in
  time for every class: [guess], the frames of the next bout tell.
- Whether the mod's Blocked or Reversed action sets his move state (`+0x500`): the plan treats a
  reaction the mod started in the last 900 ms as his own move, not an attack.
- The 40 contacts that were never told (section 3.2 item 4): only the guard stagger's part is
  explained.
