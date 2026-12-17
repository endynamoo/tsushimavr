#pragma once

// What a held shield sounds like (2026-12-17, the owner in the headset: "Shield bash threshold too
// high and plays katana sound when it should play shield bash sound when jin gets hit").
//
// Where the katana came from: the game knows only the katana. A strike the player's shield parries
// goes to the game's own guard when the katana is in the other hand (BlockHit.cpp PressArm), and
// that guard plays the katana's block; a bash is a hit made with the katana's data (RealHit.cpp
// MakeHit), so the game plays the katana's hit. A strike that the mod meets itself plays nothing.
//
// The game's sounds have names. Its cue is the 64-bit hash of a name (EffectCatalogue.h NameHash),
// and the Wwise event behind it the 32-bit FNV-1 of the same name. Every name below was matched on
// both against the cue table of init_sound.sprig (11 216 cues) [data, high], and the shields' events
// are in common_sound.sprig's bank, always loaded [data, high]. Which of them the game posts in a
// fight is read from their names, not heard yet [medium]: each contact's log line lists what was
// heard at it.
//
// So, while the shield is what met the strike (or struck): the katana's cues are dropped, for that
// contact only, and the game's own shield impact plays at the shield, as when a Mongol's shield is
// hit. With no game sound (another build), or with `source synth`, the mod's own (ShieldSynth.h).
//
// shield_sounds.txt (read live; on while the file is there, as it ships):
//   off                      the katana's sounds as before
//   source game|synth|both   which plays (game)
//   volume <0..1>            the mod's own, by the hit's power too (0.7); the game's keep its mix
//   keep_clash               the katana's are not dropped
//   window <ms>              how long after the contact the katana's are dropped (450; 50 to 1500)
//   block|counter|bump|launch <name|0x hex>   another cue of the game's for that contact
//   drop <name|0x hex>       one more cue to drop (up to 8)
// No game or Windows code here (shield_sound_selftest).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "game/EffectCatalogue.h"

