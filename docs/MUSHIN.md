# Mushin (無心): Jin's first ability

2026-12-04, branch `feat/mushin` (from `feat/alpha-next`). Nothing here has run in the game yet:
everything is **UNTESTED IN GAME**, built and checked offline (`mushin_selftest`, 96 checks).

**The name.** Mushin, "no-mind": the samurai's calm, clear focus in combat, the mind that does
not stop on anything, so that time seems to slow. It is proposed to the owner; the name is one
constant (`mushin::kName` in `src/game/Mushin.h`), so a rename is one line for the log (the file
`mushin.txt`, the launcher's label and the controls row say it too).

## The owner's design (2026-12-04, after bout 151)

> "Make it easier: you can cut through the enemy's guard. This is a buff for Jin; right now
> Jin's pretty nerfed. We'll make it harder later."
>
> "This is the first ability. Name it from the lore, something a samurai would do, signifying
> focus and slowed-down time. Whenever your hand is at your scabbard and you push the hilt up
> with the left stick, you get a few seconds of focus."
>
> "Matter of fact, make it the dash strike that we use. And make it always hit. Make it strong."
>
> "The Mushin dash strike should do the game's dismemberment." "Mushin in normal combat costs
> the game's Resolve, so it can't be used with no Resolve. In a standoff it's free."

## How it plays

1. **The kick.** The left grip on the scabbard, the sword in it, and L3 or a firm push up of the
   left stick (over 0.7, after it was under 0.3: walking already pushed is no kick). The hilt
   pops up (NativeDraw's thumb push, the koiguchi; only the hilt: the game is asked to draw when
   the right hand pulls, since bout 208), both controllers give a deep pulse, and the
   world slows to `slow` (0.3) for `time` (3) real seconds. The player's hands and view stay real
   time.
2. **Draw and cut.** Drawing the katana in the focus is the point. The first draw-cut (the drawn
   blade in the right hand, the wrist over 300 cm/s, as the standoff's draw-cut) is the **Mushin
   strike**: the nearest living enemy within `reach` (8 m) and 45 degrees of the head's heading
   is the target. X goes to the game aimed at him (his `+0x530` attack target), Jin is handed to
   the game's move (`GameMove.h Kind::Mushin`, the finisher's hand-over), and the two are pulled
   together (`CombatPace.h Pull`, up to 6 m/s): **the dash**. If the blade touches an enemy first
   (or nobody was in front for the dash), that hit is the strike instead, on him.
3. **It always lands.** His health is lowered just before X so that X's own hit does `damage`
   (6) times the weapon's (a kill for a basic enemy: a katana's 25 times 6 is 150). If X does
   not land, the mod's own hit is made (from the blade's ray, or for the dash a ray from Jin's
   chest to his), even when Jin's move had started (then once that move is over, 0 to 400 ms
   later). It goes through his guard (never stamped Blocked).
