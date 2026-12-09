# No katana: the game and the mod assuming Jin has one

The owner, 2026-12-09: "Research the main risk, the game (and our mod) assuming Jin has a katana,
so we get ahead of it and build the system how we need it. If we need to decouple it, decouple
it. If we need to build around it, build around it. If we need to stamp out the game's checks and
make our own event system, stamp it out and make our own events."

And the fallback: "If research shows it's too complex for now, gate the big rework for the
stable release, and just spawn armour, a katana and a tanto with Jin when he wakes up on the
island after falling off the bridge."

The opening this is for (the story stamp, `docs/STORY-STAMP.md` on research/story-stamp): Jin
starts unarmed after the bridge, kills the first enemy bare-handed, takes that enemy's weapon and
armour; his own katana is hidden and found hours later.

## The decision and the gate

**Beta (Fri 2026-12-18): Jin wakes with his katana, his tanto and basic armour.** No unarmed
opening, no stashed-gear quest. The full unarmed opening is **gated for the stable release.**

Why, in one line: nothing crashes without a katana, but with none the mod's real hits, punches,
Mushin, Iai, the challenge, Chi-Homura and every counter go silent, and the game itself plans
every button attack, block, counter and paired kill on the katana's ability rows. Making all of
that work through enemy weapons and fists is a rework of the combat layer that cannot be tested
in the headset enough by the 18th (details below).

What is built now (cheap and safe, behaviour unchanged unless `no_katana.txt` exists):

