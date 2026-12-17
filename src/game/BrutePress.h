#pragma once

// Brutes press (2026-12-17). The owner, headset, bout 370: "Brutes roll too much they should
// attack more and be aggressive and that can close them out."
//
// What bout 370's log and recording show (docs/BRUTE-PRESS.md has the counts):
//   - the mod's own sidestep (EnemyDodge.cpp) rolled the brutes away: 7 asked, 7 played in 26 s
//     within 12 m, each up to 1.5 s long with his AI's other requests waiting. In the recording of
//     the last one's fight every roll is one of them;
//   - between them he stood: his director gave him no order to attack (role 2, or role 0 with
//     instruction 0 while an arrow wave ran) for 16 of his 26 s within 12 m, and within 0.1 s
//     of being told to attack he attacked.
// So: (1) each kind has its own share of the sidestep's chance (`brute`, `shield`, `light` in
// enemy_dodge.txt), and (2) one heavy enemy at a time, the presser, is always one of his wave's
// attackers, also in a ranged wave and when he joined late (`press*` in more_attackers.txt). His
// attacks, his own waits between them and their damage are the game's. He is not pressed with a
// broken guard.
//
// Pure logic, no game or Windows code (brute_press_selftest); BrutePressGame.cpp has the game side.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>

#include "game/AnimalKind.h"

namespace tsv::brutepress {

// --- Who is who ------------------------------------------------------------------------------

enum class Kind : uint8_t { Light, Shield, Heavy };
inline constexpr int kKinds = 3;
inline const char* Name(Kind k) {
    return k == Kind::Heavy ? "brute" : (k == Kind::Shield ? "shield" : "light");
}

// The game's own flags of an archetype (AnimalKind.h): the heavy body (Brute, HeavyShieldman,
// HeavyAxeman, FireLancer, OniBrute, BloodBrute) and the bosses and duelists.
inline constexpr uint32_t kHeavyFlag = 0x10, kBossFlag = 0x01000000;

inline Kind KindOf(int32_t archetype) {
    const uint32_t flags = animal::Flags(archetype);
    if ((flags & animal::kPersonFlag) && (flags & kHeavyFlag)) return Kind::Heavy;
    if (std::strstr(animal::Name(archetype), "Shieldman")) return Kind::Shield;
    return Kind::Light;
}

// Who may press: a heavy one, never a boss (his fight is the script's).
inline bool Presses(int32_t archetype) {
    return KindOf(archetype) == Kind::Heavy && !(animal::Flags(archetype) & kBossFlag);
}

// --- The words --------------------------------------------------------------------------------

namespace detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '='; }
// The token after `word` anywhere in `text` (the last one counts). False when there is none.
inline bool After(const std::string& text, const char* word, std::string* out) {
    std::string token;
    bool next = false, found = false;
    for (size_t i = 0; i <= text.size(); ++i) {
        if (i < text.size() && !Space(text[i])) {
            token += text[i];
            continue;
        }
        if (token.empty()) continue;
        if (next) {
            *out = token;
            found = true;
        }
        next = token == word;
        token.clear();
    }
    return found;
}
// A number after `word`, held to its range; anything else leaves `value`.
inline void Number(const std::string& text, const char* word, float least, float most, float* value) {
    std::string token;
    if (!After(text, word, &token)) return;
    char* end = nullptr;
    const float v = std::strtof(token.c_str(), &end);
    if (end == token.c_str() || !std::isfinite(v)) return;
    *value = v < least ? least : (v > most ? most : v);
}
}  // namespace detail

// enemy_dodge.txt, after its numbers: "brute 0.05", "shield 0.05", "light 1": the share of the
// sidestep's chance each kind has (0: never).
inline constexpr float kBruteDodge = 0.05f, kShieldDodge = 0.05f, kLightDodge = 1.0f;

