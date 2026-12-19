#pragma once

// The story stamp's first step, a read-only probe of the game's task graph over time
// (story.txt with the word `probe`; off with no file; docs/STORY-STAMP.md). The pure part: the
// file, the change list and the lines; tested on its own (story_probe_selftest). The game side
// is StoryProbeGame.cpp, which reads the graph with the pieces SystemicDump.h already finds.
//
// Once a second, on the game's thread, in every world (the title too, and through cutscenes):
// every task's id and its two states (the graph's, the running row's). The first read of a graph
// (a new game, a load, the title) is written whole to story_tasks_N.csv; after that, each task
// whose state changed is one line in story_probe_N.log, with the time, the world and where Jin
// stands, so a play of the prologue shows which task changes when, and where Jin was when the
// story put him somewhere (the wake-up on the shore). Ctrl+F8 writes a whole snapshot. Nothing is
// ever written to the game.
//
// The words (one or more a line, # starts a comment): probe, voices, off, and the stamp's own
// (StoryStamp.h): stamp, gifts, nogifts, dry, shore, noshore, at_grant, at_start. Other words are
// counted as not understood.
//
// `voices` (docs/OWN-STORY.md 3, read only): every spoken line the game loads (its voice file's
// name, "<line>~<speaker>+<take>", as lang_<language>_audio names the files) is written once to
// story_probe_N.log with how often it came and who asked for it, so a play with Yuna near shows
// which of her lines the game itself plays, when, and through which of its callers: the first
// step of a story director that plays chosen lines of hers at the mod's own beats.

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "game/SystemicDump.h"  // TaskStateName, RowStateName, Hex64

namespace tsv::storyprobe {

struct Settings {
    bool probe = false;
    bool voices = false;
    // The story stamp (StoryStamp.h, StoryStampGame.cpp): a new game in the mod's fresh save
    // stamped to the shore after the bridge. `gifts` (off unless asked; `nogifts`) adds the give list;
    // `dry` logs the plan and changes nothing.
    bool stamp = false;
    // Off by default for 0.2 (the owner, 2026-12-09, bout 266: the gifts' unlocks put up the
    // flat game's full-screen cards right after the shore, and stances and techniques are being
    // rebuilt for VR): `gifts` asks for them.
    bool gifts = false;
    bool dry = false;
    // With the stamp: Jin moved to the shore spawn after the read-back (PlaceJinGame.h). On
    // unless `noshore`.
    bool shore = true;
    // When the stamp runs (docs/STORY-STAMP.md "Spirit start"): `at_grant` (the default) waits for
    // the beach ride's gear grant (the archer shoots the horse), fades to black, stamps, moves Jin
    // to the shore and fades back in; `at_start` stamps as soon as the new game has settled (the
    // first version: no ride, no fade).
    bool atGrant = true;
    // After the beach (StoryHide.h, docs/STORY-STAMP.md "After the beach"; with `stamp`): the
    // story missions kept off the journal, the objective line, the banners and the followed tale
    // in the mod's save folder past the prologue. On unless `keep_story` (`hide_story` asks again).
    bool hideStory = true;
    // With it, the exile (ExileKamiagata) and the Iki intro answered "not held". On unless
    // `keep_exile` (`exile` asks again).
    bool exileOpen = true;
    // With it, the game's act texts (the map card's "Act 3", the act's titles) shown as ours: the
    // war's count (StoryHide.h OurActText). On unless `keep_act` (`hide_act` asks again).
    bool hideAct = true;
};

namespace detail {
inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}
}  // namespace detail

// No file: off. `probe` turns the task probe on, `voices` the voice-line log, `stamp` the story
// stamp (`dry`: plan only; `nogifts`/`gifts`: the give list; `keep_story` / `keep_exile`: the
// story missions / the exile left as the game shows them after the beach; `keep_act`: the game's
// act texts kept); `off` turns all of
// them off again (the last word wins). `bad` counts the words not understood.
inline Settings Parse(const std::string& text, bool present, int* bad) {
    Settings s;
    int notUnderstood = 0;
    size_t at = 0;
    while (present && at < text.size()) {
        const char c = text[at];
        if (c == '#') {
            while (at < text.size() && text[at] != '\n') ++at;
            continue;
        }
        if (detail::Space(c)) {
            ++at;
            continue;
        }
        size_t end = at;
        while (end < text.size() && !detail::Space(text[end]) && text[end] != '#') ++end;
        const std::string w = detail::Lower(text.substr(at, end - at));
        if (w == "probe") s.probe = true;
        else if (w == "voices") s.voices = true;
        else if (w == "stamp") s.stamp = true;
        else if (w == "gifts") s.gifts = true;
        else if (w == "nogifts") s.gifts = false;
        else if (w == "dry") s.dry = true;
        else if (w == "shore") s.shore = true;
        else if (w == "noshore") s.shore = false;
        else if (w == "at_grant") s.atGrant = true;
        else if (w == "at_start") s.atGrant = false;
        else if (w == "hide_story") s.hideStory = true;
        else if (w == "keep_story") s.hideStory = false;
        else if (w == "exile") s.exileOpen = true;
        else if (w == "keep_exile") s.exileOpen = false;
        else if (w == "hide_act") s.hideAct = true;
        else if (w == "keep_act") s.hideAct = false;
        else if (w == "off") s.probe = s.voices = s.stamp = s.dry = false;
        else ++notUnderstood;
        at = end;
    }
    if (bad) *bad = notUnderstood;
    return s;
}

