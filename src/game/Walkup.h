#pragma once

// Walk-up interactions, the first build (docs/WALKUP-INTERACTIONS.md sections 5 to 7; the owner,
// 2026-12-15: "walk-up behaviour like the horse's for bamboo stalks and every other interaction").
// The pure part: no game, XR or Windows code here (tests/walkup_selftest.cpp). The game side is
// WalkupGame.cpp; the hands' side HeadTracking.cpp PlayBamboo.
//
// 1. The bamboo strike by real cuts. The minigame's five strikes are the game's input actions
//    ("btnk") 94..98 (BambooStrike1..5 = A, X, Y, B, LB on the pad) and 99 leaves it (RT)
//    [static, section 3.1]. No code in the exe asks for them by a constant: the minigame is the
//    game's script, which asks through the btnk natives (IS_BTNK_PRESSED and its family, script
//    natives at +0xCEC240..+0xCF9840, each `push rbx; sub rsp,20h; mov rbx,rdx; ... mov edx,
//    [rdx+4]; call <the query>; mov [rbx], al`) [static, 2026-12-15]. WalkupGame.cpp hooks those
//    natives (never the query +0x536970 itself, which PadInjectGame.cpp hooks for crouch_direct):
//    a real cut ANSWERS the script's own read of that strike's btnk, with no pad at all.
//    - The minigame is running while the script reads any of 94..99 (SessionOn).
//    - Which strike it wants: when the script reads exactly one of 94..98 (it asks only for the
//      expected one), any clean cut is that one (Expected). When it reads all five, the cut's
//      direction says which (CutDetector): A straight down, X left to right, Y right to left,
//      B rising, LB a thrust (the doc's section 5 way 1).
//    - Sheathing the katana while it runs answers BambooStrikeExit (99) (SheatheGate: only a
//      sheathe seen during it, after the katana was seen drawn).
//    - Since 2026-12-15 afternoon (section 10, the owner: "a speed-based threshold ... and then you
//      get the event reward"): no strike is answered by default. A cut faster than
//      `bamboo_speed` is a clean cut; `bamboo_cuts` of them answer the exit, and once the script
//      stops reading, the stand's own task is asked Complete (the task's on-Complete effects are
//      the reward and the cut stalks). The old per-cut strikes are `bamboo strikes` (dev).
//    - Without the hooks (bytes not as expected) or with `pad`: the pad button for kPadMs.
//    - Since 2026-12-17 (section 12; bout 368, the owner: "I started a bamboo strike and it's
//      unplayable"): all of the above is `bamboo game` (dev). The minigame is the game's own
//      outside camera with the samurai's scripted pose: no view, no hands and no blade of the
//      player's. So the stand is cut in normal play instead: the swing path's blade meets the
//      stalks (RealHit.cpp MeetProp -> MetBamboo), SwingCuts judges each swing once, StandRun
//      counts, and the stand's task is asked Complete. The prompt's RT starts the count, never
//      the minigame; a minigame that starts anyway is left at once (GameLeaver).
// 2. The probes (section 6): every read of btnks 89..105 is counted per native and per btnk,
//    with its caller, and logged once a second while any happen (`probe`).
// 3. The text-id table (section 7 step 1): each prompt's text id (+0x2E8, the one field that
//    reads on the live prompts) to an activity: walk over loot/supplies/collectibles = take, walk
//    up to an activity = start (Interaction.h Kind::Activity), which gestures start it. The ids
//    come from the owner's walk-past bout; until then each row is empty and `text <row> <hex>`
//    in walkup.txt fills it. The game's "Collect" prompt (rewards, supplies, flowers, resources;
//    the owner 2026-12-16 in the headset: "it says 'Collect' -- this should be an auto-walk
//    interaction") is the `collect` row, known: walking up to one within reach, or standing at
//    it, takes it (Interaction.h Kind::Loot; docs/WALKUP-INTERACTIONS.md section 11).
// 4. `bamboo repeat` (dev, the owner 2026-12-15: "make bamboo strike repeatable so we can tune
//    it"): walking up to a COMPLETED bamboo stand (map location kind 13, BambooGame) asks its
//    mission back to Available through the task graph's gate (TaskGraphGateGame.h), after a
//    backup of the save folder. The reward (Resolve: the hero's stat 167, Jin +0x4644) is held
//    at what it was before the repeat until the stand reads Complete again and 10 s pass, so
//    no repeat ever adds Resolve.
// 5. Someone to talk to (dialogue.txt, DialogueGame.cpp): the hand's side of our own prompt at the people
//    of a freed village (TalkGate).
//
// walkup.txt (any order, case does not matter; with no file: the defaults below):
//   off                 nothing of this file runs
//   probe | noprobe     the btnk probe and the prompts' text-id and class lines (probe default)
//   nobamboo            the cuts do not drive the bamboo strike
//   bamboo game         DEV: the game's own minigame (its outside camera), as before 2026-12-17
//   bamboo direction    always the cut's direction (never the strike the game reads alone)
//   bamboo repeat       DEV: a completed bamboo stand is offered again (see 4 above)
//   bamboo strikes      DEV: each cut also answers a strike (the old button way)
//   bamboo nocomplete   the cuts do not ask the stand's task Complete
//   bamboo_one <m/s>    the blade speed that cuts one stalk, 2.5 to 40 (8), and
//   bamboo_step <m/s>   for each stalk more, 0 to 15 (4): three stalks 16, five 24
//   bamboo nofall       the cut stalks stay whole (BambooCut.h; else they come apart), and how they
//                       fall: bamboo_follow, bamboo_tilt, bamboo_push, bamboo_push_most,
//                       bamboo_lift, bamboo_spin, bamboo_gone (BambooCut.h Fall)
//   bamboo_speed <m/s>  `bamboo game`: a clean cut's least hand speed, 1 to 8 (2.5)
//   bamboo_cuts <n>     clean cuts that complete a stand, 1 to 15 (3)
//   pad                 press the pad buttons instead of answering the game's reads
//   cut <m/s>           the hand's speed that starts a cut, 0.8 to 6 (1.8)
//   notable             the text-id table is not used (every prompt as before)
//   noactivities        activities are not started by walking up (the trigger still works)
//   nocollect           Collect prompts and loot are not taken by walking up (the trigger still
//                       takes them); `collect` puts walking up back
//   text <row> <hex>    a text id for a row of the table (bamboo, shrine, inari, fox, onsen,
//                       haiku, pillar, lighthouse, collect, chest, body, supplies, record,
//                       artifact, banner, cricket, door, talk, vendor); up to kMostIds in all.
//                       The file's ids are looked up before the table's own.

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sstream>
#include <string>

#include "game/BambooCut.h"