struct Shares {
    float of[kKinds] = {kLightDodge, kShieldDodge, kBruteDodge};
    float Of(Kind k) const { return of[static_cast<int>(k)]; }
};
inline bool operator==(const Shares& a, const Shares& b) {
    return a.of[0] == b.of[0] && a.of[1] == b.of[1] && a.of[2] == b.of[2];
}
inline Shares ParseShares(const std::string& text) {
    Shares s;
    detail::Number(text, "light", 0.0f, 1.0f, &s.of[static_cast<int>(Kind::Light)]);
    detail::Number(text, "shield", 0.0f, 1.0f, &s.of[static_cast<int>(Kind::Shield)]);
    detail::Number(text, "brute", 0.0f, 1.0f, &s.of[static_cast<int>(Kind::Heavy)]);
    return s;
}

// more_attackers.txt, each on its own line (MoreAttackers.h Parse leaves lines that start with
// "press" alone): "press on|off", "press_range 20" (m), "press_turn 12" (s).
struct Settings {
    bool on = true;
    float rangeM = 20.0f;  // a heavy enemy this near presses
    float turnS = 12.0f;   // then another one, if there is one
};
inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.rangeM == b.rangeM && a.turnS == b.turnS;
}
inline Settings Parse(const std::string& text) {
    Settings s;
    std::string token;
    if (detail::After(text, "press", &token)) {
        if (token == "off" || token == "0") s.on = false;
        if (token == "on" || token == "1") s.on = true;
    }
    detail::Number(text, "press_range", 3.0f, 40.0f, &s.rangeM);
    detail::Number(text, "press_turn", 2.0f, 120.0f, &s.turnS);
    return s;
}

// --- The presser: one at a time -----------------------------------------------------------------

struct Heavy {
    uintptr_t who = 0;
    uint64_t seenMs = 0;  // his director last updated with him against the player
    float cm = 0.0f;      // from the player, on the flat
    bool fit = false;     // alive, his guard not broken, not bound
};
inline constexpr int kMostHeavies = 16;
inline constexpr uint64_t kSeenMs = 1000;     // a director that did not update this long: gone
inline constexpr float kKeepShare = 1.25f;    // the presser may be this much past the range

class Turns {
public:
    // One director's look at one heavy enemy.
    void See(const Heavy& h) {
        Heavy* slot = nullptr;
        for (Heavy& e : heavies_) {
            if (e.who == h.who) {
                slot = &e;
                break;
            }
            if (!slot || e.seenMs < slot->seenMs) slot = &e;
        }
        *slot = h;
    }
    // Who presses now: the same one for a turn (and on, with nobody else), else the nearest other
    // within the range. 0: nobody. True in `changed` when it is another one than before.
    uintptr_t Update(uint64_t now, const Settings& s, bool* changed) {
        const uintptr_t was = presser_;
        const float range = s.rangeM * 100.0f;
        bool keep = false;
        const Heavy* best = nullptr;
        for (const Heavy& e : heavies_) {
            if (!e.who || !e.fit || now - e.seenMs > kSeenMs) continue;
            if (e.who == presser_) {
                keep = e.cm <= range * kKeepShare;
            } else if (e.cm <= range && (!best || e.cm < best->cm)) {
                best = &e;
            }
        }
        const bool over = static_cast<float>(now - sinceMs_) >= s.turnS * 1000.0f;
        if (!s.on) {
            presser_ = 0;
        } else if (!keep || (over && best)) {
            presser_ = best ? best->who : 0;
        }
        *changed = presser_ != was;
        if (*changed) sinceMs_ = now;
        return presser_;
    }
    uintptr_t presser() const { return presser_; }
    uint64_t sinceMs() const { return sinceMs_; }

private:
    Heavy heavies_[kMostHeavies];
    uintptr_t presser_ = 0;
    uint64_t sinceMs_ = 0;
};

// The director's current wave, by its vtable.
enum class Wave : uint8_t { None, Melee, Ranged, Other };

// Whether the presser's role is raised to an attacker's (0): only from "wait" (2), and only in the
// melee wave and the ranged waves whose updates read each member's role.
inline bool Lifts(Wave wave, int32_t role) {
    return role == 2 && (wave == Wave::Melee || wave == Wave::Ranged);
}

}  // namespace tsv::brutepress
