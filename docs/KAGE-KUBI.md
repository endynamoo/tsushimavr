# Kage-Kubi (影首, "Shadow Head"): the tanto's blink and cut

2026-12-06, branch `feat/kage-kubi` (from `main` 9e66912). Nothing here has run in the game yet:
everything is **UNTESTED IN GAME**, built and checked offline (`kage_kubi_selftest`, 119 checks).

## The owner's design

> "A skill that you activate by holding the Tanto and clicking RS for something that blinks you
> to the closest enemy and cuts their head off with that elite enemy animation."
>
> "It should also drop smoke on the decapitated enemy so it can start an assassination chain."

## How it plays

1. **The trigger.** The tanto in Jin's right hand (drawn by hand, `tanto.txt`) and a **tap of the
   right stick click**. With the tanto in the hand the tap is Kage-Kubi's: the game never gets
   that R3 (`input: the right stick click's tap is Kage-Kubi's ...`). Without the tanto the tap
   is the game's R3 as before, and holding the click still recenters or gives the D-pad
   (StickShift.h is unchanged: the tap is taken as it is sent, on release).
2. **The checks** (`KageKubi.h Gate`, in this order; a light buzz and a log line when refused):
   the switch off, the game's code not as expected (the room mover's bytes, Jin not read), the
   tanto no longer in the hand, Jin dead, Jin downed (his life state 2, or no health), a
   cutscene, a menu, on the horse (or his mount not readable), a standoff or its dash chain or
   the ghost standoff or Mushin's focus, a game move already holding Jin (a finisher, an
   assassination, a Kage-Kubi), the cooldown, not enough Resolve (only when Resolve can be read),
   and no enemy.
3. **The target.** The nearest living hostile person within `range` (8 m) and 45 degrees of the
   head's heading, on the flat (not a tower's archer): Mushin's pick (`mushin::PickDashTarget`)
   over every enemy near, aware or not (`debugtools::AllFoesNear`, the census and the world's
   list, AllFoes.h).
4. **The cost.** `cost` (1) Resolve, spent through Mushin's Resolve reader (`mushin.txt`'s
   `resolve at`): free while Resolve is not found (docs/MUSHIN.md "Resolve: not found"; the
   infinite-resolve work had nothing on `main`). The cooldown (8 s) paces it meanwhile.
5. **The black-out and the blink.** The headset goes black in 60 ms (the comfort vignette's pass:
   the same full-view fade as `snap_fade` and the cutscene fade, `xr::VignetteShape`), stays
   black `fade` (0.35 s), and comes back over 0.18 s. Meanwhile Jin is **pulled to him at the
   dash's speed** (`roommove::SetDash`, the standoff chain's and Mushin's mover: about 0.35 s for
   8 m, `StandoffDash.h DashPull`), stopping 1.1 m from him. The pull ends on arrival (1.6 m) or
   after 0.7 s; within 3 m the cut goes on, farther (a wall between) it is given up.
6. **The cut, the game's pair.** X goes to the game **aimed at him** (`[Jin+0x9C8]+0x530`, X's
   target, StartMove, as every finisher of the mod) with **his health lowered so that the game's
   own hit kills** (half the weapon's, as the finisher path does): the game plays its killing
   pair on him, Jin's move and his death reaction together (`GameMove.h Kind::KageKubi`: lands
   by 0.8 s, "nothing started" at 0.15 s, the two pulled together, ends by Jin's action). It
   always kills: if X misses or starts nothing, the player's killing hit (a ray from Jin's chest,
   through his guard) is made, after Jin's move if it had started (Mushin's late hit).
   `pair heavy` presses Y (the heavy attack) instead of X. See "The animation" below for what
   the game plays and why this is the closest Jin-playable cut to the owner's "elite" kill.
7. **The smoke.** When the move is over and he is dead, **the game's own smoke bomb** is dropped
   on him (below), and the **assassination chain** opens.
8. **Haptics, sound, log.** A strong pulse in both hands at the start, a tick in the right hand
   as Jin arrives and the cut goes, the hit pulse of the kill; the perfect parry's slowed sound
   (`gamesound::PlayFocusStart`) from the click to the end. Every step is logged (below).

## The smoke and the assassination chain

The owner (2026-12-06): "should also drop smoke on the decapitated enemy so it can start an
assassination chain."

