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
// The words (one or more a line, # starts a comment): probe, off. Other words are counted as not
// understood (the stamp's own words come later).

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "game/SystemicDump.h"  // TaskStateName, RowStateName, Hex64

namespace tsv::storyprobe {

struct Settings {
    bool probe = false;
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

// No file: off. `probe` turns the probe on; `off` turns it off again (the last word wins).
// `bad` counts the words not understood.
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
        else if (w == "off") s.probe = false;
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

}  // namespace tsv::storyprobe
