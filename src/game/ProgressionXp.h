#pragma once

// The flat game's experience stopped (progression.txt; the owner, 2026-12-09: "Stamp out
// experience, leveling up and the skill menu"). Progression.h closes the cards; this stops the
// gain itself, so no Legend level and no technique point comes from play. Pure logic, no game or
// Windows code: tests/game_menu_selftest.cpp. The game's side is ProgressionXpGame.cpp.
//
// [static, build v1053.9.1110.1020; docs/RE-NOTES.md "Experience and technique points"]
// Every experience write goes through one function, +0x519030(save, track, delta, flag,
// context): `test r8d, r8d; je ret`, then the profile's int at [profile + 0x20 + 4 * track] +=
// delta (never below 0), the technique points before and after (+0x5227F0: points from XP by
// the table +0x6CA650, minus the spent at +0x58) and, when they change, the game's event 0xFB
// (tracks 0 and 1 only: "technique point earned"). Its eight callers (return addresses below)
// are the natives' four wrappers, the reward items, two counters and a loadout.
//
// The hook is a mid hook past the zero test (+0x519039: `mov rax, rsp; mov [rax+20h], r9b;
// mov [rax+10h], edx`): edx = the track, r8d = the delta, r9b = the flag, [rsp] = the caller.
// A blocked grant gets r8d = 0: the function then adds nothing and, the points the same, posts
// nothing and leaves the save alone. Nothing of the game's is lowered: a spend (a negative
// delta) and every other track pass, and the XP already earned stays in the save.

#include <cstdint>

namespace tsv::progressionxp {

enum class Mode { Block, Allow, Probe };

inline const char* ModeName(Mode m) {
    switch (m) {
        case Mode::Block: return "stopped (no experience, Legend level or technique point from play)";
        case Mode::Allow: return "the game's own (experience adds up)";
        case Mode::Probe: return "probe (every experience change logged, none stopped)";
    }
    return "?";
}

// The two hero tracks: their XP gives the Legend level and the technique points (+0x972310
// picks one of them for the player's grants; the HUD's event 0xFB is for these only). Other
// tracks are counters the game keeps (8 and 9 get +1 from +0x69F12F / +0x69F2F3): left alone.
inline bool HeroTrack(int track) { return track == 0 || track == 1; }

// Where a write came from, by its return address (pinned build only; any other is Unknown).
enum class Source {
    Unknown,
    CountA,      // +0x69F134: track 8, +1
    CountB,      // +0x69F2F8: track 9, +1
    RewardItem,  // +0x6BCB5F: a reward of kind 0x1B, its row of the XP table (+0xB61580)
    ScriptRaw,   // +0x971228: a script native's adjust (registered as ADJUST_XP_RAW)
    Script,      // +0x971250: a script native's adjust (ADJUST_XP; its arguments swapped)
    Table,       // +0x9712C6: a row of the XP table times a scale (+0x971260; rdi = the row)
    Loadout,     // +0x97148F: a loadout's technique points set (flag 1, context -1): exempt
    SetTotal,    // +0x973BE1: a script native that sets a total (the difference added)
};

struct SourceRow {
    uint32_t ret;
    Source source;
    const char* name;
};

inline constexpr SourceRow kSources[] = {
    {0x69F134, Source::CountA, "a counter (track 8)"},
    {0x69F2F8, Source::CountB, "a counter (track 9)"},
    {0x6BCB5F, Source::RewardItem, "a reward item"},
    {0x971228, Source::ScriptRaw, "a script's raw adjust"},
    {0x971250, Source::Script, "a script's adjust"},
    {0x9712C6, Source::Table, "the XP table"},
    {0x97148F, Source::Loadout, "a loadout"},
    {0x973BE1, Source::SetTotal, "a script's set"},
};

// `known`: the code matched the pinned build at its fixed place (so the return addresses hold).
inline Source SourceOf(uint32_t retRva, bool known) {
    if (!known) return Source::Unknown;
    for (const SourceRow& r : kSources) {
        if (r.ret == retRva) return r.source;
    }
    return Source::Unknown;
}

inline const char* SourceName(Source s) {
    for (const SourceRow& r : kSources) {
        if (r.source == s) return r.name;
    }
    return "another caller";
}

// For the table's grants (+0x971260): its own caller, at [rsp + 0x50] inside the hook (it
// pushes rdi and takes 0x40), and its row in rdi.
inline constexpr uint32_t kTableCallerAt = 0x50;

// A loadout's set (flag 1, context -1): the game's own deliberate grant, never a play's.
inline bool LoadoutWrite(Source s, uint8_t flag, uint64_t context) {
    return s == Source::Loadout || (flag == 1 && context == ~0ull);
}

enum class Verdict { Pass, Block, Log };

struct Write {
    int track = 0;
    int32_t delta = 0;
    uint8_t flag = 0;
    uint64_t context = 0;
    Source source = Source::Unknown;
};

// What the hook does with one write.
inline Verdict Decide(Mode mode, const Write& w) {
    const bool grant = w.delta > 0 && HeroTrack(w.track) && !LoadoutWrite(w.source, w.flag, w.context);
    switch (mode) {
        case Mode::Block: return grant ? Verdict::Block : Verdict::Pass;
        case Mode::Probe: return w.delta != 0 ? Verdict::Log : Verdict::Pass;
        case Mode::Allow: return Verdict::Pass;
    }
    return Verdict::Pass;
}

// The log's rate: every line for the first kFree, then at most one each kEveryMs, with the count
// of the quiet ones; never more than kMost in a session. Not thread safe (the game's thread).
inline constexpr int kFree = 40;
inline constexpr uint64_t kEveryMs = 1000;
inline constexpr int kMost = 400;

class LogGate {
public:
    // True: log now (`quiet` = how many were not logged since the last line).
    bool Take(uint64_t now, uint32_t* quiet) {
        if (lines_ >= kMost) {
            ++quiet_;
            return false;
        }
        if (lines_ >= kFree && last_ && now - last_ < kEveryMs) {
            ++quiet_;
            return false;
        }
        if (quiet) *quiet = quiet_;
        quiet_ = 0;
        ++lines_;
        last_ = now ? now : 1;
        return true;
    }
    int Lines() const { return lines_; }

private:
    int lines_ = 0;
    uint32_t quiet_ = 0;
    uint64_t last_ = 0;
};

}  // namespace tsv::progressionxp
