#pragma once

// The story stamped out after the beach (docs/STORY-STAMP.md "After the beach"): the pure part,
// no game or Windows code (story_stamp_selftest). The game side is StoryHideGame.cpp, driven by
// the story stamp (StoryStampGame.cpp).
//
// The owner, 2026-12-18: "finish stamping out the story mode so when a player is kicked out on
// the beach there is no mission or exile status." What the logs show (story_tasks_41, 42, 199):
// completing the prologue makes the next story missions Available (m_gp_yuna_backstab,
// m_gp_ishikawa_intro); overrun's camps, asked Available right after, let the missions' rules
// complete Acts 1 and 2 up to m_gp_exile and make m_gp_pass Available (its objective "talk to Yuna
// at Jogaku temple"), with the hero's ExileKamiagata lock held. Neither direction of the graph is
// safe to ask (forward completes the story to its end; back runs the rules backward, bout 253), so
// the story stays in the graph and is taken off the player's screens:
//   - every story mission's node (the m_gp_* list below) gets the game's own display flags
//     HideStartBanner, HideAvailableBanner, HideCompleteBanner, HideJournalEntry and
//     HideObjectives (node +0x60; the journal +0x6C3CC0 and "can follow" +0x6C3D00 read them),
//     the original byte kept and put back when the hide ends;
//   - the followed (tracked) tale may not be a story mission: SetFollowedMission +0x6D68D0 is
//     refused for one (the game's own auto-follow at +0x6C9CE8 included), and a story mission
//     found followed (a save, or one followed before the hide) is let go with the game's own
//     unfollow (the same call with no mission), which takes the HUD's objective line and the
//     guiding wind with it;
//   - the exile: the hero's ExileKamiagata and IkiIntro answered "not held" through the ability
//     getter (FastTravelUnlockGame.cpp), at runtime only.
// Only past the prologue (m_gp_storm Complete), in the mod's save folder, with story.txt's stamp.
//
// The ids are the game's identifiers (cited as facts, named through the package table,
// docs/STORY-STAMP.md "Method"). No game file is read for them at runtime.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace tsv::storyhide {

struct Named {
    uint64_t id;
    const char* name;
};