namespace tsv::shieldsound {

using fxcat::NameHash;

// The Wwise event of a cue: FNV-1 (32 bit) of the same name, lower case.
inline constexpr uint32_t EventHash(const char* s) {
    uint32_t h = 2166136261u;
    for (; s && *s; ++s) {
        const char c = (*s >= 'A' && *s <= 'Z') ? static_cast<char>(*s - 'A' + 'a') : *s;
        h = (h * 16777619u) ^ static_cast<uint8_t>(c);
    }
    return h;
}

// --- The contact -------------------------------------------------------------------------------

enum class Shield : uint8_t { Round, Tall, Buckler, Count };
enum class Event : uint8_t { Block, Counter, Bump, Launch, Count };
inline constexpr int kShields = static_cast<int>(Shield::Count);
inline constexpr int kEvents = static_cast<int>(Event::Count);

// By its name (ForeignWeapon.h's rows: "an enemy's round shield", "tall shield", "buckler").
inline Shield ShieldOf(const char* name) {
    if (name && std::strstr(name, "tall")) return Shield::Tall;
    if (name && std::strstr(name, "buckler")) return Shield::Buckler;
    return Shield::Round;
}

inline const char* EventName(Event e) {
    switch (e) {
        case Event::Block: return "a block";
        case Event::Counter: return "a counter";
        case Event::Bump: return "a bump";
        case Event::Launch: return "a launch";
        default: return "?";
    }
}
inline bool IsBash(Event e) { return e == Event::Bump || e == Event::Launch; }

// --- The cues ----------------------------------------------------------------------------------

// The shield's. `wpn_shield_heavy_block` is the body of `wpn_shield_metal_large_block` without the
// two metal layers that one adds to the same sound [data]: the thud. The attack impacts are the
// Mongols' own shield bashes.
inline const char* CueName(Shield s, Event e) {
    switch (e) {
        case Event::Block:
            return s == Shield::Tall      ? "wpn_shield_heavy_block"
                   : s == Shield::Buckler ? "wpn_mongol_buckler_block"
                                          : "wpn_mongol_shield_block";
        case Event::Counter:
            return s == Shield::Tall ? "wpn_shield_heavy_attack_impact" : "wpn_mongol_shield_attack_impact";
        case Event::Bump: return "wpn_mongol_shield_attack_impact";
        case Event::Launch: return "wpn_shield_heavy_attack_impact";
        default: return "";
    }
}

// The katana's, dropped while a shield's contact lasts. `guard`: at a strike the shield met; `bash`:
// at a bash. `hero`: only the player's katana makes it, so it needs no place; the others are dropped
// only on the contact's own person or right at it (an enemy's clash elsewhere is his).
struct Steel {
    const char* name;
    bool guard, bash, hero;
};
inline constexpr Steel kSteel[] = {
    {"wpn_hero_katana_block", true, true, true},
    {"wpn_hero_katana_block_counter", true, true, true},
    {"wpn_hero_katana_block_scrape", true, true, true},
    {"wpn_hero_katana_whoosh_block", true, false, true},
    {"wpn_hero_katana_impact", true, true, true},
    {"wpn_katana_block_break_hero", true, false, true},
    {"wpn_katana_block_break", true, true, false},
    {"wpn_spear_impact_blade", true, false, false},
    {"wpn_hero_swing_blocked", false, true, true},
    {"wpn_hero_katana_impact_end", false, true, true},
    {"wpn_hero_katana_hit", false, true, true},
    {"wpn_hero_katana_hit_flesh", false, true, true},
    {"wpn_hero_katana_slice", false, true, true},
    {"wpn_hero_katana_stab", false, true, true},
    {"wpn_hero_katana_stab_light", false, true, true},
    {"wpn_hero_katana_stab_heavy", false, true, true},
    {"fx_sword_impact_gore_spurt", false, true, false},
    {"wpn_npc_katana_block", false, true, false},
    {"wpn_large_sword_block", false, true, false},
};

inline const Steel* SteelOf(uint64_t cue) {
    for (const Steel& s : kSteel) {
        if (NameHash(s.name) == cue) return &s;
    }
    return nullptr;
}
inline const Steel* SteelOfEvent(uint32_t event) {
    for (const Steel& s : kSteel) {
        if (EventHash(s.name) == event) return &s;
    }
    return nullptr;
}

// Whether a dropped cue is the meeting itself, so that the shield's own sound is due: not a whoosh
// on the way to it, nor a cue the file only adds to the list.
inline bool Lands(const Steel* s) { return s && !std::strstr(s->name, "whoosh"); }

// A cue's name for the log, or null: the ones above and the common ones round a fight.
inline const char* NameOf(uint64_t cue) {
    if (const Steel* s = SteelOf(cue)) return s->name;
    for (int s = 0; s < kShields; ++s) {
        for (int e = 0; e < kEvents; ++e) {
            const char* n = CueName(static_cast<Shield>(s), static_cast<Event>(e));
            if (NameHash(n) == cue) return n;
        }
    }
    static constexpr const char* kOthers[] = {
        "wpn_mongol_shield_block_hero", "wpn_mongol_buckler_block_hero", "wpn_shield_metal_small_block",
        "wpn_shield_metal_medium_block", "wpn_shield_metal_large_block", "wpn_shield_metal_small_block_hero",
        "wpn_shield_metal_medium_block_hero", "wpn_shield_metal_large_block_hero", "wpn_shield_spiked_block",
        "wpn_shield_heavy_slam", "wpn_shield_heavy_attack_impact_hero", "wpn_mongol_shield_attack_impact_hero",
        "wpn_mongol_shield_impact", "wpn_mongol_shield_whoosh", "wpn_mongol_shield_heavy_whoosh",
        "wpn_shield_block_break", "wpn_shield_heavy_block_break", "wpn_npc_katana_hit", "wpn_npc_katana_hit_flesh",
        "wpn_npc_katana_whoosh_light", "wpn_npc_katana_whoosh_heavy", "wpn_npc_katana_stab_hero",
        "wpn_hero_katana_whoosh_light", "wpn_hero_katana_whoosh_heavy", "wpn_hero_katana_blocked_kick",
        "wpn_club_hit_flesh", "wpn_club_hit_flesh_hero", "wpn_axe_large_hit_flesh", "wpn_sword_large_hit_flesh",
        "wpn_spear_impact_slice", "wpn_spear_impact_stab", "wpn_pike_impact_slice_hero", "wpn_pike_impact_stab_hero",
        "wpn_generic_melee_impact", "fx_hero_stagger_enemy", "fx_blood_spray", "fx_blood_spray_med", "fx_blood_light",
        "fx_blood_splatter_ground", "ui_perfect_parry", "ui_block_break_stinger", "mongol_melee"};
    for (const char* n : kOthers) {
        if (NameHash(n) == cue) return n;
    }
    return nullptr;
}

// --- shield_sounds.txt -------------------------------------------------------------------------

enum class Source : uint8_t { Game, Synth, Both };
inline const char* SourceName(Source s) {
    return s == Source::Game ? "the game's" : s == Source::Synth ? "the mod's own" : "the game's and the mod's own";
}

inline constexpr float kVolumeDefault = 0.7f;
inline constexpr uint32_t kWindowDefault = 450;
inline constexpr int kMostDrops = 8;

struct Settings {
    bool on = false;
    Source source = Source::Game;
    float volume = kVolumeDefault;
    bool keepClash = false;
    uint32_t windowMs = kWindowDefault;
    uint64_t cue[kEvents] = {};  // 0: CueName's
    uint64_t drop[kMostDrops] = {};
    int drops = 0;
    int errors = 0;
    bool operator==(const Settings&) const = default;
};

// A cue word: 0x-hex, or a name (hashed as the game does). 0 for none.
inline uint64_t CueWord(const std::string& w) {
    if (w.size() > 1 && w[0] == '0' && (w[1] == 'x' || w[1] == 'X')) {
        char* end = nullptr;
        const uint64_t v = std::strtoull(w.c_str() + 2, &end, 16);
        return w.size() > 2 && end && *end == 0 ? v : 0;
    }
    return NameHash(w.c_str());
}

// `there`: the file is in the game folder.
inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.on = there;
    if (!there) return s;
    std::istringstream lines(text);
    std::string line;
    while (std::getline(lines, line)) {
        const size_t comment = line.find('#');
        if (comment != std::string::npos) line.resize(comment);
        std::istringstream words(line);
        std::string w;
        while (words >> w) {
            std::string v;
            if (w == "off") {
                s.on = false;
            } else if (w == "on") {
                s.on = true;
            } else if (w == "keep_clash") {
                s.keepClash = true;
            } else if (w == "source" && words >> v) {
                if (v == "game") s.source = Source::Game;
                else if (v == "synth") s.source = Source::Synth;
                else if (v == "both") s.source = Source::Both;
                else ++s.errors;
            } else if ((w == "volume" || w == "window") && words >> v) {
                char* end = nullptr;
                const float f = std::strtof(v.c_str(), &end);
                if (end == v.c_str() || *end || !std::isfinite(f)) ++s.errors;
                else if (w == "volume") s.volume = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
                else s.windowMs = static_cast<uint32_t>(f < 50.0f ? 50.0f : f > 1500.0f ? 1500.0f : f);
            } else if ((w == "block" || w == "counter" || w == "bump" || w == "launch" || w == "drop") && words >> v) {
                const uint64_t cue = CueWord(v);
                if (!cue || (w == "drop" && s.drops >= kMostDrops)) {
                    ++s.errors;
                } else if (w == "drop") {
                    s.drop[s.drops++] = cue;
                } else {
                    const Event e = w == "block"     ? Event::Block
                                    : w == "counter" ? Event::Counter
                                    : w == "bump"    ? Event::Bump
                                                     : Event::Launch;
                    s.cue[static_cast<int>(e)] = cue;
                }
            } else {
                ++s.errors;
            }
        }
    }
    return s;
}

