#pragma once

// Mushin's native locomotion (mushin.txt "locomotion native"; docs/MUSHIN.md "Native locomotion",
// build/housekeeping/captures/MUSHIN-LOCOMOTION-RESEARCH-2026-12-08.md). The owner, 2026-12-08
// (bout 231): "Mushin still needs to be less sticky. Currently it's way too sticky ... research
// the locomotion system, figure out how we can manipulate it for that skill, and then reset it
// back when we're done."
//
// No game or Windows code here: the sites, the decisions, the state machine and the snapshot are
// tested on their own (mushin_loco_selftest); MushinLocoGame.cpp puts them in the game.
//
// What the game does [static, build v1053.9.1110.1020; the research file has every address].
// Jin's walking and running is two skills of his skill manager ([Jin+0x9C0]): the walk/run skill
// (CIntegratedMoveSkill, class 0x21F) and the hero skill (CHeroSkill, 0x21E, the controller
// modes). Each image the manager's think walk (+0x88BB90, through its second vtable at +0x28;
// the owner at [this+0x20]) runs every skill's think (vt+0x50), and the commit's move walk
// (+0x88C8F0 from +0x6A311A, rcx the manager, the owner at +0x48) every skill's move (vt+0x80),
// which fills a move request and calls the move solve (+0x6A1720). Jin's per-character time
// dilation (+0x9A9080) speeds only his animation (its root motion) and three velocity paths: the
// skills and the solve read the game channel's dt (+0x149EDF8 = the real dt x the scale
// +0x149EE00) straight from the clock. So in Mushin's focus his legs ran at real speed while the
// walk skill steered, accelerated, turned and judged its path ten times slower: sticky.
//
// The fix: one clock for Jin's whole locomotion. While his own skill manager runs (the two walks,
// inline-hooked: a thread-local scope, so other people's skills and other threads never see it),
// every game-dt read the walk/run skill makes is multiplied by his clock (1/scale: his real time),
// as the move solve's already is (MoveSolve.h). Nothing of the game's is written: the dt is scaled
// in a register as it is loaded, and only inside the scope, only in the focus. On top of that the
// mod's own layers are off in native (the grip, the extra turn, the stop brake, the top speed and
// the momentum), and the combat pace acts in the focus as outside it, so the focus moves him
// exactly as a normal-speed Jin moves.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace tsv::mushinloco {

// --- mushin.txt ------------------------------------------------------------------------------------

enum class Mode : uint8_t {
    Layered,  // the old path (the solve on his clock plus the grip, turn, stop, top, momentum)
    Native,   // his whole locomotion on his clock, no layers on top
};

inline constexpr Mode kModeDefault = Mode::Layered;

// "locomotion native" or "locomotion layered" (the words after "locomotion"); false if not one.
inline bool ParseMode(const std::string& word, Mode* out) {
    if (word == "native") {
        *out = Mode::Native;
        return true;
    }
    if (word == "layered" || word == "old") {
        *out = Mode::Layered;
        return true;
    }
    return false;
}

inline const char* ModeName(Mode m) { return m == Mode::Native ? "native" : "layered"; }

// --- The places [static, build v1053.9.1110.1020] ---------------------------------------------------

inline constexpr uintptr_t kGameDt = 0x149EDF8;     // the game channel's dt
inline constexpr uintptr_t kRealDt = 0x149EE18;     // the real channel's dt
inline constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin
inline constexpr uintptr_t kSkillManager = 0x9C0;   // Jin's skill manager
inline constexpr uintptr_t kWalkSkillVtable = 0x129AA60;  // CIntegratedMoveSkill (0x21F)
inline constexpr uintptr_t kHeroSkillVtable = 0x12151D0;  // CHeroSkill (0x21E)
inline constexpr uintptr_t kSkillNext = 0x50;        // the move list: [manager+0x50], next +0x50

// The skill manager's two walks: think (+0x88BB90, `this` the manager's second base at +0x28,
// the owner at [this+0x20]) and move (+0x88C8F0, `this` the manager, the owner at +0x48).
struct Walk {
    uintptr_t at;
    uint8_t bytes[16];
    uintptr_t ownerOffset;  // the owner entity, from `this`
    const char* what;
};

inline constexpr Walk kThinkWalk = {
    0x88BB90,
    {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x41, 0x20, 0x48, 0x85, 0xC0, 0x74, 0x0D, 0x80, 0xB8,
     0xB2},
    0x20, "the skills' think walk (+0x88BB90)"};