// Every story mission of this build (m_gp_*: Tsushima's, Iki's, the replays and New Game+'s), in
// the graph's word order (story_tasks_199, the owner's save, 2026-12-18).
inline constexpr Named kStory[] = {
    {0x72FE562F15BBF931ull, "m_gp_invasion"},
    {0xCCB83CBB051AECDCull, "m_gp_family_replay"},
    {0x915BFE788C3D9A7Bull, "m_gp_kill_khan_replay"},
    {0x1175346C71FF9939ull, "m_gp_rescue_shimura_replay"},
    {0x76C95B2DF81A7FB1ull, "m_gp_shimura_darkness_replay"},
    {0x302D310F712EB734ull, "m_gp_yarikawa_defend_replay"},
    {0xC0322EBE2DE43C25ull, "m_gp_iki_finale_replay"},
    {0x693BAFEE956B6CCAull, "m_gp_iki_stronghold_replay"},
    {0x38B83A390F4CD736ull, "m_gp_invasion_2"},
    {0x921B30CEA1E78B3Full, "m_gp_occupation"},
    {0x36F684D790106E5Aull, "m_gp_omi_training"},
    {0x6767B1D2B27AAA3Full, "m_gp_escape"},
    {0xCBE924442F83133Bull, "m_gp_assault"},
    {0xCBE9291CBB4D6DA7ull, "m_gp_funeral"},
    {0x84D36725E9255C7Bull, "m_gp_storm"},
    {0x5F15AAD086AACE26ull, "m_gp_ngp_intro"},
    {0x3E9FF0B1AB11C161ull, "m_gp_yuna_backstab"},
    {0x4EE139B3BE31455Aull, "m_gp_ishikawa_intro"},
    {0x903A11D4341CA20Cull, "m_gp_ngp_ariake_merchant"},
    {0xBC5FE4AC1F6D5B45ull, "m_gp_rescue_taka"},
    {0x57343DCF0300EADDull, "m_gp_masako_intro"},
    {0x740DC9D3F89B0DF9ull, "m_gp_meet_ryuzo"},
    {0xD16508FE79C09291ull, "m_gp_stray_dogs"},
    {0x5B56FAB0C49A342Cull, "m_gp_clear_komatsu"},
    {0x1085E523DB9C29F3ull, "m_gp_hook"},
    {0xD940CAA826BCB89Dull, "m_gp_rescue_shimura"},
    {0xCBE92AFC74B89C43ull, "m_gp_horizon"},
    {0xBEB802A891E44AFBull, "m_gp_warning_mainland"},
    {0x65EFEEE0CE3CE1DAull, "m_gp_yarikawa_intro"},
    {0x6767B1D753E6BF4Eull, "m_gp_ghosts"},
    {0x31316BFA139EB4F3ull, "m_gp_iki_onboard"},
    {0x37A93E9DC31B82E6ull, "m_gp_yarikawa_ambush"},
    {0x6784427885FA69DBull, "m_gp_iki_shipwrecked"},
    {0x5E56CF798AF9AECCull, "m_gp_iki_eagle"},
    {0xF46FAD7E74BF9ED2ull, "m_gp_iki_horserescue"},
    {0x72FE5329C1E53B63ull, "m_gp_iki_cove"},
    {0x37A93EA4E9136E84ull, "m_gp_yarikawa_defend"},
    {0xA43AFBBA629265D8ull, "m_gp_iki_cove_warship"},
    {0xCE2787396A9D7BF4ull, "m_gp_blindsided"},
    {0x42353C0B32153A72ull, "m_gp_iki_stronghold"},
    {0xA5313C2068F2FFBAull, "m_gp_shimura_castle"},
    {0x04292342F841E09Cull, "m_gp_iki_cove_defend"},
    {0x86E548F5E97838F5ull, "m_gp_shimura_darkness"},
    {0x383FDAF679006739ull, "m_gp_iki_finale"},
    {0x84D36725928D9A45ull, "m_gp_exile"},
    {0xCBEA04E97B1A0276ull, "m_gp_iki_tenzos_epilogue"},
    {0x1085E523DC17C299ull, "m_gp_pass"},
    {0x9A6A5FDDB4ECC271ull, "m_gp_scout_izumi"},
    {0x49780337E6FE354Aull, "m_gp_contact_shimura"},
    {0x5EA30085F5197EE7ull, "m_gp_kill_khan"},
    {0x6767B1D4B5E77ACCull, "m_gp_family"},
};
inline constexpr size_t kStoryCount = sizeof(kStory) / sizeof(kStory[0]);

// The prologue's last mission: Complete on the shore after the stamp (and in every save past it).
inline constexpr uint64_t kStorm = 0x84D36725E9255C7Bull;

// The graph's mission states (StoryStamp.h): 0 Unavailable, 1 Locked, 2 Available, 3 Active,
// 4 Complete.
inline constexpr int32_t kAvailable = 2, kActive = 3, kComplete = 4;

// The index of `id` in kStory, or -1.
inline int StoryIndex(uint64_t id) {
    for (size_t i = 0; i < kStoryCount; ++i) {
        if (kStory[i].id == id) return static_cast<int>(i);
    }
    return -1;
}
inline bool IsStory(uint64_t id) { return StoryIndex(id) >= 0; }

// --- The display flags (a mission node's byte +0x60; the enum at +0x82DF90) ----------------------
inline constexpr uint8_t kHideStartBanner = 0x01, kHideAvailableBanner = 0x02, kHideCompleteBanner = 0x04,
                         kHideJournalEntry = 0x08, kHideObjectives = 0x10;
inline constexpr uint8_t kHideBits =
    kHideStartBanner | kHideAvailableBanner | kHideCompleteBanner | kHideJournalEntry | kHideObjectives;

// The byte with our bits in; the game's other bits kept.
inline uint8_t Hidden(uint8_t real) { return static_cast<uint8_t>(real | kHideBits); }
inline bool IsHidden(uint8_t now) { return (now & kHideBits) == kHideBits; }