inline uint64_t CueFor(const Settings& s, Shield shield, Event e) {
    const uint64_t own = s.cue[static_cast<int>(e)];
    return own ? own : NameHash(CueName(shield, e));
}

// Whether a cue of the game's is dropped in a contact of kind `e`. `atIt`: on the contact's own
// person, or within kReach of it.
inline constexpr float kReach = 250.0f;  // cm
inline bool Drops(const Settings& s, Event e, uint64_t cue, bool atIt) {
    if (!s.on || s.keepClash) return false;
    for (int i = 0; i < s.drops; ++i) {
        if (s.drop[i] == cue) return atIt;
    }
    const Steel* steel = SteelOf(cue);
    return steel && (IsBash(e) ? steel->bash : steel->guard) && (steel->hero || atIt);
}
// The same at Wwise's door, where the place is not known: only the player's own.
inline bool DropsEvent(const Settings& s, Event e, uint32_t event) {
    if (!s.on || s.keepClash) return false;
    const Steel* steel = SteelOfEvent(event);
    return steel && steel->hero && (IsBash(e) ? steel->bash : steel->guard);
}

// How loud the mod's own is (0.4 to 1): by the strike's speed, or the push of a bash (cm/s).
inline float Power(Event e, float speed) {
    const float v = std::isfinite(speed) && speed > 0.0f ? speed : 0.0f;
    const float base = e == Event::Launch ? 0.8f : e == Event::Counter ? 0.65f : e == Event::Bump ? 0.5f : 0.4f;
    const float full = IsBash(e) ? 900.0f : 1600.0f;  // cm/s: the loudest
    return base + (1.0f - base) * (v >= full ? 1.0f : v / full);
}

// --- The contact's time ------------------------------------------------------------------------

// One contact at a time, from its start (a guard asked of the game, a strike met, a bash) until
// `until`. A guard is asked before they meet: its sound waits for the meeting, or for the game's own
// clash, whichever comes first (`owed`).
struct Contact {
    uint32_t number = 0;
    Event event = Event::Block;
    uint64_t foe = 0;
    uint64_t began = 0, until = 0;
    bool open = false;
    bool owed = false;
    bool played = false;

    void Open(Event e, uint64_t who, uint64_t now, uint64_t ms) {
        ++number;
        event = e;
        foe = who;
        began = now;
        until = now + ms;
        open = true;
        owed = played = false;
    }
    bool Live(uint64_t now) const { return open && now < until; }
    // The strike of `who` the shield met now: the one its guard was asked for?
    bool Same(uint64_t who, uint64_t now) const { return Live(now) && !IsBash(event) && foe == who; }
    // Its sound is due: once only.
    void Owe() { owed = open && !played; }
    bool TakeOwed() {
        if (!open || !owed || played) return false;
        owed = false;
        played = true;
        return true;
    }
    // The mod made a hit on `who`: on another person, or on the bashed one once the bash's own hits
    // are made (in the same moment), it is a blade's (or a fist's) own, and so are the sounds after
    // it. Not while the shield's own sound is still to come.
    static constexpr uint64_t kOwnHitsMs = 60;
    bool EndsAtHit(uint64_t who, uint64_t now) const {
        return open && played && (who != foe || (IsBash(event) && now > began + kOwnHitsMs));
    }
};

}  // namespace tsv::shieldsound