- **Jin's arms** (`src/game/JinArms.h`, `jin_arms_selftest`): one weapon-agnostic state of what
  is in each hand (nothing, the katana, the tanto, an enemy's weapon, a gadget) and what he owns,
  with Equipped / Unequipped / Owned / Lost events on a bus, as the defense events are.
- **The decoupled paths** that read it (below, "What was changed").
- **`no_katana.txt`**, a test mode: the mod behaves as if Jin owns no katana (no draw from the
  hip, the belt's katana and scabbard out of sight, no game katana moves, LB never to the game,
  no katana pull), enemy weapons and fists only. The opening can be tried in the headset without
  editing the save. `tanto` in the file keeps the tanto his.

**The way for stable: build around, not remove.** The game's katana object is never taken out of
Jin's things (no save edit, no inventory removal). "Owned" is the mod's (JinArms `Kit`); the
game's object stays in his things, sheathed and hidden, and lends the game's hit, the ability rows
and the counters. Every place below that needs a katana gets it from that hidden object; every
place that shows one (the belt, the hand, the game's moves) asks the mod's ownership first.

## The game (static analysis of the pinned exe, read only; [static] unless marked)

### What the game does with no katana gadget

- **The button dispatcher** (`+0xB22530`, RE-NOTES "How a reason picks the move") asks Jin's
  carried things in turn, sorted by type (`+0xB15280`), to plan a pressed button through the
  evaluator `+0xB0EDD0`; on a no it says "request failed" (`+0xB15480`) and goes on, and the
  press is used only on a yes. The evaluator bails when the thing is not in his melee component's
  list (`comp+0x40`). **So with no katana thing (type 7), X and Y plan nothing: no light or heavy
  attack, no combo, no counter. No crash: the press is simply unused.** The stealth kills and the
  end of suffering are on the type 5 thing (no joint, the game's hidden tanto) and survive.
- **Stances**: the abilities are asked "on a gadget", and the stance reactions are kind 2 (a
  stance gadget, type 0x3A) in the reaction list (`+0xA87C00`). Jin's stance moves are rows of the
  katana's ability table (`[gadget+0x28]+0x350`); with no katana the stance switch has nothing to
  play. The dive, the dash strike, the perfect-parry counter (`C35806AF...`) and every pair (the
  finishers, the standoff's strike) are katana rows: `SetPairState`'s info carries Jin's katana
  (comp `+0x570`).
- **LB** (the block): the game's block draws its katana (WEAPON-SYSTEM.md "No sheathing in a
  block"). With no katana there is no block of the game's; the attacker's outcome (Blocked,
  Reversed) is decided from the defender's current animation (`+0x86F0F0`), which an unarmed Jin
  never plays: **every enemy hit lands** unless the mod meets it (arm guards, held blades).
- **The damage step**: a hit request carries a weapon object (`+0x871150`), and the mod's own hits
  borrow Jin's (RealHit.cpp). An enemy's weapon in Jin's hand is the enemy's object (its owner and
  side are the enemy's): the game's side check (`+0x847DF0`) would refuse it as a lender.
- **The AI**: enemies plan against the attacker's move (the outcome object), not against a weapon
  check; the `<Weapon>Available` / `<Weapon>Equipped` names (`KatanaAvailable`, `KatanaEquipped`,
  `SwordAvailable`, ... one array at `+0x17A7C78`) are archetype and hero-state tags in the
  behaviour vocabulary. Who reads `KatanaAvailable` for the hero is NOT found; an AI that waits for
  a drawn katana (the standoff's `AllowStandOff`, duels) is the open risk.
- **The game's own unarmed and gear-suppression vocabulary** (script natives, names from the
  exe's string table; functions from the native registrar `+0xE7070..+0x32ADF1`):
  `SUPPRESS_GEAR` (`+0xCF19E0`), `SUPPRESS_ALL_GEAR_EXCEPT` (`+0xCFEC00`), `SUPPRESS_GEAR_CONTEXT`,
  `HERO_HIDE_GEAR_SLOTS`, `SET_GADGET_HIDDEN` / `IS_GADGET_HIDDEN` / `RESET_HIDDEN_GADGETS` (a byte
  per gadget kind at `obj+0x38`, set by `+0xB1E6F0`, which then notifies `+0xB0DDA0(.., 8)`),
  `REMOVE_GADGET`, `DROP_GADGET`, `DROP_WEAPONS` (`+0xCF7740`), `DROP_EQUIPPED_WEAPONS`,
  `TRY_ENSURE_GADGET_STORED` (`+0xCE9920`) / `_EQUIPPED` (`+0xCF7CC0`), `MELEE_GADGET_AVAILABLE` /
  `_EQUIPPED`, `SET_UNARMED_GAIT_SET` (`+0xCF8F80`), `IS_GEAR_ACQUIRED` / `SET_GEAR_ACQUIRED` /
  `GRANT_GEAR` / `DOES_HERO_HAVE_GEAR`, `TRAINING_WEAPON_KIND`. And katana gear variants:
  `SwordKatanaYoung`, `SwordKatanaYoungIki`, `SwordKatanaBroken`, `SwordKatanaSakaiStorm`,
  `SwordKatanaHonjo`, `SwordKatanaYarikawa`. **So the game's story hides and suppresses gear
  rather than removing it** (an unarmed gait set exists for story moments). The registrar's
  name-to-function pairing can be off by one (RE-NOTES "the script VM's natives"); the addresses
  above are leads, not confirmed. Which story beats use them needs the scripts (not decompiled).
- **The save inventory**: the katana is gear (`GEAR_KIND`, `IS_GEAR_ACQUIRED`). Removing it from
  the save is NOT needed and NOT done: the build-around keeps it.

### The game: decisions

| The game's assumption | With no katana | Decision |
|---|---|---|
| X / Y planned on the katana's rows | presses unused, no attack | Build around: the katana object stays (hidden); VR swings do not use X anyway (the mod's real hits) |
| LB draws the katana for the game's block | no block | Stamp out: LB never goes to the game with no katana owned (`arms::MayPassBlockToGame`); the mod's arm guards and held blades meet attacks (DefenseEvents) |
| Finishers, counters, the dive, standoffs, pairs on katana rows | they would show the katana | Stamp out: no game katana move with no katana owned (`arms::MayStartGameMove` / the kit); Mushin's strike is the mod's own (`StrikeMove::Own`) |
| The game's hit needs a weapon object of Jin's | no lender, no hits | Build around: the hidden katana lends (then the tanto, then the last seen: `arms::ChooseLender`) |
| Stealth kills on the type 5 thing | survive | Fine (tanto-gated by the mod already) |
| Gear visible on the belt | the katana shows | Build around: hide its joint (no_katana mode) |
| Who reads `KatanaAvailable` for the hero | not found | Open risk: test the standoff and duels in no_katana mode |

## The mod

Two audits (2026-12-09): `CameraProbe.cpp`, and every other file. Nothing crashes with no katana
object: every lookup returns 0 and logs. What happens instead:

### What breaks with no katana object (or with one never drawable)

1. **Real hits' lender** (RealHit.cpp `Meet` :2684, `MeetProp` :2262, `RayHitOn` :3476,
   `IaiCut` :3827, `BluntTarget` :6070): the hit is "the katana's" through `FindKatana`, the only
   fallback `g_seen` (set only by a button attack). With no katana object **no blade, prop, blunt
   or punch hit lands**, Mushin's dash, the standoff chain, the parry kick, Ghost Host, Iai and the
   challenge's flash all fail. Every weapon's damage is the katana's plain hit times its share
   (tanto, foreign, blunt, fist). **Decouple** (one lender rule) **and build around** (the hidden
   katana keeps lending, so the shares stay right; the tanto object, type 6, reads 20 against the
   katana's 25, so a tanto lender would apply the tanto's share twice: only a fallback).
2. **The game's asks of the katana** (`AskDive` :1086 for Mushin's dive, the dodge counter, the
   tanto impale, Iai's counter, the parry kick probe; `fakeattack::Begin` :1398/:1497 telling
   enemies a swing comes; pair reactions `g_katana` :824): all need the katana object's rows.
   **Build around** (the hidden katana), and with no katana owned the moves that SHOW the katana are
   refused (below).
3. **Mushin** starts by a kick with the left grip on the katana's scabbard (`Mushin.h:683`), and
   its draw-cut needs the katana held (`:671`, `in.held` from the katana's draw machine,
   CameraProbe :3386). **Decouple the draw-cut** (any blade in a hand: `bladeInHand`); the start
   gesture has no scabbard to hold with no katana: **gated for stable** (a new gesture: the tanto's
   sheath, or a stance with an enemy sword).
4. **Iai** is the katana's draw from the scabbard (`freed`, Sliding to Held, CameraProbe :3413).
   With no katana there is no draw. **Gated for stable** (the tanto's draw as an Iai, or none);
   its `held` follow-up reads any blade now.
5. **The challenge** starts from the katana's scabbard (`ChallengeGame.cpp:200 ThumbRest`); once
   running any blade's draw counts. **Gated for stable** with Mushin's gesture.
6. **Chi-Homura** is the katana class only (`CameraProbe :3437`, `ChiHomura.h PoseOf`), its
   effects on `FindKatana`'s object. **Gated for stable** (a class test exists; the entity must be
   the held object).
7. **Defense events' weapon** (`BlockHit.cpp:117`): the main hand's weapon defaults to the katana
   until a blade is fed; a fist-only Jin's game slow-motion events said "katana". **Decouple**:
   with the arms state fed and no blade in a hand, the hands.
8. **Blood and the wipe** (`WeaponBlood.h:82` the katana's profile is "the hit weapon";
   `GashGame.cpp:225 BladeThing`; `KatanaEnds`): keyed to the katana object that lent the hit.
   With a hidden katana lending, an enemy sword's cut would bloody the hidden katana. **Decouple**
   needs the foreign weapon's own blood profile (none yet: `BladeId::Foreign` has no profile).
   For now: unchanged (the foreign weapon does not bleed; the katana's blood shows only on the
   katana). Stable: give the foreign blade its profile.
9. **The draw machine** (CameraProbe `DriveDraw` :2852, NativeDraw): works from joints (592 the
   belt, 637 the hand, 639 the scabbard in hand), not the object. With a katana that is hidden
   the hands still grab an invisible hilt and scabbard at the hip, and press the game's draw.
   **Stamp out** in no_katana mode: no grips, no thumb, no draw press, no reach (`arms::
   MayDrawFromHip`), so the tanto, gadgets and fists near the hip are never beaten by a ghost hilt.
10. **The belt**: the katana and its scabbard hang on joint 592 (the tanto on 594). **Build
    around** in no_katana mode: joint 592 is collapsed (zero scale) at the end of the pose, after
    everything that reads it.
11. **The buttons** (`xr/SwordButtons.h`): LB, X and Y go to the game when the katana is out; a
    double press of X or Y draws it. **Stamp out** in no_katana mode: the sword is "stored and not
    drawn" for the buttons, the double press too.
12. **The game's own draws** (a standoff, a finisher, the game's block): in no_katana mode
    `OnSwordTimer` puts a drawn katana away at once.
13. **The force pull, the finder, the grab core** (CameraProbe :8595, :9476 `GrabShadow`): the
    katana and scabbard are always "in their slot". **Stamp out** in no_katana mode: absent.
14. **Small**: `CombatArbiter` (any blade, fists never warn enemies), `xr::BladeInHand` (a
    foreign weapon is no blade for LT), `VrMenu Busy.sword`, `EnemyDefend HitTag` (the lender's
    rows): fine with the hidden katana; listed for stable.

**Fine** (no change): Gear's floor scale, ForeignWeapon (lets go when the katana comes), Kage-Kubi
(tanto-gated), the standoff probes, NativeFinisher, FistGate (per hand), the tanto latch
(inert with no katana in a hand), the weapon table's data rows.

### What was changed (feat/no-katana)

- `src/game/JinArms.h`: the arms state and events; `no_katana.txt` (`ParseMode`, `KitFor`); one
  pure function per decision (`DefenseWeaponOf`, `ChooseLender`, `MayDrawFromHip`, `ShowOnBelt`,
  `MayStartGameMove`, `MayPassBlockToGame`, `MayPull`, `StrikeReady`, `Bleeds`).
- CameraProbe `PoseFingers` feeds the state every image (each hand: the katana, the tanto, an
  enemy's weapon with its type, a taken gadget) and logs each event (`arms: #3 equipped an enemy's
  weapon (right hand, tag 8)`).
- RealHit: one lender for all five sites (`FindLender`: the katana's object, the tanto's, the last
  seen; `real hit: the hit's lender is ...` once per change); no game katana move with no katana
  owned (finishers, Mushin's dive or X: its own hit instead).
- BlockHit: the defense events' weapon is the hands when the state says no blade is in a hand.
- Mushin: the draw-cut takes any blade in a hand (`FocusInput::bladeInHand`).
- `no_katana.txt` (read with the other switches, listed in the launcher's development switches
  and the uninstaller): the kit (Lost events); the draw machine's grips, thumb, stow, draw press
  and reach off (`DriveDraw`); no double press of X or Y draws (`SwordButtons.h noKatana`,
  `native_draw_selftest`); the grab core's katana and scabbard (and tanto and sheath, unless
  `tanto`) absent; the tanto's take refused unless `tanto`; joint 592 (and 594) collapsed at the
  pose's end (`HideUnownedOnBelt`); the game's put-away timer 0 (`OnSwordTimer`); LB never to the
  game, the player's or the mod's (`input::SetNoGameBlock`).

Not done (stable): Iai, the challenge and Chi-Homura still start only from the katana's scabbard;
the dodge counter, the tanto impale and the parry kick still ask the katana's dash (the hidden
object lends it: the dash may show the katana in no_katana mode, untested); blood on an enemy's
sword (no profile); `CombatArbiter`, `xr::BladeInHand`, `VrMenu Busy.sword` read the old katana
or tanto state; the left hand's dual-wield draw of the tanto from the sheath is gated, the left
hand's own pass and catch paths are not.

## To test in the headset (no_katana.txt in the game folder)

1. Load a save: the log says `arms: no_katana.txt: Jin owns no katana (and no tanto)`, then
   `arms: #1 lost the katana`, `#2 lost the tanto`. No katana or scabbard on the belt.
2. Grip at the hip: nothing is drawn, the hand closes into a fist; LB does not draw.
3. Punch an enemy: it lands (`real hit: the hit's lender is the katana's object`, the hidden one).
4. Kill one, take his sword (`enemy_weapons.txt` take): `arms: equipped an enemy's weapon (right
   hand, tag 8)`; cut: hits land; no finisher starts (`finisher: ... no katana owned`).
5. Block his attack with the sword: the defense event says "an enemy's weapon"; with empty hands,
   "hands".
6. Mushin (with the katana in a normal save, then started and a foreign blade taken): the
   draw-cut fires with the enemy's sword.
7. Without the file: everything as before.

Risks: the collapsed joint 592 is untested (if the game draws the scabbard from another joint, it
shows); a standoff or duel may wait for a katana draw (`KatanaAvailable`); a tanto lender would
apply the tanto's share twice (only if the katana object is ever missing).