// The byte to put back when the hide ends: the game's own, unless the byte no longer holds what
// we wrote (then the game wrote it since: left as it is). `wrote` is Hidden(real).
inline bool MayPutBack(uint8_t now, uint8_t wrote) { return now == wrote; }

// --- The followed tale ----------------------------------------------------------------------------

enum class Follow : uint8_t {
    Pass,      // the game's own call, as asked
    Refuse,    // a story mission asked: nothing changes
    Unfollow,  // a story mission asked while another story mission is followed: let that one go
};

// SetFollowedMission(graph, mission, ...): `active` the hide is on for this save; `askedStory` the
// mission asked is a story mission (a null mission, the game's own unfollow, is never one);
// `followedStory` the one followed now is a story mission.
inline Follow DecideFollow(bool active, bool askedStory, bool followedStory) {
    if (!active || !askedStory) return Follow::Pass;
    return followedStory ? Follow::Unfollow : Follow::Refuse;
}

// --- What the save shows --------------------------------------------------------------------------

struct Mission {
    uint64_t id = 0;
    int32_t state = -9;  // the graph's (-9: not read)
};

// The story missions open now (Available or Active), as "m_gp_pass Available, m_gp_iki_eagle
// Available"; empty when none is.
inline std::string OpenText(const std::vector<Mission>& missions) {
    std::string out;
    for (const Mission& m : missions) {
        if (m.state != kAvailable && m.state != kActive) continue;
        const int i = StoryIndex(m.id);
        if (i < 0) continue;
        if (!out.empty()) out += ", ";
        out += kStory[i].name;
        out += m.state == kActive ? " Active" : " Available";
    }
    return out;
}

// The story missions open now that were not open in `before` (the game opened them: its rules or
// a script), as OpenText.
inline std::string NewlyOpen(const std::vector<Mission>& before, const std::vector<Mission>& now) {
    std::vector<Mission> fresh;
    for (const Mission& m : now) {
        if (m.state != kAvailable && m.state != kActive) continue;
        bool was = false;
        for (const Mission& b : before) {
            if (b.id == m.id && b.state == m.state) was = true;
        }
        if (!was) fresh.push_back(m);
    }
    return OpenText(fresh);
}

// Past the prologue: m_gp_storm read Complete.
inline bool PastPrologue(const std::vector<Mission>& missions) {
    for (const Mission& m : missions) {
        if (m.id == kStorm) return m.state == kComplete;
    }
    return false;
}

// Why the hide is not on for this save ("" when it is): the switch, the save folder, the world,
// the spirit start still running, the prologue, the backup.
struct Inputs {
    bool on = false;          // story.txt stamp, not keep_story, not safe mode
    bool gate = false;        // the mod's save folder in use (StoryStampGame.cpp's gate)
    bool title = false;       // the title's world (its graph is the last save's)
    bool stampHolds = false;  // the spirit start armed / running, or a stamp under way
    bool graph = false;       // the graph read, its story missions found
    bool past = false;        // PastPrologue
    int backup = 0;           // 1 the save folder backed up this launch, -1 failed, 0 not yet
};

inline const char* WhyNot(const Inputs& in) {
    if (!in.on) return "story.txt does not ask for it";
    if (!in.gate) return "not the mod's save folder";
    if (in.title) return "the title screen";
    if (in.stampHolds) return "the spirit start is under way";
    if (!in.graph) return "the task graph is not read";
    if (!in.past) return "the prologue is not over (m_gp_storm not Complete)";
    if (in.backup < 0) return "the save's backup FAILED";
    if (in.backup == 0) return "waiting for the save's backup";
    return "";
}

// Whether the save's backup is wanted now: everything else holds.
inline bool WantsBackup(const Inputs& in) {
    return in.on && in.gate && !in.title && !in.stampHolds && in.graph && in.past && in.backup == 0;
}