inline constexpr Walk kMoveWalk = {
    0x88C8F0,
    {0x40, 0x53, 0x48, 0x83, 0xEC, 0x40, 0x48, 0x8B, 0x05, 0xF3, 0xC3, 0xC4, 0x02, 0x48, 0x8D,
     0x1D},
    0x48, "the skills' move walk (+0x88C8F0)"};

// The register a site's dt is loaded into.
enum class Reg : uint8_t { Xmm0, Xmm1, Xmm2, Xmm3, Xmm4, Xmm7, Xmm10 };

inline int RegIndex(Reg r) {
    switch (r) {
        case Reg::Xmm0: return 0;
        case Reg::Xmm1: return 1;
        case Reg::Xmm2: return 2;
        case Reg::Xmm3: return 3;
        case Reg::Xmm4: return 4;
        case Reg::Xmm7: return 7;
        case Reg::Xmm10: return 10;
    }
    return -1;
}

// What a site is part of (the per-second log's columns).
enum class Part : uint8_t { Steer, Clip, Input, Helper };
inline constexpr int kPartCount = 4;

inline const char* PartName(Part p) {
    switch (p) {
        case Part::Steer: return "steer";
        case Part::Clip: return "clip";
        case Part::Input: return "input";
        case Part::Helper: return "helpers";
    }
    return "?";
}

// One game-dt load of the walk/run skill's (`movss xmmN, [rip+game dt]`, 8 or 9 bytes at
// `check`), hooked on the next instruction (`hook`), where the register holds the dt just
// loaded. The 16 bytes at `check` are compared first; no branch lands inside the bytes the hook
// takes (checked on the whole listing). The turn sites of sub-mode 1 and 7 (+0xC152DF,
// +0xC155C3/+0xC154CF, +0xC15756) are the move solve's (MoveSolve.h) and follow the same scope in
// native. Not hooked: +0xB46694 (its next instruction is a call) and +0xC154CF's own next (a jmp;
// its join +0xC155D6 is the solve module's).
struct Site {
    uintptr_t check;
    uint8_t bytes[16];
    uintptr_t hook;
    Reg reg;
    Part part;
    const char* what;
};