4. **The focus's other hits** also cut through guards and do `damage` times.
5. **The end.** Time comes back at the end of `time`, 1.5 s after the strike went to the game
   (the strike's slow motion outlasts `time`), on sheathing (after a draw in the focus), a
   cutscene, a menu, Jin's death, a standoff starting (its kick owns the focus there), or
   `mushin.txt` removed; never later than 12 s. A light tick on the right controller.
6. **The cooldown.** `cooldown` (8 s) after the end: a kick before that gets a light buzz and the
   log line `Mushin: the kick refused: still cooling down`.
7. **Resolve.** Outside a standoff it spends `resolve` (1) of the game's Resolve; with too little,
   a light buzz and no focus. **Resolve is not found yet** (below): until `resolve at <hex>` is
   set in `mushin.txt`, Mushin is free and the cooldown alone paces it. In a standoff it is free.

## Every enemy near, and the ghost standoff (after bout 156, UNTESTED IN GAME)

- **The dash's target is every enemy near, aware of Jin or not.** In bout 156 (17:15:47) each
  draw-cut said `no enemy within 8.0 m in front (0 living of 0 in the roster)` with two archers
  and a brute in front: the census only knows those who fight Jin. The draw-cut now takes its
  target from `debugtools::AllFoesNear` (src/debug/AllFoes.h, docs/STANDOFF-STATUS.md "Every
  enemy near"): every living hostile person the game has in its world within 20 m, from its own
  add and take functions, the census's first. Those over 2.5 m above or below Jin (a tower's
  archer) are not dashed to. The log: `Mushin: DRAW-CUT at N cm/s: the dash strike on X, D m away
  (N near, K for a dash: A aware, U unaware; W in the world; ...)`.
- **The ghost standoff** (StandoffGhost.h) is Mushin's twin for when the game refuses a
  standoff (archers, alerted groups): its kick is the same focus (the standoff's slot, free of
  Resolve), and its draw-cut and each hard swing after it dash-strike the nearest, then the
  next, enemy (the standoff's dash chain, up to 5). While it runs Mushin's kick waits
  (`standoff::GhostOn`).
- **One stab, one body** (src/game/SecondTarget.h). "I stabbed somebody really easily twice and
  it killed 2 people both times": a stab went on through the first enemy into the one behind
  him by the blade's reach (90 cm past the tip), at 6 times in the focus. A bug, not the
  intended cleave: after the first person in a swing, a thrust hits nobody else, and a cut only
  with the drawn blade itself. The focus's cleave with the real blade stays.

## One ability with the standoff's kick

The standoff's kick (StandoffKick.h) and Mushin are the same ability:

- **One kick.** `Mushin.h KickEdge` is the L3-or-push-up edge for both; `standoff::Kick` uses it.
- **One clock slot, one owner.** The game's clock (`+0x149EDF0`) has 28 time-scale slots; the
  game's scale (`+0x149EE00`) is the least of those under 1 (times those over 1). The focus slot
  is picked once from 3, 1, 5 (free: exactly 1, no callback), never the cutscene skip's (5, 3,
  1). `clockslot::WantFocus(owner, scale)` takes both wants; `Mushin.h Arbitrate` gives the slot
  to the standoff while it wants slow time, else to Mushin. Set on the game's thread through the
  byte-checked `SetTimeScaleSlot` (`+0x56F440`), as before (docs/CUTSCENE-SKIP.md).
- **The standoff keeps its own numbers:** its 6 s draw-cut window (`cut wait`) and its scale
  (`slow` in standoffs.txt, 0.2). A Mushin running when a standoff starts ends (`a standoff`).
- **The game's own slow motion is still seen.** BlockHit's counter window (SlowMotion.h) read
  the game's scale; the focus would have looked like the game's slow motion and hidden a perfect
  parry or dodge. It now sees only a scale clearly under the focus's (`Mushin.h GameOwnScale`):
  a perfect parry's 0.1 under Mushin's 0.3 still opens the counter. (Under the standoff's 0.2 it
  is 0.1 too, so it is seen; a `slow` of 0.1 or less would hide it.)

## What scales with the game's clock (checked)

- VR tracking, the view, the hands, NativeDraw, the sword's physics, the swing speeds and the
  room scale all use real time (QueryPerformanceCounter or GetTickCount64): they stay real time.
- The game's moves (`GameMove.h`) are timed in real ms. In the focus the game's X lands about 3
  times later than its 0.25 s, so the Mushin kind waits 2 s, and has no early "nothing started"
  check. **No finisher, counter or execution starts in the focus**: the first hit in it is the
  Mushin strike, and any later hit in it is the player's own (at `damage` times), as those
  moves' real-ms times would cut them short in slowed time. After the focus they are as before.
- **Combat pace** (`combat_pace.txt`, CombatPace.h) stretches Jin's slow combat walk by real
  time, up to 3 times: in a fight in the focus the stick walk is partly brought back toward the
  pace, outside a fight it slows with the world. Since bout 165 Jin keeps his real speed in
  Mushin (below, "Jin at real speed"), so the pace sees real-speed steps there.
- The arrows (ArrowDeflect) read the game's scale for their own flight: they slow with the world.

## Jin at real speed (bout 165, UNTESTED IN GAME)

> "When Mushin starts, Jin is slowed down too. He should run at regular speed." The owner chose
> "do the inverse": Jin's own time sped up by 1/scale while the world is slowed.

**What controls Jin's speed** [static, build v1053.9.1110.1020; confidence: high that the
mechanism exists and is the game's own per-character time; medium-high that it covers his walk
and run as well as his animations, until the headset says so]:

