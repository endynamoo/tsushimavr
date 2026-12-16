# Kage-Kubi (影首, "Shadow Head"): the tanto's blink and cut

> **Status (2026-12-10):** 🟡 built and on (`kage_kubi.txt`), not confirmed in the headset (README).
> 2026-12-16: gated to unaware targets or its own smoke ("The proper conditions").

2026-12-06, branch `feat/kage-kubi` (from `main` 9e66912); reworked after bout 213 on
`fix/kage-kubi-2` (from `test/rolling-3`): the cut is now the tanto's own stab, never a game
move (below, "Bout 213 and the rework"). The rework is **UNTESTED IN GAME**, built and checked
offline (`kage_kubi_selftest`, 140 checks).

## The proper conditions (2026-12-16, `fix/kage-kubi-gate`)

The owner, 2026-12-14: "Kage-Kubi can be done whenever. It should be gated to its proper
conditions." **UNTESTED IN THE HEADSET.**

Why it went whenever: the target was any living enemy in front within `range`, **aware of Jin or
not**, the cooldown has been 0 since 2026-12-11 (Ki the only limiter), and Ki fills from kills and
parries, so in the middle of an open fight every tap blinked. The logs on the game folder
(2026-12-15) hold no BEGINS line, only refusals with no target, so the states it fired in come
from the code.

Kage-Kubi is a shadow kill: the tanto's assassination with a blink, whose smoke "starts an
assassination chain" (the owner's design). The game's own rule for an assassination is its
stealth check (`+0x8E8E90`, below "The aware enemies in the smoke"): the target unaware of Jin,
or Jin vanished in smoke. So the target must now be (`KageKubi.h Eligible`):

- **unaware of Jin**: no list of the mod has him in a fight with Jin (the census's people, or
  `debugtools::InFight`: the tanto's assassination's own rule, Tanto.h), **or**
- **in Kage-Kubi's own live smoke** (`InSmoke`, `smoke time` and `smoke radius`): blinded, so the
  chain still goes (blink, cut, smoke, blink again at the aware ones in it);
- the practice yard's dummies always count (its lesson "Kage-Kubi a dummy").