namespace tsv::walkup {

inline constexpr const char* kName = "walkup";

// --- The game's input actions (btnk) -----------------------------------------------------------

inline constexpr int kBtnkUse = 0;
inline constexpr int kStrikeFirst = 94;  // BambooStrike1
inline constexpr int kStrikeExit = 99;   // BambooStrikeExit
inline constexpr int kProbeFirst = 89;   // PlayerChoiceUp
inline constexpr int kProbeLast = 105;   // OnsenChoice2
inline constexpr int kProbeCount = kProbeLast - kProbeFirst + 1;

inline const char* BtnkName(int btnk) {
    switch (btnk) {
        case 0: return "Use";
        case 89: return "PlayerChoiceUp";
        case 90: return "PlayerChoiceDown";
        case 91: return "PlayerChoiceRight";
        case 94: return "BambooStrike1";
        case 95: return "BambooStrike2";
        case 96: return "BambooStrike3";
        case 97: return "BambooStrike4";
        case 98: return "BambooStrike5";
        case 99: return "BambooStrikeExit";
        case 104: return "OnsenChoice1";
        case 105: return "OnsenChoice2";
        default: return "btnk";
    }
}

// The five strikes and the exit, with their pad buttons [static, section 3.1].
enum class Strike : uint8_t { A, X, Y, B, LB, Exit, None };
inline constexpr int kStrikes = 5;

inline int BtnkOf(Strike s) {
    return s == Strike::None ? -1 : kStrikeFirst + static_cast<int>(s);
}
inline Strike StrikeOfBtnk(int btnk) {
    return btnk >= kStrikeFirst && btnk <= kStrikeExit ? static_cast<Strike>(btnk - kStrikeFirst)
                                                       : Strike::None;
}
inline const char* PadName(Strike s) {
    switch (s) {
        case Strike::A: return "A";
        case Strike::X: return "X";
        case Strike::Y: return "Y";
        case Strike::B: return "B";
        case Strike::LB: return "LB";
        case Strike::Exit: return "RT";
        case Strike::None: return "none";
    }
    return "?";
}
inline const char* CutName(Strike s) {
    switch (s) {
        case Strike::A: return "a downward cut";
        case Strike::X: return "a cut left to right";
        case Strike::Y: return "a cut right to left";
        case Strike::B: return "a rising cut";
        case Strike::LB: return "a thrust";
        case Strike::Exit: return "the katana sheathed";
        case Strike::None: return "none";
    }
    return "?";
}

// --- The script's btnk natives [static, build v1053.9.1110.1020] ------------------------------

// What a native's query reads in the input's bit sets: +0x79C0 the buttons down, +0x79E0 the
// presses, +0x79F0 the releases. `clears`: the query also clears the press (+0x5356B0).
enum class ReadKind : uint8_t { Down, Pressed, Released };

struct Native {
    uint32_t rva;     // the native
    uint32_t callAt;  // its call of the query, from its start (E8 rel32)
    uint32_t callee;  // the query
    ReadKind kind;
    bool clears;
    const char* name;  // what the query does, for the log
};

// Every native is `push rbx; sub rsp,20h; mov rbx,rdx` first (kNativeHead); the result byte is
// [rdx], the btnk [rdx+4]. The ones with a call at +0x1C take an optional max age ([rdx+8]).
inline constexpr uint8_t kNativeHead[] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA};
inline constexpr Native kNatives[] = {
    {0xCEC240, 0x0C, 0x536580, ReadKind::Down, false, "down"},
    {0xCEC260, 0x0C, 0x536620, ReadKind::Down, false, "down (peek)"},
    {0xCEC280, 0x0C, 0x5367B0, ReadKind::Pressed, false, "pressed and down (peek)"},
    {0xCEC2A0, 0x1C, 0x536860, ReadKind::Pressed, true, "pressed (clears)"},
    {0xCEC2E0, 0x1C, 0x536CB0, ReadKind::Released, false, "released"},
    {0xCEC320, 0x0C, 0x536DB0, ReadKind::Released, false, "released (peek)"},
    {0xCF97C0, 0x0C, 0x5366C0, ReadKind::Pressed, true, "pressed and down (clears)"},
    {0xCF97E0, 0x1C, 0x536970, ReadKind::Pressed, false, "pressed (no clear)"},
    {0xCF9820, 0x0C, 0x536A70, ReadKind::Pressed, false, "pressed (peek)"},
    {0xCF9840, 0x1C, 0x536B10, ReadKind::Released, true, "released (clears)"},
};
inline constexpr int kNativeCount = static_cast<int>(sizeof(kNatives) / sizeof(kNatives[0]));

// `code`: the native's first callAt + 5 bytes, read at `rva`. Its head and its call's target.
inline bool NativeMatches(const Native& n, const uint8_t* code) {
    if (!code) return false;
    for (size_t i = 0; i < sizeof(kNativeHead); ++i) {
        if (code[i] != kNativeHead[i]) return false;
    }
    if (code[n.callAt] != 0xE8) return false;
    int32_t rel = 0;
    std::memcpy(&rel, code + n.callAt + 1, 4);
    const int64_t target = static_cast<int64_t>(n.rva) + n.callAt + 5 + rel;
    return target == static_cast<int64_t>(n.callee);
}

// --- Answering the game's reads ----------------------------------------------------------------

// One press of a btnk, as the game's own button would show it: DOWN for kDownMs, PRESSED for the
// reads of one game frame from the first one (kEdgeMs), or until a clearing read; RELEASED the
// same way once it is up. A press no read saw in kLapseMs lapses (the caller says so, and may
// press the pad instead).
inline constexpr uint64_t kDownMs = 120;
inline constexpr uint64_t kEdgeMs = 20;
inline constexpr uint64_t kReleaseMs = 250;
inline constexpr uint64_t kLapseMs = 400;

class Answers {
public:
    static constexpr int kSlots = kProbeCount;

    // The mod's thread: press `btnk` (89..105) now. False for another btnk.
    bool Press(int btnk, uint64_t now) {
        Slot* s = At(btnk);
        if (!s) return false;
        s->pressed.store(0, std::memory_order_relaxed);
        s->released.store(0, std::memory_order_relaxed);
        s->pressGone.store(false, std::memory_order_relaxed);
        s->releaseGone.store(false, std::memory_order_relaxed);
        s->read.store(false, std::memory_order_relaxed);
        s->yes.store(false, std::memory_order_relaxed);
        s->at.store(now, std::memory_order_release);
        return true;
    }
    // The game's read of `btnk` by a native of `kind`: true answers it yes.
    bool Read(int btnk, ReadKind kind, bool clears, uint64_t now) {
        Slot* s = At(btnk);
        if (!s) return false;
        const uint64_t at = s->at.load(std::memory_order_acquire);
        if (at == 0 || now < at || now >= at + kDownMs + kReleaseMs) return false;
        s->read.store(true, std::memory_order_relaxed);
        bool yes = false;
        switch (kind) {
            case ReadKind::Down: yes = now < at + kDownMs; break;
            case ReadKind::Pressed: yes = Edge(&s->pressed, &s->pressGone, clears, now); break;
            case ReadKind::Released:
                yes = now >= at + kDownMs && Edge(&s->released, &s->releaseGone, clears, now);
                break;
        }
        if (yes) s->yes.store(true, std::memory_order_relaxed);
        return yes;
    }
    // The mod's thread: a press no read saw within kLapseMs; *btnk is it. It is gone then.
    bool Lapsed(uint64_t now, int* btnk) {
        for (int i = 0; i < kSlots; ++i) {
            Slot& s = slots_[i];
            uint64_t at = s.at.load(std::memory_order_acquire);
            if (at == 0) continue;
            const bool read = s.read.load(std::memory_order_relaxed);
            if (!read && now >= at + kLapseMs) {
                if (s.at.compare_exchange_strong(at, 0, std::memory_order_acq_rel)) {
                    *btnk = kProbeFirst + i;
                    return true;
                }
            } else if (read && now >= at + kDownMs + kReleaseMs) {
                s.at.compare_exchange_strong(at, 0, std::memory_order_acq_rel);
            }
        }
        return false;
    }
    bool Pending(int btnk) {
        Slot* s = At(btnk);
        return s && s->at.load(std::memory_order_acquire) != 0;
    }
    // A read of the press was answered yes at least once.
    bool Answered(int btnk) {
        Slot* s = At(btnk);
        return s && s->yes.load(std::memory_order_relaxed);
    }

private:
    struct Slot {
        std::atomic<uint64_t> at{0};        // the press, ms (0 none)
        std::atomic<uint64_t> pressed{0};   // its first PRESSED read
        std::atomic<uint64_t> released{0};  // its first RELEASED read
        std::atomic<bool> pressGone{false};
        std::atomic<bool> releaseGone{false};
        std::atomic<bool> read{false};
        std::atomic<bool> yes{false};
    };
    static bool Edge(std::atomic<uint64_t>* first, std::atomic<bool>* gone, bool clears,
                     uint64_t now) {
        if (gone->load(std::memory_order_relaxed)) return false;
        uint64_t f = first->load(std::memory_order_relaxed);
        if (f == 0) {
            first->compare_exchange_strong(f, now, std::memory_order_relaxed);
            f = first->load(std::memory_order_relaxed);
        }
        if (now > f + kEdgeMs) {
            gone->store(true, std::memory_order_relaxed);
            return false;
        }
        if (clears) gone->store(true, std::memory_order_relaxed);
        return true;
    }
    Slot* At(int btnk) {
        return btnk >= kProbeFirst && btnk <= kProbeLast ? &slots_[btnk - kProbeFirst] : nullptr;
    }
    Slot slots_[kSlots];
};