// One task as a pass reads it, by its word (its index in the graph's task array).
struct TaskState {
    uint64_t id = 0;       // 0: no task at this word
    int16_t slot = -1;     // its node slot (for its mission, read only when needed)
    int32_t graph = -9;    // the graph's state (0..4), -9 not read
    int32_t row = -9;      // the running row's state, -9 not read
};

struct Change {
    uint32_t word = 0;
    TaskState before, after;
};

// The same graph as the last pass: as many words, and the same id at each. A load or a new
// game builds a new graph (a different count or order), which is then written whole.
inline bool SameGraph(const std::vector<TaskState>& a, const std::vector<TaskState>& b) {
    if (a.size() != b.size() || a.empty()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].id != b[i].id) return false;
    }
    return true;
}

// The tasks whose graph or row state changed (the same graph). At most `most` are returned;
// `total` gets how many changed.
inline std::vector<Change> Diff(const std::vector<TaskState>& before,
                                const std::vector<TaskState>& after, size_t most, size_t* total) {
    std::vector<Change> out;
    size_t n = 0;
    const size_t count = before.size() < after.size() ? before.size() : after.size();
    for (size_t i = 0; i < count; ++i) {
        if (before[i].graph == after[i].graph && before[i].row == after[i].row) continue;
        ++n;
        if (out.size() < most) out.push_back({static_cast<uint32_t>(i), before[i], after[i]});
    }
    if (total) *total = n;
    return out;
}

// More changes than this in one pass are written as a whole snapshot, not line by line.
inline constexpr size_t kMostChangeLines = 400;

inline std::string StateText(int32_t graph, int32_t row) {
    char b[64];
    std::snprintf(b, sizeof(b), "%s/%s", graph == -9 ? "-" : systemicdump::TaskStateName(graph),
                  row == -9 ? "-" : systemicdump::RowStateName(row));
    return b;
}

// Where the pass was: seconds since the probe started, the world, Jin's place (cm).
struct Where {
    double seconds = 0.0;
    bool title = false;
    bool haveJin = false;
    float jin[3] = {};
};

inline std::string WhereText(const Where& w) {
    char b[128];
    if (w.haveJin) {
        std::snprintf(b, sizeof(b), "%9.1f s %s Jin (%.0f, %.0f, %.0f)", w.seconds,
                      w.title ? "title" : "world", w.jin[0], w.jin[1], w.jin[2]);
    } else {
        std::snprintf(b, sizeof(b), "%9.1f s %s no Jin", w.seconds, w.title ? "title" : "world");
    }
    return b;
}

// One change: "<where> | word 123 0x... mission 0x... Available/none -> Complete/complete".
inline std::string ChangeLine(const Change& c, uint64_t mission, const Where& w) {
    char b[320];
    std::snprintf(b, sizeof(b), "%s | word %u %s mission %s %s -> %s\n", WhereText(w).c_str(),
                  c.word, systemicdump::Hex64(c.after.id).c_str(),
                  mission ? systemicdump::Hex64(mission).c_str() : "-",
                  StateText(c.before.graph, c.before.row).c_str(),
                  StateText(c.after.graph, c.after.row).c_str());
    return b;
}

inline constexpr const char* kSnapshotHeader =
    "word,id,slot,mission,graph_state,graph_state_name,row_state,row_state_name\n";

inline std::string SnapshotRow(uint32_t word, const TaskState& t, uint64_t mission) {
    char b[256];
    std::snprintf(b, sizeof(b), "%u,%s,%d,%s,%d,%s,%d,%s\n", word,
                  systemicdump::Hex64(t.id).c_str(), t.slot,
                  mission ? systemicdump::Hex64(mission).c_str() : "-", t.graph,
                  t.graph == -9 ? "-" : systemicdump::TaskStateName(t.graph), t.row,
                  t.row == -9 ? "-" : systemicdump::RowStateName(t.row));
    return b;
}