inline constexpr Site kSites[] = {
    // +0xC15410 (the final steer), sub-mode 6, the velocity-steered move: the velocity +0xE0
    // stepped toward the wanted by the acceleration ([data+0x18]) x dt, the yaw step +0x100 by the
    // turn rate x dt. xmm1 is copied to xmm9 right after.
    {0xC1586A,
     {0xF3, 0x0F, 0x10, 0x0D, 0x86, 0x95, 0x88, 0x00, 0x33, 0xFF, 0x8B, 0x8B, 0x68, 0x01, 0x00, 0x00},
     0xC15872, Reg::Xmm1, Part::Steer, "the steer, sub-mode 6 (+0xC1586A)"},
    // Sub-mode 6: "does he arrive within this update" (a time against dt).
    {0xC15999,
     {0xF3, 0x0F, 0x10, 0x0D, 0x57, 0x94, 0x88, 0x00, 0x48, 0x8D, 0x4D, 0xE0, 0x0F, 0x2F, 0xC1, 0x48},
     0xC159A1, Reg::Xmm1, Part::Steer, "the steer's arrival, sub-mode 6 (+0xC15999)"},
    // Sub-mode 6: the velocity's step toward the target (accel x dt).
    {0xC15A3F,
     {0xF3, 0x0F, 0x10, 0x0D, 0xB1, 0x93, 0x88, 0x00, 0x0F, 0xC6, 0xD2, 0x00, 0xF3, 0x0F, 0x10, 0x58},
     0xC15A47, Reg::Xmm1, Part::Steer, "the steer's velocity step, sub-mode 6 (+0xC15A3F)"},
    // +0xC12D50, from the clip state machine (+0xC15D90): the acceleration x dt of a clip's move.
    {0xC12E0B,
     {0xF3, 0x0F, 0x10, 0x3D, 0xE5, 0xBF, 0x88, 0x00, 0xF3, 0x44, 0x0F, 0x10, 0x40, 0x18, 0xF3, 0x0F},
     0xC12E13, Reg::Xmm7, Part::Clip, "the clip machine's step (+0xC12E0B)"},
    // The walk input +0xC17540 dispatches to three paths; +0xC17EC0 is the player's (the stick,
    // its wanted speed and yaw, the path ahead swept for walls and edges).
    {0xC17FCA,
     {0xF3, 0x0F, 0x10, 0x3D, 0x26, 0x6E, 0x88, 0x00, 0x0F, 0x59, 0xD2, 0xF2, 0x0F, 0x7C, 0xD2, 0x0F},
     0xC17FD2, Reg::Xmm7, Part::Input, "the input, its edge states 7 and 8 (+0xC17FCA)"},
    {0xC18A5E,
     {0xF3, 0x0F, 0x10, 0x25, 0x92, 0x63, 0x88, 0x00, 0x41, 0x0F, 0xB6, 0xDD, 0x0F, 0x28, 0xB5, 0xC0},
     0xC18A66, Reg::Xmm4, Part::Input, "the input, the path ahead (+0xC18A5E)"},
    // +0xC192A0: the input while the skill's timer +0x154 is set.
    {0xC19C23,
     {0xF3, 0x0F, 0x10, 0x05, 0xCD, 0x51, 0x88, 0x00, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x28, 0x41, 0x0F},
     0xC19C2B, Reg::Xmm0, Part::Input, "the input, its timed path (+0xC19C23)"},
    // +0xC175C0: the input while the skill moves him to a point (+0x360).
    {0xC17764,
     {0xF3, 0x0F, 0x10, 0x05, 0x8C, 0x76, 0x88, 0x00, 0xF3, 0x0F, 0x11, 0x44, 0x24, 0x20, 0xE8, 0x09},
     0xC1776C, Reg::Xmm0, Part::Input, "the input, to a point (+0xC17764)"},
    // The helpers the steer and the input call (also called by other people's skills: only in
    // Jin's scope).
    {0xA2CE86,
     {0xF3, 0x0F, 0x10, 0x05, 0x6A, 0x1F, 0xA7, 0x00, 0x4C, 0x8D, 0x4C, 0x24, 0x50, 0x4C, 0x8B, 0x46},
     0xA2CE8E, Reg::Xmm0, Part::Helper, "a steer helper (+0xA2CE86)"},
    {0xA2D17D,
     {0xF3, 0x0F, 0x10, 0x15, 0x73, 0x1C, 0xA7, 0x00, 0x48, 0x8D, 0x4C, 0x24, 0x40, 0x4C, 0x8B, 0xCE},
     0xA2D185, Reg::Xmm2, Part::Helper, "a steer helper (+0xA2D17D)"},
    {0xA2BF3D,
     {0xF3, 0x44, 0x0F, 0x10, 0x15, 0xB2, 0x2E, 0xA7, 0x00, 0x44, 0x0F, 0x29, 0x9C, 0x24, 0xC0, 0x00},
     0xA2BF46, Reg::Xmm10, Part::Helper, "a steer helper (+0xA2BF3D)"},
    {0xC58B3C,
     {0xF3, 0x0F, 0x10, 0x05, 0xB4, 0x62, 0x84, 0x00, 0x0F, 0xC6, 0xC0, 0x00, 0x41, 0x0F, 0x59, 0xC4},
     0xC58B44, Reg::Xmm0, Part::Helper, "an input helper (+0xC58B3C)"},
};
inline constexpr int kSiteCount = static_cast<int>(sizeof(kSites) / sizeof(kSites[0]));

// The load's length and its destination register as encoded (`F3 [44] 0F 10 modrm rel32`, a
// RIP-relative movss), and the address it reads. False if the bytes are not such a load.
struct Load {
    int length = 0;
    int reg = -1;
    uintptr_t target = 0;
};

inline bool DecodeLoad(uintptr_t at, const uint8_t b[16], Load* out) {
    int i = 0;
    if (b[i++] != 0xF3) return false;
    bool rexR = false;
    if ((b[i] & 0xF0) == 0x40) {
        if (b[i] & 0x0B) return false;  // only REX.R may be set
        rexR = (b[i] & 0x04) != 0;
        ++i;
    }
    if (b[i++] != 0x0F || b[i++] != 0x10) return false;
    const uint8_t modrm = b[i++];
    if ((modrm & 0xC7) != 0x05) return false;  // mod 00, rm 101: [rip + rel32]
    int32_t rel = 0;
    std::memcpy(&rel, b + i, 4);
    i += 4;
    out->length = i;
    out->reg = ((modrm >> 3) & 7) + (rexR ? 8 : 0);
    out->target = static_cast<uintptr_t>(static_cast<intptr_t>(at + i) + rel);
    return true;
}

// --- The decisions -----------------------------------------------------------------------------------

inline constexpr float kDtMost = 0.1f;   // s: no step bigger than this, whatever the clock
inline constexpr float kClockMost = 20.0f;  // Mushin.h kJinMostFactor