// --- What the script reads now ------------------------------------------------------------------

// The minigame runs while the script read any strike (94..99) this recently.
inline constexpr uint64_t kSessionMs = 1500;
// The strike it wants: the only one of 94..98 it read this recently.
inline constexpr uint64_t kExpectMs = 250;

// `last`: the last read of each strike 94..99 (ms, 0 never).
inline bool SessionOn(const uint64_t last[kStrikes + 1], uint64_t now) {
    for (int i = 0; i <= kStrikes; ++i) {
        if (last[i] != 0 && now >= last[i] && now - last[i] <= kSessionMs) return true;
        if (last[i] > now) return true;  // read on another thread just now
    }
    return false;
}

inline Strike Expected(const uint64_t last[kStrikes + 1], uint64_t now) {
    int found = -1, count = 0;
    for (int i = 0; i < kStrikes; ++i) {
        const bool recent = last[i] != 0 && (last[i] > now || now - last[i] <= kExpectMs);
        if (recent) {
            found = i;
            ++count;
        }
    }
    return count == 1 ? static_cast<Strike>(found) : Strike::None;
}

// --- The cut's direction ---------------------------------------------------------------------------

// A cut: the sword hand faster than `start` m/s, until it slows under kCutEnd or kCutMostMs pass;
// at least kCutPath m long. Its way in the head's level frame: forward (a thrust), up/down, right
// or left. One strike per cut; kCutQuietMs after it.
inline constexpr float kCutStart = 1.8f;
inline constexpr float kCutEnd = 0.8f;
inline constexpr float kCutPath = 0.20f;
inline constexpr uint64_t kCutMostMs = 500;
inline constexpr uint64_t kCutQuietMs = 200;
inline constexpr float kThrustOver = 1.2f;  // forward this many times the others: a thrust

// The way of a cut (metres in the room, y up) along the head's level forward (fx, fz).
inline Strike Classify(const float d[3], float fx, float fz) {
    const float level = std::sqrt(fx * fx + fz * fz);
    if (!(level > 0.01f)) return Strike::None;
    fx /= level;
    fz /= level;
    const float rx = -fz, rz = fx;  // the head's right (OpenXR: x right, -z forward)
    const float fwd = d[0] * fx + d[2] * fz;
    const float right = d[0] * rx + d[2] * rz;
    const float up = d[1];
    const float side = std::fmax(std::fabs(right), std::fabs(up));
    if (fwd > 0.0f && fwd >= kThrustOver * side) return Strike::LB;
    if (std::fabs(up) >= std::fabs(right)) return up < 0.0f ? Strike::A : Strike::B;
    return right > 0.0f ? Strike::X : Strike::Y;
}

struct CutOut {
    Strike strike = Strike::None;  // a cut ended now (its way)
    bool tooShort = false;         // a fast move ended now, under kCutPath (strike None)
    float speed = 0.0f;            // its peak, m/s
    float path = 0.0f;             // m
    uint64_t ms = 0;
    float from[3] = {};            // the hand where it began and ended (room metres, y up)
    float to[3] = {};
};

// The tilt of a cut's way: 0 level, 90 straight up or down (degrees).
inline float CutTilt(const float d[3]) {
    const float level = std::sqrt(d[0] * d[0] + d[2] * d[2]);
    if (!(level > 0.0f) && !(std::fabs(d[1]) > 0.0f)) return 0.0f;
    return std::atan2(std::fabs(d[1]), level) * 57.29578f;
}

class CutDetector {
public:
    // Each XR frame: the sword hand (room metres), tracked, whether the blade is in it, the head's
    // level forward. `start`: walkup.txt `cut`.
    CutOut Update(uint64_t now, const float hand[3], bool tracked, bool armed, float fx, float fz,
                  float start = kCutStart) {
        CutOut out;
        if (!tracked || !armed) {
            known_ = false;
            on_ = false;
            return out;
        }
        float speed = 0.0f;
        if (known_ && now > last_) {
            const float dt = static_cast<float>(now - last_) / 1000.0f;
            const float d[3] = {hand[0] - at_[0], hand[1] - at_[1], hand[2] - at_[2]};
            speed = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]) / dt;
            if (!std::isfinite(speed)) speed = 0.0f;
        }
        if (!on_ && speed >= start && now >= quietUntil_) {
            on_ = true;
            since_ = now;
            peak_ = speed;
            for (int k = 0; k < 3; ++k) from_[k] = at_[k];
        } else if (on_) {
            peak_ = std::fmax(peak_, speed);
            if (speed < kCutEnd || now - since_ >= kCutMostMs) {
                on_ = false;
                const float d[3] = {hand[0] - from_[0], hand[1] - from_[1], hand[2] - from_[2]};
                const float path = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
                out.speed = peak_;
                out.path = path;
                out.ms = now - since_;
                for (int k = 0; k < 3; ++k) {
                    out.from[k] = from_[k];
                    out.to[k] = hand[k];
                }
                if (path >= kCutPath) {
                    out.strike = Classify(d, fx, fz);
                    quietUntil_ = now + kCutQuietMs;
                } else {
                    out.tooShort = true;
                }
            }
        }
        for (int k = 0; k < 3; ++k) at_[k] = hand[k];
        last_ = now;
        known_ = true;
        return out;
    }

private:
    bool known_ = false;
    bool on_ = false;
    float at_[3] = {};
    float from_[3] = {};
    uint64_t last_ = 0;
    uint64_t since_ = 0;
    uint64_t quietUntil_ = 0;
    float peak_ = 0.0f;
};

