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
//
// walkup.txt (any order, case does not matter; with no file: the defaults below):
//   off                 nothing of this file runs
//   probe | noprobe     the btnk probe and the prompts' text-id and class lines (probe default)
//   nobamboo            the cuts do not drive the bamboo strike
//   bamboo direction    always the cut's direction (never the strike the game reads alone)
//   bamboo repeat       DEV: a completed bamboo stand is offered again (see 4 above)
//   bamboo strikes      DEV: each cut also answers a strike (the old button way)
//   bamboo nocomplete   the cuts do not ask the stand's task Complete
//   bamboo_speed <m/s>  a clean cut's least hand speed, 1 to 8 (2.5)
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
    {"bamboo", "bamboo stand", Act::Start, 0, 0},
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
    bool directionOnly = false;  // `bamboo direction`
    bool repeat = false;         // `bamboo repeat` (dev)
    bool pad = false;            // `pad`
    float cut = kCutStart;
    float bambooSpeed = kBambooSpeed;  // `bamboo_speed <m/s>`
    int bambooCuts = kBambooCuts;      // `bamboo_cuts <n>`
    bool strikes = false;        // `bamboo strikes` (dev): each cut answers a strike, as before
    bool complete = true;        // `bamboo nocomplete` clears it
    bool table = true;           // `notable` clears it
    bool activities = true;      // `noactivities` clears it
    bool collect = true;         // `nocollect` clears it: Collect and loot on the trigger only
    int ids = 0;
    int idRow[kMostIds] = {};
    uint64_t id[kMostIds] = {};

    bool operator==(const Config& o) const {
        if (on != o.on || probe != o.probe || bamboo != o.bamboo || directionOnly != o.directionOnly ||
            repeat != o.repeat || pad != o.pad || cut != o.cut || bambooSpeed != o.bambooSpeed ||
            bambooCuts != o.bambooCuts || strikes != o.strikes || complete != o.complete ||
            table != o.table || activities != o.activities || collect != o.collect ||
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
                if (v == "direction") c.directionOnly = true;
                else if (v == "repeat") c.repeat = true;
                else if (v == "strikes") c.strikes = true;
                else if (v == "nocomplete") c.complete = false;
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
        } else if (w == "bamboo_speed" || w == "bamboo_cuts") {
            const std::streampos at = in.tellg();
            std::string v;
            char* end = nullptr;
            if (in >> v) {
                const float f = std::strtof(v.c_str(), &end);
                if (end != v.c_str() && *end == '\0') {
                    if (w == "bamboo_speed") {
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
                  "ON: bamboo by real cuts %s (a clean cut from %.1f m/s, %d complete the stand%s; "
                  "%s; %s, a cut from %.1f m/s)%s; text-id table %s (%d "
                  "row(s) known, %d id(s) from the file), activities by walking up %s, Collect "
                  "prompts and loot by walking up %s; probe %s",
                  c.bamboo ? "yes" : "no", c.bambooSpeed, c.bambooCuts,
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
