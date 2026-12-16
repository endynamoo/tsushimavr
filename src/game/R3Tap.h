#pragma once

#include <cstdint>

#include "game/KageKubi.h"

// The right stick click's tap (R3): ONE place decides whose it is, by priority and state, as
// ThumbPress.h does for the left stick's (L3). Pure logic, no game code (r3_tap_selftest).
//
// The owner, 2026-12-10: "I'm trying to do the Kage Kubi and it's not activating quite right. I
// hear the haptic feedback, but I was in range of plenty of enemies and I didn't teleport". The
// log: kage_kubi.txt was not there (Kage-Kubi off), and the tanto was at the hip, not in the
// hand, so every tap went to the crouch (the haptic he felt). Before, the tap was Chi-Homura's,
// then Kage-Kubi's only with the tanto in the hand (taken even with no enemy near), then the
// crouch's: three checks in HeadTracking.cpp, none knowing of the others' reasons.
//
// The table, in this order (the first that applies):
//   1. Chi-Homura          its grip (the left on the scabbard, the right on the hilt, `gesture
//                          click|both`): the tap lights the blade.
//   2. crouch              Kage-Kubi off (kage_kubi.txt), or the tanto neither in the right hand
//                          nor at the hip (with `autodraw`): decided on the pad's thread at once.
//   3. (the pose job)      otherwise Kage-Kubi's checks and its target are looked at on the
//                          next image (KageKubiGame.cpp Drive), and:
//   4. crouch              a state where Kage-Kubi can never go (Jin dead or downed, a cutscene,
//                          a menu, on the horse, a standoff or Mushin, its code not as expected);
//   5. crouch              no enemy in front within `range`, with the tanto at the hip only;
//   5b. Kage-Kubi, refused no enemy in front with the tanto IN the right hand (2026-12-11, the
//                          owner: Kage-Kubi failed while running and every tap crouched): the
//                          tap was meant for him, so the haptic and "Kage-Kubi: no target in
//                          front", never a crouch toggle;
//   5c. as 5 and 5b       enemies in front within range, but every one aware of Jin (in a
//                          fight) and none in Kage-Kubi's live smoke (2026-12-16, the owner:
//                          "Kage-Kubi can be done whenever"; KageKubi.h Eligible): the crouch
//                          with the tanto at the hip; with it in the hand refused ("seen");
//   6. Kage-Kubi, refused  an enemy is targeted but it waits (cooling down, a game move has Jin,
//                          not enough Resolve): a light buzz, no crouch (the tap was meant for
//                          him, and a crouch in front of an enemy is never what was meant);
//   7. Kage-Kubi           an enemy is targeted: the blink, the cut, the smoke (the tanto
//                          snatched from the hip into the right hand during the blink).
// The hold (recenter) and the hold with the left stick (the D-pad) stay StickShift.h's.
namespace tsv::r3tap {

enum class Owner : uint8_t {
    ChiHomura,
    Crouch,
    Ask,          // Kage-Kubi may take it: the pose job decides (AtJob)
    KageKubi,
    KageRefused,  // Kage-Kubi's, refused for now: no crouch
};

inline const char* OwnerName(Owner o) {
    switch (o) {
        case Owner::ChiHomura: return "Chi-Homura";
        case Owner::Crouch: return "crouch";
        case Owner::Ask: return "Kage-Kubi's checks";
        case Owner::KageKubi: return "Kage-Kubi";
        case Owner::KageRefused: return "Kage-Kubi (refused)";
    }
    return "?";
}

enum class Why : uint8_t {
    ChiGrip,      // Chi-Homura's grip
    KageOff,      // kage_kubi.txt not there, or off in it
    NoTanto,      // the tanto neither in the right hand nor at the hip
    Ask,          // the pose job decides
    Situation,    // a state where Kage-Kubi never goes (the refusal says which)
    NoTarget,     // no enemy in front within range
    Seen,         // enemies in front, but all aware of Jin and out of the smoke
    Waits,        // targeted, but it waits (the refusal says why)
    Target,       // targeted: Kage-Kubi
};

inline const char* WhyText(Why w) {
    switch (w) {
        case Why::ChiGrip: return "Chi-Homura's grip (the scabbard and the hilt)";
        case Why::KageOff: return "Kage-Kubi is off (kage_kubi.txt)";
        case Why::NoTanto: return "the tanto is neither in the right hand nor at the hip";
        case Why::Ask: return "Kage-Kubi may take it: its target is looked for";
        case Why::Situation: return "Kage-Kubi cannot go now";
        case Why::NoTarget: return "no enemy in front within range";
        case Why::Seen: return "every enemy in front is aware of Jin (in a fight), none in the smoke";
        case Why::Waits: return "an enemy is targeted, but Kage-Kubi waits";
        case Why::Target: return "an enemy is targeted";
    }
    return "?";
}

// The pad's thread, as the tap begins.
struct PadIn {
    bool chiHomura = false;    // Chi-Homura took it (its own TakeClick: its grip)
    bool kageOn = false;       // kage_kubi.txt on
    bool tantoInHand = false;  // the tanto in the right hand
    bool tantoAtHip = false;   // the tanto in its sheath at the hip, his to draw
    bool autoDraw = false;     // kage_kubi.txt `autodraw` (on by default)
};

inline Owner AtPad(const PadIn& in, Why* why) {
    if (in.chiHomura) {
        *why = Why::ChiGrip;
        return Owner::ChiHomura;
    }
    if (!kagekubi::TakesClick(in.kageOn, in.tantoInHand, in.tantoAtHip, in.autoDraw)) {
        *why = !in.kageOn ? Why::KageOff : Why::NoTanto;
        return Owner::Crouch;
    }
    *why = Why::Ask;
    return Owner::Ask;
}

// Whether Kage-Kubi's refusal is a state where it never goes (the tap is the crouch's then), or
// a wait (the tap stays Kage-Kubi's when an enemy is targeted).
inline bool Waits(kagekubi::Refuse r) {
    return r == kagekubi::Refuse::Busy || r == kagekubi::Refuse::Cooldown ||
           r == kagekubi::Refuse::Resolve;
}

// The pose job: `refused` Kage-Kubi's gate (KageKubi.h Gate, before the target), `targeted` an
// enemy in front within range, `tantoInHand` the tanto in the right hand now (not at the hip).
inline Owner AtJob(kagekubi::Refuse refused, bool targeted, Why* why, bool tantoInHand = false) {
    if (refused != kagekubi::Refuse::None && refused != kagekubi::Refuse::NoEnemy &&
        refused != kagekubi::Refuse::Seen && !Waits(refused)) {
        *why = refused == kagekubi::Refuse::Off ? Why::KageOff
               : refused == kagekubi::Refuse::NoTanto ? Why::NoTanto
                                                      : Why::Situation;
        return Owner::Crouch;
    }
    if (!targeted) {
        *why = refused == kagekubi::Refuse::Seen ? Why::Seen : Why::NoTarget;
        return tantoInHand ? Owner::KageRefused : Owner::Crouch;
    }
    if (Waits(refused)) {
        *why = Why::Waits;
        return Owner::KageRefused;
    }
    *why = Why::Target;
    return Owner::KageKubi;
}

}  // namespace tsv::r3tap
