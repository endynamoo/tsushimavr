# Enemy AI: how the game runs its enemies, what the mod changes, and one class for it

2026-12-18, beta day. The owner: "I noticed kunai do not auto target animals and maybe archers,
since we excluded them from the attack slots there has been some wierd behavior but their AI is
correct, perhaps now is the time to include them again and take a deeper look at how the EnemyAI
works and make a class for it."

Sources: our own static RE of build v1053.9.1110.1020 (docs/RE-NOTES.md "Archers with melee",
"Archers in the melee slots", "Attackers at once"; docs/AI-PACING-FINDINGS.md;
captures/LEGENDS-ENEMIES-RESEARCH-2026-12-07.md section 2) and the logs of bouts 370 to 378. No
outside code. [static] = read from the exe, [live] = seen in a log, [guess] = not checked.

## 1. How the game runs a fight (as far as we know)

- **The director** (one per group that fights Jin: `+0x38` target, `+0x430`/`+0x438` members of
  0x90, `[m+0x10]` the member's role, `[m+8]` his instruction holder). It runs one **wave** at a
  time; the script (`SET_MELEE_ATTACK_WAVE`, `SET_ARROW_ATTACK_WAVE`) or the game itself sets the
  next one. [static]
- **Roles** (set when a wave starts): 0 a melee attacker of this wave, 2 waiting (circling, not on
  the list), 3 the arrow wave's shooter, 4 the special ranged wave's shooter (a grenadier). [static]
- **Instructions** (the wave tells each member every update, `SetInstruction +0xA84280`, holder
  `+0x50`): 0 none, 1 hold back, 2 close in, 3 attack now; the brain sets 4 when the attack
  starts, 5 as a shot ends, 6 other. [static]
- **The melee wave** (vtable `+0x12A75C0`): its list gets role 0, everyone else role 2. Every
  update it lets at most `[wave+0x708]` attack at once (the game: 1) and `[wave+0x70C]` close in
  (3). It ends 4 s after its start with no attack, 10 s after the first, 5 s after the last, at
  its most attacks, or by the mercy rule. [static]
- **The melee chooser** `+0xAE8FB0` picks the next melee group by a budget and a rule that
  depends on the wave now running (byte table `+0xAE9568`). Its candidates are only members of
  a melee kind (`+0xAEC300`, archetype flag 0x20 CombatRoleMelee): **archers are never melee
  candidates** in the game itself. [static]
- **The arrow wave** (vtable `+0x12A78D0`, shooting role 3) and the special ranged wave
  (`+0x12A7990`, role 4) share one update `+0xCCE540`: shooters are told 3 when `+0xAF4050`
  allows them; **every other member gets instruction 0** (`+0xCCE8F9`). [static]
- **The archers' own loop**: an archer shoots only while he holds the shooting role of a ranged
  wave. In a melee wave he is role 2 and keeps his distance. That loop is the game's, unchanged.
- **Archetypes** (`person+0x3E84`) and their flags (table `+0x1821E80`), with the game's own bit
  names (`+0x17CA880`): 0x1 Human, 0x2 Animal, 0x4/0x8/0x10 body melee/ranged/heavy, 0x20/0x40/0x80
  combat role melee/ranged/grenadier, 0x100 reluctant melee, 0x8000 TribeOni, 0x20000
  TribeJapanese (villagers), 0x400000 OniElite, 0x800000 Hero, 0x1000000 Duelist. [static]
- **Animals** are characters too: `CStep` (dogs, wolves, boars, deer) or `CHorse` (horses, and
  bears: bout 231), told apart by archetype. Hostile: dog, wolf, bear, boar
  (AnimalKind.h `IsHostile`). The player's horse: a CHorse with `+0x41B0` IS_HERO_HORSE, or the
  one Jin rides (`jin+0xAE8`). [static]
- **Who is in a fight**: the mod's census (DebugTools.cpp `Build`) only knows the directors it saw
  start a wave, Jin's ring of incoming attacks, his attack target and pair partner. The world list
  (AllFoes.h: hooks on add/take-from-world) knows every character. [static, live]

## 2. Every place the mod changes or reads enemy AI

| File | What | Why | Switch |
|---|---|---|---|
| MoreAttackers.h/.cpp | melee budget, archer counts, one-archer rule, crowds (Gather top-up), most attacks x, at once, waits /often | more enemies attack | more_attackers.txt numbers 1, 2, 5-8 |
| MoreAttackers (`together`) | a script melee wave becomes an arrow wave with the same melee list: archers shoot while the melee attack | archers in the fight | number 3; now also the word `archers join\|apart` |
| MoreAttackers (`free`) | arrow wave's rule byte = melee rule; the script's arrow waves get melee attackers (`Fill`) | ranged waves starved the melee (bouts 11-19, 90-124) | number 4 |
| MoreAttackers (`ArcherSlot`) | arrow wave slot +0x60: archers one after another | bout 90 volleys | number 9 |
| MoreAttackers (`OnRangedMember`, +0xCCE87B) | role-0 members of a ranged wave get 3/2 instead of 0 | bout 124 lulls | number 10 |
| BrutePress.h/Game | one heavy enemy always attacks, also in ranged waves | bout 370 brutes rolled/stood | `press` words |
| Rescue.h/RescueGame | a melee wave of rescuers while Jin kills | owner 12-10 | `rescue` words |
| EnemyDodge / EnemySidestep | sidesteps against VR swings (movement kind 7), shares by kind | evades never played | enemy_dodge.txt |
| EnemyDefend / EnemyDefendGame | response picker on real hits (react mode, guard) | enemies defend | enemy_defend.txt |
| EnemyGuard.h, RealHit | what stops the blade: shield or weapon; guard break | VR blocks | enemy_guards.txt, guard_break.txt |
| EnemyReaction | the game's Blocked / Kill reactions | block animation, Kage-Kubi | enemy_block_anim.txt, kage_kill_anim.txt |
| FakeAttack | VR swing enters each foe's incoming ring | enemies react to VR swings | fake_attack.txt, fake_guard.txt, fake_events.txt |
| HitsToKill.h | damage floor by kind (normal, brute, Oni, elite, boss) | strikes to kill | damage.txt |
| EliteBoss.h | elite/boss rank | charge punch, logs | none |
| OniGroups, LegendsEnemies | Oni spawns, archetype swaps | Oni faction | oni.txt, legends_enemies.txt |
| AllFoes.h + DebugTools | who is a foe (people only: animals, villagers, Hero, allies out) | standoff, Mushin, kunai, arrows, arts, ... (about 25 readers) | none (always) |
| EnemyScan, WaveTrace, census | read only | research | enemy_scan.txt, wave_trace.txt, enemy_census.txt |

Each of these classifies enemies on its own: `allfoes::Judge`, `brutepress::KindOf`
(heavy/shield/light), `hitstokill::KindOf`, `eliteboss::RankOf`, `animal::IsHostile`, the census's
"archers" (role 3), LegendsEnemies' flag masks. They agree today, by luck more than by design.

## 3. The archers and the attack slots

- 2026-12-02 (RE-NOTES "Archers in the melee slots"): `together` put archers in every script
  melee wave (a mixed wave). The melee list of a mixed wave never attacked (bouts 79, 81: the
  arrow wave's update gives them instruction 0), so 2026-12-03 `together` went off by default:
  **archers were taken out of the melee waves**. Since then an archer shoots only in the
  script's or the game's own arrow waves.
- 2026-12-03 (bout 124): `OnRangedMember` fixed instruction 0 for role-0 members of ranged waves.
  `together` was never turned back on after that fix.
- Evidence of the weird behaviour now (census rows of archer kinds, alive):

| bout | waiting (role 2) | shooting (role 3) |
|---|---|---|
| 376 | 147 | 14 |
| 378 | 739 | 157 |
| 370 | 371 | 209 (+42 role 7) |

  Archers idle beside Jin: bout 376 12:40:16.844 to 12:40:20.908 `EE4000 Eaglemaster ... role 2
  order 0` at 2 to 5.5 m; bout 378 13:31:22.184 to 13:31:25.222 `576000 Eaglemaster` 2.5 to 5.5 m,
  role 2. The census line said `archers 0` at bout 378 13:33:26.883 with six Eaglemasters listed
  (it counted role 3, not the kind).
- A second lead: "melee in ranged waves" is often unreadable: bout 378 13:25:37.637 `told to
  attack 0, to close in 0, left as told 0, not readable 348`, 13:26:07.649 (101), 13:26:47.688
  (54); bout 376 12:40:15.574 (142). In the script's arrow waves it works (bout 378 13:33:15.972
  `melee 56C000 told to attack during a arrow wave`). The windows with only "not readable" are the
  game's own arrow waves (archer turns with no "before this arrow wave" line). Why the read fails
  is not known; the log now names which read failed (section 6).

**Decision:** archers join again: the word `archers join` in more_attackers.txt turns `together`
on (each script melee wave also has the archers the game chooses shoot, one after another), with
`free`, `ranged` and the brute press kept, so the melee keep attacking. `archers apart` is
today's behaviour. Untested in the headset.

## 4. Why kunai do not take animals (and archers)

1. **Animals:** the kunai, the arrows and Onibi pick from `debugtools::AllFoesNear`, which keeps
   only people: `allfoes::Judge` returns `Animal` for archetype flag 0x2, and `IsPerson` passes
   only CStep/CStepSwap, so a bear (CHorse) is not even read. Bout 375: a Boar near Jin
   (12:24:44.903 `defend: class 9 (Boar)`), then two volleys at 12:24:51.140 and 12:24:53.589:
   `target none: straight along the throw (0 hostile within 28 m ...)`.
2. **Archers:** no filter leaves them out. Two rules do: the kunai's range (25 m) and its pick,
   the **nearest** enemy in a 90 degree cone. Archers stand back. Bout 378 13:33:30.892 to
   13:33:40.640: four kunai bent 64 to 86 degrees off the throw (347 to 448 cm of bend) into a
   SpikeShieldman and a Halberdman 14 to 21 m away, while the Eaglemasters were 22 to 35 m away
   (census 13:33:26.883 to 13:33:30.933). Arrows (8 degree cone, the one looked at, 40 m) do
   not have this problem; their only gap is animals.

**Fix:** a target list with animals (EnemyAI `ThrownTier`: hostile animals like people, passive
wildlife only when nobody else is in the cone, never a horse, an ox, Jin's own horse, a villager or
an ally), aimed at a height for their kind, and the kunai's pick by aim (`AimScore`: degrees off
the throw plus a degree a metre) instead of the nearest. Words in torso_gadgets.txt:
`kunai_pick aim|nearest` (nearest = before), `kunai_animals yes|no`; vr_bow.txt
`arrow_aim_animals yes|no`. An archer beyond `kunai_range` (25 m) is still not taken: the word
raises it (`kunai_range 35`).