// A dt read in the scope: x`clock` (his real time over the world's), never under the game's, never
// over kDtMost or 3 real dts. `dt` must be the game's as loaded (`gameDt`), else it is left.
inline float ScopeDt(bool inScope, bool on, float clock, float dt, float gameDt, float realDt) {
    if (!inScope || !on || !std::isfinite(dt) || !(dt > 0.0f) || !(dt == gameDt) ||
        !std::isfinite(clock) || !(clock > 1.0f)) {
        return dt;
    }
    if (clock > kClockMost) clock = kClockMost;
    const float out = dt * clock;
    float most = kDtMost;
    if (std::isfinite(realDt) && realDt > 0.0f && realDt * 3.0f < most) most = realDt * 3.0f;
    if (!std::isfinite(out)) return dt;
    if (out > most) return most > dt ? most : dt;
    return out;
}

// Whose skill manager a walk runs: the scope is on for Jin's alone.
inline bool JinsWalk(uintptr_t owner, uintptr_t jin) { return jin >= 0x10000 && owner == jin; }

// --- The snapshot: his locomotion's parameters, as the focus begins and as it ends -------------------
//
// Native writes nothing of the game's, so the after must equal the before unless the game changed
// it itself meanwhile (a new movement set, a controller mode): both are logged, and the difference
// is named, never written back (the game's own change stays the game's).
struct Snapshot {
    bool valid = false;
    uintptr_t skill = 0;   // his walk/run skill
    uintptr_t data = 0;    // its movement set ([skill+0x80])
    float accel = 0.0f;    // [data+0x18], cm/s^2: the acceleration limit (the move request +0x08)
    float turn[4] = {};    // [data+0x20..+0x2C]: the turn rates
    float speed[3] = {};   // skill +0x8C, +0x90, +0x94: the run, walk and sprint speeds (cm/s)
    int32_t subMode = -1;  // skill +0x60
    int32_t ctlMode = -1;  // the hero skill's +0x658
};

// What differs between two snapshots, a bit each.
enum Diff : uint32_t {
    kDiffNone = 0,
    kDiffSkill = 1u << 0,
    kDiffData = 1u << 1,
    kDiffAccel = 1u << 2,
    kDiffTurn = 1u << 3,
    kDiffSpeed = 1u << 4,
    kDiffSubMode = 1u << 5,
    kDiffCtlMode = 1u << 6,
    kDiffValid = 1u << 7,
};

inline bool SameFloat(float a, float b) {
    if (std::isnan(a) && std::isnan(b)) return true;
    return a == b;
}

inline uint32_t Compare(const Snapshot& a, const Snapshot& b) {
    if (a.valid != b.valid) return kDiffValid;
    if (!a.valid) return kDiffNone;
    uint32_t d = kDiffNone;
    if (a.skill != b.skill) d |= kDiffSkill;
    if (a.data != b.data) d |= kDiffData;
    if (!SameFloat(a.accel, b.accel)) d |= kDiffAccel;
    for (int i = 0; i < 4; ++i) {
        if (!SameFloat(a.turn[i], b.turn[i])) d |= kDiffTurn;
    }
    for (int i = 0; i < 3; ++i) {
        if (!SameFloat(a.speed[i], b.speed[i])) d |= kDiffSpeed;
    }
    if (a.subMode != b.subMode) d |= kDiffSubMode;
    if (a.ctlMode != b.ctlMode) d |= kDiffCtlMode;
    return d;
}

// The parameters that must come back exactly (the movement set's own values): a difference in
// these with the same set means something wrote them; the sub-mode and the controller mode change
// with play and are only told.
inline constexpr uint32_t kDiffMustMatch = kDiffAccel | kDiffTurn | kDiffSpeed;

inline bool RestoredExactly(const Snapshot& before, const Snapshot& after) {
    const uint32_t d = Compare(before, after);
    if (d & kDiffValid) return false;
    // A new movement set (the game chose one) brings its own values: not ours to compare.
    if (d & (kDiffSkill | kDiffData)) return true;
    return (d & kDiffMustMatch) == 0;
}

inline std::string Describe(const Snapshot& s) {
    if (!s.valid) return "not read (no walk/run skill of his found)";
    char b[320];
    std::snprintf(b, sizeof(b),
                  "accel %.0f cm/s^2, turn rates %.2f %.2f %.2f %.2f, speeds %.0f/%.0f/%.0f cm/s "
                  "(run/walk/sprint), sub-mode %d, controller mode %d (skill %llX, set %llX)",
                  s.accel, s.turn[0], s.turn[1], s.turn[2], s.turn[3], s.speed[0], s.speed[1],
                  s.speed[2], s.subMode, s.ctlMode, static_cast<unsigned long long>(s.skill),
                  static_cast<unsigned long long>(s.data));
    return b;
}

