# World spawns: fuller roads, animals, more Mongols, never in view (2026-12-18)

Branch `feat/spawn-world` (from `test/beta` 5fffa908a). Research first, then the plan for the four
parts of the owner's ask. Tags: **[static]** read from a read-only copy of the player's
`GhostOfTsushima.exe` (the same bytes as the game folder's, v1053.9.1110.1020) with pefile and
capstone; **[live]** from the owner's logs (`captures/bout369..379`, `systemic_dump_28.log`);
**[guess]** not checked. Builds on SPAWN-ZONES.md (the systemic manager, the pools, state 6, the
proxy swap) and SPAWN-NEVER-APPEARS.md (the spawn system's person path and its crash nets).

The owner (2026-12-18): *"We need to look at our spawn zones too for enemies it still feels too
empty when travelling, mongols should be out and about in the roads and the animal vs enemy spawns
needs to be found so we can manipulate to increase animals up to 3 max and triple the mongols that
spawn with them, we also need to spawn outside the view of the user, I verified it does spawn
infront of us so we need code to make it so that doesn't happen but still spawns outside their
view"*

## 1. How the open world's spawns are chosen today

**The game's systemic manager** [`+0x34EEDA0`; SPAWN-ZONES.md 1]. Its state step (`+0x9FE990`,
the jump table at `+0x9FD728`) runs one pool at a time [static, high]:

| State | Code | What it does |
|---|---|---|
| 2 | `+0x9F87E0` | the pool chooser: **round robin**, the next pool after the last whose kind is RealityBubble (0) or OnRoad (1), whose cooldown clock (`pool+0x10C0`) has passed and whose world flag (`pool+0x3C`) fits. No weights between pools. |
| 3 | `+0x9FD4A2`, `+0x9FEA25` | the pool's next time = clock + its cooldown (4..5 s; more_enemies: 16 times as often); live (`+0x1068`) under cap (`+0x28`); reject volumes (class 0xBF); then state 4 if the pool's kind is 0, **state 5 if it is OnRoad** |
| 4 | `+0x9FD528` | RealityBubble: a spot query around the hero within the pool's radius (`+0x30`, 150 m), 16 candidates (`+0x9F54D0`, `+0x5F8550`) |
| 5 | `+0x9F62C0` | **OnRoad: the spot is AHEAD.** The heading is the hero's velocity (`[+0x34DBC30]`, `+0x93FE50`) when he moves faster than 1 m/s, else the main camera's forward (`[+0x1EF09D0]+0x100`); two points at 150 m (`15000.0` at `+0x113BB48`) at heading -0.5 and +0.5 rad (`0.5` at `+0x13B1038`); the road network (`[+0x35059C0]`, `+0xC04D30`) gives the road points within 20 m of that chord |
| 6 | `+0x9FD62A` | the draw (`+0x9FAC70`: rules, the weighted entry, path mesh, pool spacing `+0x2C`, **group spacing**), the proxy's config, the spawn (`+0x9FA9F0`) |

**Animals and enemies share one group.** The 16 pools [live, `systemic_dump_28.log`]:

| Pool | Kind | Group | Cap (game, today x4) | Spacing | Encounters |
|---|---|---|---|---|---|
| 1 | RealityBubble | **0** | 2 (8) | 150 m | Japanese, MongolOnly, MongolWithHostage, BanditOnly, RoninOnly |
| 2 | **OnRoad** | **0** | 2 (8) | 150 m | the same **and Prey** (weight 3 of about 34 in a Mongol prefecture) |
| 3 | RealityBubble | -1 | 1 (4) | 40 m | Prey (deer sites) |
| 4 | RealityBubble | **0** | 1 (4) | 40 m | Prey |
| 5 | RealityBubble | -1 | 3 (12) | 20 m | Prey (monkey, cat sites) |
| 6 | RealityBubble | **0** | 1 (4) | 150 m | **Predator** (bears, wolves) |
| 13 | RealityBubble | **0** | 2 (8) | 0.1 m | ambush sites: Japanese, MongolOnly, BanditOnly |

**Where the animal-or-enemy choice is made** [static, high]: there is no single roll. It is made
in three places:
1. **The group spacing** in the draw (`+0x9FAE7E..+0x9FAF22`): when the drawing pool's group
   (`pool+0x24`) is not -1, every live slot of every pool of the same group must be farther than
   the group's spacing (`[manager+0x1B0] + group*0x28 + 0x20`), else refusal 7. Pools 4 and 6
   (animals) share **group 0** with the people's pools 1, 2 and 13: one live deer or bear group
   blocks Mongols within 150 m, and one Mongol group blocks animals. This is the "animal versus
   enemy" competition. `pool+0x24` is read only there (`+0x9FAE7E`, `+0x9FAEC9`; the pool
   constructor writes it) [static].