The pick takes the nearest **eligible** enemy in front; an aware one nearer is passed over (`aware
of Jin, not in the smoke` in the tap's list). With enemies in front but every one aware and out of
the smoke the refusal is `every enemy in front is aware of Jin (in a fight), none in the smoke`:
with the tanto in the hand a weak tick and the banner "Kage-Kubi: they see you" (`ki: Kage-Kubi
REFUSED: the enemies in front are aware ...`), no crouch; with the tanto at the hip the tap is the
crouch's (`r3: crouch (the tanto at the hip; Kage-Kubi: every enemy ...)`). Also **busy** now
covers the tanto's own assassination and impale (Jin's body is the game's then).
`aware 1` in `kage_kubi.txt` takes the aware ones too (the gate before).

## Bout 213 and the rework (2026-12-06)

The owner, after two Kage-Kubi in bout 213 (02:47:36 and 02:47:53): "Really janky", "Getting
tanto smacked into holster". The log, both times:

1. BEGINS, BLINK, then the PAIR with X aimed at him: as built.
2. At once `tanto: back on its own joint 594` and `tanto: one of the game's moves has Jin's
   body: the tanto is its`: **the game's X took the tanto back to its sheath** (the smack), as
   any game move does (docs/TANTO.md).
3. `finisher: the game's Kage-Kubi cut: it did not land (Jin's action changed 15 ms after X)`,
   1.6 s after X: Jin's X swung (unarmed, the katana sheathed) and never landed.
4. `Kage-Kubi: over (... life state 0 ...: not killed)`. **He did die**: the late hit was made
   (`Mushin: the strike's hit on ... made late (14.0 into 12.50 health)`) in the same image, and
   the census had him `hp 0/138 ... life 3` 0.1 s later (DualSword 06A000 the same at 02:47:55.9).
   The judgement came an image before the game's script took the hit.
5. So no smoke and no head rows (both wait for "killed").
6. `1.0 Resolve spent (6.0 -> 5.0)` with `infinite_resolve.txt` on.

**The rework:**

- **No X or Y by default.** The cut is `pair stab`: no game move, so Jin's body and the tanto
  stay the player's. On arrival (a tick in the right hand) the player's own tanto stab on him is
  the cut (his health fell), or after 0.4 s the mod's own: **a killing hit through RealHit's hit
  path** (MakeHit, a ray from Jin's chest to his, through his guard, for more than his health),
  so his death reaction is the game's own hit-death, as for every real hit.
- **His death is waited for, and made sure of.** After the cut the run waits up to 1.5 s for him
  to be dead (life state 3, or no health; downed and suffering counts). Still alive 0.3 s after
  the cut: the killing hit again, up to three times (`KageKubi.h Run::Death`). Only then the
  head rows, the smoke and the chain.
- **Resolve**: nothing is spent while `infinite_resolve.txt` keeps it full (as Mushin does:
  `free (infinite_resolve.txt)`).
- **The game's tanto assassination on him** is `pair assassinate` (an experiment):
  StartMove(Kind::Assassination), the tanto's own button aimed at him, as TantoLook does. On an
  aware enemy the game most likely refuses it: its stealth check (`+0x8E8E90`) takes an aware
  enemy only while Jin has status 18 Vanish. **Vanish cannot be set yet** (static, confidence
  high on the layout): a person's statuses are a list at `+0x1DE0` (0x28-byte entries, the kind
  at `+4`, its end on the game clock at `+0xC`, -14400 for none; count `+0x1DE8`), read by
  `+0x690C40`/`+0x690C60`; adding one needs the game's own adder, not found, and writing into
  that list by hand could overrun it. If he lives after it, the Death step kills him. The game's
  move takes the tanto as it plays (its own assassination uses it).
- `pair finisher` and `pair heavy` are the first build's X and Y, kept only to compare.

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
   assassination, a Kage-Kubi, the tanto's assassination or impale), the cooldown, not enough
   Resolve (only when Resolve can be read), no enemy, and (2026-12-16) every enemy in front aware
   of Jin and out of the smoke ("The proper conditions" above).
3. **The target.** The nearest living hostile person within `range` (8 m) and 45 degrees of the
   head's heading, on the flat (not a tower's archer): Mushin's pick (`mushin::PickDashTarget`)
   over every enemy near, aware or not (`debugtools::AllFoesNear`, the census and the world's
   list, AllFoes.h).
4. **The cost.** `cost` (1) Resolve, spent through Mushin's Resolve reader (Jin `+0x43A4` on
   `test/rolling-3`, or `mushin.txt`'s `resolve at`); free while `infinite_resolve.txt` keeps it
   full, or while Resolve cannot be read.
5. **The black-out and the blink.** The headset goes black in 60 ms (the comfort vignette's pass:
   the same full-view fade as `snap_fade` and the cutscene fade, `xr::VignetteShape`), stays
   black `fade` (0.35 s), and comes back over 0.18 s. Meanwhile Jin is **pulled to him at the
   dash's speed** (`roommove::SetDash`, the standoff chain's and Mushin's mover: about 0.35 s for
   8 m, `StandoffDash.h DashPull`), stopping 1.1 m from him. The pull ends on arrival (1.6 m) or
   after 0.7 s; within 3 m the cut goes on, farther (a wall between) it is given up.
6. **The cut: the tanto's stab** (`pair stab`, the default since bout 213). No game move: the
   tanto stays in the hand. A tick in the right hand on arrival; the player's own stab on him in
   0.4 s is the cut, else the mod's killing hit then (RealHit's hit path, through his guard: the
   game's own hit-death). Then his death is waited for and made sure of (the killing hit again
   every 0.3 s, up to three times, given up at 1.5 s). `pair assassinate` tries the game's tanto
   assassination on him instead; `pair finisher`/`pair heavy` the first build's X/Y (see "Bout
   213 and the rework"). See "The animation" below for what the game has, and the head.
7. **The smoke.** Once he is dead, **the game's own smoke bomb** is made on him and goes off at
   once (below; `smoke at start|both` also where Jin leaves), and the **assassination chain**
   opens.
8. **Haptics, sound, log.** A strong pulse in both hands at the start, a tick in the right hand
   as Jin arrives and the cut goes, the hit pulse of the kill; the perfect parry's slowed sound
   (`gamesound::PlayFocusStart`) from the click to the end. Every step is logged (below).

## The smoke and the assassination chain

