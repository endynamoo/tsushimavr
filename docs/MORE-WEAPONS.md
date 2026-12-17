# More weapons: spears, heavy weapons, shields and throwing (research, 2026-12-11)

Research only: no source was changed, nothing was built or deployed, the game was not started.
Read from `origin/main` 9d616a4 (worktree `build/housekeeping/build/moreweapons`, branch
`research/more-weapons`). Paths are under `src/game/` unless they say otherwise.

**The owner (2026-12-11):** "Research how we can add weapons". From 2026-12-10: Jin force-pulls
and fights with enemies' swords, "Just their swords right now. We're gonna add more weapons later."

Builds on, and does not repeat: `captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md` (the E0 to E7
plan: how an enemy weapon object is moved, taken and released), `docs/WEAPON-SYSTEM.md` (grips,
anchors, grip roles, two hands, W1 to W4, "Enemy weapons inherit the weapon system"),
`docs/DUAL-WIELD.md`, `docs/TANTO.md`.

Marks: **[live]** seen in the game's log; **[code]** read in this repo; **[exe]** read from the
installed `GhostOfTsushima.exe` (read only, a table of string pointers); **[public]** a cited public
source; **[lead]** fits, not proven; **[decide]** needs the owner.

Clean room: this repo, the owner's own logs, the installed exe read as data, and public pages
(cited). No other mod's code.

---

## 0. The answer in brief

1. **The game's weapon type enum is now read in full** [exe]: 80 names at `.data +0x17B7830`
   (section 1). The melee weapons enemies carry are: Katana 7, Saber 8 and Saber2 9, Spear 15,
   Halberd 16, Shield 17, HeavyShield 18, Mace 33, HookSword 44/45, GrenadierDagger 46, FireLance 47,
   Pike 48, EliteSword 49, HeavyAxe 50, Glaive 53, Torch 54, Buckler 56, BladeStaff 59. Ranged and
   thrown: MediumbowMongol 19, **LongbowMongol 20** (the "archer's, type 20, not in the table" of
   the `eweapon:` lines), GrenadeMongol 21, Blowdart 27, ThrowingDaggerMongol 52.
2. **Handled today:** the sword class only (7, 8, 9, 49: `ForeignWeapon.h kClasses`). Seen in the
   logs and pullable but not takeable: Halberd 16, Spear 15, Pike 48, Mace 33, the bow 20, shields
   17 and 56.
