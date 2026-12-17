#pragma once

// Straight to the title menu (skip_splash.txt, docs/MAIN-MENU.md "Straight to the title"): the
// game's boot plays one movie, movies/cutscene/splash_pc.webm (24 s: "Sony Interactive
// Entertainment presents", the blue PlayStation montage and the PlayStation Studios logo,
// Sucker Punch, Nixxes), in the SplashMovie state of its boot state machine. The mod's hook
// (SplashSkipGame.cpp) sends the machine from BeginSound to WaitAllSound instead, so the
// movie is never made; the rest of the boot (sound banks, trophies, the title world) runs as
// the game has it.
//
// Pure logic, tested offline by splash_skip_selftest: the file's words, the boot states'
// names and the one redirect.

#include <cstring>
#include <string>

namespace tsv::splashskip {

// The boot state machine's states (GhostOfTsushima.exe v1053.9.1110.1020, names from its
// table at +0x14A2810; SetState is +0x5A2230, the update +0x5A24F0).
enum State : int {
    kPending = 0,
    kStart = 1,            // picks the movie's name ("splash_pc")
    kBeginSound = 2,       // loads the sound banks; waits for them, then SplashMovie
    kSplashMovie = 3,      // makes and plays the movie; waits for its end (or the game's skip)
    kWaitAllSound = 4,
    kWaitTrophies = 5,
    kWaitKickStarter = 6,
    kFinalize = 7,         // warps to the title world (ghost_title): the title menu
    kDone = 8,
};

inline const char* StateName(int state) {
    static const char* const kNames[] = {"Pending",      "Start",        "BeginSound",
                                         "SplashMovie",  "WaitAllSound", "WaitTrophies",
                                         "WaitKickStarter", "Finalize",  "Done"};
    return state >= 0 && state <= kDone ? kNames[state] : "?";
}

// skip_splash.txt. No file, or an empty one: on. "off" plays the splash again; "flashbacks" plays
// the two short flashback movies again (below), whatever the splash does.
struct Settings {
    bool on = true;
    bool flashbacks = false;
};

namespace detail {

inline bool Space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline bool SameWord(const std::string& a, const char* b) {
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (c != b[i]) return false;
    }
    return i == a.size() && b[i] == 0;
}

}  // namespace detail

// One line: "off", "on", empty, or a "#" comment (also after the word). False if it is not
// understood: it then changes nothing.
inline bool ParseLine(std::string line, Settings* settings) {
    const size_t hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    size_t at = 0;
    while (at < line.size() && detail::Space(line[at])) ++at;
    size_t end = at;
    while (end < line.size() && !detail::Space(line[end])) ++end;
    const std::string word = line.substr(at, end - at);
    size_t rest = end;
    while (rest < line.size() && detail::Space(line[rest])) ++rest;
    if (word.empty()) return true;
    if (rest != line.size()) return false;  // one word a line
    if (detail::SameWord(word, "off")) {
        settings->on = false;
        return true;
    }
    if (detail::SameWord(word, "on")) {
        settings->on = true;
        return true;
    }
    if (detail::SameWord(word, "flashbacks")) {
        settings->flashbacks = true;
        return true;
    }
    return false;
}

// The whole file; `bad` counts the lines not understood. The last "on" or "off" wins.
inline Settings Parse(const std::string& text, int* bad) {
    Settings settings;
    int notUnderstood = 0;
    size_t from = 0;
    while (from <= text.size()) {
        size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        if (!ParseLine(text.substr(from, to - from), &settings)) ++notUnderstood;
        from = to + 1;
    }
    if (bad) *bad = notUnderstood;
    return settings;
}

// The state the boot goes to when it asks for `to`: SplashMovie becomes WaitAllSound while
// the skip is on (the movie is never made). Every other state is the game's own.
inline int Redirect(int to, bool on) {
    return on && to == kSplashMovie ? static_cast<int>(kWaitAllSound) : to;
}

// The flashback movies that stop the fight the first time a move of the game's is used (the owner,
// bout 371: "Make it so that cutscene about jin attacking from the shadows doesn't play"):
// movies/cutscene/v_t_dfa_micro_flashback.webm (13.8 s, "Only cowards strike from the shadows", at
// the first kill from above, which the air dash asks for) and v_t_poison_micro_flashback.webm
// (16.4 s). `name` is the movie's own, with no folder and no ending. Every other movie plays.
inline bool IsFlashback(const char* name) {
    return name && std::strncmp(name, "v_t_", 4) == 0 && std::strstr(name, "_micro_flashback") != nullptr;
}

}  // namespace tsv::splashskip