## 5. The EnemyAI class (src/game/EnemyAI.h, pure; tests/enemy_ai_selftest.cpp)

One place that answers "who is this, what is the game having him do, and what may the mod do
with him". Modules ask it instead of reading flags and roles themselves.

- `Who Classify(archetype, vtableClass)`: `Kind` (Melee, Archer, Grenadier, Brute,
  Beast (hostile animal), Wildlife, Stock (horse, ox), Villager, Hero, Unknown), `oni`, `rank`
  (EliteBoss.h), by the game's flag names above.
- `Slot SlotOf(role)`: MeleeAttacker (0), Waiting (2), Shooting (3, 4), None (not in a director).
- `Doing DoingOf(instruction)`: None, HoldBack, CloseIn, Told, Attacking, Recovering, Other.
- `Tier ThrownTier(who, alive, ownMount)`: may a thrown or shot thing take him (people come
  already judged hostile by AllFoes.h, so allies never reach it).
- `float AimHeightCm(who, archetype)`: his chest above his feet (people 130; dog, wolf, boar,
  bear, deer: their own [guess, by eye]).
- `Picked PickThrown(...)` (EnemyAITargets.h): the kunai's pick: by tier, untaken first, by aim
  or nearest (`nearest` gives exactly the old KunaiArc PickTarget / MultiHold PickUntaken picks,
  the selftest checks it).