- **The game's own smoke bomb, thrown the game's way** (docs/TORSO-GADGETS.md, RE-NOTES "The ghost
  tools" and "Where a bomb sets off"): Kage-Kubi asks the game's quick-fire tool for the smoke
  bomb (19, the saved choice the game makes Jin's tool on its next frame), waits until
  `CHero+0x6D4` reads 19 (at most 0.4 s: else he has not learned it, and nothing is thrown), holds
  RB for 0.12 s, and puts the player's own choice back once the launch was seen (or after 1.5 s).
  It waits while the torso gadgets are throwing.
- **On him.** A bomb's smoke rises where the bomb is when it sets off. The ammo's launch hook
  (`+0xBA9C70`, byte-checked, the torso gadgets' and the bow's) turns this bomb's flight into a
  0.35 s lob onto the dead enemy's feet (`KageKubi.h Lob`, through the game's velocity setter
  `+0x591F50`, its own gravity). Without the hook (other bytes) the game drops it at Jin's feet,
  1.1 m from him.
- **What the smoke does is the game's**: its own cloud blinds the enemies in it, as a thrown smoke
  bomb does.
- **The cost.** `smoke cost 0` (the default): the throw's spend is not written (the inventory's
  count setter `+0x52C970`, the hook `infinite_arrows.txt` uses, byte-checked), and with none left
  the mod gives one first, which the throw spends. `smoke cost 1`: it is one of Jin's, and with
  none left there is no smoke. Either way he must have learned the smoke bomb.
- **The chain** (`KageKubi.h CooldownMs`, `InSmoke`): from RB, for `smoke time` (10 s), within
  `smoke radius` (4 m) of the dead enemy:
  - **the next Kage-Kubi** waits `chain` (1.5 s) instead of `cooldown`: blink, cut, smoke,
    blink again. A second Kage-Kubi from the smoke keeps the short wait while the first smoke
    lives; once it is gone the full cooldown is back. Never longer than `cooldown`.
  - **the tanto's assassination** (crouched, the tip at his neck, docs/TANTO.md) takes the
    enemies **in the smoke even when they are aware of Jin**: in the game's smoke they are
    blinded, as the game's own assassinations in smoke.

## The animation (static search, 2026-12-06, exe v1053.9.1110.1020)

**What was asked:** the game's head-cut ("that elite enemy animation"), as a move Jin can be
told to play on an enemy, paired with his death.

**What the exe has** (a static search on a scratch copy of the exe; the scripts and the ability
data are hashed game data, not in the exe):

- **No hero move named for a decapitation, and no Heavenly Strike ability the mod can name.**
  `HeavenlyStrikeKill` is entry 65 of a stats enum (table `+0x17B6120`, next to MeleeKill,
  PerfectParryKill): a statistic only (confidence high). `HeavenlyStrikeCombo` is entry 111 of
  the PC input actions (`+0x17C8050`, next to Combo, UltimateCombo, GhostStanceCombo): the
  keyboard binding of the R1+Triangle chord (high). Its unlock is one of the hero ability bits
  (`+0x8E87A0(hero, id)`, ids 0 to 0x116, no names in the exe: which id is not known) and its
  cost is in the scripts (`ULTIMATE_COST` `+0x8E6E10`). Whether its kill cuts a head is the
  scripts' choice (unknown). RB+Y on the pad might start it if the save has it (a guess).
- **The elite's beheading is the enemies'**: the hostage execution (`ENABLE_EXECUTION`, a field of
  the hostage-rescue objective, native at `+0x28D809`; `ExecutionTarget` an AI role beside
  CowerTarget; `EXECUTE_ON_FAIL`): guards executing a hostage (medium). **Jin cannot play it**
  (high): `+0x873320` plays only abilities in the gadget's own rows (`[gadget+0x28]+0x350`), Jin's
  katana does not carry an enemy weapon's rows, and the victim's half comes from the victim's own
  pair table (`+0x1720`) for his class.
- Executions of the downed (`Execute` 4, `PunishWoundedTarget` 0x800, `FinishWoundedTarget`
  0x1000 in the ability kinds `+0x82A520`) are the mod's end-suffering already; none is a paired
  decapitation (medium). Assassination tiers (`AssassinationAnimTier`, a modifier stat): nothing
  says any of them cuts a head (a guess: no).
- **The decapitation itself is in the exe**, as script natives the mod can call: **SETUP_DISMEMBERMENT**
  `+0x6A1010(person, slot 0..2, key)` (first bytes `83 FA 02 77 49 48 63 C2 4C 8D 0C C1 49 C7 81
  28`) puts one of his fragment rows (`[person+0x28]+0x398`, 16 bytes {key, data}, count `+0x3A0`)
  in his slot `person+0x4028+slot*8`; **DISMEMBER** `+0x68F3D0(person, slot, joint or -1)` (`4C 8B
  DC 41 57 48 81 EC 00 02 00 00 48 8B 05 3D`) hides that piece's bones on him and spawns the cut
  piece, flung off with -1. The name/function pairing was re-checked from the natives' thunks
  (high). Which row is the head is a hash per class: **not known yet**.

