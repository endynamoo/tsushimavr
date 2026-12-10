# Story battles: more enemies, the allies fall (intro_horde.txt)

**Status: built, selftests pass (intro_horde_selftest 92 checks).** Shipped on
(`ShippedDefaults.h`: `10 14 1 72 3 2 8 20 100 1`). In 0.2 the intro's beach ride is played in
VR before the spirit start ([STORY-STAMP.md](STORY-STAMP.md)), so the horde runs there; the
points in "UNTESTED IN GAME" below have not been checked one by one in the headset. Every
"does" is what the code is written to do.

## The owner's call (2026-12-04)

For the intro's beach battle: **more enemies, NO extra allies, the allies who are there
should be dying, and the player should feel outnumbered.** The first WIP (90e7836) set the
Mongols at 2 for each ally, so as the allies fell the enemies fell with them. It now works
the other way round:

- **No ally is ever added or made stronger.** The mod never spawns, heals or boosts an ally.
  (The WIP never spawned allies either, but its enemy count followed the allies.)
- **Outnumbered:** once a fight is a big battle (at least `<min allies>` allies fought near Jin
  in it) it stays one while the allies fall, and keeps at least `<enemies>` Mongols near Jin
  (or `<ratio>` for each of Jin and his allies, if more), never more than `<cap>` at once.
- **The allies fall:** a Mongol's hit on a samurai ally near Jin does `<ally harm>` times the
  game's damage (default 5). The last `<keep>` allies near Jin (default 1) take only the
  game's own damage.

## Settings

`intro_horde.txt`, on by default (launcher Combat tab, `tested` = true, removed by
`tools/uninstall.ps1`). Default text `10 14 1 72 3 2 8 20 100 1` (bout 162: lowered for frame rate; was `20 24 2 60 3 4 6 60 5 1`) (was `16 24 2 60 3 4 6 60 3 1` until bout 160; an existing intro_horde.txt keeps its own numbers):

| # | Name | Default | Range | What |
|---|---|---|---|---|
| 1 | enemies | 10 (was 20, 16) | 0..40 | Mongols near Jin in a big battle, however many allies are left |
| 2 | cap | 14 (was 24) | 1..40 | the most enemies alive near Jin at once (the game's and ours) |
| 3 | ratio | 1 (was 2) | 0..4 | at least this many for each of Jin and his allies, if more than `enemies` |
| 4 | min fps | 72 (was 60) | 0..144 | no new enemies while the game's smoothed frame rate is lower |
| 5 | min allies | 3 | 1..50 | allies near Jin that make a fight a big battle |
| 6 | wave | 2 (was 4) | 1..8 | the most added at once |
| 7 | gap | 8 s (was 6) | 2..120 | from one wave to the next |
| 8 | most | 20 (was 60) | 0..200 | the most added in one fight |
| 9 | ally harm | 100 (was 5, 3; 100 and up: a touch kills, bout 167) | 1..1000 | the Mongols' hits on samurai allies do this many times the damage, and the allies bleed (below) by (harm - 1) x 1% of their most health a second (1: both off) |
| 10 | keep | 1 | 0..20 | the last this many allies near Jin take only the game's damage |

Why these numbers: bout 133's beach census saw at most 12 Mongols at once (the first wave),
then 1 to 6, with a median 77 fps and a minimum of 40 (XR loop 72). 16 to 24 is up to twice
the game's own peak, still under the frame gate; at 60 fps or less no wave is added. How many
of them swing at Jin together is still `more_attackers.txt`'s (up to 6), which this does not
change.

## How it works

Logic in `src/game/IntroHorde.h` (no game code; `tests/intro_horde_selftest.cpp`), engine in
`src/game/MoreEnemies.cpp`, the damage hook in `src/game/HitLog.cpp` (`OnDamage` calls
`enemies::HordeHit`).

- **Rosters (unchanged from the WIP):** the intro's people are script roster members
  (CRoster), not the open world's pools, so `more_enemies.txt` does nothing there. The mod
  hooks the roster's start and end (list only) and, four times a second, counts the allies and
  Mongols near Jin (60 m) from the rosters. A wave adds members to Mongol rosters, as the
  roster's own start makes them (MaySpawn +0xB93120, MakeMember +0xB93BC0, AddToList
  +0x5F5970), copying a member whose first-seen place is out of view or 35 m+ away.
- **Big battle latch:** `horde::Big`. The count starts again after 30 s with no allies or
  enemies near Jin.
- **Allies also counted from hits:** the intro's samurai may not be roster members. Each samurai
  that the damage function sees a Mongol hit near Jin is remembered for 20 s
  (`horde::Recent`) and counted as an ally while alive and near, once.