inline std::string DiffNames(uint32_t d) {
    if (d == kDiffNone) return "nothing";
    std::string out;
    const auto add = [&](uint32_t bit, const char* name) {
        if (!(d & bit)) return;
        if (!out.empty()) out += ", ";
        out += name;
    };
    add(kDiffValid, "readable");
    add(kDiffSkill, "the skill");
    add(kDiffData, "the movement set");
    add(kDiffAccel, "the acceleration");
    add(kDiffTurn, "the turn rates");
    add(kDiffSpeed, "the speeds");
    add(kDiffSubMode, "the sub-mode");
    add(kDiffCtlMode, "the controller mode");
    return out;
}

// --- The state machine -------------------------------------------------------------------------------

enum class State : uint8_t {
    Off,      // the game's own (or the layered path)
    On,       // native: his locomotion on his clock, the layers off
    Tripped,  // a fault in a hook: off until the game restarts, everything the game's
};

enum class Why : uint8_t {
    None,
    Began,
    FocusEnded,   // Mushin's focus ended (sheathed, toggled off, death, a cutscene, a menu, ...)
    WordRemoved,  // mushin.txt no longer says "locomotion native"
    NewJin,       // another Jin: a load
    NotReady,     // a site's bytes or a hook went away
    Fault,        // an exception in a hook
};

inline const char* WhyName(Why w) {
    switch (w) {
        case Why::None: return "none";
        case Why::Began: return "the focus began";
        case Why::FocusEnded: return "the focus ended";
        case Why::WordRemoved: return "\"locomotion native\" left mushin.txt";
        case Why::NewJin: return "another Jin (a load)";
        case Why::NotReady: return "its hooks are not in";
        case Why::Fault: return "a fault in a hook";
    }
    return "?";
}

struct Inputs {
    bool focus = false;   // Mushin's own focus is on (the slot slowed for Mushin, not a standoff)
    bool wanted = false;  // mushin.txt "locomotion native"
    bool ready = false;   // the scope's walks and at least one site are hooked
    bool fault = false;   // a hook caught an exception since the last step
    uintptr_t jin = 0;    // Jin now
};

struct Step {
    State state = State::Off;
    bool begin = false;  // take the before snapshot, log it
    bool end = false;    // take the after snapshot, log the restore
    Why why = Why::None;
};

class Machine {
public:
    Step Update(const Inputs& in) {
        Step s;
        s.state = state_;
        if (state_ == State::Tripped) return s;
        if (in.fault) {
            s.end = state_ == State::On;
            state_ = s.state = State::Tripped;
            s.why = Why::Fault;
            jin_ = 0;
            return s;
        }
        if (state_ == State::On) {
            Why why = Why::None;
            if (in.jin != jin_) {
                why = Why::NewJin;
            } else if (!in.focus) {
                why = Why::FocusEnded;
            } else if (!in.wanted) {
                why = Why::WordRemoved;
            } else if (!in.ready) {
                why = Why::NotReady;
            }
            if (why != Why::None) {
                s.end = true;
                s.why = why;
                state_ = s.state = State::Off;
                jin_ = 0;
            }
            // A load in the focus: the next update begins again on the new Jin (never the same
            // update: its end is logged first).
            return s;
        }
        if (in.focus && in.wanted && in.ready && in.jin >= 0x10000) {
            s.begin = true;
            s.why = Why::Began;
            state_ = s.state = State::On;
            jin_ = in.jin;
        }
        return s;
    }
    State state() const { return state_; }
    uintptr_t jin() const { return jin_; }

private:
    State state_ = State::Off;
    uintptr_t jin_ = 0;
};

// --- What native turns off of the layered path (the mod's own, never the game's) ----------------------

struct Layers {
    float grip = 1.0f;   // MushinGrip.h: x the acceleration limit (1: the game's)
    float turn = 1.0f;   // x his turn on top of his clock (1: none)
    float stop = 0.0f;   // s, the quick stop (0: the game's own stop)
    float top = 3000.0f; // cm/s (MushinGrip.h kTopMost: no hold)
    bool momentum = false;  // the momentum's ramp
    bool paceInFocus = true;  // the combat pace acts in the focus as outside it
};

// The layers in native; `layered` the mushin.txt ones otherwise.
inline Layers Effective(bool native, const Layers& layered) { return native ? Layers{} : layered; }

}  // namespace tsv::mushinloco
