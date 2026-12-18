#pragma once

// The onryō's voice (docs/SAMURAI-CREATOR-RESEARCH.md section 7; the owner, 2026-12-18: "Samurai
// creator needs to be inspected and corrected for the sound portion so we can start creating our
// own Onryo's and remove the `Jin` persona we currently have"). Pure: no game or Windows code,
// tested by samurai_creator_selftest; the game's side is HeroVoiceGame.cpp.
//
// The game speaks a line by its line and speaker names (each its name hash, h = h*101 + c):
// the line resolver +0xAC8290(out, line, speaker, ., pawn) finds the voice file
// "<line>~<speaker>[+<take>].wem" in lang_<language>_audio.psarc, and fails ("line %s~%s not
// found", nothing played) when there is none. The hero's speaker is `hero`: 7557 of the archive's
// 29380 files (98 barks `b_*`, the rest mission, tale and training lines). The Legends classes have
// voices of their own: the game's table +0x1208500, in the archetype order Samurai, Hunter, Ronin,
// Assassin, names `shimura`, `yuna`, `ishikawa`, `ryuzo` (each with `b_combat_taunt`, `b_exert_*`,
// the Legends buddy barks).
//
// What the mod does with a line in the hero's voice (Decide):
//   - the creator's Sounds row on a class: the class's own voice. Where the class has a line for
//     the same moment under another name, that line (kLineSwaps: the standoff's call is the
//     class's taunt, the last enemy's line the class's "last of them", hurt breaths ...); else the
//     same line in the class's voice, which the class has only for a few (the horse's); where it
//     has none, the resolver fails as for any missing line: silence. Never the hero's own.
//   - the row on "none": silence (a speaker no file has).
//   - `voice barks` in creator.txt: only the hero's 98 barks are touched, his mission and tale
//     dialogue stays his; `voice off`: the game's own hero voice.

#include <cstdint>
#include <cstdio>
#include <string>

