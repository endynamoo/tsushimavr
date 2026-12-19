#pragma once

// The game hero's own grunts and breaths, dropped (docs/SAMURAI-CREATOR-RESEARCH.md section 9; the
// owner, 2026-12-18: "Samurai creator needs to be inspected and corrected for the sound portion so
// we can start creating our own Onryo's and remove the `Jin` persona we currently have"). Pure: no
// game or Windows code, tested by samurai_creator_selftest; the game's side is HeroVoiceGame.cpp
// (herogrunts::DropPosted, called from the PostEvent hook in GameSound.cpp).
//
// Where the hero's vocal sounds are [static, data: the game's sound packages read 2026-12-18, names
// and ids only]: not in `common_sound` (round 1's guess, the layer 0x02141B55 under 51 events, is
// the HORSE: its actor-mixer 0x26753E59 is routed to the bus `horse`, its children to `horse_vox`,
// `horse_footsteps`, `horse_movement`), but in a small bank of its own inside core_common, the bank
// named `hero` (Wwise id 0xBE8866A9 = FNV("hero"), 15 events, always loaded). Its events whose
// sounds go to the voice buses (`voice` > ... > the hero's voice bus 0x5329468C, and `breathing`)
// are the hero's vocals; the others go to the foley buses and stay. The hero's voice FILES
// (barks, exert lines, dialogue) are another path: the line resolver, HeroVoice.h.
//
// Each event here is watched (its first post logged with its object, a 60 s tally); only those of
// kind Effort, and of kind Breath unless `grunts breaths`, are dropped. Stops and breaks are never
// dropped (a loop started before a change of mind still ends).

#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::herogrunts {

enum class Kind : uint8_t {
    Effort,       // the hero's effort vocals: DROPPED (unless `grunts on`)
    Breath,       // the hero's breathing (starts): DROPPED (unless `grunts on` or `grunts breaths`)
    Stop,         // a stop or break of one of the above: kept
    Foley,        // the hero bank's foley (cloth, body): kept
    VoiceFile,    // the voice-file players (external sources): kept, the line resolver decides the line
    Other,        // the hero bank's, on a bus outside the mix tree: kept
    Horse,        // round 1's guess, really the horse: kept (watched to prove it)
    ClassEffort,  // the Legends class effort (legends_mode_sound, not loaded in story): kept
};

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Effort: return "effort";
        case Kind::Breath: return "breath";
        case Kind::Stop: return "stop";
        case Kind::Foley: return "foley";
        case Kind::VoiceFile: return "voice file";
        case Kind::Other: return "other";
        case Kind::Horse: return "horse";
        default: return "class effort";
    }
}

struct Watched {
    uint32_t event;  // Wwise event id
    Kind kind;
    const char* what;
};