// What a cut presses: the strike the game reads alone (`expected`, unless `directionOnly`), else
// the cut's own way.
inline Strike StrikeFor(Strike cut, Strike expected, bool directionOnly) {
    if (cut == Strike::None || cut == Strike::Exit) return cut;
    if (!directionOnly && expected != Strike::None && expected != Strike::Exit) return expected;
    return cut;
}

// --- Bamboo by a real cut (docs/WALKUP-INTERACTIONS.md section 10) -------------------------------

// A clean cut: the hand's peak at least `bamboo_speed` m/s (the owner, 2026-12-15: "a speed-based
// threshold"), a path of kCutPath or more, and a cut, not a thrust. `bamboo_cuts` of them complete
// the stand: the minigame's exit is answered, then the stand's own task is asked Complete.
inline constexpr float kBambooSpeed = 2.5f;     // m/s; today's one logged cut: 3.8
inline constexpr float kBambooSpeedLeast = 1.0f;
inline constexpr float kBambooSpeedMost = 8.0f;
inline constexpr int kBambooCuts = 3;           // the game's first round
inline constexpr int kBambooCutsMost = 15;      // its three rounds: 3 + 5 + 7
inline constexpr uint64_t kSheatheGraceMs = 1500;  // the start's camera hand-over is no sheathe
inline constexpr uint64_t kExitWaitMs = 3000;   // the exit unread this long: complete anyway

enum class CutVerdict : uint8_t { None, Clean, TooSlow, TooShort, Thrust };
inline const char* VerdictText(CutVerdict v) {
    switch (v) {
        case CutVerdict::None: return "no cut";
        case CutVerdict::Clean: return "ACCEPTED: a clean cut";
        case CutVerdict::TooSlow: return "not accepted: too slow";
        case CutVerdict::TooShort: return "not accepted: too short (under 20 cm)";
        case CutVerdict::Thrust: return "not accepted: a thrust, not a cut";
    }
    return "?";
}

// The cut that ended now (CutDetector), against `bamboo_speed`.
inline CutVerdict JudgeCut(const CutOut& c, float least) {
    if (c.tooShort) return c.speed >= least ? CutVerdict::TooShort : CutVerdict::None;
    if (c.strike == Strike::None || c.strike == Strike::Exit) return CutVerdict::None;
    if (c.strike == Strike::LB) return CutVerdict::Thrust;
    if (!(c.speed >= least)) return CutVerdict::TooSlow;
    return CutVerdict::Clean;
}

// Sheathing leaves the strike only when it is a sheathe DURING it: the katana seen drawn in the
// hand (with the sword's state known) kSheatheGraceMs or more after the strike began, then seen
// put away. A state not known is nothing (the start's camera hand-over read as "stored" before:
// 11:50:30 log).
class SheatheGate {
public:
    void Begin(uint64_t now) {
        since_ = now;
        drawn_ = false;
    }
    // Each frame of the strike: true once, when it is left by a sheathe.
    bool Update(uint64_t now, bool known, bool inHand, bool putAway) {
        if (!known) return false;
        if (now < since_ + kSheatheGraceMs) return false;
        if (inHand) {
            drawn_ = true;
            return false;
        }
        if (drawn_ && putAway) {
            drawn_ = false;
            return true;
        }
        return false;
    }
    bool Drawn() const { return drawn_; }

private:
    uint64_t since_ = 0;
    bool drawn_ = false;
};

// One stand's run, each frame: the session (the script reads the strikes), a clean cut now, a
// sheathe now. What the caller does this frame.
struct RunStep {
    bool began = false;     // the strike began
    bool exit = false;      // answer BambooStrikeExit now
    bool complete = false;  // ask the stand's task Complete now
    bool ended = false;     // the strike is over (the reads stopped)
    bool done = false;      // the cuts were all made (with `exit`)
    bool left = false;      // left by a sheathe (with `exit`)
};

class BambooRun {
public:
    enum class State : uint8_t { Idle, Playing, Done, Left };

    RunStep Update(uint64_t now, bool session, bool cleanCut, bool sheathed, int need) {
        RunStep r;
        if (need < 1) need = 1;
        if (session && state_ == State::Idle) {
            state_ = State::Playing;
            cuts_ = 0;
            asked_ = false;
            r.began = true;
        }
        if (state_ == State::Playing && session) {
            if (cleanCut && ++cuts_ >= need) {
                state_ = State::Done;
                doneAt_ = now;
                r.exit = r.done = true;
            } else if (!cleanCut && sheathed) {
                state_ = State::Left;
                r.exit = r.left = true;
            }
        }
        if (state_ == State::Done && !asked_ && (!session || now >= doneAt_ + kExitWaitMs)) {
            asked_ = true;
            r.complete = true;
        }
        if (!session && state_ != State::Idle) {
            r.ended = true;
            state_ = State::Idle;
        }
        return r;
    }
    int Cuts() const { return cuts_; }
    State Now() const { return state_; }

private:
    State state_ = State::Idle;
    int cuts_ = 0;
    bool asked_ = false;
    uint64_t doneAt_ = 0;
};

// --- The stand cut in normal play (docs/WALKUP-INTERACTIONS.md section 12) ----------------------

// The stand's prompt, "Cut bamboo" (bout 368, 2026-12-17 08:23:25 to 08:23:30: the CURRENT prompt
// 71 cm from the samurai as the minigame began, its parent's place the BambooGame location's own).
inline constexpr uint64_t kBambooText = 0x559A67D85125C073ull;

// One clean cut (the owner, 2026-12-17: "it was just one cut that required a certain speed to cut
// through with 5 stalks being the fastest ... Should just be one clean cut"): the more stalks, the
// faster the blade must be where it meets them. From 158 real cuts of bouts 357 to 369 (m/s: 5th
// percentile 7.7, 25th 14.7, median 20.5, 75th 26.2, 90th 29.7): one stalk 8, three 16, five 24.
inline constexpr int kStalksMost = 5;
inline constexpr int kStalksUsual = 3;           // when they cannot be counted
inline constexpr float kOneStalk = 8.0f;         // m/s of the blade where it meets the stalk
inline constexpr float kStalkStep = 4.0f;        // m/s for each stalk more
inline constexpr float kBladeSpeedLeast = 2.5f;  // (the swing path's own touch: swing::kTouch)
inline constexpr float kBladeSpeedMost = 40.0f;
inline constexpr float kStalkStepMost = 15.0f;
inline float SpeedFor(int stalks, float one, float step) {
    const int n = stalks < 1 ? 1 : stalks > kStalksMost ? kStalksMost : stalks;
    return one + step * static_cast<float>(n - 1);
}
// How many stalks a blade at `speed` (m/s) goes through: for the player's line after a slow cut.
inline int StalksThrough(float speed, float one, float step) {
    int n = 0;
    while (n < kStalksMost && std::isfinite(speed) && speed >= SpeedFor(n + 1, one, step)) ++n;
    return n;
}
inline constexpr float kAlongStalk = 0.94f;      // within 20 deg of the stalk's own way: not across
inline constexpr uint64_t kSwingBackMs = 300;    // a cut back the other way: a new one
inline constexpr uint64_t kSwingWaitMs = 250;    // no clean contact of a swing this long: a miss
inline constexpr float kStandReach = 200.0f;     // cm, level: the stalk met to the stand's place
inline constexpr float kStandNear = 300.0f;      // cm: its prompt within this: RT is the stand's
inline constexpr float kStandAway = 600.0f;      // cm, level: walked off
inline constexpr float kFaceNear = 200.0f;       // cm, and the rest: standing facing it
inline constexpr float kFaceCos = 0.5f;
inline constexpr float kFaceSlow = 40.0f;        // cm/s
inline constexpr uint64_t kFaceMs = 300;
inline constexpr uint64_t kStandIdleMs = 60000;  // no cut this long: the count is dropped
inline constexpr uint64_t kStandDoneMs = 45000;  // all cut and still offered: try again

