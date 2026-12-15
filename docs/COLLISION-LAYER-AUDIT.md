# The collision layer: audit and design (2026-12-14)

The owner, 2026-12-14: "I noticed collisions were missing on the enemy weapons for some things.
[...] in the weapon system class that the enemy weapons would inherit, maybe we should have a
class that gives them that collision layer as well, and have a collision layer class. So when
they inherit it, they automatically just pick up what they need to, so that they can collide with
things. And then as we add weapons, we don't have to make custom colliders or anything, they would
just work." Earlier (2026-12-07): weapons should "collide with each other even when you're dual
wielding them [...] They shouldn't pass through our own body".

This was research only; the build wave took the migration list (section 4). C0 to C4 are built
on `feat/collision-layer` (section 6), untested in the headset.

## 1. Today's map

A weapon is a `weapon::WeaponDef` (`src/game/Weapon.h`). Its only geometry is
`heldblade::Spec` (`src/game/HeldBlade.h`): pommel, hand, guard and tip along +Z with five radii,
a mass and a balance. Every collision layer builds its own shape from that `Spec` with its own
function, and the game side in `CameraProbe.cpp` decides which weapons each layer sees:

| Layer | Pure header (selftest) | Shape from the def | Wired in (CameraProbe.cpp unless named) | Who is registered |
|---|---|---|---|---|
| World (walls, rocks, trees, ground) | `BladeTouch.h`, `BladeLayers.h` | `heldblade::TouchShape(spec)`: 6 points, katana radii | `TouchSword` (l. 4579), `TouchSwordWorld<Slot>` (l. 15736; called l. 21493-21495) | 3 fixed slots: `kKatanaSlot`, `kTantoSlot`, `kForeignSlot` |
| Jin's own body (and his scabbard, sheath, a lying blade) | `SwordBody.h`, `Scabbard.h` | `heldblade::BodyShape(spec)` (guard to tip), or `foreignweapon::BodyShapeOf` (a pole's whole length) | `StopSwordAtBody<Slot>` (l. 4709): `stopBlade` for the katana and tanto, `StopForeign` (l. 11189) for an enemy weapon | the same 3 slots; "other blade" is only the lying tanto (`TantoColliders`, l. 10296) or the lying katana (`LyingKatanaCollider`, l. 10318, only for a held tanto) |
| Held vs held (dual wield) | `WeaponCollide.h` | `weaponcollide::ShapeOf(spec)`: handle + 3 blade pieces | `CollideWeapons` (l. 4992), called once at l. 11732 with `sides = {katanaSide, tantoSide}`, `specs = {KatanaSpec(), tantoBlade}` | **the katana and the tanto only** (`secondSide` needs `tantoInHand`, l. 11706) |
| Hits on enemies | `RealHit.cpp`, `Swing.h` | swing points `SwingZ` (`swingFrom` to `swingTo`) | `realhit::SetBlade` / `SetSecondBlade` (katana l. 4500, tanto l. 9789, foreign l. 10181) | first and second blade slots; a held shield is not fed |
| Parry / block / clash vs enemy weapons | `BlockHit.cpp`, `EnemyGuard.h`, `ShieldGuard.h`, `PoleParry.h` | the first and last swing point (`g_hilt`, `g_tip`), the second blade, the arm guards | `blockhit::Look` (BlockHit.cpp l. 679); a held shield as an arm guard (`realhit::SetShield`, l. 10145) | the same blade slots + forearms + one shield |
| Enemy weapon stops the player's swing | `EnemyGuard.h` | the enemy's box ends | `RealHit.cpp WeaponBetween` (l. 2247), `ShieldBetween` (l. 2196) | the struck target's drawn weapon (`weapontypes::Guards`), any carried shield by ray; this refuses the hit, it does not move the blade |
| Dropped / thrown | `WeaponPhysics.h` (katana, tanto, scabbard), `NativeDrop.h`; enemy weapons: the game's own solver (`ForeignWeapon.h` Dynamic motion kind) | `heldblade::DropBody(spec)` | `CameraProbe.cpp` (22 `weaponphysics::` uses) | katana, tanto, scabbard: our rigid body (stick, bounce, roll); enemy weapons: the game's physics, no stick |
| Force pull | `ForcePull.h` | the anchors (`PickAnchor`) | `foreignweapon::ForeignWeaponPull` etc. | every loose thing; while coming, no stops anywhere (`why = "pulled to the hand"`) |