- `IsArcher`, `IsAnimal`, `KindName`, `SlotName`, `DoingName`, `TierName` for the logs.

Game side (src/game/EnemyAIGame.h/.cpp): `enemyai::TargetsNear(...)` = AllFoesNear's people
(already judged hostile) plus `debugtools::BeastsNear` (the world list's animals and horses),
each classified once.

Moved onto it today: the kunai's and the arrows' target pick (CameraProbe.cpp), and the census's
classification (DebugFormat.h: each row names the kind, the count line counts archers by kind).

**The React part (2026-12-18, `src/game/EnemyAIReact.h`, `EnemyAIReactGame.cpp`;
tests/enemy_react_selftest.cpp; docs/ENEMY-REACTIONS.md):** "what may he do now" against a VR
swing. Its per-enemy memory (`Book`: his sidesteps, the hits he took, his last guard and parry, the
swings in a row by shape, his answer for the swing, the swing's kept outcome) is the one place the
reaction deciders read and write. Moved onto it:
- **EnemyDodge's roll** (item 3 below, in part): with `enemy_react.txt` the dodge is the React
  part's answer (`Plan`: his kind, his guard, the chase), and `enemydodge::OnSwing(..., decided)`
  only checks that he can (alive, not attacking, not reacting, Jin in front); its chance and shares
  are read through `enemydodge::ChanceFor`. Its own roll stays for `enemy_react.txt off`.
- **The guard verdict** (RealHit.cpp Meet; EnemyGuard.h `DecideAi` stays the geometry's say): the
  swing's outcome is `react::Decide` (dodged, parried, guarded by the blade or by his pose, cut
  through, hurt), kept for the swing; GuardStagger's grade refines it (`Refine`: staggered, broken).
- **EnemyReaction** plays the outcome's animation (Blocked 9 by GuardStagger, the soft parry's
  Reversed 10).
- `ParryShare(style, rank)`: who parries, by his style (swords and spears; never bows, bombs,
  shields, heavies or animals) and rank.
- **Evening rework** ([ENEMY-AI-TRACE.md](ENEMY-AI-TRACE.md)): `Style`/`StyleOf`/`CanOf` (what each
  class can show), the game's rhythm (the first blow lands, then the react mode: `alert`, `defend`),
  `reach`, `dodge_gap`, the answer's source (the game's guard or the mod's), the mod's guard and
  parry shown at the swing's start, and `PlanApplies` (an answer carries to the swing's cut).