enum class BladeVerdict : uint8_t { None, Clean, TooSlow, NotThrough, Thrust, Along };
inline const char* BladeText(BladeVerdict v) {
    switch (v) {
        case BladeVerdict::None: return "nothing";
        case BladeVerdict::Clean: return "a clean cut";
        case BladeVerdict::TooSlow: return "too slow";
        case BladeVerdict::NotThrough: return "a flick or a poke, not a whole swing";
        case BladeVerdict::Thrust: return "a thrust, not a cut";
        case BladeVerdict::Along: return "along the stalk, not across it";
    }
    return "?";
}
// The player's line for a swing that did not count.
inline const char* MissText(BladeVerdict v) {
    switch (v) {
        case BladeVerdict::TooSlow: return "Too slow: cut faster";
        case BladeVerdict::NotThrough: return "Swing right through";
        case BladeVerdict::Thrust: return "Cut, do not thrust";
        case BladeVerdict::Along: return "Cut across the stalks";
        default: return "";
    }
}

// Where a swing's blade met a stalk, from the swing path (world, z up).
struct BladeMeet {
    uint32_t swing = 0;
    bool whole = false;    // a stroke of the swing path (a cut or a thrust), no flick or poke
    bool thrust = false;
    float speed = 0.0f;    // cm/s of the blade there
    float at[3] = {};
    float move[3] = {};    // the blade's way there
    float blade[3] = {};   // hilt to tip
    uintptr_t prop = 0;    // the stalk
};

// The stalks stand upright: a cut goes across them, and so does the blade.
inline BladeVerdict JudgeBlade(const BladeMeet& m, float least) {
    if (!std::isfinite(m.speed)) return BladeVerdict::None;
    if (!m.whole) return BladeVerdict::NotThrough;
    if (m.thrust) return BladeVerdict::Thrust;
    if (!(m.speed >= least * 100.0f)) return BladeVerdict::TooSlow;
    const auto up = [](const float v[3]) {
        const float size = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        return size > 0.001f ? std::fabs(v[2]) / size : 0.0f;
    };
    if (up(m.move) > kAlongStalk || up(m.blade) > kAlongStalk) return BladeVerdict::Along;
    return BladeVerdict::Clean;
}

struct BladeCut {
    BladeVerdict verdict = BladeVerdict::None;
    BladeMeet meet;
};

// One verdict a swing, however many stalks it goes through and however often it is told: clean at
// its first clean contact; else, kSwingWaitMs after its last contact or at the next swing, why not
// (its fastest contact's). Meet is the swing path's thread, Take the game's: the caller locks.
class SwingCuts {
public:
    void Meet(const BladeMeet& m, float least, uint64_t now) {
        const BladeVerdict v = JudgeBlade(m, least);
        if (v == BladeVerdict::None) return;
        if (!open_ || m.swing != swing_) {
            Close();
            if (told_ && m.swing == swing_) {  // this swing has its verdict, but:
                // a miss may still become a clean cut, and a blade swung back the other way
                // without resting (the swing path's number goes on) is a new one.
                if (v != BladeVerdict::Clean) return;
                if (toldClean_ && !(now >= cleanAt_ + kSwingBackMs && Back(m))) return;
            }
            open_ = true;
            told_ = false;
            swing_ = m.swing;
            best_ = BladeCut{v, m};
        } else if (m.speed > best_.meet.speed) {
            best_ = BladeCut{v, m};
        }
        last_ = now;
        if (v == BladeVerdict::Clean) {
            best_ = BladeCut{v, m};
            cleanAt_ = now;
            for (int k = 0; k < 3; ++k) cleanWay_[k] = m.move[k];
            Close();
        }
    }
    bool Take(uint64_t now, BladeCut* out) {
        if (open_ && now >= last_ + kSwingWaitMs) Close();
        if (count_ == 0) return false;
        *out = ready_[0];
        --count_;
        for (int i = 0; i < count_; ++i) ready_[i] = ready_[i + 1];
        return true;
    }

private:
    static constexpr int kReady = 4;
    bool Back(const BladeMeet& m) const {
        return m.move[0] * cleanWay_[0] + m.move[1] * cleanWay_[1] + m.move[2] * cleanWay_[2] < 0.0f;
    }
    void Close() {
        if (!open_) return;
        open_ = false;
        told_ = true;
        toldClean_ = best_.verdict == BladeVerdict::Clean;
        if (count_ < kReady) ready_[count_++] = best_;
    }
    bool open_ = false;
    bool told_ = false;
    bool toldClean_ = false;
    uint64_t cleanAt_ = 0;
    float cleanWay_[3] = {};
    uint32_t swing_ = 0;
    uint64_t last_ = 0;
    BladeCut best_;
    BladeCut ready_[kReady];
    int count_ = 0;
};

// The count at one stand, in normal play: nothing is taken from the player while it runs, so
// nothing can be stuck. It begins with the trigger at the prompt, standing facing it for kFaceMs,
// or simply the first clean cut; it ends when the cuts are made, the blade is sheathed, B, walking
// off, or kStandIdleMs without a cut. Standing there does not begin it again after a sheathe, B or
// the idle time (the trigger and a cut do); walking off arms that again.
enum class StandEnd : uint8_t { None, Sheathed, Button, Away, Idle, Gone };
inline const char* StandEndText(StandEnd e) {
    switch (e) {
        case StandEnd::None: return "not ended";
        case StandEnd::Sheathed: return "the blade was sheathed";
        case StandEnd::Button: return "B";
        case StandEnd::Away: return "walked off";
        case StandEnd::Idle: return "no cut for 60 s";
        case StandEnd::Gone: return "the stand is no longer offered";
    }
    return "?";
}
struct StandIn {
    bool offered = false;   // the stand's task Available or Active
    bool trigger = false;   // the right trigger pressed at its prompt
    bool facing = false;    // standing at it, facing it
    bool away = false;      // kStandAway from it (or no stand near)
    bool sheathed = false;  // the blade put away now
    bool button = false;    // B pressed now
    bool cut = false;       // a clean cut now
    int need = kBambooCuts;
};
struct StandOut {
    bool began = false;
    bool counted = false;
    bool done = false;      // the last cut: ask the stand's task Complete
    bool again = false;     // all cut, not complete after kStandDoneMs: it may be cut again
    StandEnd ended = StandEnd::None;
};
class StandRun {
public:
    enum class State : uint8_t { Idle, Open, Done };
    StandOut Update(uint64_t now, const StandIn& in) {
        StandOut r;
        const int need = in.need < 1 ? 1 : in.need;
        if (in.away) armed_ = true;
        if (!in.facing) facingSince_ = 0;
        else if (facingSince_ == 0) facingSince_ = now ? now : 1;
        if (state_ == State::Done) {
            if (in.away) {
                state_ = State::Idle;
            } else if (in.offered && now >= last_ + kStandDoneMs) {
                state_ = State::Idle;
                armed_ = true;
                r.again = true;
            }
            return r;
        }
        if (state_ == State::Idle) {
            if (!in.offered || in.away) return r;
            const bool faced = armed_ && facingSince_ != 0 && now >= facingSince_ + kFaceMs;
            if (!in.trigger && !in.cut && !faced) return r;
            state_ = State::Open;
            cuts_ = 0;
            last_ = now;
            r.began = true;
        }
        if (in.cut) {
            ++cuts_;
            last_ = now;
            r.counted = true;
            if (cuts_ >= need) {
                state_ = State::Done;
                r.done = true;
            }
            return r;
        }
        if (!in.offered) r.ended = StandEnd::Gone;
        else if (in.away) r.ended = StandEnd::Away;
        else if (in.sheathed) r.ended = StandEnd::Sheathed;
        else if (in.button) r.ended = StandEnd::Button;
        else if (now >= last_ + kStandIdleMs) r.ended = StandEnd::Idle;
        if (r.ended != StandEnd::None) {
            state_ = State::Idle;
            armed_ = r.ended == StandEnd::Away;
        }
        return r;
    }
    // The completion was not possible: the stand may be cut again at once.
    void Failed() {
        if (state_ == State::Done) {
            state_ = State::Idle;
            armed_ = true;
        }
    }
    State Now() const { return state_; }
    int Cuts() const { return cuts_; }

private:
    State state_ = State::Idle;
    bool armed_ = true;
    int cuts_ = 0;
    uint64_t last_ = 0;
    uint64_t facingSince_ = 0;
};

