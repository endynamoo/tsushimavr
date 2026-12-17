#pragma once

// What a weapon's def says about its collision layer (docs/COLLISION-LAYER-AUDIT.md section 3):
// the part of CollisionLayer.h that lives in weapon::WeaponDef (Weapon.h), kept in a header of its
// own with no includes of the weapon system, so the def can hold it. Everything is optional: a def
// that leaves it as it is (the katana, the tanto, every sword) gets its collider from its geometry
// (heldblade::Spec) by today's formulas. No game code here (collision_layer_selftest).

#include <cmath>
#include <cstdint>

namespace tsv::collisionlayer {

// What a piece is made of: its sparks and its sound at a clash (SparkSurface).
enum class Material : uint8_t { Steel, Wood, Iron /* blunt heads */, Hide /* leather faces */ };

inline const char* MaterialName(Material m) {
    switch (m) {
        case Material::Wood: return "wood";
        case Material::Iron: return "iron";
        case Material::Hide: return "hide";
        default: return "steel";
    }
}

// Which layers a weapon takes part in. Default: all of them; a def may opt out (the bow, later).
enum Layer : uint32_t {
    kWorld = 1, kBody = 2, kPair = 4, kHits = 8, kGuard = 16, kLying = 32, kEnemyHeld = 64,
    kAll = 0x7F,
};

// How its shape is built from its geometry: a blade (the guard to the tip), a pole (its whole
// length, a thin haft and a head), a heavy (a pole with a fat head) or a shield (a face across its
// X). Also its recoil class (Recoil.h Weapon).
enum class Build : uint8_t { Blade, Pole, Heavy, Shield };

inline const char* BuildName(Build b) {
    switch (b) {
        case Build::Pole: return "pole";
        case Build::Heavy: return "heavy";
        case Build::Shield: return "shield";
        default: return "blade";
    }
}

struct CollisionSpec {
    uint32_t layers = kAll;
    Build build = Build::Blade;
    float headRadius = NAN;  // cm: a heavy's head (NAN: the blade's radius, as today)
    float width = 0.0f;      // cm: a shield's face across its X (0: not a shield)
    float guardHigh = 0.0f;  // cm: a tall shield's guard along its X, each way of the handle (0: none)
    float guardWide = 0.0f;  // cm: and half as wide as that guard
    Material material = Material::Steel;  // its blade or head (a shield: its face)
    Material haft = Material::Steel;      // its handle or haft
};

}  // namespace tsv::collisionlayer