**Next, in this order** (each one small, each with its selftest moved):
1. `allfoes::Judge` asks `Classify` for Animal/Villager/Hero (the same answers; one rule).
2. `brutepress::KindOf` and `hitstokill::KindOf` from `Classify` (heavy = Brute, Oni, rank).
3. EnemyDodge's shares by kind (still BrutePress.h's), and `MayDodge(who, slot, doing)`: no sidestep
   while Told/Attacking (the React part's `Plan` already refuses while he attacks or reacts).
4. EnemyDefend/EnemyGuard: `MayGuard(who, doing)` (animals never guard).
5. MoreAttackers' census of a wave (`ReadWaveBefore`, `RangedState`) through `SlotOf`/`DoingOf`.
6. A game-side `State StateOf(person)` (role, instruction, life, pair, alarm) read once per
   frame for everyone, so the modules stop reading the game separately (the biggest win, and the
   riskiest: last).
7. Onibi (OnibiGame.cpp) onto `TargetsNear` once `SpellHit` on an animal is checked.

## 6. What the logs show now

- At the start: `kunai: the target pick is the enemy nearest the throw's line (kunai_pick aim; ...),
  animals taken ...` and `bow: arrow aim takes animals (arrow_aim_animals; ...)`.
- Each throw: `kunai: thrown ... target the enemy nearest the throw's line (kunai_pick aim) (N hostile
  within 28 m, A of them animals, L animals or horses left out; ...) <id> (archer, Eaglemaster) at
  X m, Y deg off the throw ...`.
- Each arrow: `bow: arrow aim: ARROW ... TAKES <id> (beast, Wolf) at ... (an animal's height over his
  feet); N hostile within 43 m (A of them animals) ...`.
- `attackers: archers join (more_attackers.txt "archers join"): each script melee wave ...` at the
  start, then each mixed wave `attackers: archers join: wave N: K archer(s) shoot while M attack`.
- Before each wave, when any read failed: `attackers: melee in ranged waves: not readable since
  the last wave: D no director at the wave's +0x28, M its members not sensible, F a fault ...`.
- The census row: `576000 Eaglemaster [archer] hp ...`; the count: `archers 2 shooting of 6`.
