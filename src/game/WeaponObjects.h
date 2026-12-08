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

}  // namespace tsv::weapon