The owner (2026-12-06): "should also drop smoke on the decapitated enemy so it can start an
assassination chain."

- **The game's own smoke bomb, made where it goes off** (2026-12-06, `src/game/SmokeAtPoint.h`,
  RE-NOTES "The smoke bomb made at a point"). The throw below failed in the headset ("the game did
  NOT take the smoke bomb in 400 ms (its tool 0)"), so the bomb is now made at the place with the
  game's own ammo spawn (`+0xBABA70`, ammo 19, an upright matrix 10 cm above his feet: no throw,
  no quick-fire choice, no RB, nothing for the player to see but the smoke) and fused by the
  game's own PRIME (`+0xBB0460`, 0 s: `smoke fuse`), so its per-frame call sets it off at once and
  the smoke is the game's own (the prefab the bomb carries, at the bomb). It is made on the game's
  thread (RealHit's camera update, where the run ends). Found at the start by its bytes, else its
  signature (`smoke at a point: ... found` or `NOT found` in the log); not found, or `smoke way
  throw`, it is thrown the old way below. It need not be learned.
- **Where** (`smoke at`): `target` (the default) on the dead enemy, the chain's smoke; `start`
  where Jin leaves as the blink begins (he vanishes in it, the chain opens there); `both` (two
  smoke bombs, the chain moves to the target's). The default is the target: the start's cloud
  rises behind the player during the black-out and is seen only by turning round, while the
  target's wraps the player and the body as the view comes back, and blinds the next enemies.
- **The old throw, thrown the game's way** (`smoke way throw`, or the spawn not found;
  docs/TORSO-GADGETS.md, RE-NOTES "The ghost tools" and "Where a bomb sets off"): Kage-Kubi asks the game's quick-fire tool for the smoke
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
- **The cost of the made bomb.** `smoke cost 0` (the default): free, since Kage-Kubi already costs
  Resolve and the smoke is part of the ability; the log still says Jin's count. `smoke cost 1`:
  one of Jin's (written to his count, so the HUD's counter may lag until its next change), and
  with none left there is no smoke and no chain.
- **The cost of the old throw.** `smoke cost 0` (the default): the throw's spend is not written (the inventory's
  count setter `+0x52C970`, the hook `infinite_arrows.txt` uses, byte-checked), and with none left
  the mod gives one first, which the throw spends. `smoke cost 1`: it is one of Jin's, and with
  none left there is no smoke. Either way he must have learned the smoke bomb.
- **The chain** (`KageKubi.h CooldownMs`, `InSmoke`): from the made bomb (or RB), for `smoke time` (10 s), within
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

## The tap, the hip and the smoke assassinations (2026-12-10, `feat/kage-kubi-flow`)

The owner, 2026-12-10: "I hear the haptic feedback, but I was in range of plenty of enemies and I
didn't teleport and assassinate any of them ... it should teleport, assassinate the first person
it targets, and then when it drops a smoke bomb, that's when you would do VR assassinations."

The log of that bout: `Kage-Kubi: kage_kubi.txt not there (off until it has its animation): off`,
`equipment: ... the tanto at the hip`, and the tap's only line `crouch: R3 tap toggles crouch ON`
(the haptic he felt). Two causes: the switch was not shipped (so Kage-Kubi was off), and the tap
was Kage-Kubi's only with the tanto already drawn. **UNTESTED IN THE HEADSET.**

- **Shipped on.** `kage_kubi.txt` (empty) is now in `core/ShippedDefaults.h`, written once into a
  folder that has not had it.
- **One arbitration for R3** (`src/game/R3Tap.h`, `r3_tap_selftest`), as `ThumbPress.h` is for
  L3. In order: Chi-Homura's grip; the crouch at once when Kage-Kubi is off or the tanto is
  neither in the right hand nor at the hip; otherwise the pose job runs Kage-Kubi's checks and
  looks for its target, and gives the tap back to the crouch when it can never go now (dead,
  downed, a cutscene, a menu, the horse, a standoff or Mushin) or there is no enemy in front
  within `range`. With a target it is Kage-Kubi's: refused with a light buzz (no crouch) while
  it cools down, a game move has Jin, or Resolve is short; otherwise the blink. Every tap logs one
  `r3:` line: `r3: crouch (Kage-Kubi is off (kage_kubi.txt))`, `r3: crouch (no target within
  8.0 m in front: ...)`, `r3: the tap goes to Kage-Kubi (target <addr> 6.2 m, the tanto drawn
  from the hip: close the right grip to hold it)`.
