# Enemy reactions: one answer, one outcome, the soft parry (2026-12-18)

> **Evening rework (2026-12-18, [ENEMY-AI-TRACE.md](ENEMY-AI-TRACE.md)):** the owner, in the headset:
> "they just want to get hit or dodge like crazy or an archer does an invisible guard". The trace of
> the game's own reaction update (`+0xA87C00`) and each class's data replaced the coins below: the
> game's own guard when his window is open; else, within reach (300 cm), a fresh sword, spear or
> shield man takes the first blow and then defends for 4 s (the game's react mode) with what his
> class can show, **started at the swing's start** (his own Blocked or Reversed), never a guard or a
> parry he did not show; archers never guard or parry (their "Reversed" is a shared recoil clip);
> no "safe" miss in a dodge; dodges 3 s apart; an answer carries to the swing's cut (the next swing
> number). Sections 3 and 4 below describe the morning's version; the trace doc has the current one.

The owner, beta day: "Enemy hit reactions need work, I hit enemies and hear them guard but reaction
is dodge, hurt, or disconnected guard. We also need to add the ability for enemies to soft parry
you, we had it before but it needed some work, let's see how it all works with the new animation
framework." Then: "Dodge needs to move the enemy further away from the player right now I can chase
and chain attacks down on enemies and they roll dodge but get caught, they should want to soft parry
out of that situation." And: "Work this in tandem with enemy AI class."

Evidence: today's logs (`tsushimavr.4.log` to the live `tsushimavr.log`, 07:57 to 09:38; the same
runs as `captures/bout380..384`). Nothing was run in the game for this; the fix is untested.

## 1. Every path that makes an enemy play something for one VR swing

| When | Who decides | What he plays | Sound / sparks |
|---|---|---|---|
| The swing's start (tip comes at him) | **the game's AI**, told the swing by `fake_attack.txt` (`fakeattack::Begin`, a ring entry with a predicted impact) | his own guard (the guard window `0x25BD552CE3D14B` opens), on the game's clock: 0.17-0.33 s before the *predicted* impact | the game's guard voice/foley with his guard animation |
| The same moment | **EnemyDodge** (`enemy_dodge.txt` "1 900 0": chance **1** a swing, 900 ms cooldown) | a sidestep through his AI movement controller, 1.1-1.5 s, holding his AI's requests | none |
| The blade's contact | **RealHit Meet**: the rays (`WeaponBetween`, `ShieldBetween`), `enemy_guards.txt ai` (`DecideAi`: window open or seen within 400 ms), ShieldStop's board | stop: sparks, recoil, GuardStagger's Blocked (9) / flinch / stumble / break (`reaction:` / `guard stagger:`) | the mod's sparks; the shield's own sound (ShieldSound) |
| The contact, when not stopped | the hit (`MakeHit`) | **the game's own hurt** reaction, HitReactBody's push (`hit react body: ... pushed 13 cm`) | the game's hit sounds |
| The swing's end | `fake_events.txt` (event 0x99 with the outcome) | his response to Damage/Blocked (`defend:`) | |

Four deciders, no shared state: the game's guard, the mod's sidestep, the mod's guard verdict and the
hit each answered the same swing on their own.

## 2. The mismatches, with timestamps

Tally of today (a parse of the `guard:`, `real hit:` and `sidestep:` lines of the 5 logs): 159 swings told, 51 sidesteps asked (50
played), 98 hits landed, 35 `ai: ... his raised guard stops it`, 24 `his guard is down: it lands`,
5 cut through.

1. **The guard sound, then hurt** (8 swings): the hit lands, and 30-200 ms later the *same swing*
   meets his weapon with his guard window just opened. Live log 09:01:16.760 `real hit: swing 270 ...
   3DC92102000`, then 09:01:16.839 `ai: ... his guard window 2 (seen open 78 ms ago): his raised guard
   stops it` (opened 1 ms after the hit), then `went from 50.69 to 34.12`. Also 08:00:53.554/.756,
   08:00:54.785/.815, 08:02:50.460/.523, 08:22:07.560/.620, 08:22:14.282/.313, 09:23:32.597/.638,
   09:23:46.465/.500; and 09:36:19.231/.300 (`seen open 78 ms ago` again). **Cause:** the game raises
   his guard for the told swing on its own clock (the predicted impact, 0.15-0.40 s); a real blade
   that arrives first lands, and his guard animation (and its sound) still starts. The mod's second
   verdict for the same swing only logged (`g_swing.Guarded` refused it), but the game's guard played.
