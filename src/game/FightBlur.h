#pragma once

// The game's fight-start smear, held off in VR play (docs/COMBAT-ENTRY-FX.md). No game or
// Windows code here, so the rules are tested on their own (tests/fight_blur_selftest.cpp).
//
// Where it lives [static]: the game's 353 environment parameters (names at +0x181E2D0, notes at
// +0x181EE00) are blended every frame by +0x61B5A0 from a sorted list of weighted layers (the
// owner's +8 list, each layer 353 entries of 0x20 bytes and a weight at +0x2C34) and copied to the
// owner's +0x110; the mod's hook right after the copy (SteadyRender.h, +0x61B8DB) is where steady
// render, the foliage, Mushin's storm and the Legends red already write. Among the 353 is the
// only screen radial blur the engine has: 160 RADIAL_BLUR_CENTER, 161 MIN_RADIUS, 162
// ELLIPSE_XY_RATIO, 163 RADIAL_BLUR_STRENGTH ("Strength of the radial blur effect."), 164
// RADIAL_BLUR_MAX ("Maximum amount of blurring from the radial blur effect."). No other radial,
// zoom or "combat" blur is in the exe's strings, and the lens switches (MotionBlurScale,
// ScreenEffects) are already 0 for VR with the smear still there. So the fight start's smear is a
// layer blended in and out over the volumes, and holding 163 and 164 at 0 after the blend, in
// play, takes it away, whatever pushes the layer. The rest of the set is the game's.
//
// What is not proven: that the smear is this layer and not a pass of its own. The watch below
// settles it in the first fights of a session (automatic, read only): it logs every parameter
// that moved around a fight's start, the game's own values before the hold.
//
// combat_fx.txt (CombatFx.h's Parse): "keep_blur" leaves the game's blur as it is;
// "blur_watch <n>" watches n fight starts (3, 0 to 10). no_combat_fx.txt (no pulse) also leaves
// the game's effect as it is.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#include "game/SteadyRender.h"
#include "xr/CombatFx.h"