**So the cut is built as:** the closest Jin-playable kill, **the game's own finisher pair** (X
aimed at him with his health lowered so that it kills: Jin's move and his death reaction
together, the path every finisher of the mod has taken since bout 13), and at the moment it lands
(his health 0) the mod **logs his fragment rows** (`Kage-Kubi: head: X (vtable +0x...) has N
fragment row(s): 0:KEY(n) 1:KEY(n) ...`) and, when `kage_kubi.txt` names the head (`head key
<hex>`, or `head row <n>` to try a row), **cuts it off with the game's DISMEMBER**, flung, on the
camera update (the game's thread, where every hit of the mod is made), both natives byte-checked
(`the game's dismemberment natives found` / `NOT as expected: no head is ever cut`). By default
only the rows are logged: one bout of Kage-Kubi kills shows each class's rows; the key common to
every class with a head is the head (try `head row <n>` on one class to see what falls). Then
`head key <hex>` goes in the defaults. `pair heavy` (Y) is the other killing move to compare.

What can go wrong: classes with no rows (count 0: armoured, helmeted, the Oni, animals: no cut,
logged); a cut on a body already falling may look late (it is made the moment his health is 0);
the slot already used by the game's own dismemberment (all three taken: no cut, logged).

**The aware enemies in the smoke.** The game's stealth-attack check (`+0x8E8E90(hero, target,
flag)`) lets an enemy who is aware of Jin (`+0x957930` on `target+0x39B0` at 1.0 or more) be
assassinated only while Jin has status 18, **Vanish** (`+0x690C40(hero, 0x12)`, statuses 0
Staggered ... 18 Vanish, 19 Protected) and a perception test passes (high on the code). Whether
the smoke bomb gives Jin Vanish is not known: the mod's tanto now presses the assassination on
aware enemies in the smoke, and the game decides (the log says `tanto: ASSASSINATE` and then
whether the game's assassination landed).

## Settings: `kage_kubi.txt`

A development switch (LauncherCore.h `DevSwitches`, removed by `tools/uninstall.ps1`): **on with
no file**. Words on any line; a number out of range keeps the default.

| Word | Default | Range |
|---|---|---|
| `off` (or `on`) | on | |
| `range <m>` (the target's distance) | 8 | 2 to 15 |
| `cooldown <s>` | 8 | 0 to 120 |
| `cost <n>` (Resolve, when it can be read) | 1 | 0 to 10 |
| `fade <s>` (the black-out's hold, 0: none) | 0.35 | 0 to 1.5 |
| `pair finisher` / `pair heavy` (X or Y) | finisher | |
| `smoke 0` / `smoke 1` (drop the smoke on him) | 1 | |
| `smoke cost 0` / `smoke cost 1` (one of Jin's) | 0 | |
| `smoke time <s>` (the chain's smoke lives) | 10 | 0 to 60 |
| `smoke radius <m>` (who is in it) | 4 | 1 to 15 |
| `chain <s>` (the next Kage-Kubi from the smoke) | 1.5 | 0 to 120 |
| `head key <hex>` (the fragment row cut off at the kill) | none: the rows only logged | |
| `head row <n>` (his n-th row: an experiment) / `head off` | off | 0 to 31 |

**Why on by default.** It only acts on an explicit tap with the tanto drawn, every game write is
behind byte checks that fail safe (the room mover, real hits' code, the ammo launch, the count
setter), it uses only paths already on by default (Mushin's dash, the finisher's X, the torso
gadgets' smoke throw), and a watchdog ends any run after 6.7 s. `off` in `kage_kubi.txt` turns it
off.

## Fail-safe

- The click is taken only with the switch on and the tanto in the hand; refused, it buzzes.
- **No room mover** (its bytes differ): `the game's code is not as expected`, nothing happens.
- **No real hits' code** (realhit not ready): the camera update never takes the target, and it is
  given up after 0.6 s (`the camera update never took the target`).
- **No ammo launch hook**: the smoke falls at Jin's feet (beside him). **No count hook**: the
  smoke bomb is spent as the game spends it.