2. **The road pool's weighted entry** (`+0x9FA020`): Prey is one entry beside the Mongol ones.
3. **The round robin** (state 2): each pool takes its turn and its cooldown.

**The mod's spawners.** Bigger groups (`more_enemies.txt`: x3 members, pools x16 tries, caps x4),
the fortress's waves, the story horde, the Oni groups, legends `spawn`, the overrun garrisons, the
clones and the yard all make **members** through `spawnsys::Spawn` and then ask the game for each
member's **person** (`+0xB4BA50`), placed **1.5 to 3 m beside a living member of the same roster**
(`SpawnSystem.h PersonSpot`, the "away from Jin" side). The zones (`zones.txt`) redirect the
manager's state 6 to their points and swap the proxy. Oni groups: one every 900 s.

## 2. Where the spawns in front came from

1. **The mod's persons, beside a donor in view** [live]. Every person placed in bouts 369..379 was
   the fortress wave's (the bigger groups were held by the frame-rate guard, 36..44 fps), and many
   were placed straight ahead, the donor standing in view (angle to the camlock heading, and to it
   plus `gaze-cam`; both agree where the gaze and the camera agree):
   - bout377 13:11:38.227: two at 123 m, 2.4 deg (and -2.7) from the gaze;
   - bout369 08:45:19.468 and 08:45:22.802: 81 m and 51 m, 8.3 and 7.0 deg (-0.6, 0.3);
   - bout376 12:34:10.800: 146 m and 171 m, 7.5 and 2.1 deg (10.3, 4.9);
   - bout378 13:33:16.111: two at 14.5 m, -5.5 and -13.9 deg from the gaze.
   Of 103 persons placed in bouts 369..378, 47 were within 60 deg of the camlock heading (58 of
   the heading plus `gaze-cam`); every one was the fortress's. No caller checks
   the view at the placement: `MoreEnemies.cpp`'s groups and the horde check the group's first
   place, and let a member in view after 8 s (`IntroHorde.h SpotOk`: "far, in view" at 35 m, then
   anything not too near); the fortress wave checks nothing.
