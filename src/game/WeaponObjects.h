#pragma once

// The weapon system's objects (docs/WEAPON-SYSTEM.md): every thing a hand may hold, drop and
// force pull back - a blade or the scabbard / sheath it lives in - as ONE descriptor in ONE
// table. The force pull (ForcePull.h) and the claim routing read only this table: a new weapon
// or scabbard gets the pull, the reasons in the "pull:" line, the holster yield and the
// highlight's name by adding an entry, with no per-item pull code.
//
// The owner, bout 237: "The tanto scabbard, when it's on the ground, it looks like it doesn't
// have the force pull ability. Look at the weapon system and see if scabbards are getting their
// force pull from decoupled code and not coupled code we built with the scabbard, so we don't
// have to keep doing this each time we add a scabbard, because we're going to add more."
//
// Before this, the shared rule (Judge, Choose, ChooseBoth) was one, but the wiring around it
// was per item, by index, in the tanto's update: each item's hands, held and stuck set by hand
// (p[Katana].handMay = ..., p[Scabbard].handMay = ...), each class's PullSpec listed in order,
// and three places that tested claims by name:
//   - the holster at his hip yielded only to a claim on the katana or the tanto
//     (`weaponClaim`), so a press pointed at a dropped scabbard or sheath lost to the holster;
//   - which update answers a claim (the katana's or the tanto's) was `claim == Tanto ||
//     claim == Sheath`, written out four times;
//   - the highlight's names and kinds were a second list of the same four.
// Each new scabbard would have needed all of them again. Now each is a field of its entry.
//
// No game code here, so it can be tested on its own (weapon_objects_selftest).

#include <cstdint>

#include "game/ForcePull.h"

namespace tsv::weapon {

// A blade (a loose weapon) or what holds one (a scabbard, a sheath, a quiver).
enum class ObjectKind : uint8_t { Blade, Holder };

// Which hands may hold it.
enum class HandRule : uint8_t {
    Either,      // any hand (the tanto's sheath)
    LeftOnly,    // the left only (the katana's scabbard: the draw machine's hold[0])
    BladeHands,  // the right; the left too with dual_wield.txt's `left` (the katana, the tanto)
};

// Which config tunes its pull beyond the defaults (tanto.txt `aim` and `nopull`).
enum class PullTuning : uint8_t { Default, Tanto };

// Which update moves it, and so answers a press whose pull claims it (CameraProbe.cpp: DriveDraw
// the katana's two, DriveTanto the tanto's two). A new thing names the update that owns its fall.
enum class Drive : uint8_t { Katana, Tanto, Other };

struct ObjectDef {
    const char* name = "";       // as the "pull:" line names it ("the tanto's sheath")
    const char* lit = "";        // as the highlight names it ("the dropped tanto's sheath lit")
    ObjectKind kind = ObjectKind::Blade;
    HandRule hands = HandRule::Either;
    PullTuning tuning = PullTuning::Default;
    Drive drive = Drive::Other;
    int holds = -1;              // a holder: the index of the blade it holds (-1: none)
};

// The config's numbers for the tuned classes.
struct PullTunings {
    float tantoAimDeg = kAimDefaultDeg;
    bool tantoPull = true;
};

// The table. Its order is the pull list's (tanto::Loose: 0 the katana, 1 its scabbard, 2 the
// tanto, 3 its sheath); entries past the four are new things, pulled by the same rule.
struct ObjectTable {
    ObjectDef defs[kMostItems];
    int count = 0;