2. **Dodge and hurt** (10 hits landed during his own sidestep): the chase of 09:36:10-19 on
   `3DC91273000` (DualSword): sidestep 10.590, hit 10.906 (316 ms in); sidestep 11.617, hit 12.741;
   sidestep 13.407, hit 13.590 (183 ms in); sidestep 15.055, **hit 15.058** (3 ms in); sidesteps
   16.708 and 18.068, hit 19.231. Each sidestep runs 1.1 s and gains little ground: the player
   follows (09:36:11.480 `lunge: swing 612 -> 0.22 m toward 3DC91273000` helps). **Cause:** the
   sidestep is asked at the swing's start and the blade's contact does not know it: a hit during it is
   a plain hit (his hurt over his dodge). Others: 08:00:52.046, 08:02:25.497, 08:22:16.834,
   08:54:55.331, 09:00:31.149, 09:01:12.839, 09:23:15.429, 09:23:29.034.
3. **The guard sound with a dodge**: 08:54:55.548 `swing 24 at 3DC22933000: ai: ... his guard window
   2 (seen open 219 ms ago): his raised guard stops it` while his sidestep of 08:54:54.352 ran (to
   55.843): sparks and recoil on a man rolling away. **Cause:** the told swing's guard (window seen
   open 219 ms before) and the mod's sidestep both played; the verdict trusted the held window.
4. **A disconnected guard**: (a) the guard pose of the told swing is up but the rays miss his weapon
   (the blade goes round it): the hit lands into a guard pose (`ai` guards only where the blade meets
   the weapon). (b) 4 stops where `reaction: guard stagger, light: ... does not play his Blocked
   reaction (9): he is in a move of his own` (08:02:34.358, 08:20:35.241, 08:35:41.751, 08:59:11.312):
   sparks with no guard reaction, his window open inside his own move. (c) 7 times the blade met his
   *shield* (type 17) with his window closed: `his guard is down: it lands` (09:23:29.685 and others):
   a shield in the way, and a hurt.
5. **Two dodges in a row** are allowed by the chance 1 and a 900 ms cooldown against a 1.1 s dodge:
   the brief's `3DC91273000` was asked to sidestep 4 times in 6 s.

## 3. The design: EnemyAI's React part (`src/game/EnemyAIReact.h`, pure; selftested)

**One answer at the swing's start** (`Plan`, RealHit's told loop asks `react::AtSwing`):

| Answer | When (in order) | Then |
|---|---|---|
| none | dead, bound (air dash, a perfect's slow motion), attacking, in a reaction, from behind | the blade decides |
| **soft parry (chased)** | his kind parries (melee 1, archer/grenadier 0.5, elite x1.5, boss x2, brutes/animals never), `chase` (1) dodge(s) within 5 s, and the blade landed after his last dodge or the player stands within 230 cm again; not within 1.5 s of his last parry | his parry waits for the blade |
| guard | his guard window open now, or he guarded the last swing within 800 ms | no sidestep: his guard answers |
| soft parry (chance) | `parry` 0.15 x his share, + `repeat` 0.15 for each identical swing in a row (thrust, down, up, from his left, from his right; within 3 s), at most `most` 0.7 | his parry waits for the blade |
| dodge | enemy_dodge.txt's chance for his kind, its cooldown | EnemyDodge plays the sidestep with no roll of its own (`OnSwing(..., decided)`), and **he is not told the swing**: the game starts no guard beside the dodge |

**One outcome at the blade's contact** (`Decide`, Meet asks `react::AtContact`), kept for the swing
(a later image of it gets the same: no "landed, then his guard stops it"):

1. kept already: the same outcome. 2. In his dodge, 80 ms to `safe` (700) ms in: **dodged** (no
damage, no sparks). 3. His shield's board in the blade's way: **guarded** (wood, whatever his guard).
4. In his dodge otherwise: **caught**: his dodge is let go (`enemydodge::LetGo`), **hurt**.
5. Cannot guard: hurt. 6. His planned soft parry, the blade from his front, not a firm swing, not
in his own attack: **parried**. 7. The blade met his raised guard (the rays and `AiUp`): **guarded**
(a firm one: cut through). 8. His guard window open now and the blade from his front (`front yes`):
**guarded by his pose** (the guard you see and hear is what the blade gets). 9. Otherwise **hurt**.
GuardStagger refines it: a heavy blow **staggered**, a break **broken**.

What each outcome plays:

- guarded: his own guard pose, or GuardStagger's Blocked (9) / flinch / stumble / break; sparks and
  recoil (`blockhit::Show`); 0x99 Blocked at the swing's end.
- **parried** (`RealHit.cpp SoftParry`): his own half of the game's **Reversed** outcome (10: the
  defender's parry; `enemyreaction::OnAsked(person, jin, 10)`), alone on his body (not the old paired
  deflect, which took Jin's body for 800 ms); his Blocked (9) if the Reversed does not start. The
  blade: sparks, the push on the hand and blade and the controller clash (`blockhit::Show`, a Block
  from his weapon), and the swing ends (`g_swing.Guarded`). His AI is told the move ended
  **Reversed** (`fake_events.txt`), so his response to a parried attack (his counter) is the game's.
- dodged: his sidestep goes on; his ring entry is closed (`fakeattack::Drop`).
- hurt / cut through: the game's hurt; **his ring entry for the swing is closed at the contact**
  (`fakeattack::Drop`), so the game's AI should start no guard for it after the hit (mismatch 1).

**The sidestep's reach** (`dodge_cm`, 280): [static, build v1053.9.1110.1020] the game's Aim
`+0xA2CCB0` -> `+0xA2F010` takes the asked direction into his frame and multiplies x and y by the
action's reach (definition `[action+0x28]` `+0xF0` positive side, minus `+0xE0` negative side;
`+0xA2F19A..+0xA2F21C`) **without normalising it**. So the mod asks the direction `dodge_cm / reach`
times longer (1 to 3). **Unknown**: whether the motion that follows honours more than the
animation's reach (the old logs show `aimed (0.00; 0 0 0)`: the aim's out values stay 0, so it may
not take effect at all). The log now says the reach, the stretch, and how far he really went.