- **The game's clock** (`+0x149EDF0`, docs/CUTSCENE-SKIP.md) steps five time channels each frame
  (`+0x56EE80`): the real frame time times each scale, `+0x08` (scale `+0x10`, slots up to 0x1A,
  the game's), `+0x18` (`+0x20`, slots up to 9), `+0x28` (`+0x30`, slot 0 only: real time),
  `+0x38` (`+0x40`) and `+0x48` (`+0x50`). The focus slot (3, 1 or 5) is in every channel but
  real time, so it slows everything, Jin too.
- **The time step of a character's animation** (`+0x9B9BE0`, used at `+0x9BBB48` and
  `+0x9C029A`) picks its channel by a byte (`[obj+0x660]+0xF4`: 1 the `+0x18` channel, 2 real
  time, else the game's) or a flag (`[obj+0x668]+0x2D9` bit 0x10: real time), and is then
  **multiplied by the character's own time dilation**.
- **The time dilation** is a list at `+0x34ED968`. An entry: `{entity, start (the real-time
  clock, 1/1440 s), id, factor, ramp in, hold, ramp out (s)}`; its factor ramps 1 -> factor ->
  1 over real seconds (`+0x9A9160`). `+0x9A8FC0` adds a global one (the perfect parry's 0.1, read
  into clock slot 0x16), **`+0x9A9080(list, entity, params)` adds one to one character** (his
  chain `[entity+0x2F8]+0x6F8`, next `+0x20`, id `+0xC`) and returns its id, **`+0x9A9580(list,
  id)`** takes one away (nothing for an unknown id), `+0x9A9320` clears all (a load).
  `+0x9A92B0` multiplies a character's chain; its five callers are his animation step
  (`+0x9BBAC4`, `+0x9C02B1`) and three velocity paths (`+0x9E8453`, `+0x9E8BD3`, `+0x9EED61`).
- **The game uses it itself:** every hit's hit-stop (`+0x85AD89`, `+0x85ADA5`) puts `{0.2, 1/30,
  1/30, 1/15}` on both fighters (the hit's `+0x48` attacker, Jin when he hits, and `+0x30`), and
  a script native (`+0x98C4E0`) exposes it. Jin's pointer (`+0x34DBC30`) is that same entity.
- **The perfect parry** (`+0x6AFDE0`) slows the world through a global dilation into slot 0x16,
  which is **not** in the `+0x18` channel (slots up to 9): whatever runs on that channel keeps
  its speed in a parry's slow motion. That may be why Jin feels quicker then. It adds nothing on
  the hero himself. Mushin's slot (up to 5) is in that channel, so the parry's trick does not
  help here; the per-character dilation does.

**What the mod does:** on the game's thread, right after the focus slot is set
(`cutsceneskip::NoteImage`), `mushin::JinTime` puts one dilation on Jin of `1 / scale` (x10 at
the default `slow` 0.1, at most x20), for Mushin's focus only (not the standoff's: its paired
moves are the game's). Each entry holds 2 s and is renewed every second (taken away and added
again in the same frame), so if the mod ever stops calling, the game drops it by itself within
2 s. At the end it is taken away by its id in the same frame as the slot goes back to 1. Before
taking it away the mod checks that the id is still in **this** Jin's chain: after a load (the
game clears the list) or with another Jin, it is only forgotten, never touched. The three
functions' first bytes and the hit-stop's reference to the list are checked first
(`Mushin: the game's time dilation per character found ...`); on a mismatch Jin is simply
slowed with the world. Every call is SEH-guarded. `jin <0..1>` in `mushin.txt` is the share of
the slowdown he escapes (1, the default: his real speed; 0.5: halfway; 0: off).

**What follows from it:** the stick walk and run, his attacks, the game's Mushin dash strike
(X) and his dodges play at his normal speed; the enemies, arrows and the world stay slowed.
Combat pace (CombatPace.h) judges his steps in real time, so it now acts as outside the focus.
A perfect parry inside the focus still slows him with the world (the clock takes the least
slot, 0.1). Not known [guess]: whether the cloth and hair of his body, and the game's physics
of his sword in a hit, follow the dilation; whether a game's paired move (a finisher) desyncs
with him at x10 and his foe at x0.1 (the Mushin strike is one: watch it).

Log: `Mushin: Jin at real speed: his own time x10.00 against the world's x0.10 (the game's time
dilation N on Jin ...)`, `Mushin: Jin's time back to x1 (the game's dilation N taken away)`,
`Mushin: Jin's time dilation N is gone (a load|the game cleared it): forgotten`.

