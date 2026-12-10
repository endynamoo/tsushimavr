#pragma once

// The game's time stops for a prompt in play, taken away (prompt_stop.txt; docs/ITEMS-AND-
// INVENTORY.md, "Phase 1"). Pure logic, no game or Windows code: tests/prompt_stop_selftest.cpp.
// The game's side is PromptStopGame.cpp.
//
// Bout 249 (2026-12-09, a new game): right after the horse is shot the game granted gear (the
// Traveler's Attire and the trainers that come with it) and stopped its time in play to wait
// for a button: clock slot 22 at 0. Nothing the player pressed in VR ended it, and the mod's
// old answer (CutsceneSkipGame.cpp: slot 22 written back to 1) cannot work there: the game's
// clock rebuilds slot 22 every frame from its list of time dilations, so the write lasts one
// frame and the time only flickers.
//
// [static, build v1053.9.1110.1020] The list is at +0x34ED968. Its first pointer (+0) is the
// chain of the WORLD's dilations (entity 0), next at +0x20; the clock's update (+0x56EFD0)
// multiplies that chain into slot 22. An entry: +0x00 the entity (0 for the world), +0x08 its
// start, +0x0C its id, +0x10 the factor, +0x14 the ramp in, +0x18 the hold, +0x1C the ramp out
// (seconds). The world's entries come from three places only: the perfect parry's slow motion
// (0.1), the bow's aim slow motion (0.1) and a script native (any factor, any hold). So an
// entry at 0 that lasts is a script's stop: a trainer's prompt (a tutorial card) waiting for
// its input. +0x9A9580(list, id) takes an entry away (nothing for an unknown id; the script's
// later "end" or "remove" of that id is then nothing too).
//
// What this does: in play (the gameplay camera, not a menu or a scripted camera), an entry of
// the world's at a factor under kStopped, of kLongSeconds or more (ramp in + hold + ramp out),
// is a prompt's stop. Bout 250 showed what ends the new-item cards: A (the confirm), pressed a
// few times (both stops ended after the owner's A presses). So by default the mod presses A for
// the player (kMostTaps times, kTapEveryMs apart, from kFirstTapMs), and if the stop is still
// there after that it is taken off the list: the game's time runs on (a card that wanted another
// button then stays on the HUD until done, or never). A script that adds it again is handled
// again. The parry's and the aim's (0.1) and short stops are never touched. The owner
// (2026-12-09): "the UI doesn't pause the screen when you get a new item" (the VR toast is
// phase 2, docs/ITEMS-AND-INVENTORY.md).
//
// prompt_stop.txt: no file (or `confirm`): as above. `release`: taken away at kSettleMs, no A.
// `probe`: logged only, the game's stop stands (the old slot-22 write is not made either).
// `off`: none of this; the old slot write as before. With item_banner.txt on (ItemBanner.h), a
// `confirm` or `release` stop is taken away at kStopReleaseMs with no A: the time never stops
// for the player, and a banner says what came. keep_tutorial_freeze.txt
// (CutsceneSkipGame.cpp) keeps every stop of the game's.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