// --- The act on the map card (docs/STORY-STAMP.md "The act on the map card") ---------------------
//
// The owner, 2026-12-18: "We need the act 3 in the map card gone so we can completely stamp out
// their story and make ours." Every UI text is a text id (tbid) looked up in the language package
// (docs/MAIN-MENU.md, "The text"); the act's texts are these ids of lang_english_text [data: the
// package's {id, offset} table, read only from the player's install]. The ids are the same in every
// language's package (each lang_*_text has all of them), so the match by id holds in any language.
// Where each is used [data, the packages' bytes]: the titled ones in game.sprig (I..IV) and
// game_missions_all.sprig (1..3, and core_common twice); the bare "Act II" / "Act III" in mission
// packages (m_am_akashima_lighthouse_fort, m_gp_exile: the act's title card [guess]); the two-line
// one in core_common. Which of them the map card shows was not seen in a log [guess: one of these].
// The text box's layout (MainMenuGame.cpp OnLayout) is given our text instead: display only, no
// game memory and no save written.
enum class ActForm : uint8_t {
    Bare,      // "Act III": our heading alone
    Titled,    // "Act III: <the act's goal>": our goal and the war's count on one line
    TwoLines,  // "Act 1" a newline "<the act's goal>": the same on two lines
};

struct ActText {
    uint64_t tbid;
    ActForm form;
    const char* game;  // the game's English text, for the log
};

inline constexpr ActText kActTexts[] = {
    {0xC3145BF73283D6CEull, ActForm::Bare, "Act I"},
    {0xC3145CEE5A0BE717ull, ActForm::Bare, "Act II"},
    {0xC3145DE58193F760ull, ActForm::Bare, "Act III"},
    {0xC3145EDCA91C07A9ull, ActForm::Bare, "Act IV"},
    {0xCB67701161E28A2Dull, ActForm::Titled, "Act I: ..."},
    {0xCB67701161E28A2Eull, ActForm::Titled, "Act II: ..."},
    {0xCB67701161E28A2Full, ActForm::Titled, "Act III: ..."},
    {0xCB67701161E28A30ull, ActForm::Titled, "Act IV: ..."},
    {0x384FAA51372AAAB2ull, ActForm::Titled, "Act 1: ..."},
    {0x384FAB485EB2BAFBull, ActForm::Titled, "Act 2: ..."},
    {0x384FAC3F863ACB44ull, ActForm::Titled, "Act 3: ..."},
    {0xAFC0F74B6D2EEC8Bull, ActForm::TwoLines, "Act 1 / ..."},
};
inline constexpr size_t kActTextCount = sizeof(kActTexts) / sizeof(kActTexts[0]);

inline const ActText* FindActText(uint64_t tbid) {
    for (const ActText& a : kActTexts) {
        if (a.tbid == tbid) return &a;
    }
    return nullptr;
}

// The war's count shown in place of the act: the territory book's places (camps, villages,
// fortresses) held by the player (freed, or freed and raided) of all it knows. total 0: the book
// is not filled yet (the count is left out).
struct WarCount {
    int held = 0;
    int total = 0;
};

// Our text for an act text of `form`. Player-facing: no he/Jin (gender-neutral wording).
inline std::string OurActText(ActForm form, const WarCount& w) {
    char count[64] = {};
    if (w.total > 0) {
        const int held = w.held < 0 ? 0 : (w.held > w.total ? w.total : w.held);
        std::snprintf(count, sizeof(count), "%d of %d freed", held, w.total);
    }
    const bool n = count[0] != '\0';
    switch (form) {
        case ActForm::Bare: return n ? std::string("Tsushima: ") + count : std::string("Tsushima");
        case ActForm::Titled: return n ? std::string("Retake Tsushima: ") + count : std::string("Retake Tsushima");
        case ActForm::TwoLines: return n ? std::string("Retake Tsushima\n") + count : std::string("Retake Tsushima");
    }
    return "Tsushima";
}

namespace detail {
inline bool ActAlnum(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
}
}  // namespace detail