    // Adds one; its index, or -1 when the table is full.
    int Add(const ObjectDef& d) {
        if (count >= kMostItems) {
            return -1;
        }
        defs[count] = d;
        return count++;
    }
    const ObjectDef* At(int i) const { return i >= 0 && i < count ? &defs[i] : nullptr; }
};

inline ObjectDef KatanaObject() {
    return ObjectDef{"the katana", "sword", ObjectKind::Blade, HandRule::BladeHands,
                     PullTuning::Default, Drive::Katana, -1};
}
inline ObjectDef KatanaScabbardObject() {
    return ObjectDef{"the katana's scabbard", "scabbard", ObjectKind::Holder, HandRule::LeftOnly,
                     PullTuning::Default, Drive::Katana, 0};
}
inline ObjectDef TantoObject() {
    return ObjectDef{"the tanto", "tanto", ObjectKind::Blade, HandRule::BladeHands,
                     PullTuning::Tanto, Drive::Tanto, -1};
}
inline ObjectDef TantoSheathObject() {
    return ObjectDef{"the tanto's sheath", "tanto's sheath", ObjectKind::Holder, HandRule::Either,
                     PullTuning::Tanto, Drive::Tanto, 2};
}

inline constexpr int kKatanaObject = 0;
inline constexpr int kKatanaScabbardObject = 1;
inline constexpr int kTantoObject = 2;
inline constexpr int kTantoSheathObject = 3;
inline constexpr int kBuiltInObjects = 4;

// The mod's own things, in the pull list's order.
inline ObjectTable DefaultObjects() {
    ObjectTable t;
    t.Add(KatanaObject());
    t.Add(KatanaScabbardObject());
    t.Add(TantoObject());
    t.Add(TantoSheathObject());
    return t;
}

// The one table the game uses.
inline const ObjectTable& Objects() {
    static const ObjectTable table = DefaultObjects();
    return table;
}

// Whether this hand (0 left, 1 right) may hold it at all; `leftBlades`: dual_wield.txt `left`.
inline bool HandMay(const ObjectDef& d, int side, bool leftBlades) {
    switch (d.hands) {
        case HandRule::Either: return true;
        case HandRule::LeftOnly: return side == 0;
        case HandRule::BladeHands: return side == 1 || leftBlades;
    }
    return true;
}

// Its pull's numbers (ForcePull.h PullSpec): one cone and reach for all, a tuned class's config.
inline PullSpec SpecOf(const ObjectDef& d, const PullTunings& t) {
    PullSpec s{d.name};
    if (d.tuning == PullTuning::Tanto) {
        s.aimDeg = t.tantoAimDeg;
        s.pull = t.tantoPull;
    }
    return s;
}

// What the game sees of one thing now, whichever hand.
struct ObjectSeen {
    bool loose = false;  // on the ground or in the air, not on its way to a hand
    bool held = false;   // in a hand
    bool stuck = false;  // stuck in the ground or a tree (pulled out all the same)
};

// One hand's pull items for every thing in the table, from what the game sees (`objects`) and
// what this hand measures (`hand`: distance, aim, the press's grace), both indexed as the table.
// Everything else - the hands it may be in, its cone, reach and tuning, its name - is its entry's.
inline int BuildItems(const ObjectTable& table, const PullTunings& tunings,
                      const ObjectSeen* objects, const PullSeen* hand, int side, bool leftBlades,
                      PullItem* out) {
    for (int i = 0; i < table.count; ++i) {
        const ObjectDef& d = table.defs[i];
        PullSeen seen = hand[i];
        seen.loose = objects[i].loose;
        seen.held = objects[i].held;
        seen.stuck = objects[i].stuck;
        seen.handMay = HandMay(d, side, leftBlades);
        out[i] = MakeItem(SpecOf(d, tunings), seen);
    }
    return table.count;
}

// Whether a press whose pull claims thing `claim` (-1: none) is the pull's rather than a holster
// take at his hip: any thing in the table, a blade or a scabbard alike (ForcePull.h
// HolsterYields: unless the hand is on the holster's grip spot).
inline bool ClaimBeatsHolster(const ObjectTable& table, int claim, float toGripSpot) {
    return HolsterYields(table.At(claim) != nullptr, toGripSpot);
}

// Whether thing `claim` is moved by update `drive` (its press is that update's).
inline bool ClaimFor(const ObjectTable& table, int claim, Drive drive) {
    const ObjectDef* d = table.At(claim);
    return d && d->drive == drive;
}

// --- Dynamic entries: things the world lends (an enemy's dropped weapon) ---------------------
// The owner, bout 239: "I was able to pick up an enemy katana. But it dropped too fast, and it
// was way too hard to force pull. Look at where the force pull code lives and make sure it's in
// a place all the weapons can reach, perhaps the weapon system class."
//
// Before this, an enemy's weapon (enemy_weapons.txt `take`, ForeignWeapon.h) was scored by a
// second path after the mod's own four (CameraProbe.cpp's old ForeignPull): one hand at a time
// (no ChooseBoth), no press grace, its own "pull:" line, and its aim measured at the point of
// its HANDLE nearest the wrist, where the katana's is the best point of the WHOLE thing
// (NativeDrop.h PartAim, bout 234). A saber lying 78 cm off, pointed at along its blade, was
// "aim too wide" in about fifteen presses (17:41:3x-17:41:55).
//
// Now each loose enemy weapon is one more entry of this table for the image: a blade, either
// hand, the default pull's numbers - the katana's cone, reach, near cone and press grace - and
// the same BuildItems / ChooseBoth / Describe as the katana. Its press is not the katana's or
// the tanto's update's (Drive::Other): the foreign take answers it (DynamicIndex).
inline constexpr int kMostDynamic = kMostItems - kBuiltInObjects;

// An enemy's (or any lent) blade: `name` as the "pull:" line names it, `lit` the highlight's.
inline ObjectDef LentBladeObject(const char* name, const char* lit) {
    return ObjectDef{name, lit, ObjectKind::Blade, HandRule::Either, PullTuning::Default,
                     Drive::Other, -1};
}

// The table with `count` dynamic entries after `base`'s (at most kMostDynamic: the rest are
// left out). Entry i of `extra` is at index kBuiltInObjects + i when `base` is the default's.
inline ObjectTable WithDynamic(const ObjectTable& base, const ObjectDef* extra, int count) {
    ObjectTable t = base;
    for (int i = 0; extra && i < count; ++i) {
        if (t.Add(extra[i]) < 0) {
            break;
        }
    }
    return t;
}

// Which dynamic entry a claim is (-1: one of the mod's own, or none).
inline int DynamicIndex(const ObjectTable& table, int claim) {
    return claim >= kBuiltInObjects && claim < table.count ? claim - kBuiltInObjects : -1;
}

// How a hand measures a loose thing, as the mod's own (CameraProbe.cpp DriveTanto's `measure`):
// the wrist's distance to the part that is held (`handleFrom` to `handleTo`, world cm), and the
// aim at the best of kLooseAimSamples places along the whole of it (`wholeFrom` to `wholeTo`):
// the largest cosine between the pointing way (`way`, null: not known) and the way to it.
inline constexpr int kLooseAimSamples = 17;  // NativeDrop.h kAimSamples
inline void MeasureLoose(const float wrist[3], const float* way, const float handleFrom[3],
                         const float handleTo[3], const float wholeFrom[3],
                         const float wholeTo[3], float* distance, float* aim) {
    Measure(wrist, nullptr, handleFrom, handleTo, distance, aim);
    *aim = -2.0f;
    if (!way) {
        return;
    }
    const float w = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
    if (!std::isfinite(w) || w < 1.0e-6f) {
        return;
    }
    float best = -2.0f;
    for (int i = 0; i < kLooseAimSamples; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(kLooseAimSamples - 1);
        float d[3];
        for (int k = 0; k < 3; ++k) {
            d[k] = wholeFrom[k] + (wholeTo[k] - wholeFrom[k]) * t - wrist[k];
        }
        const float size = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (!std::isfinite(size)) {
            continue;
        }
        if (size < 1.0e-3f) {
            *aim = 1.0f;  // the hand is on it
            return;
        }
        best = std::fmax(best, (way[0] * d[0] + way[1] * d[1] + way[2] * d[2]) / (size * w));
    }
    *aim = best;
}

}  // namespace tsv::weapon
