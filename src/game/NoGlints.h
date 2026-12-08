#pragma once

// no_glints.txt and attack_tell.txt (docs/GAME-SOUND.md "The glints at the source"). No game
// code here, so it is tested on its own (tests/no_glints_selftest.cpp); the hook is in
// NoGlintsGame.cpp.
//
// The owner, 2026-12-08: "Remove all blue and red glints from the game and all sound effects to
// let you know an unblockable is coming." Until then the glints were only kept out of the eyes
// while the fight flag was up (the eyes got the world without the UI pass); they still showed
// before and around fights and on the HUD's quads.
//
// [static, build v1053.9.1110.1020] The glint is the weapon's WINDUP EFFECT: every gadget (a
// weapon) carries a `CGadget::CWindupEffects` at gadget +0x7A0 (the name is the particle tag at
// +0x1209810). The game's script arms it for an attack (the native at +0xCEA360 ->
// +0x87D540(windup, id, effect): +0x38 a scripted thing's id, +0x40 a particle effect, state 0).
// Each frame the windup's update +0x87D790 asks the attacker's predicted impact (+0xB20D00 on
// his comp) and, when it is closer than the difficulty's lead (the floats at +0x1209830: 1.0,
// 0.8, 0.6, 0.5 s, picked by +0x51F3A0), fires it: SetState +0x87D2A0(windup, 1, &lead) plays
// the particle effect on the gadget (+0x5B4600 at +0x87D46A, tag "CGadget::CWindupEffects")
// and starts the scripted thing (type 0x102, its variable 0xF78B43FC48 set to the lead). State
// -1 stops both, clears +0x38/+0x40 and takes the windup off the update list. Nothing in the
// game's combat reads the windup: the block, the parry and the outcome come from the attack's
// ability (+0x87AA70, +0x86F0F0), not from it.
//
// So the mod refuses state 1 at SetState's entry: the windup goes to -1 instead (stopped, as if
// the attack ended), and the glint (the flash, its light, its scripted thing and whatever sound
// that thing plays) never starts. Every weapon, every attack, in and out of fights.
//
// The replacement tell (attack_tell.txt): the same moment is the attack's warning, so when the
// attacker's target is Jin, both controllers buzz: twice for a red (unblockable) attack, once
// for a blue one. The kind: the game's own "can he block it" (+0x87AA70(gadget, ability key,
// Jin)): -1 is "cannot be blocked" (the ability's unblockable tags, FORCE_UNBLOCKABLE_ATTACKS,
// or a weapon he lacks the skill for): red; 0 or 1: blue. attack_tell.txt may name effects:
// `red 0x<effect>` / `blue 0x<effect>` (from the log's `glint:` lines) win over that.

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace tsv::noglints {

// --- The game's code (checked at the start; nothing is hooked or called on other bytes) -------

// SetState(windup, state, float* lead): `push rbx; push rsi; push rdi; sub rsp, 0xA0; mov rax,
// [rip+...]` (the stack cookie).
inline constexpr uintptr_t kSetState = 0x87D2A0;
inline constexpr uint8_t kSetStateBytes[] = {0x40, 0x53, 0x56, 0x57, 0x48, 0x81, 0xEC,
                                             0xA0, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x05};
// int CanBlock(gadget, ability key, defender): -1 he cannot, 0 an ordinary attack, 1 he can by a
// skill (+0x87ACA0).
inline constexpr uintptr_t kCanBlock = 0x87AA70;
inline constexpr uint8_t kCanBlockBytes[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C,
                                             0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48};
// The windup: +0x10 its gadget, +0x30 its state (-1 off, 0 armed, 1 fired), +0x38 the scripted
// thing's id, +0x40 the particle effect.
inline constexpr uintptr_t kWindupGadget = 0x10, kWindupState = 0x30, kWindupThing = 0x38,
                           kWindupEffect = 0x40;
// The gadget: [[+0x5A8]+0x28] its owner; [+0x5E8] its current ability row (+0 the key).
inline constexpr uintptr_t kGadgetHolder = 0x5A8, kHolderOwner = 0x28, kGadgetAbility = 0x5E8;
// The person: [+0x9C8] his comp; [comp+0x510] his target spec (+0x30 kind, +0x38 the person
// for kinds 0, 1 and 7; HitLog.cpp SpecTarget).
inline constexpr uintptr_t kPersonComp = 0x9C8, kCompTarget = 0x510, kSpecKind = 0x30,
                           kSpecPerson = 0x38;

inline constexpr int kFire = 1;
inline constexpr int kStop = -1;

// --- no_glints.txt: on without it ------------------------------------------------------------

namespace detail {
inline std::vector<std::string> Words(const std::string& text) {
    std::vector<std::string> out;
    std::string word;
    bool comment = false;
    for (size_t i = 0; i <= text.size(); ++i) {
        const char ch = i < text.size() ? text[i] : '\n';
        if (ch == '\n') comment = false;
        if (ch == '#') comment = true;
        if (comment || std::isspace(static_cast<unsigned char>(ch)) || ch == ',') {
            if (!word.empty()) {
                out.push_back(word);
                word.clear();
            }
        } else {
            word += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        }
    }
    return out;
}

inline bool Hex64(const std::string& w, uint64_t* out) {
    if (w.empty() || w.size() > 18) return false;
    char* end = nullptr;
    const unsigned long long v = std::strtoull(w.c_str(), &end, 16);
    if (!end || *end != '\0' || v == 0) return false;
    *out = v;
    return true;
}
}  // namespace detail

// The glints are refused unless the file says `off`. No file: refused.
inline bool ParseNoGlints(bool exists, const std::string& text) {
    if (!exists) return true;
    for (const std::string& w : detail::Words(text)) {
        if (w == "off") return false;
    }
    return true;
}

// The decision at SetState's entry: the state the game asked for, or kStop for a fire.
inline int StateToRun(bool on, int asked) { return on && asked == kFire ? kStop : asked; }

// --- attack_tell.txt: on without it ----------------------------------------------------------

enum class Kind { Red, Blue };

struct TellSettings {
    bool on = true;
    std::vector<uint64_t> red;   // effects (or scripted things' ids) named red
    std::vector<uint64_t> blue;  // and blue
    int errors = 0;
};

// Words: `off`; `red <hex>`, `blue <hex>` (0x optional). '#' starts a comment.
inline TellSettings ParseTell(bool exists, const std::string& text) {
    TellSettings s;
    if (!exists) return s;
    const std::vector<std::string> w = detail::Words(text);
    for (size_t i = 0; i < w.size(); ++i) {
        if (w[i] == "off") {
            s.on = false;
        } else if (w[i] == "on") {
            s.on = true;
        } else if ((w[i] == "red" || w[i] == "blue") && i + 1 < w.size()) {
            uint64_t id = 0;
            if (detail::Hex64(w[i + 1], &id)) {
                (w[i] == "red" ? s.red : s.blue).push_back(id);
            } else {
                ++s.errors;
            }
            ++i;
        } else {
            ++s.errors;
        }
    }
    return s;
}

inline bool Listed(const std::vector<uint64_t>& list, uint64_t id) {
    for (uint64_t v : list) {
        if (v == id) return true;
    }
    return false;
}

// `canBlock`: the game's answer (-1, 0, 1), or anything else when it could not be asked.
inline Kind Classify(const TellSettings& s, uint64_t effect, uint64_t thing, int canBlock) {
    if (Listed(s.red, effect) || Listed(s.red, thing)) return Kind::Red;
    if (Listed(s.blue, effect) || Listed(s.blue, thing)) return Kind::Blue;
    return canBlock == -1 ? Kind::Red : Kind::Blue;
}

inline const char* Name(Kind k) { return k == Kind::Red ? "red" : "blue"; }

// The buzz: `count` pulses of `ms` at `strength`, `gapMs` from one start to the next.
struct Pattern {
    int count;
    float strength;
    unsigned ms;
    unsigned gapMs;
};

inline constexpr Pattern kRedTell{2, 0.9f, 70, 150};
inline constexpr Pattern kBlueTell{1, 0.55f, 45, 0};

inline Pattern PatternOf(Kind k) { return k == Kind::Red ? kRedTell : kBlueTell; }

// A tell only for an attack at Jin by someone else, with the switch on.
inline bool ShouldTell(bool on, uintptr_t attacker, uintptr_t target, uintptr_t jin) {
    return on && jin != 0 && attacker != 0 && attacker != jin && target == jin;
}

// The same windup fired again within this is one attack (the update may ask more than once).
inline constexpr uint64_t kSameAttackMs = 400;

}  // namespace tsv::noglints