## The effects (UNTESTED IN GAME)

One hook each: the start (`Mushin.cpp Drive`, `out.started`), the end (the time restored, above)
and each dash strike as it lands (`mushin::NoteDashStrike`: Mushin's strike in `RealHit.cpp
MushinStrike`, and each chain strike in `ChainDashHit`).

- **The wind burst** at the start (`wind <0..1>`, 1; 0 for none): a long, strong pulse in both
  hands (250 to 700 ms) and **a gust of the game's own wind** along Jin's gaze (below, "The
  wind"; `mushin_wind.txt`). `wind` scales the gust too.
- **Lightning** on the enemy of every `lightning every`-th dash strike (3), with chance
  `lightning <0..1>` (0.33). The count runs over the whole game start (Mushin's single strike
  counts too). **A placeholder:** a sharp double pulse and `Mushin: effect: LIGHTNING on X
  (dash strike N, ...)`; a miss logs `lightning rolled r, not under c`. The game has a storm's
  `LightningStrikeChance` (a weather field) and `Thunder`, but no way to call a strike on a
  place is found. Next step: find the weather's lightning spawn (the code that reads
  `LightningStrikeChance`) and its position argument.

## The wind (`mushin_wind.txt`, UNTESTED IN GAME)

The owner (2026-12-06): "For Mushin, we should create an effect that blows wind out your mouth
and all the wind around you starts blowing the trees once you engage it."

**What it does.** As the focus begins, the world's wind turns to blow along Jin's level gaze (the
head's heading, else the eye pose's) and grows: its speed `speed` times (4) and at least `least`
(6; the exe's default speed is 1), its gusts `gust` times (2). It rises over `rise` (0.5 s), is
held for `hold` (4 s) and eases back to the game's own wind over `ease` (3 s), smoothly at each
edge, the way turned along the shorter arc. The game's wind is one direction for the whole world,
so the gust blows from Jin along his gaze, not outward in every direction. Its length and its z
are the game's; it is never made calmer than the game's. `wind` in `mushin.txt` scales it (0:
none). Logged as `Mushin: effect: WIND from Jin along his gaze (N deg) ...`, `Mushin: wind: the
game's wind (x, y, z), speed s, gusts g: pushed toward N deg`, `Mushin: wind: full: ...` and
`Mushin: wind: back to the game's own after N s`.

**How (static, build 1110.1020; confidence high on the values, medium on the look).** The
world's wind is three of the environment's 353 blended values (SteadyRender.h): `+0x61B5A0`
blends them and copies the set to its owner `+0x33A85B0` at `+0x110`, so the set is
`+0x33A86C0`, 0x20 bytes each in the order of the name table `+0x181E2D0`:

| # | Name | Type, the exe's default | Read by |
|---|---|---|---|
| 108 | `WIND_DIRECTION` (`+0x33A9440`) | Vector, (0, 0, 0) | `+0x65A5C0` (the world's wind state `+0x14AD970` +0x210, the previous at +0x290), `+0x5678B0` (the vegetation's wind constants, normalised), the guiding wind's sound `+0x968FA0` |
| 109 | `WIND_SPEED` (`+0x33A9460`) | Float, 1 | `+0x65A5C0` (+0x200), then the materials (`+0x56D320`) |
| 111 | `GUST_AMPLITUDE` (`+0x33A94A0`) | Float, 1 | `+0x56D320`, from the set |

Proof of the layout: `+0x65A5C0` reads indices 108 to 116, 136 (`WIND_Z_VELOCITY`) and 184 to
187 (the high-frequency gusts), and multiplies 187 (`GUST_MAP_ROTATION_HIGH_FREQ`, "degrees") by
pi/180; the defaults (`+0x181F9F0`, 24 bytes each) are 1 for the speed and the amplitude. The
blend copies the whole set each time, so the mod writes the three right after the copy (the
steady hook, `CameraProbe.cpp OnSteadyBlend`, already in for `steady_render.txt`) and reads the
game's values fresh each time: nothing is restored, and without a gust nothing is written. Each
entry's number and type are checked first (`steady::EntryIs`: 108 a Vector, 109 and 111
Floats), and values that are not finite or out of range are left alone. Without the steady hook
(other bytes) the gust is only the pulse. **Not known:** how strong the trees look at x4, and
whether the gust map (its travel scales with the speed) jumps as the speed rises; tune `speed`,
`least`, `gust` and `rise` in the headset.