- **From the hip** (`autodraw`, on): the tanto in its sheath on the belt counts; during the blink
  (up to 2 s) it is snatched into the right hand as soon as the right grip is down (the pinch's
  snatch: no slide), never into a hand holding the katana or a gadget. The grip open, it stays in
  its sheath and the cut is the mod's killing hit as before (`Kage-Kubi: the tanto SNATCHED ...`
  or nothing).
- **Smoke assassinations** (`KageKubi.h JudgeSmoke`, RealHit's hit path): while the smoke lives
  (`smoke time`, `smoke radius`), an enemy whose feet are in it is blinded: his guard does not
  stop the blade, and the player's own stab (a thrust, or a short hard cut) of the tanto, or the
  katana (`smoke katana 1`), at his neck from any side (within `smoke neck` cm) or into his back
  from behind (within `smoke cone` degrees of its middle, 80 to 175 cm up) kills him at once: the
  mod's killing hit through his guard, never a game move (Jin's body and the blade stay the
  player's). One after the other while the smoke lives (`Kage-Kubi: smoke: ASSASSINATION 2 of
  this smoke ...`); near misses in the smoke say why. The next Kage-Kubi from the smoke still
  waits only `chain`. The game's own "blinded" status on enemies (KnockDown.h names it) is not
  read yet: the smoke's place and time stand for it.

| Word | Default | Range |
|---|---|---|
| `autodraw 0` / `autodraw 1` (the tanto at the hip counts) | 1 | |
| `smoke kill neck` / `back` / `both` / `off` | both | |
| `smoke katana 0` / `smoke katana 1` (the katana assassinates in the smoke too) | 1 | |
| `smoke neck <cm>` (how near his neck) | 30 | 5 to 60 |
| `smoke cone <deg>` (how far round from the middle of his back) | 80 | 10 to 180 |

## The instant blink and the slowdown (2026-12-10, after the first headset look)

The owner: "The blink should be instant. When I click R3 right now there's a delay." and "when you
do this R3 click, you should get 3 seconds of time slowdown so that you can aim your hit and hit
it. And that way it drops smoke in slow motion." **UNTESTED IN THE HEADSET.**

- **Where the delay was:** the tap is decided by the pose job (one image after the pad), which
  only stored the target for RealHit's camera update to start the pull (another image); then the
  dash's own pull (22 m/s, about 0.35 s for 8 m) inside a 0.06 + 0.35 + 0.18 s black-out. The tap
  itself still comes on the click's release (StickShift.h: a hold is the recenter).
- **Now:** the pose job starts the mover's pull on the image that decides the tap
  (`roommove::SetDash(target, blink speed, 0.012 s)`), at the blink's own speed (`blink speed`,
  80 m/s: 8 m in about 0.1 s, OwnDash.h DashPull's new speed arguments), inside a 0.04 + 0.15 +
  0.15 s black-out. The tanto's snatch from the hip is asked on the same image, so it is never
  before the blink.
- **The slowdown:** from the same image the world goes to `slow` (x0.1) for `slow_time` (3 s),
  then eases back over 0.5 s, through the focus slot on Mushin's side (`clockslot::WantKage`, the
  least of Mushin's and Kage-Kubi's wants), so Jin keeps his real speed (Mushin's jin layer and
  dilation). The blink, the stab and the smoke happen in it; the player's stab window is the rest
  of the slowdown (at least 0.4 s) before the mod's killing hit. No game moves while it slows (as
  in Mushin's focus). Never with Mushin on (Kage-Kubi's gate refuses), ended at once by a
  cutscene, a menu, Jin's death, Mushin or a challenge. No extra Resolve.

| Word | Default | Range |
|---|---|---|
| `blink speed <m/s>` | 80 | 20 to 200 |
| `slow <x>` (the world's scale; 1: none) | 0.1 | 0.05 to 1 |
| `slow_time <s>` (0: none) | 3 | 0 to 10 |

## Settings: `kage_kubi.txt`

A development switch (LauncherCore.h `DevSwitches`, removed by `tools/uninstall.ps1`): **off
without the file** (the owner, 2026-12-06: off until it has its animation); the file, even empty,
turns it on. Words on any line; a number out of range keeps the default.

| Word | Default | Range |
|---|---|---|
| `off` (or `on`) | on while the file is there; off without it | |
| `range <m>` (the target's distance) | 8 | 2 to 15 |
| `aware 0` / `aware 1` (1: enemies aware of Jin may be the target outside the smoke too) | 0 | |
| `cooldown <s>` | 0 (none, 2026-12-11) | 0 to 120 |
| `cost <n>` (Resolve, when it can be read) | 1 | 0 to 10 |
| `fade <s>` (the black-out's hold, 0: none) | 0.15 | 0 to 1.5 |
| `pair stab` / `pair assassinate` / `pair finisher` / `pair heavy` (the cut) | stab | |
| `smoke 0` / `smoke 1` (drop the smoke on him) | 1 | |
| `smoke cost 0` / `smoke cost 1` (one of Jin's) | 0 | |
| `smoke at target` / `smoke at start` / `smoke at both` (where it goes) | target | |
| `smoke way spawn` / `smoke way throw` (made there, or the old throw) | spawn | |
| `smoke fuse <s>` (the made bomb goes off after) | 0 | 0 to 3 |
| `smoke time <s>` (the chain's smoke lives) | 10 | 0 to 60 |
| `smoke radius <m>` (who is in it) | 4 | 1 to 15 |
| `chain <s>` (the next Kage-Kubi from the smoke) | 1.5 | 0 to 120 |
| `head key <hex>` (the fragment row cut off at the kill) | none: the rows only logged | |
| `head row <n>` (his n-th row: an experiment) / `head off` | off | 0 to 31 |

**Why it was on by default** (until the owner turned it off, 2026-12-06). It only acts on an explicit tap with the tanto drawn, every game write is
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
- **The made bomb not found** (other bytes): `smoke at a point: ... NOT found`, and the old throw.
  **Its call faults**: caught, never called again this session, and the old throw.
  **The game makes nothing**: `the game made nothing for ammo 19`, and the old throw.
  **It does not go off**: the log says `NOT STARTED` or `STUCK` (below); no smoke, the chain open.
- **Smoke bomb not learned** (the old throw only): `the game did NOT take the smoke bomb`, no
  smoke, no chain.
- **Never stuck**: a watchdog ends a run after 6.7 s; the pair never holds Jin longer than 4 s
  (and GameMove's own 3 s safety net).

## The log

`Kage-Kubi: kage_kubi.txt ...` (the settings), `input: the right stick click's tap is
Kage-Kubi's (the tanto in the hand): no R3`, `Kage-Kubi: the click refused: <why>` (with the
cooldown left, the Resolve, or the enemies counted), `Kage-Kubi: BEGINS on X, d m away in front
...: <cost>; the black-out ...`, `Kage-Kubi: BLINK to X, d m`, `pull: Jin dashes to X`,
`Kage-Kubi: ARRIVED at X d m away, N ms after the click: the tanto stays in the hand; a stab on
him in 400 ms is the cut, else the mod's`, `Kage-Kubi: the killing hit on X (no stab in time|the
player's stab landed|he still lives after the cut): A into H health through his guard`,
`Kage-Kubi: over (the cut, N ms after the click (life state 3, 0.00 health) on X: KILLED; the
smoke goes on him)`, or with a game move's pair `Kage-Kubi: the PAIR on X d m away, N ms after the click: X aimed at him (+0x530), his health ...
lowered to ...`, the finisher lines (`finisher: the game's Kage-Kubi cut landed N ms after X` or
`... handed back ...`), `Kage-Kubi: over (the cut is over N ms after the click (life state 3) on
X: KILLED; the smoke made on him)`, the made bomb's lines: `smoke at a point: ammo 19 MADE at (x,
y, z) for at the target (where he died), no throw: X, CGrenade (0x20); fused by the game's PRIME,
its trigger T, the clock C (0.00 s); started yes|not yet; its smoke prefab (+0x6C0) set|EMPTY`,
`Kage-Kubi: smoke at the target (where he died): the game's smoke bomb MADE there, no throw, fuse
0.00 s; Jin's smoke bombs N, none spent (smoke cost 0); the chain is open ...`, then `smoke at a
point: the ammo 19 made N ms ago (X): waiting|GONE (set off: the smoke should be there)|NOT
STARTED by the world|STUCK ...; started, list slot, trigger, clock` (at 0.25 s and at the end, at
most 2 s). With the old throw: `Kage-Kubi: smoke: the game's smoke bomb asked for at (x, y,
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
  the fade, the smoke's hand-offs: `MakeSmoke`, `BlinkBegan`, `Finished`).