// --- Voice lines (`voices`) -------------------------------------------------------------------
//
// A voice file's name, as the game asks for it (its +0x5B60D0 builds "<name>.wem" from it) and as
// the language archives list them: "b_combat_taunt~yuna+03", "m_gp_escape_mongolskilled-01~yuna",
// maybe with a folder in front or ".wem" behind. The line is the part before '~', the speaker the
// part after it up to '+', the take the number after '+' (-1 when there is none).
struct VoiceLine {
    std::string line;
    std::string speaker;
    int take = -1;
};

// What kind of line it is, by the line's prefix: the game's systemic barks (b_: combat, buddy,
// exertion), its calls and interruptions (c_), the main story (m_gp_, m_dp_), the trainings
// (m_tr_), any other mission (m_), else unknown.
enum class LineKind : uint8_t { Bark, Call, Story, Training, Mission, Other };

inline const char* LineKindName(LineKind k) {
    switch (k) {
        case LineKind::Bark: return "bark";
        case LineKind::Call: return "call";
        case LineKind::Story: return "story";
        case LineKind::Training: return "training";
        case LineKind::Mission: return "mission";
        default: return "other";
    }
}

inline bool Printable(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s) {
        if (c < 0x20 || c > 0x7E) return false;
    }
    return true;
}

inline bool ParseVoiceLine(std::string name, VoiceLine* out) {
    if (!Printable(name)) return false;
    const size_t slash = name.find_last_of("/\\");
    if (slash != std::string::npos) name = name.substr(slash + 1);
    if (name.size() > 4 && detail::Lower(name.substr(name.size() - 4)) == ".wem") {
        name.resize(name.size() - 4);
    }
    const size_t tilde = name.find('~');
    if (tilde == std::string::npos || tilde == 0 || tilde + 1 >= name.size()) return false;
    VoiceLine v;
    v.line = name.substr(0, tilde);
    std::string rest = name.substr(tilde + 1);
    const size_t plus = rest.find('+');
    if (plus != std::string::npos) {
        const std::string take = rest.substr(plus + 1);
        rest.resize(plus);
        if (!take.empty() && take.size() <= 4 &&
            take.find_first_not_of("0123456789") == std::string::npos) {
            v.take = std::atoi(take.c_str());
        }
    }
    if (rest.empty()) return false;
    v.speaker = rest;
    *out = v;
    return true;
}

inline LineKind KindOfLine(const std::string& line) {
    auto starts = [&](const char* p) { return line.rfind(p, 0) == 0; };
    if (starts("b_")) return LineKind::Bark;
    if (starts("c_")) return LineKind::Call;
    if (starts("m_gp_") || starts("m_dp_")) return LineKind::Story;
    if (starts("m_tr_") || starts("m_train_")) return LineKind::Training;
    if (starts("m_")) return LineKind::Mission;
    return LineKind::Other;
}

// The names seen this session and how often: the first time a name comes, Note says so (the
// log writes it then); later times only count. At most kMostVoiceNames distinct names are kept
// (a long session's rest only counts in `dropped`).
inline constexpr size_t kMostVoiceNames = 4096;

class VoiceTally {
public:
    // Returns the count after this one (1: the first time); 0 when the table is full.
    int Note(const std::string& name) {
        for (Entry& e : entries_) {
            if (e.name == name) return ++e.count;
        }
        if (entries_.size() >= kMostVoiceNames) {
            ++dropped_;
            return 0;
        }
        entries_.push_back({name, 1});
        return 1;
    }
    size_t Distinct() const { return entries_.size(); }
    size_t Dropped() const { return dropped_; }

private:
    struct Entry {
        std::string name;
        int count = 0;
    };
    std::vector<Entry> entries_;
    size_t dropped_ = 0;
};

// One voice line's log line: "<seconds> s voice b_combat_taunt~yuna+03 | bark, speaker yuna,
// take 3 | from +0xB636CB". A name that is not "<line>~<speaker>" is written as it came.
inline std::string VoiceLogLine(double seconds, const std::string& name, uint32_t callerRva) {
    char b[400];
    VoiceLine v;
    if (ParseVoiceLine(name, &v)) {
        std::snprintf(b, sizeof(b), "%9.1f s voice %s | %s, speaker %s, take %d | from +0x%X\n",
                      seconds, name.c_str(), LineKindName(KindOfLine(v.line)), v.speaker.c_str(),
                      v.take, callerRva);
    } else {
        std::snprintf(b, sizeof(b), "%9.1f s voice %s | (not line~speaker) | from +0x%X\n",
                      seconds, name.c_str(), callerRva);
    }
    return b;
}

}  // namespace tsv::storyprobe