- **Smoke bomb not learned**: `the game did NOT take the smoke bomb`, no smoke, no chain.
- **Never stuck**: a watchdog ends a run after 6.7 s; the pair never holds Jin longer than 4 s
  (and GameMove's own 3 s safety net).

## The log

`Kage-Kubi: kage_kubi.txt ...` (the settings), `input: the right stick click's tap is
Kage-Kubi's (the tanto in the hand): no R3`, `Kage-Kubi: the click refused: <why>` (with the
cooldown left, the Resolve, or the enemies counted), `Kage-Kubi: BEGINS on X, d m away in front
...: <cost>; the black-out ...`, `Kage-Kubi: BLINK to X, d m`, `pull: Jin dashes to X`,
`Kage-Kubi: the PAIR on X d m away, N ms after the click: X aimed at him (+0x530), his health ...
lowered to ...`, the finisher lines (`finisher: the game's Kage-Kubi cut landed N ms after X` or
`... handed back ...`), `Kage-Kubi: over (the cut is over N ms after the click (life state 3) on
X: KILLED; the smoke goes on him)`, `Kage-Kubi: smoke: the game's smoke bomb asked for at (x, y,
z)`, `Kage-Kubi: smoke: Jin has N smoke bomb(s) ...`, `Kage-Kubi: smoke: the game's tool is the
smoke bomb (19): RB`, `Kage-Kubi: smoke: RB went to the game with the smoke bomb: the chain is
open for 10.0 s ...`, `Kage-Kubi: smoke: the smoke bomb launched N ms after RB, its flight turned
onto him`, `Kage-Kubi: smoke: the game sets the smoke bombs 3 -> 2: kept (smoke cost 0)`,
`Kage-Kubi: smoke: the player's quick-fire choice put back to N`, `Kage-Kubi: smoke: done (...)`.

## Code

- `src/game/KageKubi.h`: the pure rules (settings, trigger, gate and refusals, the target pick,
  the fade, the blink and pair steps, the smoke drop's steps, its count and lob, the chain),
  tested by `tests/kage_kubi_selftest.cpp`.
- `src/game/KageKubiGame.h/.cpp`: the threads' glue (the click, the pose job's checks and pick,
  the fade, the smoke's hand-offs).
- `src/game/RealHit.cpp` `KageStep`, `KagePair`, `KageHead`: the blink, the game's move and the head (camera update);
  `TantoLook`: the smoke's assassinations.
- `src/xr/HeadTracking.cpp`: the click (beside `pad.rightThumb`), the black-out
  (`VignetteShape`), `DropKageSmoke` (the pad's smoke drop).
- `src/game/CameraProbe.cpp`: `kage_kubi.txt`, `kagekubi::Drive` after Mushin's,
  `KeepKageSmoke` (the count setter), the lob in `OnAmmoLaunch`, `SmokeBombCount`,
  `GiveSmokeBomb`.
- `src/game/GameMove.h` `Kind::KageKubi`; `src/game/MushinGame.h` `ReadJinResolve`,
  `SpendJinResolve`.

## Headset steps (the first bout)

Deploy, start the recording, start the game from `TsushimaVR.exe`. No file is needed (on by
default). For the smoke, Jin must have learned the smoke bomb.

1. Check the log's start: `Kage-Kubi: kage_kubi.txt not there (on by default): ON ...`.
2. **Without the tanto**, tap the right stick click: the game's R3 as before (no Kage-Kubi line).
3. Crouch, draw the tanto, stand. With no enemy near, tap the right stick click: a light buzz,
   `the click refused: no enemy in front within range`.
4. Face an enemy 3 to 8 m away (a basic swordsman first) and tap: the view goes black for about
   a third of a second, Jin is in front of him, and the game's kill plays. Say what animation it
   was (a head cut? which?), and how the black-out felt.
5. Right after: a smoke bomb should land on the body and smoke rise there. Then, inside 10 s,
   crouch in the smoke with the tanto at a second enemy's neck: the assassination (even though
   he was fighting). Or tap again after 1.5 s at an enemy in front: a second blink.
6. Tap again at once (under 1.5 s): `still cooling down`. After the smoke is gone, the full 8 s.
7. Refusals: on the horse, in a menu, while a finisher plays: a light buzz and the reason.
8. The `Kage-Kubi: head: ... has N fragment row(s)` lines name each enemy's rows. Then put
   `head row 0` in `kage_kubi.txt` and cut one enemy of the same kind: say what fell (head, arm,
   leg). Try rows 1, 2 ... until it is the head: that key goes in `head key <hex>`.
   Once with `pair heavy` too: does Y's heavy kill look more like the owner's cut?
9. Quit. **Send back**: every `Kage-Kubi:` line, the `finisher:` and `pull:` lines around them,
   the `gadgets:` lines, and the clip of each cut.

## Future work

- The head's fragment key from the first bout's `head:` lines, then `head key` on by default.
- Resolve (docs/MUSHIN.md), then the cost tuned with the owner.
- A clip for the controls page (`kage-kubi.gif`).