// Every id below: the event's actions read in its bank (Play 0x04, Stop 0x01, Break 0x1C), its
// sounds' output bus followed up the actor-mixer tree to a bus whose name was matched by its FNV id.
inline constexpr Watched kWatched[] = {
    // The bank `hero` (core_common), the voice buses: dropped.
    {0x8000A271, Kind::Effort, "the hero's effort (14 sounds, 7 takes x hero_player local/remote, the hero's voice bus)"},
    {0x6D0BA721, Kind::Breath, "the hero's exertion breathing (30 sounds, character_exertion, bus `breathing`)"},
    {0x53FBFBA5, Kind::Breath, "the hero's breathing (18 sounds, bus `breathing`)"},
    {0xACBA3B79, Kind::Breath, "the hero's breaths (19 sounds, the voice bus)"},
    {0x4D89B393, Kind::Breath, "the hero's breaths (19 sounds and 1, the voice bus)"},
    // Their stops and breaks: kept.
    {0xA5FF3043, Kind::Stop, "break of 6D0BA721's breathing"},
    {0x87EA284F, Kind::Stop, "break of 53FBFBA5's breathing"},
    {0x1625045B, Kind::Stop, "break of the voice-bus breaths"},
    {0xC1119E5E, Kind::Stop, "stop of the voice-bus breaths"},
    {0x3BDED431, Kind::Stop, "stop of 4EB49153"},
    // The bank `hero`, not vocal: kept.
    {0x4EB49153, Kind::Other, "18 sounds on bus 0x4F89FAA7 (outside the mix tree)"},
    {0x2E150CAF, Kind::Foley, "the hero's foley (10 sounds)"},
    {0x659941B8, Kind::Foley, "the hero's foley (9 sounds, on his animations)"},
    {0x749F3D12, Kind::Foley, "the hero's foley (5 sounds, on his animations)"},
    {0xB1F83F41, Kind::Foley, "the hero's foley (6 sounds, on his animations)"},
    // common_sound, the hero's voice buses, external sources (the voice files): kept.
    {0x8A9159AB, Kind::VoiceFile, "the hero's voice-file player"},
    {0x00A07C66, Kind::VoiceFile, "the hero's exert voice-file player (bus `exert_hero`)"},
    {0x06E6DFCF, Kind::VoiceFile, "the hero's exert voice-file player (bus `exert_hero`)"},
    {0x592A302D, Kind::VoiceFile, "the hero's exert voice-file player (bus `exert_hero`)"},
    {0xA028A63F, Kind::VoiceFile, "the hero's exert voice-file player (bus `exert_hero`)"},
    {0xF2D6A65D, Kind::VoiceFile, "the hero's exert voice-file player with a pause (bus `exert_hero`)"},
    {0xA56650FA, Kind::Stop, "stop of an exert voice file"},
    // Not the hero's: watched only.
    {0xD8314EB4, Kind::Horse, "the horse's exertion layer (round 1's guess at the hero's grunts)"},
    {0x0F446139, Kind::ClassEffort, "the Legends class effort (in legends_mode_sound: not loaded in story)"},
};
inline constexpr int kWatchedCount = static_cast<int>(sizeof(kWatched) / sizeof(kWatched[0]));

// Its index in kWatched, or -1.
inline int Find(uint32_t event) {
    for (int i = 0; i < kWatchedCount; ++i) {
        if (kWatched[i].event == event) return i;
    }
    return -1;
}

// creator.txt `grunts`: off (shipped: the hero's efforts and breaths dropped), breaths (only the
// efforts dropped, the breathing kept), on (the game's own).
enum class Mode : uint8_t { Off, Breaths, On };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Off: return "off (the game hero's efforts and breaths dropped)";
        case Mode::Breaths: return "breaths (the game hero's efforts dropped, the breathing kept)";
        default: return "on (the game hero's own efforts and breaths)";
    }
}

inline bool Drops(Mode m, Kind k) {
    if (m == Mode::On) return false;
    return k == Kind::Effort || (k == Kind::Breath && m == Mode::Off);
}

// The 60 s tally: per watched event, posts and drops.
struct Tally {
    uint32_t posted[kWatchedCount] = {};
    uint32_t dropped[kWatchedCount] = {};
    bool Any() const {
        for (int i = 0; i < kWatchedCount; ++i) {
            if (posted[i]) return true;
        }
        return false;
    }
};

inline std::string TallyLine(const Tally& t, unsigned seconds) {
    uint32_t drops = 0, keeps = 0;
    std::string dropList, keepList;
    char buf[64];
    for (int i = 0; i < kWatchedCount; ++i) {
        if (!t.posted[i]) continue;
        drops += t.dropped[i];
        keeps += t.posted[i] - t.dropped[i];
        if (t.dropped[i]) {
            std::snprintf(buf, sizeof(buf), "%s%08X %s x%u", dropList.empty() ? "" : ", ", kWatched[i].event,
                          KindName(kWatched[i].kind), t.dropped[i]);
            dropList += buf;
        }
        if (t.posted[i] > t.dropped[i]) {
            std::snprintf(buf, sizeof(buf), "%s%08X %s x%u", keepList.empty() ? "" : ", ", kWatched[i].event,
                          KindName(kWatched[i].kind), t.posted[i] - t.dropped[i]);
            keepList += buf;
        }
    }
    char head[96];
    std::snprintf(head, sizeof(head), "in %u s the watched events: %u dropped (", seconds, drops);
    std::string out = head;
    out += dropList.empty() ? "none" : dropList;
    std::snprintf(head, sizeof(head), "), %u kept (", keeps);
    out += head;
    out += keepList.empty() ? "none" : keepList;
    out += ")";
    return out;
}

}  // namespace tsv::herogrunts