- **Harder hits on allies:** the damage function of people and Jin, `+0x694180(target, hit)`
  (HitLog's hook at its start, always installed when its bytes match). In a big battle, for a
  target that is a person (CStep/CStepSwap) of the hero's team with archetype Samurai (13),
  most health (+0x1970) at most 150, within 60 m of Jin, hit by a person not on the hero's
  team (a weapon attacker is taken as its owner, `[[weapon+0x5A8]+0x28]`), while more than
  `<keep>` allies are near: the hit's health amount (+0x94, below 0 for damage) is multiplied.
  Heals, zero-damage blocks and the game's killing blow (-3.4e38) are left as they are. Jin's
  own hits are never touched (CHero is not a person here). Not in cutscenes (the latch is off
  for the damage hook while Jin is not played).
- **Targeting is not changed.** Who a Mongol attacks is still the game's; no RE yet for its
  target choice in ally fights. Only the damage is biased.

## The intro's scripted beats

- **No wave while the script has no Mongol of its own near Jin** (`horde::Wave`: enemies minus
  ours <= 0). Between the script's waves and at the fight's end, the mod does not keep the
  fight going; the script's next beat starts when it wants to.
- **Extras are roster members,** so ON_ROSTERS_DEFEATED / enemies-remaining triggers wait for
  them too: at most `<cap>` alive and `<most>` per fight. A member whose person does not appear
  in 12 s is defeated in its roster by the game's own code (+0x9455A0) and left in its list,
  never taken out: freeing it crashed the game's AI, which still held it (bout 241,
  +0x945830 reading 0x28); after 3 such failures the fight gets no more.
- **Story characters:** only archetype Samurai with at most 150 most health is harmed. Lord
  Shimura, if he is a Samurai with 150 or less, would also take harder hits; whether a scripted
  ally can die at all is still the game's (it may keep him alive by itself). UNVERIFIED.
- Adding a not-yet-ready member may re-fire the encounter's "rosters spawned and ready"
  (vtable +0x2D8): unverified risk (from the WIP).

## Bouts 160 and 161 (2026-12-04, the beach): what the log showed, and the fix (fix/beach)

The log said `horde: fight 3: 1 allies, 0 enemies ... 0 ally hits made harder ... 128 rosters
(0 of the enemy near)` all through, while the census fought IntroShieldmen and
IntroEliteSwordmen and the allies went from 16 to 1 on their own. Bout 161 the same (16 to 22
allies, 0 enemies). Three causes, and their fixes:

- **The roster table was full.** It held 128 rosters, and "128 rosters" was logged from the
  first fight on: every roster the script started after that (the beach's Mongols) was
  dropped, so the horde saw none of them, had no Mongol roster to copy and added nobody.
  Now a new roster always gets in; when full, the one seen longest ago goes
  (`horde::RosterList`, with its spots and our members). The `horde: fight` line says how
  many were evicted. [Confidence: high that it was full; medium that the beach's Mongols are
  CRoster members at all: if they come only from the wave directors, no wave can be copied
  and only the allies' fall below works.]
- **The enemies are counted from the world's list too.** `debugtools::AllFoesNear` (every
  living hostile person the game put in the world, AllFoes.h) within 60 m, and the same list
  for allies (`debugtools::AlliesNear`, `allfoes::JudgeAlly`: of side 1 or 2 and not the
  hostile one), each counted once with the rosters' (`horde::CountUnion`). The line now ends
  with `the world's list E enemies and A allies near (e and a not in a roster)`. A wave also
  comes from a roster with allies in it (the intro's may mix them), copying an enemy member.
- **The allies bleed.** No hit on an ally was ever made harder, and nothing said why. Now
  every such hit is counted by its reason (`ally hits: N made harder, N not a samurai (the last
  archetype A), N most health over the limit (the last H), N with no person as the attacker
  (the last +0xVT) ...`), and the allies fall without it: in a big battle, while more than
  `<keep>` allies are near Jin, every samurai ally near him (rosters, world list, hits) loses
  (`<ally harm>` - 1) x 1% of his most health a second (`horde::Bled`), down to 1 health,
  never to 0, so that the next Mongol hit kills him (the game's own death). At the new default
  harm 5 that is 4% a second: full to 1 health in about 25 s. Story characters with more than
  1,000 most health are left alone. The line says `N ally bleeds`.
- **Numbers:** `<enemies>` 20 (was 16), `<ally harm>` 5 (was 3): the owner's "too many allies
  on the beach; bring their numbers down and the enemies up".

## Whose side (2026-12-08, fix/horde-sides)

- **The bug.** The horde took a person whose team byte (`person+0xB8`, byte `+4`) equals the
  byte at `+0x3496774` for an ally. That byte is not Jin's side: the game's side test
  `+0x847D80` compares the same two bytes and returns 2 when they are equal, 1 when not
  [static, disassembled], and the enemies are side 2 (RealHit's "the enemies are side 2"
  in every log of 2026-12-04..08) [live]. So every open-world enemy was an "ally": every
  open-world `horde: fight` line read "N allies, N enemies ... the world's list N enemies and
  0 allies near (N and 0 not in a roster)" (the same N people, allies by the byte, enemies by
  the world's list); with 3 or more near, the fight became "a big battle", which cuts Jin's
  damage by the story battle's divisor (`legends::StoryBattleDivisor`, RealHit) and caps the
  shadow and grass distances (32 such lines in the logs of 2026-12-07..08). With no roster
  holding an "enemy", no wave was ever added, and `legends: spawn` found "no roster with an enemy near Jin"
  for the same reason.
- **The fix.** Sides come from the game's test, as `AllFoes.h` has them (`horde::SideOf`):
  side 1 or 2, the hostile one RealHit's learned side, else 2; 0, 3, 4 or not read is neither.
  A big battle also needs an enemy near when it starts (`horde::Big`), and a fight goes on only
  while an enemy is near (`horde::Fighting`): a town's samurai are no battle. The allies' bleed
  and harder hits use the same sides. The fight line ends with `sides near (game's test,
  hostile side H, 0 not learned: 2): A allies, E enemies, U unknown (the old team byte: B
  allies)`.
- **The beach.** Its logs (bouts 160, 161) were rotated out; by the same test its samurai are
  side 1 and its Mongols side 2 (bout 133: RealHit's learned sides kept Jin's blade off the
  samurai). Bout 161's "16 to 22 allies, 0 enemies" were very likely Mongols counted as allies.
  UNVERIFIED until the next beach run: check the `sides near` counts there.
- **The other users (fix/sides-everywhere).** The same byte test was in three more places;
  all now use the game's side test (`horde::SideOf`, `horde::SideCount`, `horde::IsEnemy`):
  - *Fortress* (`FortressGame.cpp`): a roster was a hostile garrison when a member's byte
    DIFFERED from `+0x3496774`, i.e. when it held Jin's side. INVERTED: the Mongols' camps had
    no garrison, so the counter-attack fed allied rosters or was "NOT sent". Now a roster with
    an enemy is hostile; the Ctrl+F11 list logs the members' sides (and the old byte's count).
  - *Chi-Homura* (`ChiHomuraGame.cpp`): drained when Jin's byte differed from the target's.
    INVERTED (Jin's byte is the enemies'): 0 drains in all 11 casts of the logs at hand; allies
    would have been drained. Now only an enemy is drained; the first 8 refusals are logged with
    the side.
  - *Ghost Host clones* (`GhostClones.cpp`): the clones' targets come from `AllFoesNear` (the
    side test already) and their donors from `enemies::CloneDonors` (fixed in fix/horde-sides:
    before it, "the hero's team" donors were Mongols, so a clone could share the enemies'
    team). Only its log label still read the byte; it now names the side. The "no clone" line
    counts the donors of Jin's side.
  UNVERIFIED in game: a fortress counter-attack, a Chi-Homura drain on an enemy, a clone
  turning on its enemy.

## UNTESTED IN GAME (everything; the headset decides)

1. Whether late roster members spawn their person at all, where they appear, whether they
   fight Jin and the allies.
2. Whether the allies are roster members, or only counted from hits (log: "fight N: X allies").
3. Whether a Mongol's hit on a samurai reaches `+0x694180` with the Mongol (or his weapon) at
   hit +0x48 and the damage at +0x94. If not, "ally hits made harder" stays 0 and the allies
   die as before.
4. Whether 3 times the damage makes the allies fall over the fight, not in the first seconds
   (tune `<ally harm>`).
5. Whether the beach fight still completes and the story advances.
6. Lord Shimura and other named allies: not killed by this.
7. Frame rate with 16 to 24 Mongols plus the allies (min fps gate 60).

## Headset test

New game or the chapter checkpoint, play the beach fight. Log lines:

- `horde: ON: ...` at start (the settings), `horde: story roster hooks ready`.
- `horde: fight N is a big battle (X allies near Jin)`.
- `horde: fight N: X allies, Y enemies (Z of them added, alive), target T; ... ally hits made
  harder; F fps` every 5 s.
- `horde: a wave of N`, `horde: enemy ... appeared ... out of view`, or `did not appear`.
- `horde: a Mongol's hit on samurai ...: -10.0 made -30.0`.

Check: the allies thin out over the fight (not all at once), the Mongols stay many, the fight
ends and the story goes on, Shimura lives, the frame rate holds.

## Next

Signatures for the new offsets (tools/signature_targets.txt); RE notes ("Story rosters") in
RE-NOTES; the Mongols' target choice if damage alone is not enough.