## 4. Words (`enemy_react.txt`, shipped, empty = the defaults; live)

`off`; `parry 0.15`; `repeat 0.15`; `most 0.7`; `chase 1` (0: never parries out of a chase);
`dodge_cm 280` (0: the game's own reach); `safe 700` (ms of a dodge in which the blade misses; 0:
never); `front yes` (his guard pose covers his front). Off: everything as before (the guard verdict
alone, EnemyDodge's own roll, every foe told).

## 5. Log lines

- Start: `react: enemy_react.txt: ON: one answer ... soft parry 0.15 a swing ...`.
- Each told swing and foe: `react: swing N at E (melee, Skirmisher, normal): answers dodge|soft
  parry|guard|none: <why> (D cm from Jin, a <shape>)`, e.g. `chased: 1 dodge(s) in 5 s and the
  blade caught him after his last: he parries out of it`.
- Each swing's outcome on him: `react: swing N at E: PARRIED|GUARDED|DODGED|HURT|STAGGERED (was
  HURT)|BROKEN|CUT THROUGH (<why>); his answer at its start: <answer>; he plays: <animation, STARTED
  or not>`; for a parry also `guard: swing N at E (...): his SOFT PARRY turns the blade aside` and
  `reaction: soft parry: E PLAYS his Reversed reaction (10) ...` (or why not).
- `fake attack: E's ring entry closed at the blade's contact (...)`.
- `sidestep: E sidesteps ...; the game's reach that way R cm, asked xK (enemy_react.txt dodge_cm
  280)` and at its end `...; it carried him M cm (asked xK of the game's reach)`.
- Every 10 s: `react: the last 10 s: N outcome(s): guarded a, parried b, dodged c, hurt d, staggered
  e, broken f, cut through g; answers at the swing's start: guard h, dodge i, soft parry j (k of them
  chased), none l`.

## 6. Guessed, open

- His half of Reversed (10) being his parry animation: the outcome table names it [static, RE-NOTES
  "The outcome stamp"]; that every class has one is not known. The log says whether it STARTED.
- Closing his ring entry at the hit stops a guard that had not started; one already scheduled may
  still play (mismatch 1 had the window open 1 ms after the hit).
- `dodge_cm`: see 3. If `it carried him` stays near the old distance, the stretch does nothing and
  the next step is the mod's own push after the dodge (the move solve, as RoomMove does for Jin).
- The guard pose rule (`front yes`) trusts the guard window for the whole front; `front no` brings
  back "only where the blade meets his weapon".
- The player's counter-window after a parry is the game's response to Reversed; the mod does not
  hold the player's next swing.

## 7. His hurt: the way the blow drove him, and its sound (2026-12-18, after bout 401)

The owner, in the headset: "Hit reactions are missing sound and need to react to the hit and the
direction it came from, it can pull the inverse angle and play the subsequent animation." Bout 401
(live log 17:20:22.684): `react: ... HURT ...; he plays: his hurt (the game's own reaction to the
hit)`, then `real hit`, `damage`, `gash`, `hit react body: ... pushed 10.0 cm`: the damage, the blood
and the small push land, but nothing in the log says which reaction he plays or what is heard.

### What the game does with a real hit [static, build v1053.9.1110.1020; pefile and capstone]

- **The stun is chosen in the damage step** (`+0x850CF0`; its stun part `+0x8524E9..+0x8571B3`, the
  jump table at `+0x8572C4` indexed by kind + 1). Every hit of the mod's carries a **Stumble** (flag
  `0x1000`; `stun:` lines saw `11C01041`, KnockDown.h). Its way (hit `+0xD0`) is built at
  `+0x85567D..+0x855819`: `normalize(A + t (V - A))`, where A is from the attacker to him on the
  ground (`+0x855714`, `+0x93C070` on both), V the hit's own velocity when it has one (`+0x855693`),
  and t **0.3** (`+0x110A544`; tag `0x6C0DB86` 0.6, `0x990EB7194BE39691` 0, `0x0EC18A92041CCC3C` and the
  five-hash list at `+0x1206010` 1.0). With no attacker it is minus his facing (`+0x85559E`, -1 x
  person `+0x150`). So **his Stumble is about 70 % "away from Jin" whatever the blade did**: he
  reels straight back from every blow.