**The guiding wind** (the touchpad swipe) is the game's "hero destination" (`+0x180F530`,
filled by `REGISTER_HERO_DESTINATION_PARAMETERS` `+0x659990` → `+0x966B00`; its update
`+0x968460` turns its own wind vector `+0x180F530`+0x3B10 toward the target from Jin at
`+0x34DBC30` and drives its sounds and its leaves). Nothing outside `+0x968460` reads that
vector, so the mod does not use it; the world's wind above is what the vegetation reads.

**The breath (off until an effect is named).** `+0x5B5C70` is the game's one-shot particle
spawn: `TriggerAt(owner, const Tag* const* tag, uint64 effect, const float4* worldPos)` (the
callers in water.cpp and bullet.cpp do it so; it calls `+0x5B4600` Spawn with no entity and
joint -1, and stops a looping effect at once). The effect is a 64-bit ID looked up in the
loaded library (`[+0x20B6818]`). The mod calls it once a gust on the game's thread (the blend
hook), SEH-guarded, its first 16 bytes checked, with Jin as the owner, a static tag (refcount
0, never freed) and the mouth: the eye pose's position, `mouth` 12 cm along the gaze and 9 cm
lower. **Which ID is a breath, the guiding wind's leaves or the Ghost stance's smoke is not
known**, so no breath is played until `breath <hex>` names one (`Mushin: wind: no breath ...`
once). Next step, a live probe: list the library's IDs (`[[lib+0x28]+0x50]`, 16 bytes each,
count at `+0x58`) while swiping the guiding wind, in the cold north and in the Ghost stance,
then try each with `breath`.

