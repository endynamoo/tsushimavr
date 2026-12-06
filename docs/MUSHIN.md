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
   pops up (NativeDraw's thumb push, the koiguchi), both controllers give a deep pulse, and the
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
   a light buzz and no focus. Resolve is Jin `+0x43A4` (found statically on 2026-12-06, below;
   not seen in the game yet), used when the game's code matched at the start. In a standoff, and
   while `infinite_resolve.txt` keeps Resolve full, it is free; `resolve 0` makes it free too.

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

- **The wind burst** at the start (`wind <0..1>`, 1; 0 for none). **A placeholder:** a long,
  strong pulse in both hands (250 to 700 ms), no camera effect, and `Mushin: effect: WIND BURST
  ...`. The game's wind is a weather setting (reflected fields `WIND_SPEED`, `GUST_AMPLITUDE`,
  `GUST_TRAVEL_SPEED`, ..., `WindHintGust`, `REGISTER_WIND_HINT_PARAMETERS`, the guiding wind
  `u_action_guidingwind`); its live object and field offsets are not found. Next step: a probe
  for the weather object (pointer to the `WindSpeed` field's float), then push it up for a
  second.
- **Lightning** on the enemy of every `lightning every`-th dash strike (3), with chance
  `lightning <0..1>` (0.33). The count runs over the whole game start (Mushin's single strike
  counts too). **A placeholder:** a sharp double pulse and `Mushin: effect: LIGHTNING on X
  (dash strike N, ...)`; a miss logs `lightning rolled r, not under c`. The game has a storm's
  `LightningStrikeChance` (a weather field) and `Thunder`, but no way to call a strike on a
  place is found. Next step: find the weather's lightning spawn (the code that reads
  `LightningStrikeChance`) and its position argument.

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
| `resolve at <hex>` (Jin's offset of Resolve) | `43A4` (the game's, when its code matched) | 1 to FFFF |
| `resolve int` (Resolve is an int32 there) | a float | |
| `resolve probe` (log what a heal changes) | off | |
| `reach <m>` (the dash) | 8 | 1 to 20 |
| `nodash` (the strike is the player's own hit at that damage) | the dash | |
| `tag <hex>` (one more tag on the strike's hit) | none | |
| `jin <x>` (the share of the slowdown Jin escapes) | 1 (his real speed) | 0 to 1 |
| `wind <x>` (the burst at the start, 0: none) | 1 | 0 to 1 |
| `lightning <x>` (the chance on a dash strike) | 0.33 | 0 to 1 |
| `lightning every <n>` (which dash strikes may) | 3 | 1 to 20 |

## Resolve: found statically (2026-12-06), not seen in the game yet

The game calls it the "ultimate": a float on Jin at `+0x43A4`, in Resolve units, his most 3 plus
the float `+0x4644` (docs/RE-NOTES.md "Jin's Resolve", with every address). It was past the
probe's old 0x4000 bytes, which is why the probe could not find it; the probe now compares
0x4800. Mushin reads and spends it there by default, when the game's code matched at the start
(the log's `resolve: Jin's Resolve is +0x43A4 ... its setter hooked`); `resolve at <hex>` still
overrides it. **Confidence: high, static only.**

- **Mushin's spend is written straight to Jin** (the mod's thread): the game's HUD and the save's
  copy follow at the game's next change of Resolve. Next: spend through the game's adjust
  (`+0x8E28E0`) on the game's thread, so that both follow at once.
- **To confirm it in the game:** with `infinite_resolve.txt` off, heal (D-pad down): the log
  says `resolve: Jin's Resolve 3.00 -> 2.00 of 3.00 (reason ...)`. With `resolve probe` in
  `mushin.txt` the probe should list `Jin +0x43A4 fell: float 3.000 -> 2.000` as well.
- **While `infinite_resolve.txt` is on, Mushin is free** (the log: `costs free
  (infinite_resolve.txt)`).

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