3. **Recommended first weapon: the pole class, starting with the halberd (16) and the spear
   (15), then pike 48, glaive 53 and bladed staff 59 by the same row.** Why:
   - they are the most common non-sword drops (Spearman, Halberdman, Pikeman, Bandit/Pirate
     Spearman; type 15 was the target's weapon 71 times in one guard log, more than the saber);
   - everything else is in place: the enemy weapon take (E3), grab anchors, grip roles, two
     hands, the thrust detector (`Swing.h kThrust`), the pole geometry the block and parry code
     already uses (`BlockHit.cpp` poles over 150 cm, `PoleParry.h`, `EnemyGuard.h` 80 cm guard);
   - it is the biggest change in feel for the least new code: reach, two-handed thrusts, and the
     game's own Wind-stance matchup [public];
   - the risks (a 2.5 m object near the head and walls) are the collision layer's job, which
     already stops held weapons.
4. **Stages** (section 6): **P1 poles** (about 3 to 4 days) → **P2 heavy/blunt** (mace 33, heavy
   axe 50: about 2 days) → **P3 shields** (17, 18, 56 in the off hand: about 3 days) → **P4
   throwing** (spears, axes, daggers: about 2 days) → later: hook swords, torches, bows.

---

## 1. The catalogue

### 1.1 The game's weapon type enum [exe]

The type of a carried thing is `[[thing+0x28]+0x330]` (RE-NOTES "Jin's things"); its names are
the string pointers at `.data +0x17B7830` (`docs/GADGET-RENDER-PLAN.md` 1.1, which read the first
few). All of them, read from the installed exe (build v1053.9.1110.1020):

| # | Name | # | Name | # | Name | # | Name |
|---|---|---|---|---|---|---|---|
| 0 | Ultimate | 15 | **Spear** | 30 | Boar | 45 | **HookSword2** |
| 1 | BrutalStance | 16 | **Halberd** | 31 | Snake | 46 | **GrenadierDagger** |
| 2 | QuickFire | 17 | **Shield** | 32 | Bear | 47 | **FireLance** |
| 3 | Carry | 18 | **HeavyShield** | 33 | **Mace** | 48 | **Pike** |
| 4 | Challenge | 19 | **MediumbowMongol** | 34 | Wolf | 49 | **EliteSword** |
| 5 | StealthKill | 20 | **LongbowMongol** | 35 | Flute | 50 | **HeavyAxe** |
| 6 | Tanto | 21 | **GrenadeMongol** | 36 | SpiritBow | 51 | Banner |
| 7 | **Katana** | 22 | Interact | 37 | HeroEmote | 52 | **ThrowingDaggerMongol** |
| 8 | **Saber** | 23 | Heal | 38 | NpcEmote | 53 | **Glaive** |
| 9 | **Saber2** | 24 | Focus | 39 | RoleAbility | 54 | **Torch** |
| 10 | Mediumbow (Jin's) | 25 | GrappleRope | 40 | Oni | 55 | LegendsInvestment |
| 11 | Longbow (Jin's) | 26 | Dog | 41 | KatanaSaya | 56 | **Buckler** |
| 12 | Throw | 27 | **Blowdart** | 42 | TantoSaya | 57 | Dodge |
| 13 | Quiver | 28 | Whistle | 43 | SaberSheath | 58 | NpcWeaponSwitch |
| 14 | Lantern | 29 | Warhorn | 44 | **HookSword** | 59 | **BladeStaff** |

(60 to 79 are mode and mission flags: HardEnemies, LethalEnemies, wave counts, Hwacha, EyesOfIyo,
RightHand 77, LeftHand 78, Storage 79.) Bold: an object an enemy can hold.

**Corrections for the code** (done in P0, `feat/weapons-p0`: one table, `src/game/WeaponTypes.h`,
that `TypeName`, `IsWeapon`, `IsShield` and `Recoil.h ClassOf` all ask; `weapon_types_selftest`): `EnemyWeaponProbe.h TypeName` calls 20
"an archer's (20, not in the table)": it is `LongbowMongol`. 19, 21, 27, 46, 47, 52 and 54 have no
name there, and `Recoil.h ClassOf` / `EnemyGuard.h IsWeapon` do not know 46, 47 or 54 (the
default puts them by length).

### 1.2 What dying enemies carried [live]

From the `eweapon:` lines of the ten `tsushimavr*.log` of 2026-12-10 (enemy_weapons.txt `take`).
Joint 632 is the right hand (every drawn melee weapon), 634 the left (the bow, the shield), 8 and
4 the hips.

| Archetype (AnimalKind.h) | His things at death | Drawn | Length (box Z) |
|---|---|---|---|
| 0 Skirmisher | Saber 8 (632), Warhorn 29 (joint 8, 23 cm), NpcEmote 38, SaberSheath 43 (joint 4), ThrowingDaggerMongol 52 | Saber 8 | 91 cm |
| 1 Shieldman | Saber 8 (632), **Shield 17 (634, 62 cm)**, Warhorn 29, NpcEmote 38, SaberSheath 43 | Saber 8 | 91 cm |
| 3 Archer | Saber 8 (joint 8, sheathed), Quiver 13, **LongbowMongol 20 (634)**, Warhorn 29, ... | Bow 20 | 165 cm |
| 10 Brute | Warhorn 29, **Mace 33 (632)**, NpcEmote 38, ThrowingDaggerMongol 52 | Mace 33 | 183 cm |
| 27 Halberdman | **Halberd 16 (632)**, Warhorn 29, NpcEmote 38, ThrowingDaggerMongol 52 | Halberd 16 | 255 cm |

Other lengths seen: Spear 15 262 and 268 cm (`guard: its weapon of type 15 (262 cm long)` 71
times in `captures/2026-12-01/guard-c5c34afe.log`), Pike 48 268 cm, Buckler 56 34 cm, Saber2 9 91
cm, a pole of 187 cm (`parry: a weapon 187 cm long (-22 to 165)`, a halberd or glaive).

What the logs say about each dropped weapon:

- **Every drawn weapon falls Dynamic at the death**, with the game's own drop: `parent 0, joint
  -1, attached 1 ... motion kind 2; moving 222 cm/s ... let go at N s, Dynamic at N s`, then `at
  rest at 5.15 s`. The halberd, mace and bow behave as the saber does.
- **Their handle is their origin** and the box runs both ways: a pole's origin is near its
  middle (`-115 to 140`, `-126 to 142`), the 187 cm one's near its butt (`-22 to 165`).
- **They despawn** between 11 s and 273 s after the death (`(type 16) GONE at 30.82 s`, `(type
  33) GONE at 30.23 s`, `(type 8) GONE at 272.75 s`, several at about 165 s together): the game's
  own cleanup. E3 already ends a take cleanly on a despawn [code]; a held weapon's lifetime under
  the game's cleanup is a probe question (section 6, P1 probe).
- **Only the drawn weapon drops.** A sheathed saber (the archer's, joint 8), the warhorn and the
  sheath stay on the body. Taking those would mean detaching them first (`DROP_GADGET`
  `+0xB0C490(holder, kind)` does it per kind [static]): later, if ever.

### 1.3 By enemy class [public + code]

Sucker Punch built the fights around four archetypes and four stances: swordsmen (Stone),
shieldmen (Water), spearmen (Wind) and brutes (Moon) ([Android Central][ac], [Sportskeeda][sk]);
spearmen "use long piercing and sweeping attacks" and brutes "wield heavy weapons" and can be
staggered by a kunai ([Fextralife: Enemies][fx], [Brute Warrior][fxb]); shieldmen need heavy
attacks to break the guard ([Fextralife: Shieldmen][fxs]). The game's archetype table
(`AnimalKind.h`) names the rest: DualSword (two weapons: HookSword 44 and 45, and the Eaglemaster's
double sword), FireLancer (FireLance 47), Grenadier (GrenadierDagger 46 and GrenadeMongol 21),
Pikeman (Pike 48), HeavyAxeman (HeavyAxe 50), Sniper and Archers (bows 19 and 20), the Oni
(Iki Island: OniBrute, OniShieldman, OniArcher, OniBerserker), and the Khan's glaive
(`khan_glaive_geom`, captures 1.5).

| Our class | Types | Carried by | Status |
|---|---|---|---|
| Sword | 7, 8, 9, 49 | Skirmisher, Samurai, Ronin, EliteSwordman, bandits, pirates, Archers (sheathed) | **done** (E3, `kClasses`; headset: forward/reverse grips untested) |
| Dual / hook sword | 44, 45 | DualSword, DualSword2, Intro/PirateDualSwordman | **row** (2026-12-15, one-hand, one taken at a time) |
| Pole | 15, 16, 48, 53, 59 | Spearman, Halberdman, Pikeman(2), Bandit/PirateSpearman, the Khan | seen and pullable, **not takeable** |
| Fire lance | 47 | FireLancer | **row** (2026-12-15, a two-hand pole, 268 cm; its fire is the enemy's, not the weapon's) |
| Heavy (blunt / chopping) | 33 mace, 50 heavy axe | Brute, HeavyAxeman, OniBrute, BloodBrute | seen (mace 183 cm), not takeable |
| Shield | 17, 18, 56 | Shieldman, HeavyShieldman(2), SpikeShieldman, Warlord/Oni/Bandit/Pirate Shieldmen | seen (17 62 cm, 56 34 cm), not takeable |
| Dagger | 46, 52 | Grenadier; most Mongols carry 52 (box: none) | 46: **row** (2026-12-15, one-hand, its blade down the fist: turned round); 52 has no model (ammo, like Jin's kunai) |
| Torch | 54 | night patrols [lead] | **row** (2026-12-15, one-hand, wood, blunt); not seen in logs |
| Bow | 19, 20 | Archer, Sniper, Fire/Poison/Oni Archer | seen (20, 165 cm); Jin has his own VR bow (`VrBow.h`) |

Legends (the co-op mode) is online multiplayer and out of scope (AGENTS.md); its Oni enemies in
the single-player Iki story are in the table above.

---

## 2. What each class needs

The weapon system makes a class a row of data (`ForeignWeapon.h ClassSpec` → `weapon::WeaponDef`).
Below, what the row must say and what new mechanism (if any) the class brings.

### 2.1 Poles: spear 15, halberd 16, pike 48, glaive 53, bladed staff 59

| Need | What it is | Exists? |
|---|---|---|
| Hands | two on the haft; one hand works (a short "choked" hold at the balance point), two is the real use | `TwoHand.h` handle span + grip roles [code]; for a pole the span is the whole haft |
| Grip points | `anchors`: the haft from `low + 10` to `high - head` as one long anchor; the origin (its middle, where the enemy's hand was) as the default place | `GrabAnchor` up to `kMaxAnchors` [code] |
| Grips | forward only to start (the head away from the body); reverse = the head behind (a butt strike), later | `GripPose[2]` |
| Contact | **the point** (thrust: the last 10 cm), **the edge** of a halberd/glaive head (cut: `high - 45` to `high`), **the haft** (blunt, a shove or a block) | swing points from the box [code]; thrust detector `Swing.h kThrust 15 cm, kThrustHand 11 cm` [code] |
| Reach | 1.3 to 1.9 m past the front hand; enemies at 2 to 3 m are reachable | from the box, no special code |
| Mass | 1.25 (Recoil.h `Mass(Pole)`); a halberd 1.4 | `NativeWeight.h` both-hands share 0.6 makes two hands feel right [code] |
| Damage | thrust 1.2 of the katana's hit, a halberd's cut 1.1, the haft 0.4 (no blood); the hits-to-kill floor applies to all (`HitsToKill.h`) | `foreign` scale in `RealHit` [code] |
| Blocks | the haft between the hands as the guard segment, ±80 cm | `BlockHit::Update(hilt, tip)` takes any segment [code] |
| Parry | a pole across the attacker's blade: as the sword's `BladeBlock.h` rules, with the haft as the blade | yes |
| Sounds, sparks, blood | the game's per-material contact sounds come from Jin's katana as the hit's game weapon today; sparks (`ContactSparks.h`) and blood (`WeaponBlood.h`) take any segment. The head bloodies, the haft does not | yes, per segment |
| Holster | none on Jin's body; the game has no spear slot. Drop it (or plant it upright: the katana's stick point first in earth and wood, `weapon_physics.txt`), or keep one long weapon on the back later | drop: yes; back slot: section 2.5 |

### 2.2 Heavy and blunt: mace 33, heavy axe 50

- **Hands:** two (a 183 cm mace); one hand allowed but slow (mass 1.7, `NativeWeight` trails it).
- **Contact:** the head only (`high - 30` to `high`). The mace is **blunt**: no cut, no
  dismemberment, no blood trail; the heavy axe cuts.
- **What a blunt hit does:** the game's damage call has **no cut/blunt/pierce type**. A hit is
  `+0x875510(weapon, target, kind)` with Jin's katana as the game weapon [static, RE-NOTES], and
  the request carries **reaction flags** (`+0x82B3A0` names: 0x2 Stumble, 0x4 Trip, 0x800000
  DebuffStagger, 0x1000000 DebuffKnockDown, 0x80000 IgnoreAp, 0x4000000 DebuffBleed, ...) and
  the move's ability key (light or heavy, `HeavySwing.h kLightKey/kHeavyKey`). So "blunt" is
  made of what the mod already drives:
  - every landed mace hit is told as **heavy** (`kHeavyKey`): it wears the guard and breaks a
    shield's guard at once (`HeavySwing.h BreaksGuard`, `Broken.h`), as the game's own Moon stance
    does to brutes and shields [public];
  - a stopped (blocked) mace swing still **wears the guard** as a heavy one does (`HeavySwing.h BlockedWear`);
  - a lead to test: the request's Stumble or DebuffStagger flag for a big swing (RE-NOTES: the
    blocked tag `0x0027FF8070A4ED1C` already plays his staggering hit [live, bout 34]).
- **Sounds:** the katana's contact sounds would ring like steel on a mace's wood/iron head. A
  blunt contact should play a duller game sound; finding it is a probe item (`GAME-SOUND.md`'s
  method), else keep the katana's.

### 2.3 Shields: 17 (Shield, 62 cm), 18 (HeavyShield), 56 (Buckler, 34 cm)

- **Hand:** the off hand only (the game hangs them on joint 634, the left hand); the main hand
  keeps the katana or another one-handed weapon.
- **No real hits** (damage 0), or a shield bash as a blunt shove (later).
- **A block surface, not a segment:** a disc of radius `box/2` around the hand, facing the
  forearm's outside. `BlockHit::SetHeldGuard(from, to)` takes a segment today [code]; a shield
  needs a disc (or two crossed segments as a stopgap). A held shield blocks without LB timing:
  any enemy blade or arrow crossing the disc is blocked (arrows: `ArrowDeflect.cpp` with the
  disc).
- **Wear:** a block on a shield costs the player less (the shieldman's own advantage); a heavy
  enemy attack (red, unblockable) still goes through, as the game's rules have it.
- **The frame is unknown:** shields' boxes were 62 and 34 cm along Z; which way the face points
  in the object's frame is a probe item.

### 2.4 Throwing: spears, axes, daggers

- The release already throws any held weapon (`ThrowRelease.h` W4: the hand's fitted velocity
  and spin) and the game's physics flies it [code]. What is missing is the **hit in flight**: a
  thrown object meeting an enemy does nothing today.
- Needed: while a released weapon flies above a speed (say 600 cm/s), cast its tip segment each
  image (as the swing rays do) and make a real hit at the first person met, the throw's speed as
  the power; then let it fall (or stick: the ground stick, and for a spear in a body, attach it to
  the hit joint, later).
- A thrown spear tip-first: the throw keeps the hand's spin; a spear should fly point-first
  (zero its spin about X/Y on release, keep the roll).
- Daggers 52 have no mesh (ammo, as Jin's kunai): thrown daggers are the kunai feature's, not
  this one.

### 2.5 Holstering and switching

- **One foreign weapon per hand** (today's rule) and drawing the katana into that hand drops it
  [code: E3].
- **Where it lives on Jin:** the game gives Jin slots only for his own things (katana, tanto,
  bow, quiver). A foreign weapon held in neither hand is dropped (today) or **planted** (a pole or
  sword let go point-down near the ground sticks, as the katana does). A back slot (one long
  weapon across the back, parented to the chest joint 10 by writing the object's `+0x38`/`+0xF0`
  as the katana's joint move does) is a later item; it needs Jin's object as the parent, which
  nothing writes yet [lead].
- **The despawn:** a held or planted weapon is still the game's object and its cleanup may take
  it. Probe it (P1).

### 2.6 What breaks with a non-katana weapon

Today a foreign weapon is "tanto-like" [code: `RealHit.cpp` `g_trackForeign`]: its own damage,
**no game moves**, so:

- **Finishers, counters, executions:** off (`!(g_trackForeign > 0.0f) && g_finishers` at
  `RealHit.cpp:3721`): the game's animation would show the katana. Keep it so.
- **Assassinations (Kage-Kubi, backstabs):** `kagekubi::Blade::Other` for a foreign weapon
  [code]. A spear backstab is fine as a plain real hit; no game assassination.
- **Mushin, Chi-Homura:** skills of the katana class (`ChiHomura.h`: "a skill of the katana CLASS,
  not of one sword") [code]. Not on foreign weapons.
- **Stances, Ghost stance, the heavy/light keys:** the fake attack still tells foes Jin attacks
  (light or heavy), fine for any class.
- **Dismemberment:** cutting heads only (`Dismember.h`); a mace never dismembers.
- **The weapon's own hit amount** (`info+0xA6`) is tuned against Jin's health: never used, as now.

---

## 3. Two-handed weapons in VR

The owner's rule (2026-12-01, WEAPON-SYSTEM "Grip roles"): **the first hand is the REAL grip, the
second a FAKE one that never steers**. That is right for a sword (the support hand only makes it
lighter). For a pole it is wrong: a spear's line **is** the line through both hands; holding it at
one hand and posing the other on it makes a 2.6 m pole swing round the main wrist.

**Proposal [decide]:** a per-class trait `steersWithBoth` (poles and heavies only, off for swords
and the tanto). With it:

- **The axis:** the pole's Z = from the rear hand to the front hand (whichever is REAL, the line
  is the two palms'); the roll from the REAL hand (its palm normal), so turning the main wrist
  turns a halberd's blade.
- **Roles stay:** the REAL hand still owns take, drop, throw, sheathe; the FAKE hand only adds the
  second point. Either hand letting go → one hand again (the existing glide, 0.25 s), the pole
  hanging from the REAL hand at its grip, its axis eased back to the hand's own.
- **The haft slides through the off hand:** the off hand's place along the haft is re-read each
  image as the projection of its palm on the axis (clamped to the anchor span), so a thrust
  (main hand pushing forward) slides the haft through the front hand, as a real spear does. With
  the grip held softly (the analog grip under a threshold, as the katana's hilt slide `slides`),
  the main hand may slide too: choke up or reach long.
- **Pivoting through the off hand:** a sweep where the front hand stays and the rear hand swings is
  a lever; with the two-point axis it just works (the head moves `L_head/L_hands` times the rear
  hand's motion). Swing speed for damage is measured at the head points, as the swing code does
  for any blade.
- **One-hand fallback:** a pole in one hand is held at its balance point (the origin) and weighs
  more (`NativeWeight` one-hand share).
- **Comfort:** the haft must never pass through the head: `SwordBody.h` already stops held blades
  at Jin's body; the pole spec gives it a 260 cm length and a haft radius.
- **The log:** `two-hand: the halberd right + left at -38.0 cm (axis from both hands; the main at
  0.0)`; `pole: thrust 1830 cm/s, the point 152 cm past the front hand`.

---

## 4. Shields and throwing as later items

- **Shields (P3):** off hand only, a block disc, no hits; a shield bash later. A shield and a
  sword together is the shieldman's own style (Water stance's matchup, [Fextralife][fxs]).
  The disc needs `SetHeldGuard` to take a disc, and the shield's facing in its frame (probe).
- **Throwing (P4):** in-flight hits for any released weapon above a speed, spear point-first; a
  thrown spear stuck in a body is later (attachment to a joint). Daggers 52 and the kunai are the
  gadgets' path.

---

## 5. Risks

- **Grip roles:** `steersWithBoth` changes the owner's verified rule for one class. Behind a
  switch word, swords untouched.
- **Length:** a 2.6 m object near the head and in walls: the collision layer stops held weapons
  (WEAPON-SYSTEM "The collision layer"); the pole spec must give it a haft radius and length.
- **The enemy weapon's own collision parts:** rays must ignore the held one (E3 does for swords).
- **Despawn while held:** handled as for swords (the take ends), but a held spear vanishing mid
  fight is bad; the probe says how often.
- **Ownership:** the dead enemy is still the weapon's holder (`+0x5A8`): blocks and kill credit
  must keep treating it as Jin's (E3 rules) [code].
- **Balance:** the hits-to-kill floor makes every class kill in N strikes; reach makes the spear
  stronger, so its thrust bonus should be small (the floor, then power).

---

## 6. Staged plan

Each stage is one `feat/` branch and PR, all selftests passing, one recorded bout, `untested`
until the headset says so. Switch: the existing `enemy_weapons.txt` gets one word per class
(`take` = swords, as now; `poles`, `heavy`, `shields`, `throw`), so a class can be turned off
alone; the shipped default (ShippedDefaults.h) turns each on after its bout.

### P0 (half a day, with P1): the table and the probe

- `EnemyWeaponProbe.h TypeName` from the full enum (section 1.1); `Recoil.h ClassOf` and
  `EnemyGuard.h IsWeapon` gain 46, 47, 54; a `weapon_types_selftest` row per enum value.
- Probe lines (read only): for a held foreign weapon, `eweapon: W (type T) still mine at N s` /
  `GONE while held at N s`; for shields, the box on all three axes (the face).

### P1: poles (spear, halberd, pike, glaive, bladed staff), about 3 to 4 days

**Built 2026-12-11 (`feat/weapons-p1`), untested in the game.** The owner: "we'll use the same
system for weapon handling": a pole is rows of data in the katana's weapon system, no new handler.

- `ForeignWeapon.h kClasses`: rows 15, 16, 48, 53, 59 (head 30/45/25/50/40 cm; cut 0.8/1.1/0.7/
  1.1/1.0, thrust 1.2/1.0/1.2/0.9/1.0, haft 0.4 of the katana's hit; mass 1.2/1.4/1.3/1.3/1.2;
  meet reach 25 cm; forward grip only). `MakePole`: the haft (butt + 10 cm to the head) is the
  handle and one long grab anchor; held at the origin (the enemy's fist) or where the hand
  closed; swing points from just ahead of the hand to the tip. Assumed: the head is at +Z (the
  box's high end), as a sword's tip.
- `enemy_weapons.txt`: `take` now takes poles too; `nopoles` keeps it to swords (`Takeable(type,
  poles)`, `GatherLent`, `AskTake`).
- `Weapon.h WeaponDef`: `steersWithBoth`, `headFrom`. `TwoHand.h`: `SlideSpot`, `TwoHand::Slide`,
  `BothPalmsFrame` (the line through both palms, the real hand's roll and place kept).
  `CameraProbe.cpp PoleTwoHand`: the same `TwoHand` machine on the held pole; the support hand is a
  fake grip for every other gate (`g_poleSupport` in `FakeGripHand`).
- Hit zones: `ForeignWeapon.h SharesOf` (per swing point: head cut, point thrust, haft shove) →
  `realhit::SetBlade(..., &shares)` → the real hit multiplies by the zone's share and logs
  `foreign: a thrust does X (the katana's Y, times 1.20: the point, point 8)` or `foreign: the
  haft meets: a shove ... (no edge)`.
- Highlight: a loose pole lit along its haft (`LitRange`).
- Not yet: the haft's hit still bleeds and may dismember (the blood and dismember paths are not
  told the zone); the main hand is not turned to the haft's line (the fist lies along the hand's
  own way); handing over to the support hand when the real one lets go (it drops).

**P1b, 2026-12-11 (`feat/weapons-p1b`), untested in the game.** The owner, from the headset:
"Spears were missing collisions as well when I tried it earlier, we should check the halberd as
well." Log of that bout: `foreign: TOOK 4E8A0CD0000 (an enemy's spear, type 15, box -126..142,
268 cm)` and `two-hand: an enemy's spear right + left at 37.1 cm along the haft`, with no
`swordbody:`/`swordtouch:` line for it: held enemy weapons were placed from the player's hand
and never went through the katana's stops.

- **The same stops as the katana** (`CameraProbe.cpp StopForeign`): a third touch slot
  (`kForeignSlot`) for `TouchSword`/`TouchSwordWorld` (walls, rocks, trees, the ground: the
  BladeTouch rays along the whole shape, butt to tip) and `StopSwordAtBody<kForeignSlot>` (his
  body, his scabbard and sheath; a pole never "goes in" a scabbard). Both now take the weapon's
  own frame. PoseForeign gives the frame in the holding hand's joint (both palms included); the
  next image's arms build it from the player's hand, stop it, move the real hand (by the stops)
  and a pole's support hand (`ForeignWeapon.h RigidDelta`, `MoveByDelta`), and PoseForeign
  places the weapon by the same change. The contact buzz goes to the hands that hold it.
- **Shape**: `BodyShapeOf`, a pole's whole length (the butt too), haft radius 2 cm, the head as a
  blade; `TouchShape` already runs butt, hand, head start, head, tip.
- **Meeting enemies**: a pole's swing points (`SwingZ`) now run from 5 cm in from the butt (five
  along the haft) to the tip (four in the head), so real hits and blocks follow the whole pole:
  the haft shoves at 0.4, the head cuts, the point thrusts.
- **Which end is the head**: still assumed the box's high end (no log line can tell). If the
  headset shows the butt ahead of the hand, `enemy_weapons.txt` `pole_head low` turns every pole
  round (`FlipFrame` at the game's object: the take, the glide's start, each write), no rebuild.
- Live checks: the pole stops at walls, trees and the ground and at Jin's torso and legs (log
  `swordtouch:`/`swordbody:`/`collide:` lines); BladeTouch lets go at 60 cm of any point
  (`kMost`), which a 140 cm reach past the hand may reach quickly; the support hand stays on the
  haft while it is stopped.

- **Data:** `kClasses` rows for 15, 16, 48, 53, 59: damage 0.9 (thrust 1.2, halberd cut 1.1),
  mass 1.25 (halberd 1.4), forward grip, `handle` = the haft, one long anchor, the head's swing
  points from `high`, `meetReach` 25 cm.
- **Mechanism:** `WeaponDef` gains `steersWithBoth` and `headFrom` (cm: where the head starts);
  `TwoHand.h` an axis-from-two-palms pose for such defs; the off hand's place re-projected each
  image (haft slide); real hits mark a thrust (`Swing.h` thrust) on the head and scale it.
- **Selftests:** `foreign_weapon_selftest`: every pole row makes a def whose anchor spans the haft
  and whose swing points lie in the head; `two_hand_selftest`: the axis from two palms, the slide
  clamped to the span, one hand back on a release, swords unchanged by the trait.
- **Log lines:** `pull: the right grip takes enemy weapon W (type 16, halberd, 255 cm): forward
  grip, at 0.0 cm on the haft (-126 to 142)`; `two-hand: the halberd right + left ... (axis from
  both hands)`; `foreign: a thrust does X (the katana's Y, times 1.20)`; `foreign: the haft
  meets (no blood)`.
- **Bout:** kill a halberdman and a spearman, pull the pole, two hands, thrust at the next
  spearman, sweep, block a sword with the haft, drop it, pull it back.

### P2: blunt and heavy (mace 33, heavy axe 50), about 2 days

- Rows (mass 1.7, damage 1.4, head `high - 30`), a `blunt` trait: no blood, no dismemberment,
  every landed hit told heavy (guard wear, shield break), a heavier `BlockedWear`; the stagger
  flag tried behind a word (`stagger`).
- Selftests: blunt never bloodies or cuts; heavy key on every landed blunt hit.
- Bout: a brute's mace against a shieldman (guard breaks) and a swordsman.

### P3: shields (17, 18, 56), about 3 days

- Off hand only; `BlockHit::SetHeldGuard` takes a disc; arrows meet the disc; block wear eased.
- Selftests: the disc's crossing tests (blade, arrow); a shield never makes a real hit; never in
  the main hand while a sword is free.
- Bout: a shield and a katana against two swordsmen and an archer.

### Built 2026-12-12 (`feat/brute-gear`, untested in the headset): the brutes' gear

The owner, by two dead Heavy Shieldmen (bout 308): "I should be able to pick up and use brute
shield and weapons."

- **Why nothing was offered (bout 308's log):** the Heavy Shieldman (archetype 28) carries an elite
  sword (49, 135 cm, takeable) and a tall shield (18, 83 cm). One killed by a plain cut died with
  both in his list and both were followed. The two the owner stood by were killed by the game's
  own finisher (X) and Genjutsu's backstab: by their death their list held only the warhorn and
  the emote (`died with 2 thing(s), drawn 0`), so nothing was followed, and nothing could be
  grabbed or pulled. Fix: each watched enemy's weapon objects are remembered while he lives
  (`EnemyWeaponProbe.h Carried`); at his death those that left his list are followed too if they
  are still the same objects (`eweapon: ... left his list before his death: ... FOLLOWED`).
  Not yet seen live: whether the finisher drops them loose or keeps them hidden.
- **Heavies (P2, part):** mace 33 (the kanabo and hammer class) and heavy axe 50 are rows,
  made as the poles are (two hands steer them, a head and a haft; a heavy may be 60 cm or more):
  mace damage 1.4, weight 2.4, head 50 cm, blunt (every hit a blow, logged so); axe 1.3, 2.0, head
  30 cm. Their weight now trails in one hand (NativeWeight.h, as the katana's), and eases out with
  two hands on them. Not done: no-blood and the heavy key for blunt hits.
- **Shields (P3, part):** round 17 (weight 1.3), tall 18 (2.2) and buckler 56 (0.6) are taken by a
  grip or the force pull into the hand that took them, held the enemy's way (his left hand joint
  sits at the shield's origin with its axes). No real hits. Its guard (`ShieldGuard.h`) is a
  capsule along its long axis, half its width round, and replaces that hand's forearm guard in
  `BlockHit.cpp MeetArms`: held still it blocks (even under parries only), swung into the attack
  it parries; logged `shield: ... BLOCKED/PARRIED`. Not done: arrows, block wear (the shield bash
  came 2026-12-16, below), and one foreign item at a time (a shield and the katana, not a shield and an enemy's sword).
- **Switch words:** `take` takes them; `noheavy` and `noshields` keep them out.
- **Shield hold (2026-12-15, solved 2026-12-16):** after a roll and a tip by guess (the owner:
  "rotated 90 degrees clockwise when gripped", "rotate 90 degrees forwards if I hold it with the
  controller pointing up"), the owner's L3 marks on a tall and a round shield (bout 348, marks 5
  to 8: the controller upright, "how I want it to be when I hold it straight up") gave the hold:
  its long axis along the controller's handle (the thumb's line: upright with the controller), its
  outer face ahead (the fingers' way), its inner side (+Y: the handle, rings and straps, seen at
  every mark) toward the player, the handle in the fist. Solved from each hand's own thumb and
  fingers (`ForeignWeapon.h HoldShield`), so mirrored by the hands. Face and guard are in its own
  frame, so they turn with it. Live trims in `enemy_weapons.txt`, 0 by default: `shield_roll`
  (round the fingers' way, clockwise as you look along it) and `shield_pitch` (tipped forward;
  `shield_pitch 90` is the strapped hold for a forearm raised upright), each with a `_left` word.
  Logged once per take: `shield hold (... hand): the solved hold ...`.
  The round shield's cutout (2026-12-16, headset QA: "L hand round needs a symmetrical flip. R hand
  round needs to keep its position and rotate around the model's center 90 degrees either way so
  the sword cutout works correctly"): unspun, the Mongol round shield's rim cutout sat at the
  player's left in either hand (toward the other hand in the right, away from it in the left), so
  the hands were not mirrors. The round shield alone is spun round its own face, its centre kept:
  `shield_spin 90` (clockwise as you see it from behind; the cutout to the top), and
  `shield_spin_left` defaults to the mirror of the right's (180 less it: 90). The tall shield and
  the buckler are not spun.
- **Shield bash (2026-12-16, `ShieldBash.h`, untested in the headset):** the owner: "swing into
  sword strikes to counter them, [...] swing into the enemy to bump them [...] If you swing super
  hard, it hits them and sends them flying." A shield in a hand is a weapon three ways. COUNTER:
  its parry (swung into the strike, the forearm's grade as above) now makes the attacker recoil
  (`RealHit.cpp ShieldCounter`: the game's Stumble away from the player, a boss a blocked-tag
  stagger); held still it blocks as before. BUMP: its face driven into an enemy's body (five
  points on its face and two lines across it, their rays as the scabbard's blunt hits) at
  `shield_bash_hit` (150 cm/s) or more along its own outer face, against the player's root: a hit
  of `shield_bash_damage` (0.1) of the katana's, a quarter of his guard worn, the game's Stumble
  along the push. LAUNCH: at `shield_bash_launch` (450): through his guard, by his rank as the
  parry kick (a normal enemy the game's knock-down Throw and the mod's launch along the shield's
  motion; an elite his guard broken and half; a boss a stagger), how far by the push times the
  shield's mass against the tall shield's (`shield_bash_force` scales it), with ragdoll.txt
  `live`. Only the face counts (motion within 60 degrees of it, the point met not behind it); a
  bash just after a block is held (`block_cooldown`), the counter never is. `noshield_bash` keeps
  it a guard only. Logs: `shield counter: ...`, `shield bash: ... BUMPS / SENDS ... FLYING /
  NO bash: ...`, and `shield bash: in the last 10 s: ...`.
- **A shield's own sounds (2026-12-17, `ShieldSound.h`, shield_sounds.txt, untested in the
  headset):** a strike it stops, its counter and its bash play the game's own shield impacts, and
  the katana's clash and cut are dropped for that contact only (GAME-SOUND.md, "The sounds'
  names"). Its sparks are wood's: weaker, smaller, no flash. Log: `shield sound: contact N ...`.
- **Dropped gear stays (`keep 120`, s; `keep 0` is the game's own time) [static]:** the game's
  cleanup object at `+0x14AFE10` keeps two lists of 16-byte entries {thing, deadline int32 +8,
  distance float +0xC}. DROP_GADGET (`+0xB0C490`) adds a dropped weapon through `+0x70F380`
  (distance 7000 cm; deadline = clock + lifetime x 1440). The tick `+0x710F60` (from `+0x59C9EE`)
  reads the clock (`+0x149EDF4`, 1440 a second), and an entry whose deadline has come goes once
  `+0x70F950` says it is out of sight or far enough (`+0x849E30`). That is why drops went from
  9.5 s to 273 s after a death, whenever they were out of view. Each followed drop's deadline is
  now moved to `keep` s after the death, and held 30 s ahead while it is in a hand; nothing else
  is written, so the game still empties the lists at an unload (`+0x710550`) and still clears
  each drop after `keep` by its own rule. Logs: `eweapon: KEPT ...`, `keep over ...`, and
  `GONE ... (the game cleared it; kept to N s)`.

### P4: throwing, about 2 days

- In-flight hits for any released weapon above 600 cm/s (the tip segment cast per image, the
  first person met), a spear point-first; `throw: the spear flies at 1450 cm/s ... meets X: a
  real hit of Y`.
- Selftests: the speed gate, point-first spin, one hit per throw.

### Later

Hook swords 44/45 (dual: one per hand, two drops), the fire lance 47 (a pole plus the game's
fire), the torch 54 (fire on hit), taking a sheathed weapon off a body (`DROP_GADGET` by kind),
a back slot for one long weapon, a thrown spear stuck in a body, the enemy bows (Jin's VR bow
already covers bows).

---

## Sources

- [ac]: Android Central, "Ghost of Tsushima: List of all enemies and their weaknesses",
  https://www.androidcentral.com/ghost-tsushima-list-all-enemies-and-their-weaknesses
- [sk]: Sportskeeda, "Ghost of Tsushima basic and advanced combat tips",
  https://www.sportskeeda.com/esports/ghost-tsushima-basic-advanced-combat-tips-win-fights-easily
- [fx]: Fextralife wiki, Enemies, https://ghostoftsushima.wiki.fextralife.com/Enemies
- [fxb]: Fextralife wiki, Brute Warrior, https://ghostoftsushima.wiki.fextralife.com/Brute+Warrior
- [fxs]: Fextralife wiki, Shieldmen, https://ghostoftsushima.wiki.fextralife.com/Shieldmen

[ac]: https://www.androidcentral.com/ghost-tsushima-list-all-enemies-and-their-weaknesses
[sk]: https://www.sportskeeda.com/esports/ghost-tsushima-basic-advanced-combat-tips-win-fights-easily
[fx]: https://ghostoftsushima.wiki.fextralife.com/Enemies
[fxb]: https://ghostoftsushima.wiki.fextralife.com/Brute+Warrior
[fxs]: https://ghostoftsushima.wiki.fextralife.com/Shieldmen