namespace tsv::fightblur {

inline constexpr int kStrengthId = 163;  // RADIAL_BLUR_STRENGTH
inline constexpr int kMaxId = 164;       // RADIAL_BLUR_MAX
inline constexpr int kHeldIds[2] = {kStrengthId, kMaxId};
inline constexpr const char* kHeldNames[2] = {"RADIAL_BLUR_STRENGTH", "RADIAL_BLUR_MAX"};

// Whether the blur is held at 0 this blend: the pulse is on (no_combat_fx.txt, "off" or strength
// 0 leave the game's effect as it is), no "keep_blur", the headset shows the stereo view, not a
// cutscene (the game's own camera keeps its look), and Jin's play (not a menu or a load).
inline bool Hold(const combatfx::Settings& s, bool vr, bool cutscene, bool play) {
    return s.on && !s.keepBlur && vr && !cutscene && play;
}

// The game's values of the held entries (NAN for an entry that is not a Float of its number).
inline void ReadHeld(const uint8_t* set, float out[2]) {
    for (int i = 0; i < 2; ++i) {
        out[i] = NAN;
        if (!steady::EntryIs(set, kHeldIds[i], steady::Float)) continue;
        std::memcpy(&out[i], set + static_cast<size_t>(kHeldIds[i]) * steady::kEntry, 4);
    }
}

// Holds the entries at 0; returns how many were not 0 (written). An entry of another number or
// type is left alone.
inline int HoldAtZero(uint8_t* set) {
    int changed = 0;
    for (int id : kHeldIds) {
        if (!steady::EntryIs(set, id, steady::Float)) continue;
        uint8_t* v = set + static_cast<size_t>(id) * steady::kEntry;
        float f = 0.0f;
        std::memcpy(&f, v, 4);
        if (f != 0.0f) {
            const float zero = 0.0f;
            std::memcpy(v, &zero, 4);
            ++changed;
        }
    }
    return changed;
}

// --- The runs of the game's blur, for the log ---------------------------------------------
//
// A run: the game's strength above kOn. Its start and end are logged, with its peak and
// length, and whether it was held. One over kSteadyMs is the game's resting value: said once.
inline constexpr float kOn = 1e-4f;
inline constexpr uint64_t kSteadyMs = 10000;

struct RunEvent {
    enum Kind { None, Started, Ended, Steady } kind = None;
    float peak[2] = {};
    uint64_t ms = 0;     // the run's length (Ended, Steady)
    bool held = false;   // held at 0 for all of it
};

class Runs {
public:
    RunEvent Update(const float game[2], bool holding, uint64_t now) {
        RunEvent e;
        const bool up = game[0] > kOn;  // the strength: 0 is no blur, whatever the max
        if (up && !in_) {
            in_ = true;
            start_ = now;
            peak_[0] = peak_[1] = 0.0f;
            held_ = holding;
            steadySaid_ = false;
            e.kind = RunEvent::Started;
        }
        if (in_) {
            for (int i = 0; i < 2; ++i)
                if (std::isfinite(game[i])) peak_[i] = std::max(peak_[i], game[i]);
            held_ = held_ && holding;
            if (!up) {
                in_ = false;
                e.kind = RunEvent::Ended;
            } else if (!steadySaid_ && now - start_ >= kSteadyMs && e.kind == RunEvent::None) {
                steadySaid_ = true;
                e.kind = RunEvent::Steady;
            }
            e.peak[0] = peak_[0];
            e.peak[1] = peak_[1];
            e.ms = now - start_;
            e.held = held_;
        }
        return e;
    }
    bool in() const { return in_; }

private:
    bool in_ = false;
    bool held_ = false;
    bool steadySaid_ = false;
    uint64_t start_ = 0;
    float peak_[2] = {};
};

// --- The watch: what moved around a fight's start ------------------------------------------
//
// The game's own set (before any write of the mod) is noted every kSnapMs while no window runs,
// the last kSnaps of them kept. When the fight flag rises in play, the oldest note (about
// kBeforeMs before) is the base; the notes after it and every blend to kAfterMs after the rise
// are compared with it. Each parameter that moved: its base, its value at the biggest move and
// when, when it first and last moved, and whether it is back by the end (a rise and fall with the
// fight). The radial blur's course at kCourseStepMs is kept as well.
inline constexpr uint64_t kSnapMs = 250;
inline constexpr int kSnaps = 7;            // 1.5 s at 250 ms, and the newest
inline constexpr int kBeforeMs = 1500;
inline constexpr int kAfterMs = 3000;
inline constexpr int kCourseStepMs = 100;
inline constexpr int kCourseSlots = (kBeforeMs + kAfterMs) / kCourseStepMs + 1;

// A parameter's value as up to 4 floats (Oid and unknown types: none).
inline int Values(const uint8_t* entry, float out[4]) {
    int32_t type = -1;
    std::memcpy(&type, entry + steady::kTypeAt, 4);
    switch (type) {
        case steady::Float: std::memcpy(out, entry, 4); return 1;
        case steady::Int: {
            int32_t i = 0;
            std::memcpy(&i, entry, 4);
            out[0] = static_cast<float>(i);
            return 1;
        }
        case steady::Bool: out[0] = entry[0] ? 1.0f : 0.0f; return 1;
        case steady::Vector: case steady::Rgb: std::memcpy(out, entry, 12); return 3;
        default: return 0;
    }
}

// Moved: more than a hair, relative to its size.
inline bool Moved(float base, float now) {
    if (std::isnan(base) || std::isnan(now)) return std::isnan(base) != std::isnan(now);
    if (std::isinf(base) || std::isinf(now)) return base != now;
    return std::fabs(now - base) > 1e-4f + 1e-3f * std::fabs(base);
}

struct Change {
    int id = -1;
    int component = 0;
    float base = 0.0f;
    float peak = 0.0f;    // the value at the biggest move
    float end = 0.0f;     // the last value seen
    int peakMs = 0;       // from the rise
    int firstMs = 0;
    int lastMs = 0;       // the last time it was off its base
    bool back = false;    // at its base again by the end
    float size = 0.0f;    // |peak - base| / (|base| + 0.05): for the order
};

// Rose and fell first (the fight's), then the bigger move.
inline bool Before(const Change& a, const Change& b) {
    if (a.back != b.back) return a.back;
    return a.size > b.size;
}

struct Report {
    int window = 0;              // 1, 2, ...
    int baseMs = 0;              // the base's time from the rise (negative)
    int blends = 0;              // samples compared
    std::vector<Change> changes; // ordered (Before)
    float course[kCourseSlots];  // RADIAL_BLUR_STRENGTH from -kBeforeMs, NAN where not seen
    bool radialMoved = false;    // 163 or 164 moved
};

class Watch {
public:
    Watch() {
        notes_.resize(static_cast<size_t>(kSnaps) * steady::kResultBytes);
        base_.resize(steady::kResultBytes);
    }

    // Fight starts still to watch (combat_fx.txt "blur_watch"); 0 stops it. After a window that
    // saw the radial blur move, no more are needed.
    void SetBudget(int windows) {
        if (windows != setting_) budget_ = windows;  // the file changed: its number again
        setting_ = windows;
    }
    int budget() const { return budget_; }
    bool running() const { return running_; }