namespace tsv::herovoice {

inline constexpr uint64_t NameHash(const char* s) {
    uint64_t h = 0;
    for (; *s; ++s) h = h * 101u + static_cast<uint8_t>(*s);
    return h;
}

// The hero's own speaker, and one no voice file has (the resolver's "not found": silence).
inline constexpr uint64_t kHeroSpeaker = NameHash("hero");                  // 0x672E5CE
inline constexpr uint64_t kSilentSpeaker = NameHash("genko_no_voice");
// A line no voice file has: the resolver asked again with it (and kSilentSpeaker) writes its own
// "not found" into the result (releasing the name it had found), so the caller plays nothing.
inline constexpr uint64_t kNoLine = NameHash("genko_no_line");

// The resolver's one-speaker fallback [static, build v1053.9.1110.1020, read 2026-12-18]: before the
// speaker-by-speaker search, +0xAC83E0 looks the LINE up alone in a table (+0xAC8160 over +0x181CA80);
// for a line found there, +0xAC8210(record, speaker) binary-searches the record's speakers (0x38
// each at +0x10, their count at +0x18), and when the speaker is not among them and the count is 1
// (+0xAC87C8: `cmp dword [rbx+0x18], 1`), the ONLY entry is used whatever the speaker. So a line only
// the hero has (`b_exert_combat_dying`, `..._kill`, `..._dash`, `b_exert_bite_damage`, ...) still
// plays `~hero` when asked in a class voice or with kSilentSpeaker (live 2026-12-18 10:02-13:02:
// "N of the hero's own that played anyway" 1 to 6 a minute). The hook checks the found file's
// speaker and, when it is the hero's on a line the mod took, asks again with kNoLine.

// Whether a found voice file's name ("<line>~<speaker>[+<take>]", maybe ".wem") is the hero's.
inline bool IsHeroFile(const char* name) {
    if (!name) return false;
    const char* s = nullptr;
    for (const char* p = name; *p; ++p) {
        if (*p == '~') s = p + 1;  // the last '~': the line names have none
    }
    if (!s) return false;
    const char hero[] = "hero";
    size_t i = 0;
    for (; i < 4; ++i) {
        if (s[i] != hero[i]) return false;
    }
    return s[i] == '\0' || s[i] == '+' || s[i] == '.';
}

// The class voices by the Sounds row's option (0 none; 1..4 Samurai, Hunter, Ronin, Assassin):
// the game's own table +0x1208500 (archetype order of +0x1215418).
inline constexpr const char* kClassSpeakers[] = {"", "shimura", "yuna", "ishikawa", "ryuzo"};
inline constexpr int kClassCount = static_cast<int>(sizeof(kClassSpeakers) / sizeof(kClassSpeakers[0]));

inline uint64_t ClassSpeaker(int option) {
    return option > 0 && option < kClassCount ? NameHash(kClassSpeakers[option]) : 0;
}

// The hero's barks (`b_*~hero`), every one in the voice archive (names only, read 2026-12-18 from
// the archive's file list): `voice barks` touches only these.
inline constexpr const char* kHeroBarks[] = {
    "b_assassinate_react", "b_buddy_call_horse", "b_buddy_call_horse_kage", "b_buddy_call_horse_kaze",
    "b_buddy_call_horse_nobu", "b_buddy_call_horse_sora", "b_buddy_call_horse_unsucessful",
    "b_buddy_call_horse_unsucessful_kage", "b_buddy_call_horse_unsucessful_kaze",
    "b_buddy_call_horse_unsucessful_nobu", "b_buddy_call_horse_unsucessful_sora", "b_buddy_coax_horse",
    "b_buddy_coax_horse_injured", "b_buddy_coax_horse_kage", "b_buddy_coax_horse_kaze",
    "b_buddy_coax_horse_nobu", "b_buddy_coax_horse_sora", "b_buddy_content_suspend",
    "b_buddy_notice_guide_bird", "b_buddy_notice_guide_bird_first", "b_buddy_pet_horse",
    "b_buddy_pet_horse_kage", "b_buddy_pet_horse_kaze", "b_buddy_pet_horse_nobu", "b_buddy_pet_horse_sora",
    "b_combat_harvest_animal", "b_combat_no_flute", "b_combat_no_flute_whisper-01",
    "b_combat_no_flute_whisper_enemies-01", "b_combat_standoff_initiate", "b_exert_breathe_cold",
    "b_hero_assassinates_npc", "b_hero_headshots_npc", "b_openworld_akashima",
    "b_openworld_ambient_jogaku_soldiers-02", "b_openworld_ambient_jogaku_soldiers-03", "b_openworld_azamo",
    "b_openworld_backstab_use_01", "b_openworld_backstab_use_02", "b_openworld_backstab_use_03",
    "b_openworld_castle_shim", "b_openworld_chain_purchase-01", "b_openworld_chain_use-01",
    "b_openworld_chime_lure-01", "b_openworld_death_purchase-01", "b_openworld_first_poison-01",
    "b_openworld_first_poison_alt-01", "b_openworld_firstbandits", "b_openworld_firstdead",
    "b_openworld_goldenforest", "b_openworld_goldenlake", "b_openworld_grenade-01", "b_openworld_heal_pep",
    "b_openworld_hiyoshi", "b_openworld_horse", "b_openworld_horse_ow_kage-01", "b_openworld_horse_ow_nobu-01",
    "b_openworld_horse_ow_sora-01", "b_openworld_horse_waiting", "b_openworld_injuredmount",
    "b_openworld_izu_goldentemple", "b_openworld_izumi", "b_openworld_jit_kunai-01", "b_openworld_jit_kunai-02",
    "b_openworld_jit_kunai-03", "b_openworld_jogaku", "b_openworld_kaneda", "b_openworld_komatsu",
    "b_openworld_komoda", "b_openworld_kushidera", "b_openworld_landing_purchase-01",
    "b_openworld_landing_purchase-02", "b_openworld_last_guy", "b_openworld_mount", "b_openworld_old_yarikawa",
    "b_openworld_omi_isle", "b_openworld_omi_sparcircle", "b_openworld_omi_temple",
    "b_openworld_omi_yuriko_tree", "b_openworld_omilake", "b_openworld_omivillage", "b_openworld_prey_use-01",
    "b_openworld_redleaf", "b_openworld_reminder_ishikawa", "b_openworld_reminder_yuna", "b_openworld_sago",
    "b_openworld_sakai_estate", "b_openworld_shotblock", "b_openworld_strawhatcamp",
    "b_openworld_taka_crickets", "b_openworld_throwing_knives-01", "b_openworld_triple_purchase-01",
    "b_openworld_umugi", "b_openworld_yarikawa", "b_player_attacks_enemy", "b_player_damage_level",
    "b_player_kills_enemy", "b_player_takes_damage",
};
inline constexpr int kHeroBarkCount = static_cast<int>(sizeof(kHeroBarks) / sizeof(kHeroBarks[0]));

// A hero line and the class's line for the same moment (every `to` is in all four class voices:
// the archive's file list, 2026-12-18). Lines not here keep their name: the class's voice has them
// or not (then silence).
struct LineSwap {
    const char* from;
    const char* to;
};
inline constexpr LineSwap kLineSwaps[] = {
    {"b_combat_standoff_initiate", "b_combat_taunt"},          // the standoff's call: a taunt
    {"b_openworld_last_guy", "b_buddy_legends_kill_last_enemy"},  // the last enemy down
    {"b_openworld_heal_pep", "b_exert_breathe_tired"},          // the heal (resolve): a breath
    {"b_exert_breathe_cold", "b_exert_breathe"},
    {"b_player_takes_damage", "b_exert_breathe_injured"},
    {"b_player_damage_level", "b_exert_breathe_injured"},
    {"b_buddy_coax_horse_injured", "b_buddy_coax_horse"},
    {"b_buddy_coax_horse_kage", "b_buddy_coax_horse"},
    {"b_buddy_coax_horse_kaze", "b_buddy_coax_horse"},
    {"b_buddy_coax_horse_nobu", "b_buddy_coax_horse"},
    {"b_buddy_coax_horse_sora", "b_buddy_coax_horse"},
    {"b_buddy_pet_horse_kage", "b_buddy_pet_horse"},
    {"b_buddy_pet_horse_kaze", "b_buddy_pet_horse"},
    {"b_buddy_pet_horse_nobu", "b_buddy_pet_horse"},
    {"b_buddy_pet_horse_sora", "b_buddy_pet_horse"},
};
inline constexpr int kLineSwapCount = static_cast<int>(sizeof(kLineSwaps) / sizeof(kLineSwaps[0]));

// creator.txt `voice`: which of the hero's lines the mod takes over.
enum class Scope : uint8_t { Off, Barks, All };

inline const char* ScopeName(Scope s) {
    switch (s) {
        case Scope::Off: return "off (the game's own hero voice)";
        case Scope::Barks: return "barks (his 98 barks; mission and tale lines stay)";
        default: return "all (every line in the hero's voice)";
    }
}

inline bool IsHeroBark(uint64_t line) {
    for (const char* b : kHeroBarks) {
        if (NameHash(b) == line) return true;
    }
    return false;
}

// The name of a line the mod knows (a bark or a swap's target), or nullptr.
inline const char* LineName(uint64_t line) {
    for (const char* b : kHeroBarks) {
        if (NameHash(b) == line) return b;
    }
    for (const LineSwap& s : kLineSwaps) {
        if (NameHash(s.to) == line) return s.to;
    }
    return nullptr;
}

enum class Act : uint8_t { Keep, Class, Silence };

struct Decision {
    Act act = Act::Keep;
    uint64_t line = 0;
    uint64_t speaker = 0;
    bool renamed = false;  // the line is the class's own for the moment (kLineSwaps)
};

// A line the game asks for. `option`: the Sounds row's (0 none, 1..4 a class).
inline Decision Decide(uint64_t line, uint64_t speaker, int option, Scope scope) {
    Decision d;
    d.line = line;
    d.speaker = speaker;
    if (scope == Scope::Off || speaker != kHeroSpeaker) return d;
    if (scope == Scope::Barks && !IsHeroBark(line)) return d;
    const uint64_t cls = ClassSpeaker(option);
    if (!cls) {
        d.act = Act::Silence;
        d.speaker = kSilentSpeaker;
        return d;
    }
    d.act = Act::Class;
    d.speaker = cls;
    for (const LineSwap& s : kLineSwaps) {
        if (NameHash(s.from) == line) {
            d.line = NameHash(s.to);
            d.renamed = true;
            break;
        }
    }
    return d;
}

// What the hook saw (the minute's tally).
struct Tally {
    uint32_t asked = 0;     // lines in the hero's voice the game asked for
    uint32_t classPlayed = 0;  // the class's voice had the line: it played
    uint32_t classNone = 0;    // the class's voice has no such line: silence
    uint32_t silenced = 0;     // no class chosen: silence
    uint32_t kept = 0;         // left to the hero's voice (`voice barks` on a dialogue line)
    uint32_t heroPlayed = 0;   // a hero line that DID play although the mod took it (must stay 0)
    uint32_t heroCaught = 0;   // the resolver's one-speaker fallback found the hero's file: asked again, silent
    bool Any() const { return asked != 0; }
};

// What the hook does with the resolver's answer to a line it took (not Keep): `heroFile`, the found
// file is the hero's. True: ask again with kNoLine (the caller then finds nothing: silence).
inline bool MustSilence(Act act, bool found, bool heroFile) { return act != Act::Keep && found && heroFile; }

inline std::string TallyLine(const Tally& t, unsigned seconds) {
    char out[400];
    std::snprintf(out, sizeof(out),
                  "in %u s %u line(s) in the hero's voice asked for: %u in the class's voice, %u silent (the class has "
                  "no such line), %u silent (no class chosen), %u left to the hero (dialogue under `voice barks`), "
                  "%u of the hero's own that played anyway, %u of the hero's own caught and silenced (the resolver's "
                  "one-speaker fallback)",
                  seconds, t.asked, t.classPlayed, t.classNone, t.silenced, t.kept, t.heroPlayed, t.heroCaught);
    return out;
}

}  // namespace tsv::herovoice