// "Act" (or "ACT") at `at`, at a word's start, then spaces, then an act's number (I..IV, 1..4)
// ending a word: its length, else 0. "Class Act", "Act now", "Actor" and "Act 12" are not one.
inline size_t ActWordAt(std::string_view s, size_t at) {
    if (at + 3 > s.size()) return 0;
    if (at > 0 && detail::ActAlnum(s[at - 1])) return 0;
    const std::string_view w = s.substr(at, 3);
    if (w != "Act" && w != "ACT") return 0;
    size_t i = at + 3;
    size_t spaces = 0;
    while (i < s.size() && s[i] == ' ') ++i, ++spaces;
    if (spaces == 0 || i >= s.size()) return 0;
    size_t num = 0;
    for (const char* n : {"III", "IV", "II", "I", "1", "2", "3", "4"}) {
        const std::string_view nv(n);
        if (s.substr(i, nv.size()) == nv) {
            num = nv.size();
            break;
        }
    }
    if (num == 0) return 0;
    i += num;
    if (i < s.size() && detail::ActAlnum(s[i])) return 0;
    return i - at;
}

// A label with the act in it, by its words (an act text whose id is not in kActTexts, in an
// English package): `out` our text. A label that is the act ("Act III"), the act and its goal
// ("Act III: ...", "Act 1" newline "...") gets OurActText; an act inside a longer label
// ("Kamiagata - Act III") is taken out with its one separator. False: no act in it.
inline bool ActTextByWords(std::string_view label, const WarCount& w, std::string* out) {
    for (size_t at = 0; at < label.size(); ++at) {
        const size_t len = ActWordAt(label, at);
        if (len == 0) continue;
        const std::string_view before = label.substr(0, at);
        const std::string_view after = label.substr(at + len);
        bool lead = true;
        for (char c : before) lead = lead && (c == ' ' || c == '\t');
        if (lead) {
            size_t k = 0;
            while (k < after.size() && after[k] == ' ') ++k;
            if (k == after.size()) {
                *out = OurActText(ActForm::Bare, w);
                return true;
            }
            if (after[k] == ':' || after[k] == '-') {
                *out = OurActText(ActForm::Titled, w);
                return true;
            }
            if (after[k] == '\n' || after[k] == '\r') {
                *out = OurActText(ActForm::TwoLines, w);
                return true;
            }
        }
        // Inside a longer label: the act and one separator next to it out.
        std::string b(before), a(after);
        auto endsWith = [](const std::string& s, std::string_view t) {
            return s.size() >= t.size() && s.compare(s.size() - t.size(), t.size(), t) == 0;
        };
        auto startsWith = [](const std::string& s, std::string_view t) {
            return s.size() >= t.size() && s.compare(0, t.size(), t) == 0;
        };
        bool cut = false;
        for (std::string_view sep : {" - ", ": ", ", ", "\n", " "}) {
            if (endsWith(b, sep)) {
                b.erase(b.size() - sep.size());
                cut = true;
                break;
            }
        }
        if (!cut) {
            for (std::string_view sep : {": ", " - ", ", ", "\n", " "}) {
                if (startsWith(a, sep)) {
                    a.erase(0, sep.size());
                    break;
                }
            }
        }
        std::string joined = b + a;
        size_t x = 0, y = joined.size();
        while (x < y && (joined[x] == ' ' || joined[x] == '\n')) ++x;
        while (y > x && (joined[y - 1] == ' ' || joined[y - 1] == '\n')) --y;
        joined = joined.substr(x, y - x);
        *out = joined.empty() ? OurActText(ActForm::Bare, w) : joined;
        return true;
    }
    return false;
}

// The text for a laid-out label: by its id first (any language), else by its words. False: not
// an act text (the game's text stays).
inline bool ActTextFor(uint64_t tbid, std::string_view label, const WarCount& w, std::string* out,
                       const ActText** byId = nullptr) {
    const ActText* a = FindActText(tbid);
    if (byId) *byId = a;
    if (a) {
        *out = OurActText(a->form, w);
        return true;
    }
    return ActTextByWords(label, w, out);
}

}  // namespace tsv::storyhide