- `src/game/SmokeAtPoint.h` (the spawn's and the fuse's bytes, the plan's words, the verdicts;
  `tests/smoke_at_point_selftest.cpp`, which also checks the pinned exe) and
  `src/game/SmokeAtPointGame.h/.cpp` (found at the start, the guarded calls, the watch).
- `src/game/RealHit.cpp` `KageStep`, `KagePair`, `KageHead`: the blink, the game's move and the head (camera update);
  `TantoLook`: the smoke's assassinations.
- `src/xr/HeadTracking.cpp`: the click (beside `pad.rightThumb`), the black-out
  (`VignetteShape`), `DropKageSmoke` (the pad's smoke drop).
- `src/game/CameraProbe.cpp`: `kage_kubi.txt`, `kagekubi::Drive` after Mushin's,
  `KeepKageSmoke` (the count setter), the lob in `OnAmmoLaunch`, `SmokeBombCount`,
  `GiveSmokeBomb`, `SpendSmokeBomb`, `smokeatpoint::Install`.
- `src/game/GameMove.h` `Kind::KageKubi`; `src/game/MushinGame.h` `ReadJinResolve`,
  `SpendJinResolve`.

## Headset steps (the first bout)

Deploy, start the recording, start the game from `TsushimaVR.exe`. No file is needed (on by
default: since 2026-12-06 make `kage_kubi.txt`, empty, to turn it on). The made smoke bomb needs
nothing learned; only the old throw (`smoke way throw`) needs the smoke bomb learned.

1. Check the log's start: `Kage-Kubi: kage_kubi.txt there: ON ...` (without the file: `not there (off until it has its
   animation): off`).
2. **Without the tanto**, tap the right stick click: the game's R3 as before (no Kage-Kubi line).
3. Crouch, draw the tanto, stand. With no enemy near, tap the right stick click: a light buzz,
   `the click refused: no enemy in front within range`.
4. Face an enemy 3 to 8 m away (a basic swordsman first) and tap: the view goes black for about
   a third of a second, Jin is in front of him, the tanto still in the hand (no smack into the
   sheath), and a tick in the right hand: stab him at once (or wait: at 0.4 s the mod's hit
   kills him). He must fall every time. Say how the black-out felt and how the kill looked.
5. Right after: smoke should rise from the body at once, with no throw seen and no bomb in the
   air (`smoke at a point: ... GONE (set off ...)`). Say whether it looked like the game's own
   smoke bomb and whether anything looked janky (a bomb lying there, a late puff). Once with
   `smoke at start` and once with `smoke at both` in `kage_kubi.txt`: which reads better? Then, inside 10 s,
   crouch in the smoke with the tanto at a second enemy's neck: the assassination (even though
   he was fighting). Or tap again after 1.5 s at an enemy in front: a second blink.
6. Tap again at once (under 1.5 s): `still cooling down`. After the smoke is gone, the full 8 s.
7. Refusals: on the horse, in a menu, while a finisher plays: a light buzz and the reason.
8. The `Kage-Kubi: head: ... has N fragment row(s)` lines name each enemy's rows. Then put
   `head row 0` in `kage_kubi.txt` and cut one enemy of the same kind: say what fell (head, arm,
   leg). Try rows 1, 2 ... until it is the head: that key goes in `head key <hex>`.
   Once with `pair assassinate` on an aware enemy: does the game play its assassination
   (`tanto: ...`, `finisher: the game's assassination landed`), or refuse (then the mod's hit)?
9. Quit. **Send back**: every `Kage-Kubi:` and `smoke at a point:` line, the `finisher:` and `pull:` lines around them,
   the `gadgets:` lines, and the clip of each cut.

## Future work

- The head's fragment key from the first bout's `head:` lines, then `head key` on by default.
- Resolve (docs/MUSHIN.md), then the cost tuned with the owner.
- A clip for the controls page (`kage-kubi.gif`).