| Word in `mushin_wind.txt` | Default | Range |
|---|---|---|
| `off` | on (also without the file) | |
| `speed <x>` (the game's speed times this at the peak) | 4 | 1 to 20 |
| `least <x>` (the peak's least speed) | 6 | 0 to 100 |
| `gust <x>` (the gusts' amplitude times this) | 2 | 1 to 10 |
| `rise <s>`, `hold <s>`, `ease <s>` | 0.5, 4, 3 | 0 to 30 |
| `breath <hex>` (the effect's 64-bit ID) | none | |
| `mouth <forward> <down>` (cm from the eyes) | 12 9 | 0 to 50 |

## Cutting through guards (`no_guard_cut.txt`)

What the mod's guard model does with a real hit (RealHit.cpp `Meet`), and what changed:

- **Before:** a hit that an enemy's drawn weapon or shield stopped (EnemyGuard.h, the rays),
  or that met his guard window from in front (`fake_guard.txt`'s paired deflect, or
  `guard_window_block.txt`), made no damage: sparks, recoil and a block (and with
  `guard_break.txt` it wore his block points).
- **Now, on by default:** such a hit is made as damage, as if nothing were in the way. The
  paired deflect is not started for it, and its request is never stamped Blocked (kind 9, which
  the game's script cancels: `pair_react.txt`, `react_solo.txt`). The log says
  `guard: swing N at X: a thing of type T would stop it, but it cuts through his guard (guard
  cut)`. `no_guard_cut.txt` brings the old guard back. **In Mushin always**, whatever the file.
- **Confidence: high** that the mod's own block is gone: the mod's hit goes through the game's
  own damage request (`+0x84BA70` ... `+0x85AA40`), which the game does not block by itself
  (RE-NOTES "Broken guards": an enemy's block is played by his side, not by a hit; the mod's
  guard is its own decision before the request). **Medium** that it looks
  right: the enemy may still raise his guard (his own AI, `fake_attack.txt`'s reactions) and
  take the damage behind it. If the game ever refuses such a hit, the next step is the guard
  break on every hit (`guard_break.txt`'s WearGuard with the whole block points).

## Settings: `mushin.txt`

On in the launcher's tested settings (Combat: "Mushin: hand on the scabbard, push the hilt up
with the left stick: a few seconds of focus, the world slowed"); read again while playing. Words
on any line:

| Word | Default | Range |
|---|---|---|
| `slow <x>` | 0.3 | 0.05 to 1 |
| `time <s>` | 3 | 0.5 to 10 |
| `cooldown <s>` | 8 | 0 to 120 |
| `damage <x>` (times the weapon's) | 6 | 1 to 100 |
| `resolve <n>` (spent outside standoffs) | 1 | 0 to 10 |
| `resolve at <hex>` (Jin's offset of Resolve) | not known: free | 1 to FFFF |
| `resolve int` (Resolve is an int32 there) | a float | |
| `resolve probe` (log what a heal changes) | off | |
| `reach <m>` (the dash) | 8 | 1 to 20 |
| `nodash` (the strike is the player's own hit at that damage) | the dash | |
| `tag <hex>` (one more tag on the strike's hit) | none | |
| `jin <x>` (the share of the slowdown Jin escapes) | 1 (his real speed) | 0 to 1 |
| `wind <x>` (the burst at the start, 0: none) | 1 | 0 to 1 |
| `lightning <x>` (the chance on a dash strike) | 0.33 | 0 to 1 |
| `lightning every <n>` (which dash strikes may) | 3 | 1 to 20 |

## Resolve: not found (TODO, a probe bout)

Nothing in RE-NOTES, the census or the torso gadgets work has Jin's Resolve
(docs/TORSO-GADGETS.md: "it spends Resolve, which is not found yet"). Jin's health is `+0x1974`
(most `+0x1970`), his block points `+0x197C`/`+0x1980`; Resolve is not next to them in any
record so far. **To find it:** put `resolve probe` in `mushin.txt`, have some Resolve, and heal
(D-pad down, or the gourd). 1.5 s after each D-pad down the log lists every float of Jin's first
0x4000 bytes that fell by 0.5 to 3.5 (or 50 to 300) and every int32 that fell by 1 to 3:
`Mushin: resolve probe: Jin +0x.... fell: float a -> b, int c -> d (try "resolve at ..." in
mushin.txt)`. Heal twice: the offset in both is Resolve. Then `resolve at <hex>` (and `resolve
int` if it is an int) makes Mushin cost it. **Confidence: none yet** (Resolve may be in another
object than Jin's, for example a player-progress component: then the probe finds nothing, and the
next step is the heal's code path).

## Dismemberment: not found (plan)

Update 2026-12-04: the static search (docs/STANDOFF-STATUS.md, "Dismemberment") found no hit
field that asks for it: three script natives do it (`+0x6A1010`, `+0x68F3D0`, `+0x68FC80`), and
the game's trigger is a damage tag in the script data, not found. The two next routes are there.
The older plan follows.

The game has a `CDismemberFragment` class (docs/BLADE-TREES.md, the breakable kinds) and its own
dismembering kills (late-game techniques and some finishers), but how a hit asks for it is not
known: none of the hit-reaction flags (RE-NOTES "Guard breaks": Flinch ... DebuffBleed) is one.
What is built is the experiment: `tag <hex>` in `mushin.txt` adds one tag to the strike's hit
(`+0x8594A0`, as `hit_tag.txt` does for every hit). **To find it:** with `hit_log.txt` and
`melee_tags.txt` on, kill enemies with the game's own moves until one is dismembered (a heavy
finisher, or the Ghost stance once unlocked), and compare that hit's flags and tags with the
other kills; then try its tag with `tag`. Until then the strike is a strong kill, not a
dismemberment.

## The log

`Mushin: mushin.txt: ON ...`, `Mushin: BEGINS by L3|the left stick pushed up: the world x0.30 for
3.0 s ...`, `focus: the game's clock slot 3 1.00 -> 0.30 for Mushin ...`, `Mushin: DRAW-CUT at N
cm/s: the dash strike on X, D m away`, `Mushin: STRIKE (the draw-cut's dash) on X: the game's
dash strike ..., 150.0 damage ...: a kill; his health lowered to ...`, `finisher: the game's
Mushin dash strike landed N ms after X` (or `... handed back, the player's hit is made`, or `...
it always lands: the player's hit in N ms`), `Mushin: ENDS (why) after N s: time restored`,
`Mushin: the kick refused: (still cooling down|not enough Resolve)`, `guard: ... cuts through his
guard (guard cut|Mushin)`, `damage: Mushin's focus: N (was M)`, `real hit: swing N at X not
taken: it already hit 1 this swing, and a stab stays in the first body (...)`.

## Future work

- **Resolve** (above), then the cost tuned with the owner.
- **Dismemberment** (above).
- Harder later (the owner): the guard cut off outside Mushin, or only for heavy swings.
- A clip for the controls page: `mushin.gif` (docs/CONTROL-CLIPS.md).