The enemy weapon rows are `foreignweapon::kClasses` (`ForeignWeapon.h` l. 119): swords 7, 8, 9,
49; poles 15, 16, 48, 53, 59; heavies 33, 50; shields 17, 18, 56. `Make`, `MakePole` and
`MakeShield` turn a row and the game's box into a `WeaponDef`. All three start from
`heldblade::Katana(0)` "for its radii", so every enemy weapon, a 62 cm shield and a 183 cm mace
included, has the katana's 1.2 cm blade radius in every stop.

## 2. The audit table

✅ works, ◐ partial, ❌ missing, n/a not meant to. "Code path" says where; "why" says what is
missing.

| Weapon | World | Own body | Held vs held (dual wield) | Hits on enemies | Parry / clash vs enemy weapons | Dropped / thrown | Force pull |
|---|---|---|---|---|---|---|---|
| Katana | ✅ `TouchSword` slot 0 | ✅ `StopSwordAtBody<0>` | ◐ with the tanto only: an enemy weapon or a shield in the other hand is not seen (l. 11732) | ✅ | ✅ | ✅ `WeaponPhysics.h`: stick, bounce, roll | ✅ |
| Tanto | ✅ slot 1 | ✅ `StopSwordAtBody<1>` | ◐ with the katana only (same) | ✅ (second blade) | ✅ | ✅ | ✅ |
| Enemy swords (katana 7, sabers 8/9, elite 49) | ✅ slot 2 (`StopForeign`) | ✅ `StopSwordAtBody<2>` | ❌ never in `CollideWeapons`: the katana or tanto in the other hand passes through it, and it through them. Neither sees it as the "other blade" either | ✅ `SetBlade`/`SetSecondBlade` | ✅ | ◐ the game's solver: falls and bounces, never sticks; a lying one is no obstacle for a held blade (only the lying katana/tanto are) | ✅ |
| Poles (spear 15, halberd 16, pike 48, glaive 53, bladed staff 59) | ✅ slot 2, whole length | ✅ `BodyShapeOf` whole length, 2 cm haft | ❌ same as swords | ✅ head / point / haft zones | ✅ | ◐ same as swords | ✅ |
| Heavies (mace 33, heavy axe 50) | ◐ slot 2, but the head is the katana's 1.2 cm blade radius: a mace head or axe bit sinks ~5-10 cm into walls | ◐ same thin head through his body | ❌ | ✅ (mace blunt) | ✅ | ◐ same as swords | ✅ |
| Shields (round 17, tall 18, buckler 56) | ◐ a 1.2 cm line along its long axis (`MakeShield` uses katana radii): the face (17-31 cm half width) goes into walls | ◐ the same line: the face goes through his torso | ❌ the katana in the other hand goes through it | n/a (no bash yet) | ✅ as an arm guard, its own radius (`ShieldGuard.h`) | ◐ same as swords | ✅ |
| Hook swords 44/45, grenadier's dagger 46, fire lance 47, torch 54 | ✅ rows since 2026-12-15: the swords' slot 2 (the fire lance a pole's whole length; the torch a wooden blade) | ✅ as the swords and poles | as the swords | ✅ (the torch blunt) | ✅ | ◐ same as swords | ✅ |
| Bare hands / gauntlets (future) | ✅ `HandTouch` (hands stop at surfaces) | n/a | n/a | ✅ `Unarmed.h` knuckles | ✅ arm guards | n/a | n/a |
| Bow (Jin's VR bow) | ❌ the held bow has no stop | ❌ | ❌ | n/a (arrows are the game's) | n/a | n/a | n/a |
| Kunai (in hand) | ❌ | ❌ | ❌ | ❌ in-hand stab (thrown: the game's projectile ✅) | ❌ | the game's | n/a |
| An enemy's weapon in an enemy's hand | n/a | n/a | ❌ our held blade is never physically stopped by it: only the hit is refused (`WeaponBetween`, the struck target only, not attacking) | n/a | ✅ graded (`blockhit::Look`) | n/a | n/a |

### What the owner most likely saw

1. **Dual wield with an enemy weapon** (the biggest gap). `CollideWeapons` is hard wired to
   `{katana, tanto}`. Katana + enemy saber, katana + shield or tanto + spear never meet: the
   blades pass through each other, with no clash, sparks or recoil. Each still stops at Jin and
   the world.
2. **Shields and heavies are too thin.** They borrow the katana's radii in the world and body
   stops, but `ShieldGuard.h` already has the shield's real radius. So the same shield is
   31 cm wide for blocking and 1.2 cm wide for walls. One shape in every layer fixes that.
3. **Lying enemy weapons are not obstacles.** A held katana bumps a lying tanto, and a held
   tanto bumps a lying katana. Nothing bumps a lying enemy weapon, and a held enemy weapon bumps
   only the lying tanto, never the lying katana (`StopForeign` calls `TantoColliders` but not
   `LyingKatanaCollider`).
4. **Logs mislabel enemy weapons as "the katana".** `heldblade::Kind` has only Katana and Tanto,
   so `swordbody:`/`swordtouch:` lines for an enemy spear say "the katana". This is no
   collision bug, but it makes the owner's bout logs misleading.
5. **Two pieces are hard coded.** The clash recoil is `recoil::Weapon::Sword` and the sparks are
   SolidMetal for any pair, so a wooden haft or shield rings like steel.

### Data fixes

None made. The gaps are in code (who is registered, and the katana radii baked into
`Make*`), not in missing rows. The five types with no row (44-47, 54) are on the owner's
"Later" list in `docs/MORE-WEAPONS.md` (hook swords: "one per hand, two drops", which E3's
one-foreign-weapon limit cannot do). A one-line row would make them half work, so they stay
for their own feature.

## 3. The design: one collider per weapon, built from its def

### The idea

A weapon gets its collision layer the way it gets its grab anchors (`DefaultAnchors`): from
its def. A new pure header, `src/game/CollisionLayer.h` (selftest `collision_layer_selftest`),
holds the one shape that every layer reads. Each layer keeps its own solver, but none builds a
shape of its own anymore. On the game side, one **registry** of held and lying weapons replaces
the fixed `{katana, tanto}` pair, the fixed "other blade" and the three hand-written slot calls.

```cpp
namespace tsv::collisionlayer {

enum class Material : uint8_t { Steel, Wood, Iron /* blunt heads */, Hide /* shield faces */ };

// Which layers a weapon takes part in. Default: all of them; a def may opt out (the bow).
enum Layer : uint32_t {
    kWorld = 1, kBody = 2, kPair = 4, kHits = 8, kGuard = 16, kLying = 32, kEnemyHeld = 64,
    kAll = 0x7F,
};

// One capsule along the weapon's own Z (cm), a radius at each end, what it is made of, and
// whether it cuts. A shield's face is a few of these side by side (`across` cm along X).
struct Piece {
    float from = 0.0f, to = 0.0f;
    float rFrom = 1.0f, rTo = 1.0f;
    float across = 0.0f;   // its X offset (a shield face's strips); 0 on the axis
    Material material = Material::Steel;
    bool edge = true;      // cuts (sparks, blood); false: a haft, a mace head, a shield
};

inline constexpr int kMostPieces = 8;

// What the def says, optional: authored pieces win; else derived (below). ClassSpec rows fill
// it from three numbers: headRadius, width, material.
struct CollisionSpec {
    uint32_t layers = kAll;
    Piece pieces[kMostPieces];
    int count = 0;           // 0: derive from heldblade::Spec
    float headRadius = NAN;  // a heavy's head (cm); NAN: the blade's
    float width = 0.0f;      // a shield's face (cm, across); 0: a blade
};

// THE collider: built once per def (and again when the def changes: a slide, a flip).
struct Collider {
    Piece pieces[kMostPieces];
    int count = 0;
    float hand[3] = {};      // what it turns round
    float mass = 1.0f;       // of the katana's
    uint32_t layers = kAll;
    float most = 0.0f;       // cm a stop may push before it lets through (longer reaches more)
    bool curved = false;     // the katana's curve applied by the caller, as today
};

Collider ColliderOf(const weapon::WeaponDef& d);   // the only way to make one

// The views each existing solver already takes, so the solvers do not change:
bladetouch::Shape   TouchView(const Collider&);   // world (BladeTouch.h)
swordbody::Shape    BodyView(const Collider&);    // Jin (SwordBody.h)
weaponcollide::Shape PairView(const Collider&);   // held vs held (WeaponCollide.h)
swordbody::Capsule  LyingCapsules(const Collider&, const float frame[16], swordbody::Capsule* out, int most);
float               SwingZ(const Collider&, const heldblade::Spec&, int point);  // hits, guards

// recoil::Weapon and the sparks' material for a pair's clash, from its pieces.
recoil::Weapon RecoilClass(const Collider&);
int SparkSurface(const Collider&, int piece);

}  // namespace tsv::collisionlayer
```

`WeaponDef` gets one field, `collisionlayer::CollisionSpec collision;`. `KatanaDef` and
`TantoDef` leave it empty, so their pieces are derived from `heldblade::Spec` by exactly
today's formulas. `ClassSpec` gets `headRadius`, `width` and `material`. `MakePole` sets the
head piece's radius from `headRadius`, `MakeShield` sets `width` (= 2 x today's `radius`), and
`BodyShapeOf` moves into `ColliderOf`.

### The registry (game side)

```cpp
// CameraProbe.cpp, filled once an image in PoseJinArms before any stop.
struct Registered {
    int slot;                 // kKatanaSlot, kTantoSlot, kForeignSlot (keeps each slot's statics)
    int side;                 // the holding hand, -1 lying
    int support;              // a second hand on it, -1 none
    const weapon::WeaponDef* def;
    collisionlayer::Collider collider;
    float frame[16];          // Jin's model space
    float hands;              // 1 or 2 hands on it
    const char* name;         // def.name: the logs say "an enemy's spear", not "the katana"
};
struct Registry { Registered held[3]; int heldCount; Registered lying[4]; int lyingCount; };
```

- **World and body.** One loop over `held[]` calls the existing `TouchSword` /
  `StopSwordAtBody<Slot>`, with the shape from `TouchView` / `BodyView`. `StopForeign` and the
  katana/tanto `stopBlade` become one function.
- **Pair.** Every two held entries in different hands go through `weaponcollide::Pair`, today's
  solver unchanged. With two hands there is at most one pair, but which two is no longer fixed.
- **Lying.** Every lying entry (the katana, the tanto, a dropped enemy weapon whose place the
  foreign code knows) is an "other blade" capsule set for every held entry. This replaces
  `TantoColliders`' other blade and `LyingKatanaCollider`. `SheathColliders::otherBlade` becomes
  a small array.
- **Hits and guards.** These stay as they are (already generic via `SwingZ` and the first and
  second blade slots). A shield's guard capsule comes from its collider's face instead of
  `ShieldGuard.h Segment`, so the same numbers are used in every layer.
- **Enemy held (later, optional).** An enemy's drawn weapon, from `blockhit::Look`'s followed
  weapons (box + matrix), is a kinematic capsule. The player's held blade gets a visual stop on
  an enemy's still guard. It goes through the same `swordbody` solve, with a generous let-through
  (`most`).

A new weapon then needs only a `ClassSpec` row (with `headRadius`, `width` or `material` when
it is not a blade). `Make*` gives the def, `ColliderOf` gives every layer, and the registry
puts it in every layer it is held or lying in. It needs no collider code of its own.

### Keeping the katana identical

The katana is tuned and verified in the headset, so its behaviour must not move:

- `ColliderOf(KatanaDef())`'s three views must equal today's `TouchShape`, `BodyShape` and
  `weaponcollide::ShapeOf` **bit for bit**. That means every point, radius, hand, mass and
  `most`, for slides `hilt::kLowest..0`, both hands, both grips and the curve applied. The same
  holds for the tanto at `tanto.txt`'s numbers and for every pole and sword row against today's
  `BodyShapeOf`/`TouchShape`. This golden check goes in `collision_layer_selftest` before any
  wiring.
- The katana stays registry entry 0 and the tanto entry 1, so a katana x tanto pair passes its
  arguments in today's order, and the pushes and recoil shares come out the same.
- The per-slot statics (`template <int Slot>`) stay, and an enemy weapon keeps slot 2, so no
  stopper's memory is shared.
- `weapon_collide_selftest`, `weapon_selftest` and `foreign_weapon_selftest` stay green with no
  edits to their expectations.
- Each new behaviour is behind the existing `no_weapon_collide.txt` (off brings back today's
  katana x tanto only).

## 4. Migration (in order, each a few hours)

| # | Step | Behaviour change | Size |
|---|---|---|---|
| C0 | `CollisionLayer.h` + `collision_layer_selftest`: `Collider`, `ColliderOf`, the three views, and the golden equality vs today's shapes for the katana, the tanto and every `kClasses` row. Nothing wired. | none | 3 h |
| C1 | The layers read their shape from the collider. `TouchSword`, `StopSwordAtBody`, `CollideWeapons` and `StopForeign` take `TouchView`/`BodyView`/`PairView`. `BodyShapeOf` is deleted (moved). Log names come from `def.name` (fixes "the katana" for enemy weapons). | none (golden), log text only | 2-3 h |
| C2 | The held registry, and the pair over any two held weapons (katana or tanto x enemy weapon, katana x shield). Mass and both hands come from the registry. `RecoilClass` and `SparkSurface` replace the hard-coded Sword / SolidMetal. Gate: `no_weapon_collide.txt`. | new: dual wield with enemy weapons collides | 3-4 h |
| C3 | The lying registry: the lying katana, tanto and enemy weapons are obstacles for every held weapon, replacing `TantoColliders`' other blade and `LyingKatanaCollider`. The foreign code publishes a lying weapon's frame (it already reads +0x150 for the finder). | new: bumps lying enemy weapons; a held enemy weapon bumps the lying katana | 2-3 h |
| C4 | Real shapes for non-blades. `ClassSpec` gets `headRadius` (mace ~9, axe ~6 cm), `width` (shields) and `material`. Shield faces are strips across X in every layer, with the guard capsule from the same collider. Heavies get a fat head piece. Body stop: the holding forearm and a shield's strap side stay out (`ArmStopsFor`), plus a `bodyRoom` so a shield held at the chest is not pushed every image. | shields and heavies stop at walls and Jin with their real size | 3-4 h |
| C5 | (Optional, after a headset pass of C2-C4.) Enemy-held weapons as kinematic colliders (`kEnemyHeld`): a still enemy guard visually stops the held blade. It is graded as today; only the shown blade stops. Off for the katana until the owner has felt it on an enemy weapon. | new feel on every swing into a guard | 4 h |
| C6 | Later, not this wave: dropped enemy weapons on our rigid body (stick, roll) or P4's thrown hits; the bow and kunai opt in with their own pieces. | none now | n/a |

Each step builds, runs every `build/bin/*selftest*.exe` and `tools/check_formats.ps1`, and logs
a `collide:` line that a headset test can read (for example, `collide: the katana x an enemy's
spear: ON`).

## 5. Risks

- **The katana's feel.** It is the most tuned thing in the mod. C0's golden test and the fixed
  registry order are the guard. Any step that changes a number on the katana's path is a bug,
  not a tuning.
- **More contact = more pushes.** Katana + shield will touch a lot (a shield held near the
  katana hand). `kMost` (30 cm), the let-through and "started overlapping: not stopped until
  apart" already handle a take across the other weapon. Watch `collide: ... held against each
  other` rates in the first bout.
- **Shields against the body.** A 62 cm face held at the chest overlaps the torso capsules. C4
  needs the `bodyRoom`, or the shield arm is pushed away constantly (the reverse-grip
  upper-arm problem again).
- **Cost.** At most 3 held and 4 lying entries, each a few capsules. The pair solve is O(pieces^2)
  = 64 checks, and the body solve was measured at tens of µs. Never lower the headset frame rate:
  if a step costs real time, cut the lying set, not the rate.
- **Enemy weapon frames.** A held enemy weapon's frame comes from `g_foreignStop` (fresh only
  within 100 ms). The registry must drop a stale entry, not hold it, or a pair pushes against a
  ghost.
- **C5 feel.** A blade that stops on every enemy guard could feel sticky, and it would conflict
  with the game's own parry animations. It stays optional and last.

## 6. Built (C0 to C4, 2026-12-14; untested in the headset)

- **C0** `src/game/CollisionLayer.h` and `CollisionSpec.h` (the def's part, `WeaponDef::collision`),
  `collision_layer_selftest`. The golden check: the katana's and the tanto's views equal today's
  shapes bit for bit (every slide, both hands, both grips, the curve; tanto.txt's ranges), every
  enemy row equals today's `BodyShapeOf`/`TouchShape`, and the pair solver as it was
  (`tests/golden/weapon_collide_before.h`) runs beside today's over a scripted bout with identical
  results. The pair learned strips (a face) with the one-strip path unchanged.
- **C1** `TouchSword`, `StopSwordAtBody`, `CollideWeapons` and `StopForeign` take a collider;
  `BodyShapeOf` forwards to `BodyView`. Logs name the real weapon.
- **C2** The held registry (`PairEntry`, `ForeignEntry`: an enemy weapon's frame no older than
  100 ms): the katana or the tanto with an enemy weapon in the other hand is a pair. Recoil class
  and sparks come from the colliders (wooden hafts and shields: Wood).
- **C3** The lying registry (`FindLyingEnemies`): loose enemy weapons within 250 cm (four
  capsules at most, SwordBody.h `kMoreLying`) and the lying katana for a held enemy weapon.
- **C4** `ClassSpec::headRadius` (mace 9 cm, heavy axe 6 cm); a shield's face (`width` = twice
  its guard's half width): 5 strips in a pair, a rim of 6 points in the world, a 3 x 3 grid at the
  body with 8 cm of room at every edge, its strap-side upper arm no stop; the shield guard reads
  its segment from the same collider (`GuardSegment`, same numbers).

The face's width is taken along the shield's own X (the design's guess); the headset test says
whether it is X or Y.

## 7. Fix after the logs of 2026-12-14 (fix/w2-oni-collision)

A taken enemy weapon's body stop used its def's spec, which always says the right hand (the
katana's). In the left hand the holding palm and forearm were therefore stops for it, and a
shield's strap-side upper arm too: `foreign: TOOK ... into the left hand` was followed by
`collide: an enemy's saber stopped at his left palm (pad 0.0 cm)` again and again, and a tall shield
by `stopped at his left upper arm`. `StopForeign` now passes the spec in the hand and grip it is
held in (`foreignweapon::HeldSpec`; foreign_weapon_selftest `held side`). The pair (C2) already
had the right hand. Still not built: C5 (an enemy's held weapon stopping ours), the held bow and
kunai, and the rows with no `ClassSpec` (44 to 47, 54).