// The game's own minigame running although it is never asked for (a press that reached the game
// before its prompt was seen): its exit answered at once, and again every kLeaveAgainMs while the
// script still reads its strikes; from the third time with the pad's RT as well.
inline constexpr uint64_t kLeaveAfterMs = 200;
inline constexpr uint64_t kLeaveAgainMs = 800;
class GameLeaver {
public:
    // 0 nothing now; else the try's number: answer the exit now.
    int Update(uint64_t now, bool session) {
        if (!session) {
            on_ = false;
            tries_ = 0;
            return 0;
        }
        if (!on_) {
            on_ = true;
            next_ = now + kLeaveAfterMs;
        }
        if (now < next_) return 0;
        next_ = now + kLeaveAgainMs;
        return ++tries_;
    }
    bool On() const { return on_; }
    int Tries() const { return tries_; }

private:
    bool on_ = false;
    int tries_ = 0;
    uint64_t next_ = 0;
};

// --- The text-id table (section 7 step 1) --------------------------------------------------------

enum class Act : uint8_t { None, Take, Start, Talk };
inline const char* ActName(Act a) {
    switch (a) {
        case Act::None: return "as before";
        case Act::Take: return "walk over = take";
        case Act::Start: return "walk up = start";
        case Act::Talk: return "talk (the trigger only)";
    }
    return "?";
}

// The hand gestures that may start a row's prompt (HandInteract.h), as bits.
inline constexpr uint8_t kPray = 1, kTouch = 2, kGrab = 4, kWater = 8, kPush = 16;
inline constexpr uint8_t kAllGestures = kPray | kTouch | kGrab | kWater | kPush;

struct Row {
    const char* key;   // in walkup.txt `text <key> <hex>`
    const char* name;  // in the log
    Act act;
    uint8_t gestures;
    uint64_t text;     // the known id; 0 = not known yet (the walk-past bout fills it)
};

// The prompts' text ids seen in the logs of 2026-12-14/15 (29 lines): 988D64CD572740B8 (15),
// DD753B1A68B7EB62 (4), 1712299B53680FFA (4), D4661A4955782847 (3), 7C5298E987FDEBEB (2),
// 5F40513EECEED428 (1); and 2026-12-16 (`walkup: prompt seen`): 988D64CD572740B8 (17),
// 1712299B53680FFA (5), BA786A1BEF97A24A (4, a cluster of four), 7C5298E987FDEBEB (3),
// 5F40513EECEED428 (3), 11B9A577026F1446 (3), E734E0AA6A4AD40A (2). Each goes into its row once
// a bout names it.
//
// Named: 988D64CD572740B8 is the game's "Collect" prompt (kCollectText). The owner stood at one,
// a reward that read "Collect", 14:34:50 to 14:36:06 on 2026-12-16 (tsushimavr.1.log: `walkup:
// prompt seen: interact 53986291C00 text 988D64CD572740B8 ... CURRENT, 108 cm from Jin`, walking
// 0 to 5 cm/s), the right trigger's Y took it at 14:36:08.611 (`approach -> ready -> begin`,
// `begin -> complete` 4.6 s later); the same id on many other objects all over the map.
inline constexpr uint64_t kCollectText = 0x988D64CD572740B8ull;

inline constexpr Row kRows[] = {
    {"bamboo", "bamboo stand", Act::Start, 0, kBambooText},
    {"shrine", "shrine altar", Act::Start, kPray | kGrab, 0},
    {"inari", "Inari shrine", Act::Start, kPray | kTouch, 0},
    {"fox", "the fox (pet)", Act::Start, kTouch, 0},
    {"onsen", "hot spring", Act::Start, kWater, 0},
    {"haiku", "haiku spot", Act::Start, 0, 0},
    {"pillar", "pillar of honour", Act::Start, kGrab | kTouch, 0},
    {"lighthouse", "lighthouse", Act::Start, kGrab, 0},
    {"collect", "Collect (a reward, supplies, flowers, resources)", Act::Take, kGrab, kCollectText},
    {"chest", "chest", Act::Take, kGrab, 0},
    {"body", "body", Act::Take, kGrab, 0},
    {"supplies", "supplies", Act::Take, kGrab, 0},
    {"record", "record", Act::Take, kGrab, 0},
    {"artifact", "artifact", Act::Take, kGrab, 0},
    {"banner", "sashimono banner", Act::Take, kGrab, 0},
    {"cricket", "singing cricket", Act::Take, kGrab, 0},
    {"door", "door", Act::None, kPush, 0},
    {"talk", "talk", Act::Talk, 0, 0},
    {"vendor", "vendor", Act::Talk, 0, 0},
};
inline constexpr int kRowCount = static_cast<int>(sizeof(kRows) / sizeof(kRows[0]));
inline constexpr int kMostIds = 48;

inline int RowByKey(const std::string& key) {
    for (int i = 0; i < kRowCount; ++i) {
        if (key == kRows[i].key) return i;
    }
    return -1;
}

// --- walkup.txt --------------------------------------------------------------------------------

struct Config {
    bool on = true;
    bool probe = true;
    bool bamboo = true;
    bool game = false;           // `bamboo game` (dev): the game's own minigame
    float one = kOneStalk;       // `bamboo_one <m/s>`
    float step = kStalkStep;     // `bamboo_step <m/s>`
    bool directionOnly = false;  // `bamboo direction`
    bool repeat = false;         // `bamboo repeat` (dev)
    bool pad = false;            // `pad`
    float cut = kCutStart;
    float bambooSpeed = kBambooSpeed;  // `bamboo_speed <m/s>`
    int bambooCuts = kBambooCuts;      // `bamboo_cuts <n>`
    bool strikes = false;        // `bamboo strikes` (dev): each cut answers a strike, as before
    bool complete = true;        // `bamboo nocomplete` clears it
    bamboocut::Fall fall;        // `bamboo nofall`, and the fall's numbers (BambooCut.h)
    bool table = true;           // `notable` clears it
    bool activities = true;      // `noactivities` clears it
    bool collect = true;         // `nocollect` clears it: Collect and loot on the trigger only
    int ids = 0;
    int idRow[kMostIds] = {};
    uint64_t id[kMostIds] = {};