    // Each blend: the game's set before the mod's writes. Returns true when a window ended;
    // `report` holds it.
    bool Update(const uint8_t* set, uint64_t now, bool flag, bool play, Report* report) {
        const bool rise = flag && !wasFlag_ && play;
        wasFlag_ = flag;
        if (running_) {
            Compare(set, static_cast<int>(static_cast<int64_t>(now) - static_cast<int64_t>(riseAt_)));
            if (now - riseAt_ >= static_cast<uint64_t>(kAfterMs)) {
                running_ = false;
                Finish(report);
                return true;
            }
            return false;
        }
        if (rise && budget_ > 0 && count_ > 0) {
            Start(now);
            Compare(set, 0);
            return false;
        }
        if (count_ == 0 || now - noteAt_[(head_ + kSnaps - 1) % kSnaps] >= kSnapMs) Note(set, now);
        return false;
    }

private:
    void Note(const uint8_t* set, uint64_t now) {
        std::memcpy(notes_.data() + static_cast<size_t>(head_) * steady::kResultBytes, set,
                    steady::kResultBytes);
        noteAt_[head_] = now;
        head_ = (head_ + 1) % kSnaps;
        if (count_ < kSnaps) ++count_;
    }

    void Start(uint64_t now) {
        running_ = true;
        riseAt_ = now;
        ++window_;
        --budget_;
        found_.assign(steady::kCount * 4, -1);
        changes_.clear();
        blends_ = 0;
        for (float& c : course_) c = NAN;
        // The base: the oldest note (about kBeforeMs before), then the newer notes compared.
        const int oldest = (head_ + kSnaps - count_) % kSnaps;
        std::memcpy(base_.data(), notes_.data() + static_cast<size_t>(oldest) * steady::kResultBytes,
                    steady::kResultBytes);
        baseMs_ = -static_cast<int>(now - noteAt_[oldest]);
        for (int k = 0; k < count_; ++k) {
            const int at = (oldest + k) % kSnaps;
            Compare(notes_.data() + static_cast<size_t>(at) * steady::kResultBytes,
                    -static_cast<int>(now - noteAt_[at]));
        }
    }

    void Compare(const uint8_t* set, int ms) {
        ++blends_;
        const int slot = (ms + kBeforeMs + kCourseStepMs / 2) / kCourseStepMs;
        if (slot >= 0 && slot < kCourseSlots && steady::EntryIs(set, kStrengthId, steady::Float))
            std::memcpy(&course_[slot], set + static_cast<size_t>(kStrengthId) * steady::kEntry, 4);
        for (int id = 0; id < steady::kCount; ++id) {
            const uint8_t* a = set + static_cast<size_t>(id) * steady::kEntry;
            const uint8_t* b = base_.data() + static_cast<size_t>(id) * steady::kEntry;
            if (std::memcmp(a + steady::kIdAt, b + steady::kIdAt, 8) != 0) continue;  // id, type
            float va[4], vb[4];
            const int n = Values(a, va);
            if (Values(b, vb) != n) continue;
            for (int c = 0; c < n; ++c) {
                int& index = found_[static_cast<size_t>(id) * 4 + c];
                const bool moved = Moved(vb[c], va[c]);
                if (index < 0) {
                    if (!moved) continue;
                    Change ch;
                    ch.id = id;
                    ch.component = c;
                    ch.base = vb[c];
                    ch.peak = va[c];
                    ch.peakMs = ch.firstMs = ch.lastMs = ms;
                    index = static_cast<int>(changes_.size());
                    changes_.push_back(ch);
                }
                Change& ch = changes_[static_cast<size_t>(index)];
                ch.end = va[c];
                if (moved) {
                    ch.lastMs = ms;
                    if (std::fabs(va[c] - ch.base) > std::fabs(ch.peak - ch.base)) {
                        ch.peak = va[c];
                        ch.peakMs = ms;
                    }
                }
            }
        }
    }

    void Finish(Report* report) {
        if (!report) return;
        report->window = window_;
        report->baseMs = baseMs_;
        report->blends = blends_;
        report->radialMoved = false;
        for (Change& c : changes_) {
            c.back = !Moved(c.base, c.end);
            c.size = std::fabs(c.peak - c.base) / (std::fabs(c.base) + 0.05f);
            if (c.id == kStrengthId || c.id == kMaxId) report->radialMoved = true;
        }
        std::sort(changes_.begin(), changes_.end(), Before);
        report->changes = changes_;
        std::memcpy(report->course, course_, sizeof(course_));
        if (report->radialMoved) budget_ = 0;  // found: no more windows needed
    }

    std::vector<uint8_t> notes_;
    std::vector<uint8_t> base_;
    uint64_t noteAt_[kSnaps] = {};
    int head_ = 0;
    int count_ = 0;
    bool wasFlag_ = false;
    bool running_ = false;
    int setting_ = combatfx::kBlurWatchDefault;
    uint64_t riseAt_ = 0;
    int budget_ = combatfx::kBlurWatchDefault;
    int window_ = 0;
    int baseMs_ = 0;
    int blends_ = 0;
    std::vector<int> found_;
    std::vector<Change> changes_;
    float course_[kCourseSlots] = {};
};

}  // namespace tsv::fightblur