- **His stun skill** (`CNewStunSkill`, class `0x232`) takes the hit from the AI's state machine
  (`+0x8F8F16` -> `+0xB85A00`), looks his reaction up in his reaction set (person `+0x1720`,
  `+0xB4F180` -> `+0xB4F1D0` with the hit's stun kind from `+0x85A730`: `0x8000` 4, `0x4000` 3,
  `0x2000` 2, `0x1000` 1, `0x800` 0, `0x10000` 7; first entry whose condition program passes) and
  plays it (`+0xB84950`). When the action starts (`+0xB813F0`) **it is aimed along the hit's way**:
  `+0xB820F0` reads flag `0x1000` and `+0xD0` and calls `+0xA2CDB0(action, way, ...)` (beside the
  sidestep's Aim `+0xA2CCB0`). So the way is the direction he is driven.
- The Flinch (flag `0x800`, `+0x850B10`: place `+0xB0`, way `+0xC0`) is what the game's own combo
  hits carry; the Stumble setter is `+0x85A6D0`. Both check the hit's `+0x28` (-1 or 0) and his class
  (vtable `+0x20` from 0xE) before they set anything.
- The outcome lookup `+0xB4ED70` (Blocked 9, Reversed 10) is first-match too: entries with outcome
  codes (`+8`, count `+0x10`), a class mask (`+0x18`) and a condition program (`+0x28`, count `+0x30`)
  evaluated with a context of (code, attacker, person) (`+0xCE3DA0`, vtable `+0x12A9C80`). Whether
  any of his Damage (0) entries are directional is data: not readable statically.

### What the mod does (`src/game/HurtReact.h`, `HurtReactGame.cpp`; enemy_react.txt, shipped on)

- **The way.** At a landed real hit, just before it is made (RealHit.cpp Meet), a watch opens on him
  with the blow's way on the ground (`AimOf`): the blade's travel when it moves at least 150 cm/s on
  the ground and that is at least 0.3 of its speed; else away from the side the blade struck (the
  contact 8 cm or more off his middle); else away from Jin (the game's own). Where it came from is the
  inverse of that way, in his frame (his facing, person `+0x150`): 0 deg his front, 90 his left, 180
  behind, -90 his right; front within 45 deg, back from 135. At the start of his damage function
  (`+0x694180`, HitLog's hook), the mod's own hit (flag `0x10000000`) on a watched man gets that way
  written into its Stumble (`+0xD0`, the hook's own argument), before the stun skill reads it. Not
  when the blow kills, he is down, Kanashibari binds him, a pair holds him (comp `+0x10B0` not -1),
  the guard stagger asks a reaction of its own for the swing (its grade is not none), or the game
  gave a heavier stun (Throw, Immobilize, Dismount, `0x4000`). The game's own Flinch is aimed too
  (`+0xC0`). `flinch <power>`: a blow under it gets his Flinch instead (flags as the setter leaves
  them, place `+0xB0` the contact); 0, the default, never.
- **The sound.** The game spawns the katana's flesh cue for a hit made with the katana's data: bout
  370's shield lines heard `wpn_hero_katana_hit_flesh` and `fx_blood_light` at every bash (ShieldSound.h).
  The owner hears none at a real hit. So each watch listens at the audio spawn (`+0x5B4615`,
  SpiritGame.cpp, after the shield's drops) for a cue on him or within 150 cm of the contact. If no
  flesh cue of the game's (`HurtReact.h kFleshCues`) came within 150 ms, the game's own cue plays at
  the contact (`chihomura::SoundPlayOnce`): `wpn_hero_katana_hit_flesh` for a cut,
  `wpn_hero_katana_stab` for a thrust (in the cue table, never heard posted), and `fx_blood_light` as a
  second layer at 700 cm/s or more (the audio spawn has no volume). A heard one is never doubled
  (`hurt_sound always` plays it anyway, for an A/B).
- **The body's give** (`hit react body:`, HitReactBodyGame) stays: it pushes the struck bone along
  the blade, now the same way the Stumble goes, and is back in 0.35 s.
- Words (enemy_react.txt; `off` still turns everything off): `hurt_way yes|no` (yes), `hurt_sound
  yes|no|always` (yes: only when the game's own is not heard), `flinch <0..3>` (0).

### The log

One line a blow, 450 ms after it (everything heard on him by then):
`hit reaction: swing 79 at 59E6B4D8000: from his left (88 deg, the blade's way) -> his Stumble driven
to his right: AIMED (the game's way (0.71 0.70) -> (0.05 -1.00)); sound: the game's
wpn_hero_katana_hit_flesh played and fx_blood_light played (the mod's, at the contact); heard on him:
...`. Or `the game's own: NOT aimed (<why>)`, and `sound: the game's own wpn_hero_katana_hit_flesh
heard: none added`. `NOT aimed (his damage function never showed the mod's hit)` would mean the
order is not as read.

### Guessed, open

- That his damage function starts before his stun skill reads the hit: the skill is driven from
  his AI's state machine (`+0x8F7AB0`), and `+0x694180` itself calls into the stun skill's code
  (`+0x694753` -> `+0xB84800`), so the read comes after the hook's start [static, medium]. The log's
  AIMED line only says the record was written; the headset says whether he reels sideways.
- That the stun skill's Stumble for his class has directional motion (the aim may only turn one
  clip). If a side blow still looks like a straight step back, `flinch 3` tries the game's Flinch
  for every blow.
- Why the owner hears no hit: the flesh cue may not be spawned for a real hit, or it is spawned
  where it cannot be heard. The `heard on him` list of the first bout settles it. The enemy's pain
  voice, if that is what is missing, is not a cue this file knows.
- A guarded or parried swing keeps what it had (the guard's sparks and the game's guard sound, the
  shield's own sound): not touched.

## Breaking an attack off, and striking back (2026-12-28, bout 411; untested in the headset)

The owner: "I can spam attacks and the enemy should be able to soft parry me or dodge and counter attack me". The log of
that session: of about 120 swings, 49 were answered "he is attacking: his attack goes on" (47 of them with no hurt just
before, so real attacks), and there was 1 soft parry and 1 sidestep. In a big fight nearly everybody is in an attack.

- **`break_off` (0.55):** a man in an attack may break it off to answer a swing: his soft parry if his class has one (not
  twice in 1.5 s), else his guard. Not while his blade strikes (its hit window open, `blockhit::Striking`), not from
  behind, not for a swing out of reach. The same cut again and again makes it surer (`repeat`, up to `most`). His reaction
  is started over his move, as his Kill reaction already is. [guess: that the game drops the attack cleanly]
- **`counter` (0.7):** after his parry or sidestep, and half as often after his guard, the attack he has ready starts at once,
  past his turn in the wave and his cooldown (`rescue::StrikeNow`, 1.5 s, one attack).
- **The samurai's own parry needs the blades near each other:** farther apart than 40 cm (times the weapon's reach) at the
  hit, and not closing in within 50 ms, is no parry (`BladeBlock.h kMetApart`). All six soft parries of that session came
  at 40 to 71 cm.

Log: `he BREAKS OFF his attack`, `strikes back after he PARRIED`, `block: at the hit by X the blades are N cm apart`.