    bool operator==(const Config& o) const {
        if (on != o.on || probe != o.probe || bamboo != o.bamboo || game != o.game || one != o.one || step != o.step || directionOnly != o.directionOnly ||
            repeat != o.repeat || pad != o.pad || cut != o.cut || bambooSpeed != o.bambooSpeed ||
            bambooCuts != o.bambooCuts || strikes != o.strikes || complete != o.complete ||
            fall != o.fall || table != o.table || activities != o.activities || collect != o.collect ||
            ids != o.ids) {
            return false;
        }
        for (int i = 0; i < ids; ++i) {
            if (idRow[i] != o.idRow[i] || id[i] != o.id[i]) return false;
        }
        return true;
    }
    bool operator!=(const Config& o) const { return !(*this == o); }
};

inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// walkup.txt's text (`exists` false: the defaults). Unknown words are skipped.
inline Config Parse(bool exists, const std::string& text) {
    Config c;
    if (!exists) return c;
    std::string clean = text;
    for (char& ch : clean) {
        if (ch == ',' || ch == '=' || ch == '\t' || ch == '\r' || ch == '\n') ch = ' ';
    }
    std::istringstream in(clean);
    std::string word;
    while (in >> word) {
        const std::string w = Lower(word);
        if (w == "off") c.on = false;
        else if (w == "on") c.on = true;
        else if (w == "probe") c.probe = true;
        else if (w == "noprobe") c.probe = false;
        else if (w == "nobamboo") c.bamboo = false;
        else if (w == "bamboo") {
            const std::streampos at = in.tellg();
            std::string v;
            if (in >> v) {
                v = Lower(v);
                if (v == "game") c.game = true;
                else if (v == "direction") c.directionOnly = true;
                else if (v == "repeat") c.repeat = true;
                else if (v == "strikes") c.strikes = true;
                else if (v == "nocomplete") c.complete = false;
                else if (v == "nofall") c.fall.on = false;
                else if (v == "expected") c.directionOnly = false;
                else {
                    in.clear();
                    in.seekg(at);
                }
            }
        } else if (w == "pad") c.pad = true;
        else if (w == "notable") c.table = false;
        else if (w == "noactivities") c.activities = false;
        else if (w == "nocollect") c.collect = false;
        else if (w == "collect") c.collect = true;
        else if (w == "cut") {
            const std::streampos at = in.tellg();
            std::string v;
            char* end = nullptr;
            if (in >> v) {
                const float f = std::strtof(v.c_str(), &end);
                if (end != v.c_str() && *end == '\0') {
                    if (std::isfinite(f) && f >= 0.8f && f <= 6.0f) c.cut = f;
                } else {
                    in.clear();
                    in.seekg(at);
                }
            }
        } else if (const bamboocut::FallWord* fall = bamboocut::FindFallWord(w)) {
            const std::streampos at = in.tellg();
            std::string v;
            char* end = nullptr;
            if (in >> v) {
                const float f = std::strtof(v.c_str(), &end);
                if (end != v.c_str() && *end == '\0') {
                    bamboocut::SetFallWord(&c.fall, *fall, f);
                } else {
                    in.clear();
                    in.seekg(at);
                }
            }
        } else if (w == "bamboo_speed" || w == "bamboo_cuts" || w == "bamboo_one" || w == "bamboo_step") {
            const std::streampos at = in.tellg();
            std::string v;
            char* end = nullptr;
            if (in >> v) {
                const float f = std::strtof(v.c_str(), &end);
                if (end != v.c_str() && *end == '\0') {
                    if (w == "bamboo_one") {
                        if (std::isfinite(f) && f >= kBladeSpeedLeast && f <= kBladeSpeedMost) c.one = f;
                    } else if (w == "bamboo_step") {
                        if (std::isfinite(f) && f >= 0.0f && f <= kStalkStepMost) c.step = f;
                    } else if (w == "bamboo_speed") {
                        if (std::isfinite(f) && f >= kBambooSpeedLeast && f <= kBambooSpeedMost) {
                            c.bambooSpeed = f;
                        }
                    } else if (f >= 1.0f && f <= static_cast<float>(kBambooCutsMost) &&
                               f == std::floor(f)) {
                        c.bambooCuts = static_cast<int>(f);
                    }
                } else {
                    in.clear();
                    in.seekg(at);
                }
            }
        } else if (w == "text") {
            std::string key, hex;
            if (!(in >> key >> hex)) break;
            const int row = RowByKey(Lower(key));
            char* end = nullptr;
            const unsigned long long id = std::strtoull(hex.c_str(), &end, 16);
            if (row >= 0 && end != hex.c_str() && *end == '\0' && hex[0] != '-' && id != 0 &&
                c.ids < kMostIds) {
                c.idRow[c.ids] = row;
                c.id[c.ids] = id;
                ++c.ids;
            }
        }
    }
    return c;
}

// The row a prompt's text id is (the file's ids first, then the table's own), -1 none.
inline int RowOf(const Config& c, uint64_t text) {
    if (!c.on || !c.table || text == 0) return -1;
    for (int i = 0; i < c.ids; ++i) {
        if (c.id[i] == text) return c.idRow[i];
    }
    for (int i = 0; i < kRowCount; ++i) {
        if (kRows[i].text != 0 && kRows[i].text == text) return i;
    }
    return -1;
}

// The stand is cut in normal play: its prompt is the mod's, never the game's minigame.
inline bool OwnStand(const Config& c) { return c.on && c.bamboo && !c.game; }
// A prompt with this text id is such a stand's.
inline bool OwnStandPrompt(const Config& c, uint64_t text) {
    const int row = OwnStand(c) ? RowOf(c, text) : -1;
    return (row >= 0 && std::strcmp(kRows[row].key, "bamboo") == 0) ||
           (OwnStand(c) && text == kBambooText);  // with `notable` too
}

// Which gestures may start a prompt with this text id: its row's, or all of them for a prompt no
// row names (the game's CURRENT prompt is what it offers either way).
inline uint8_t GesturesFor(const Config& c, uint64_t text) {
    const int row = RowOf(c, text);
    return row >= 0 ? kRows[row].gestures : kAllGestures;
}

