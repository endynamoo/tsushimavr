#pragma once

// L3 (the left stick click) for held weapons, through one arbitration point (the weapon
// system, docs/WEAPON-SYSTEM.md). No game code here, so it can be tested on its own
// (thumb_press_selftest).
//
// The owner, 2026-12-07: "The L3 katana slide-up was verified. Let's make sure that when we add
// new skills or anything, it doesn't break this, because I noticed when we started doing other
// things, it broke the L3 katana slide-up. ... decouple it and couple it to katana-class
// weapons as we develop our weapon system."
//
// The slide-up (the koiguchi, its own system in Koiguchi.h, docs/KOIGUCHI.md: the hilt pushed up
// a few cm by the thumb while the left grip holds the scabbard) is a feature of the weapon's CLASS (WeaponClass
// `thumbSlideUp`): every katana-class weapon has it, the tanto does not. Every user of an L3
// press is in kConsumers below, with its priority and what it shadows. A new skill that wants
// L3 adds a row there; it can only keep the slide-up from a press through its `blocksSlideUp`,
// which the selftest pins to false for every consumer there is today. RouteL3 is the one place
// that says who gets a press, and the log names the taker of each press.
//
// Today's routing, kept exactly (verified in the headset):
//   - the standoff's kick (in a standoff's wait with the scabbard held) and Mushin's kick take
//     the press from the miss mark (miss_mark.txt), and push the hilt up themselves: they never
//     keep the slide-up from it;
//   - the slide-up sees every L3 of a katana-class weapon (NativeDraw.h then asks for the left
//     grip on the scabbard and the blade inside);
//   - the miss mark gets the press when no skill takes it;
//   - the game always gets L3 too (run, gallop): nothing here holds it back.

#include <cstdint>

namespace tsv::weapon {

// What a weapon of a class does with its grips and the thumb. The katana's class has the
// thumb's slide-up; the tanto's has none.
struct WeaponClass {
    const char* name = "";
    bool thumbSlideUp = false;  // L3 with the left grip on its scabbard pushes its hilt up
};
inline constexpr WeaponClass kKatanaClass{"katana", true};
inline constexpr WeaponClass kTantoClass{"tanto", false};

enum class L3User : uint8_t { StandoffKick, MushinKick, SlideUp, MissMark, Game };

inline const char* L3UserName(L3User u) {
    switch (u) {
        case L3User::StandoffKick: return "the standoff's kick";
        case L3User::MushinKick: return "Mushin's kick";
        case L3User::SlideUp: return "the katana's slide-up";
        case L3User::MissMark: return "the miss mark";
        case L3User::Game: return "the game";
    }
    return "?";
}

// One consumer of L3, highest priority first.
struct L3Consumer {
    L3User user;
    int priority;          // lower first
    bool blocksSlideUp;    // a press it takes never reaches the slide-up
    bool blocksMissMark;   // a press it takes is no miss mark
};
inline constexpr L3Consumer kConsumers[] = {
    {L3User::StandoffKick, 0, false, true},
    {L3User::MushinKick, 1, false, true},
    {L3User::SlideUp, 2, false, false},
    {L3User::MissMark, 3, false, false},
    {L3User::Game, 4, false, false},
};
inline constexpr int kConsumerCount = static_cast<int>(sizeof(kConsumers) / sizeof(kConsumers[0]));

// What wants an L3 press now.
struct L3Claims {
    bool down = false;           // L3 is down
    bool standoffKick = false;   // standoff::KickTakesL3
    bool mushinKick = false;     // mushin::KickTakesL3
    WeaponClass weapon{};        // the weapon whose scabbard the left grip may hold
    bool scabbardHeld = false;   // the left grip on that scabbard (for the log's taker)
};

struct L3Route {
    L3User taker = L3User::Game;  // the highest-priority consumer that took it (the log's)
    bool slideUp = false;         // NativeDraw's in.thumb
    bool missMark = false;
};

inline bool Claims(const L3Claims& c, L3User u) {
    switch (u) {
        case L3User::StandoffKick: return c.standoffKick;
        case L3User::MushinKick: return c.mushinKick;
        case L3User::SlideUp: return c.weapon.thumbSlideUp;
        case L3User::MissMark: return true;
        case L3User::Game: return true;
    }
    return false;
}

inline L3Route RouteL3(const L3Claims& c) {
    L3Route r;
    if (!c.down) {
        return r;
    }
    bool slideUp = true, missMark = true, taken = false;
    for (const L3Consumer& k : kConsumers) {
        if (!Claims(c, k.user)) {
            continue;
        }
        if (k.user == L3User::SlideUp) {
            r.slideUp = slideUp;
            // It acts only with the scabbard in the left grip: then it is the taker.
            if (slideUp && c.scabbardHeld && !taken) {
                r.taker = k.user;
                taken = true;
            }
            continue;
        }
        if (k.user == L3User::MissMark) {
            r.missMark = missMark;
            if (missMark && !taken) {
                r.taker = k.user;
                taken = true;
            }
            continue;
        }
        if (k.user == L3User::Game) {
            if (!taken) {
                r.taker = k.user;
                taken = true;
            }
            continue;
        }
        if (!taken) {
            r.taker = k.user;
            taken = true;
        }
        slideUp = slideUp && !k.blocksSlideUp;
        missMark = missMark && !k.blocksMissMark;
    }
    return r;
}

}  // namespace tsv::weapon