2. **The game's road pool, by design** [static, high]: state 5 searches the road 150 m ahead,
   within 0.5 rad (29 deg) of the way Jin moves. Riding while looking ahead, that is the middle of
   the headset's view. With more_enemies' x16 tries it happens often. No live line yet (the
   systemic light log is off in the owner's settings): the new log says it (section 4).
3. The RealityBubble pools (state 4) choose spots all round within 150 m [static: no view input
   found in `+0x9F54D0`]; any of them may be in view.

## 3. The plan, part by part (all in `zones.txt`, shipped on, the defaults when a word is absent)

| Part | How | Word | Confidence |
|---|---|---|---|
| **Never in view** (first) | one pure rule, `SpawnView.h`: a spot is hidden when it is more than `view` degrees (100) from the headset's gaze, or, inside that, when a ray from the eyes to the spot's head height meets the world (terrain, rocks, walls, trees); never nearer than `view_near` (10 m) to the eyes. **The mod's persons:** `SpawnSystem.cpp AskPerson` tries spots around every living member of the roster and takes the first hidden one; none: the member waits (asked again each look, up to 45 s more than its 12 s), never placed in view. **The game's spawns:** the state-6 hook after the draw (`+0x9FD696`) refuses a drawn spot in view (`rax = 0`, the game's own "no proxy" path, as the zones' swap already does; the pool waits its cooldown). | `view <deg>`, `view_los`, `view_near` | high (pure, tested); the veto path is the one the zones use live (bout369 08:32:44: a zone spawned through the swap in pool 2) |
| **Roads** | (a) the road query steered: after a road spot was refused for the view, the next road query's heading (`xmm0` at `+0x9F63E1`, after the atan2) is set out of view (behind, then 130 deg each side, by turns), so road groups come from where the onryō is not looking; (b) Mongols on the road: a road draw of a Japanese travellers' proxy is swapped for a free MongolOnly or MongolWithHostage proxy (the zones' swap) `roads` percent of the time, never within 500 m of a freed place | `roads <percent>` (75), `road_steer` | (a) medium (one float, static); (b) medium-high (the swap path is live-tested) |
| **Animals up to 3** | the animal-only pools (Prey, Predator) leave group 0 (`pool+0x24` = -1, written in the state-6 spot hook, the game's thread): animals no longer block Mongols and are no longer blocked by them; a draw of an animal pool is refused while 3 animal groups live | `animals <n>` (3) | medium-high (one field, read in one place) |
| **Triple the Mongols with them** | the people pools of group 0 (1, 2, 13) and group 0 itself get a third of their spacing (150 m to 50 m, never under 30 m): about three times the groups on the same ground; their caps are already x4 (more_enemies) | `mongols <x>` (3) | medium-high (two floats, the zones already lower them) |

Every part logs once a minute what it did (`world:` lines); each systemic spawn and each refusal
says its angle from the gaze and its distance; each person placed says its angle, its distance and
why it is hidden.

### Risks

- **Crashes:** nothing new is spawned outside the existing paths. The persons still go through
  `spawnsys` and its nets; a waiting member is the existing "never appeared" path at its time (left
  in its roster, never defeated). The game's spawns: only fewer (a refusal) or a swapped proxy (the
  zones' tested swap). The group field write uses a value the game has (-1 on pools 3, 5).
- **Fewer road spawns ahead:** a road spot straight ahead is refused unless the world hides it;
  the steer then brings road groups from behind and the sides. If the roads feel empty in the
  headset, lower `view` (the half-angle) or raise `roads`.
- **The frame rate:** no per-frame work. Rays: at most 4 a look (4 looks a second), only for
  candidates inside the view; the hooks do a few reads.
- **The ray's thread:** only cast when `groundray::CanCast()` (the camera update's thread); else
  the angle alone decides (the log says "the world between not known").
- **Not proven:** that the heading at `+0x9F63E1` is used only for the road chord (static: yes,
  `xmm8` feeds the two `+0x7DF2F0` calls only); the exact unspawn distance of a road group behind.

## 4. As built (2026-12-18, untested in the headset)

- `src/game/SpawnView.h` (pure, `spawn_system_selftest`): the verdict (`Judge`: out of view,
  behind the world, in view, too near, the gaze not known, the rule not used), the spots round a
  donor (8 ways x 1.5, 3, 4.5 m), the ray's cover (a hit farther than 2 m from the spot's head),
  the wait (12 s plus at most 45 s), the steered road heading (behind, then each side past the view
  and the chord's half width).
- `SpawnSystem.cpp`: `AskPerson` chooses the spot before the game makes the person (no person is
  made and then held); hostile callers only (`MustHide`: not the clones, the Spirit Dog, the yard).
  Rays: one per donor (its far side from Jin), donors in turns, at most 4 a look, only when
  `groundray::CanCast()` and the body's ray filter is known (`spawnsys::NoteView`, fed by the
  enemies feature's `OnBody`). A minute line `spawn: never in view ...`.
- `SpawnZonesGame.cpp`: the veto, the road swap and the animals' cap in the existing `+0x9FD696`
  hook; the pool words (animals out of the group, the people's spacing) in the existing `+0x9FD649`
  hook, each value read first as the game's and put back when its word goes; the new `+0x9F63E1`
  hook (its own piece; without it the roads are refused, never steered; `safetyhook`'s x64 mid
  stub reloads xmm0..15 from the context after the call, so the written heading is the one used). `world:` lines: each
  systemic spawn let through and each refusal (at most 2 a second) with its angle and distance;
  once a minute what each part did.
- `zones.txt` words, shipped on (and the same with no word): `view 100`, `view_los on`,
  `view_near 10`, `roads 75`, `road_steer on`, `animals 3`, `mongols 3`. A zone's own wake cone is
  widened to the rule's (a zone woken at 70 deg would be refused at the draw).
- Guesses: the gaze heading's convention (atan2 of the view's forward, 0 = +X) matches the road
  search's (atan2f of the velocity): both are read the same way elsewhere in the mod, not
  measured together; the group table and `pool+0x24` are the only readers (static scan of
  `+0x9F0000..+0xA10000`).

## 5. The headset test

`zones.txt` as shipped (no new words needed). Ride a main road for five minutes, looking ahead;
then stand still and turn round slowly. Expect no group to appear in front; Mongols walking the
road behind and beside; deer and boar more often, never more than 3 groups. Log lines:
`world: systemic spawn ... deg from the gaze`, `world: REFUSED ... in view`, `world: road query
steered`, `world: roads: a travellers' draw made Mongol`, `spawn: ... placed at ... (hidden: out of
view|behind the world)`, `spawn: member ... waits for a spot out of view`, and once a minute
`world: in the last minute ...`.