namespace tsv::promptstop {

inline constexpr float kStopped = 0.01f;       // a factor under this stops the time
inline constexpr float kLongSeconds = 1.0f;    // ramp in + hold + ramp out: a stop that lasts
inline constexpr uint64_t kSettleMs = 300;     // seen this long in play first
inline constexpr int kMostTracked = 16;        // entries followed at once
inline constexpr int kMostEntries = 32;        // read from the chain at most

enum class Mode { Confirm, Release, Probe, Off };

struct Config {
    Mode mode = Mode::Confirm;
    bool unknown = false;  // a word not understood (logged)
};

inline const char* ModeName(Mode mode) {
    switch (mode) {
        case Mode::Confirm: return "confirm";
        case Mode::Release: return "release";
        case Mode::Probe: return "probe";
        case Mode::Off: return "off";
    }
    return "?";
}

// prompt_stop.txt's text (no file: empty). Words, any case, separated by spaces, commas or
// new lines; `#` starts a comment to the line's end. The last mode word wins.
inline Config Parse(const std::string& text) {
    Config config;
    std::string word;
    bool comment = false;
    const auto take = [&]() {
        if (word.empty()) return;
        if (word == "confirm" || word == "on") {
            config.mode = Mode::Confirm;
        } else if (word == "release") {
            config.mode = Mode::Release;
        } else if (word == "probe") {
            config.mode = Mode::Probe;
        } else if (word == "off") {
            config.mode = Mode::Off;
        } else {
            config.unknown = true;
        }
        word.clear();
    };
    for (char c : text) {
        if (c == '\n' || c == '\r') {
            take();
            comment = false;
            continue;
        }
        if (comment) continue;
        if (c == '#') {
            take();
            comment = true;
            continue;
        }
        if (c == ' ' || c == '\t' || c == ',' || c == ';') {
            take();
            continue;
        }
        word += static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    }
    take();
    return config;
}

// One of the world's time dilations as read from the game's list.
struct Entry {
    uint64_t entity = 0;  // 0: the world's
    int id = -1;
    float factor = 1.0f;
    float rampIn = 0.0f;
    float hold = 0.0f;
    float rampOut = 0.0f;
};

// Whether `e` is a script's stop: the world's, at 0, lasting. A hold too big to add up (or
// infinite) is a stop that lasts; a NaN anywhere is not read as one.
inline bool IsPromptStop(const Entry& e) {
    if (e.entity != 0 || e.id < 0) return false;
    if (!std::isfinite(e.factor) || e.factor < 0.0f || e.factor >= kStopped) return false;
    if (std::isnan(e.rampIn) || std::isnan(e.hold) || std::isnan(e.rampOut)) return false;
    const double total = static_cast<double>(e.rampIn) + e.hold + e.rampOut;
    return total >= kLongSeconds;
}

inline constexpr uint64_t kFirstTapMs = 600;   // the card is up and takes its confirm by then
inline constexpr uint64_t kTapEveryMs = 400;   // A again this often while the stop stands
inline constexpr int kMostTaps = 6;            // then the stop is taken away (Confirm)

struct Decision {
    int remove[kMostTracked] = {};  // ids to take away now (Release/Confirm), or to log (Probe)
    int removeCount = 0;
    bool tapA = false;              // press A for the game now (Confirm): the card's confirm
    int tapFor = -1;                // the id the tap is for (the log)
    int tapNumber = 0;              // 1 for its first tap
    int stops = 0;                  // the script stops in the list now
    int ended = 0;                  // followed ones gone from the list since the last update
};

// Follows the script stops by id. In play, a stop seen kSettleMs is decided: Release takes it
// away; Confirm first presses A (the new-item card's confirm, as the owner did in bout 250)
// from kFirstTapMs every kTapEveryMs, kMostTaps times, and takes it away only if it is still
// there after them; Probe only reports it. `releaseMs`: how long Release waits (kSettleMs; a new
// item's stop goes sooner with item_banner.txt, ItemBanner.h kStopReleaseMs). Out of play (a menu, a cutscene, a load) nothing is
// decided and the clocks start again.
class Watch {
public:
    Decision Update(const Entry* entries, int count, bool play, uint64_t now, Mode mode,
                    uint64_t releaseMs = kSettleMs) {
        Decision out;
        bool alive[kMostTracked] = {};
        for (int i = 0; i < count; ++i) {
            if (!IsPromptStop(entries[i])) continue;
            ++out.stops;
            const int id = entries[i].id;
            int slot = Find(id);
            if (slot < 0) slot = Add(id, now);
            if (slot < 0) continue;  // more than kMostTracked at once: the next update
            alive[slot] = true;
            if (!play) {
                since_[slot] = now;  // the clocks count in play only
                taps_[slot] = 0;
                continue;
            }
            if (done_[slot]) continue;
            const uint64_t age = now - since_[slot];
            if (mode == Mode::Confirm && taps_[slot] < kMostTaps) {
                const uint64_t due = kFirstTapMs + static_cast<uint64_t>(taps_[slot]) * kTapEveryMs;
                if (age >= due && !out.tapA) {
                    out.tapA = true;
                    out.tapFor = id;
                    out.tapNumber = ++taps_[slot];
                }
                continue;
            }
            const uint64_t wait =
                mode == Mode::Confirm ? kFirstTapMs + kMostTaps * kTapEveryMs : releaseMs;
            if (age >= wait && out.removeCount < kMostTracked) {
                out.remove[out.removeCount++] = id;
                done_[slot] = true;  // once per id (an id the game reuses later is new again)
            }
        }
        for (int s = 0; s < kMostTracked; ++s) {
            if (used_[s] && !alive[s]) {  // gone from the list (the game's end, or ours): forgotten
                used_[s] = false;
                ++out.ended;
            }
        }
        return out;
    }

    int tracked() const {
        int n = 0;
        for (bool u : used_) n += u ? 1 : 0;
        return n;
    }

private:
    int Find(int id) const {
        for (int s = 0; s < kMostTracked; ++s) {
            if (used_[s] && ids_[s] == id) return s;
        }
        return -1;
    }
    int Add(int id, uint64_t now) {
        for (int s = 0; s < kMostTracked; ++s) {
            if (!used_[s]) {
                used_[s] = true;
                ids_[s] = id;
                since_[s] = now;
                done_[s] = false;
                taps_[s] = 0;
                return s;
            }
        }
        return -1;
    }

    bool used_[kMostTracked] = {};
    int ids_[kMostTracked] = {};
    uint64_t since_[kMostTracked] = {};
    bool done_[kMostTracked] = {};
    int taps_[kMostTracked] = {};
};

// The stops the game itself ended (gone from the list) or the mod took away: what the story
// stamp watches for "the prologue's gear grant happened" (PromptStopGame.h Closed).
struct Closed {
    int count = 0;           // closed since the start
    uint64_t lastTick = 0;   // GetTickCount64 of the last one
};

}  // namespace tsv::promptstop