inline void Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        std::snprintf(out, size, "OFF (walkup.txt off): no cuts, no table, no probe");
        return;
    }
    int known = 0;
    for (const Row& r : kRows) known += r.text != 0 ? 1 : 0;
    std::snprintf(out, size,
                  "ON: bamboo by real cuts %s, %s (ONE clean cut: the blade at %.1f m/s for one stalk, %.1f more for each, %.1f for five; "
                  "in the game's minigame %d cut(s) from %.1f m/s of the hand%s; "
                  "%s; %s, a cut from %.1f m/s)%s; text-id table %s (%d "
                  "row(s) known, %d id(s) from the file), activities by walking up %s, Collect "
                  "prompts and loot by walking up %s; probe %s",
                  c.bamboo ? "yes" : "no",
                  c.game ? "GAME (dev): in the game's own minigame" : "in normal play, the game's minigame never started",
                  c.one, c.step, SpeedFor(kStalksMost, c.one, c.step), c.bambooCuts, c.bambooSpeed,
                  c.complete ? ", then its task asked Complete" : ", its task NOT asked (`bamboo nocomplete`)",
                  !c.strikes ? "no strike answered"
                  : c.directionOnly ? "STRIKES (dev): always the cut's direction"
                                    : "STRIKES (dev): the strike the game reads alone, else the direction",
                  c.pad ? "pad buttons (`pad`)" : "the game's own reads answered", c.cut,
                  c.repeat ? "; BAMBOO REPEAT (dev): completed stands offered again" : "",
                  c.table ? "used" : "not used (`notable`)", known, c.ids,
                  c.activities ? "yes" : "no (`noactivities`)",
                  c.collect ? "yes" : "no (`nocollect`)", c.probe ? "yes" : "no");
}

// --- Someone to talk to (docs/DIALOGUE.md; docs/WALKUP-INTERACTIONS.md section 14) -----------------
//
// The people of a freed village (dialogue.txt, DialogueGame.cpp) have no prompt of the game's: who can be
// spoken to comes from their place, the player's and where the player looks (DialoguePlay.h). This is the
// hand's side of it, each frame: the prompt shown, and the right trigger, which starts the talk as it does
// every other prompt here. The game's own talk and vendor prompts (the rows above, ids not known yet) are
// still the game's: `theirs`, when their trigger is not ours to take.

// The trigger is ours from the least squeeze (the game reads an analogue trigger, and its own `Use` is on
// it) until it is let go, also when the talk or the prompt is gone meanwhile; past kTalkPress it asks.
inline constexpr float kTalkRest = 0.1f;
inline constexpr float kTalkPress = 0.6f;

struct TalkIn {
    uint64_t who = 0;      // who can be spoken to from here (any number of theirs), 0 nobody
    bool blocked = false;  // a menu, no play
    bool theirs = false;   // the trigger has something nearer to do: loot, a door, the horse
    bool blade = false;    // a blade in the hand: it is put away first
    bool busy = false;     // the bow, a gadget, a fist, riding
    bool fight = false;
    float trigger = 0.0f;  // the player's own right trigger
};
struct TalkOut {
    bool show = false;     // the prompt
    bool sheathe = false;  // ... which says to put the blade away
    bool came = false;     // someone new is in reach
    bool take = false;     // the trigger is kept from the game and from the other interactions
    bool begin = false;    // the talk is asked for, now
};
class TalkGate {
public:
    TalkOut Update(const TalkIn& in) {
        TalkOut out;
        const bool here = in.who != 0 && !in.blocked && !in.theirs && !in.busy && !in.fight;
        out.show = here;
        out.sheathe = here && in.blade;
        out.came = here && in.who != who_;
        who_ = here ? in.who : 0;
        if (!(in.trigger > kTalkRest)) {
            armed_ = true;
            keep_ = asked_ = false;
        } else {
            // Squeezed from rest, with someone here: ours. A trigger that came here held is not.
            if (armed_ && here && !in.blade) keep_ = true;
            armed_ = false;
        }
        if (keep_ && here && !in.blade && !asked_ && in.trigger >= kTalkPress) {
            asked_ = true;
            out.begin = true;
        }
        out.take = keep_;
        return out;
    }
    bool keeping() const { return keep_; }

private:
    uint64_t who_ = 0;
    bool armed_ = false;  // at rest since the last squeeze
    bool keep_ = false;
    bool asked_ = false;  // once a squeeze
};

// --- bamboo repeat (dev) ----------------------------------------------------------------------------

inline constexpr int32_t kBambooKind = 13;       // HERODESTK BambooGame (Fortress.h KindName)
inline constexpr int32_t kRawComplete = 4;       // occupation::kComplete
inline constexpr float kRepeatNear = 1500.0f;    // cm, level, Jin to the stand
inline constexpr float kRepeatAway = 3000.0f;    // cm: re-armed when he is this far again
inline constexpr uint64_t kRepeatGuardMs = 10000;  // the reward held this long after Complete

struct Stand {
    int32_t kind = -1;
    bool placed = false;
    float pos[3] = {};
    int32_t state[3] = {-1, -1, -1};  // its task slots' raw states
};

struct Pick {
    int index = -1;  // the stand
    int slot = -1;   // its Complete task slot
    float distance = -1.0f;
};

// The nearest bamboo stand within kRepeatNear of `jin` with a Complete task.
inline Pick PickRepeat(const Stand* stands, int n, const float jin[3]) {
    Pick p;
    for (int i = 0; i < n; ++i) {
        const Stand& s = stands[i];
        if (s.kind != kBambooKind || !s.placed) continue;
        const float d = std::hypot(s.pos[0] - jin[0], s.pos[1] - jin[1]);
        if (!(d <= kRepeatNear)) continue;
        for (int k = 0; k < 3; ++k) {
            if (s.state[k] != kRawComplete) continue;
            if (p.index < 0 || d < p.distance) {
                p.index = i;
                p.slot = k;
                p.distance = d;
            }
            break;
        }
    }
    return p;
}

// The stand to complete: the nearest bamboo stand within kRepeatNear of `jin` with a task
// Available or Active (raw 2 or 3); its first such slot.
inline Pick PickComplete(const Stand* stands, int n, const float jin[3]) {
    Pick p;
    for (int i = 0; i < n; ++i) {
        const Stand& s = stands[i];
        if (s.kind != kBambooKind || !s.placed) continue;
        const float d = std::hypot(s.pos[0] - jin[0], s.pos[1] - jin[1]);
        if (!(d <= kRepeatNear)) continue;
        for (int k = 0; k < 3; ++k) {
            if (s.state[k] != 2 && s.state[k] != 3) continue;
            if (p.index < 0 || d < p.distance) {
                p.index = i;
                p.slot = k;
                p.distance = d;
            }
            break;
        }
    }
    return p;
}

// One repeat per approach: after a request, nothing until Jin is kRepeatAway from that stand
// (or the stand reads Complete again and he walks off and back).
class RepeatGate {
public:
    bool Allows(const float standPos[3], const float jin[3]) const {
        if (!armedOnce_) return true;
        const float d = std::hypot(standPos[0] - last_[0], standPos[1] - last_[1]);
        if (d > 100.0f) return true;  // another stand
        return away_;
    }
    void Asked(const float standPos[3]) {
        armedOnce_ = true;
        away_ = false;
        for (int k = 0; k < 3; ++k) last_[k] = standPos[k];
    }
    void Watch(const float jin[3]) {
        if (armedOnce_ && std::hypot(jin[0] - last_[0], jin[1] - last_[1]) >= kRepeatAway) {
            away_ = true;
        }
    }

private:
    bool armedOnce_ = false;
    bool away_ = true;
    float last_[3] = {};
};

// The reward guard: the stat after a repeat may not be above what it was before.
inline bool GuardWrites(float before, float now) {
    return std::isfinite(before) && std::isfinite(now) && now > before + 0.001f;
}

}  // namespace tsv::walkup
