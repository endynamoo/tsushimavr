#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

// combat_fx_probe.txt (development, read only, off with no file; docs/COMBAT-ENTRY-FX.md):
// what the game does to the picture as a fight starts, the "smear" the owner wants gone in
// VR. The pure part, tested in tests/combat_fx_selftest.cpp; the game side is
// CombatFxProbe.cpp. Nothing is ever written to the game.
//
// The research (captures/COMBAT-ENTRY-FX-RESEARCH-2026-12-07.md) points at the game's visual
// settings' "Radial" group: fields 160 to 178 (RADIAL_BLUR_CENTER, _MIN_RADIUS,
// _ELLIPSE_XY_RATIO, 163 RADIAL_BLUR_STRENGTH, _MAX, the radial contrast and brightness). The
// exe has their names (+0x181E2D0) and descriptions (+0x181EE00), but no table from a field to
// its place in memory: the settings are data, read by name. So the place is found live:
//
//   - at rest (in play, no fight for a while) the probe notes which floats in the game's
//     memory are exactly 0 (only pages already in memory, never one paged in or touched);
//   - just after a fight starts (or at L3) it looks which of them rose (0.01 to 100), and
//     follows those at +0.5, +1, +1.5, +2 and +3 s;
//   - those back at exactly 0 by +3 s rose and fell with the fight: a radial strength does
//     that. A page where many rose at once is a reused page, not a settings block: left out;
//   - over fights, the ones that do it every time, and next to another that does (strength
//     and max are neighbours), go first; the best kTracked are then read every frame.
//
// Each window (kBeforeMs before to kAfterMs after a fight flag's rise or an L3) goes to
// combat_fx_probe_<n>.log, a line per frame, with one summary line in tsushimavr.log.
namespace tsv::combatfxprobe {

inline constexpr int64_t kBeforeMs = 1500;
inline constexpr int64_t kAfterMs = 2500;
inline constexpr int64_t kLongestMs = 8000;  // a window that keeps being extended ends here
inline constexpr int kTracked = 16;          // floats read every frame, once found
inline constexpr float kRiseLow = 0.01f;
inline constexpr float kRiseHigh = 100.0f;
inline constexpr int kPageRiseMost = 64;  // more risen in one page: a reused page, left out
inline constexpr uint32_t kPage = 4096;
inline constexpr uint32_t kMaskBytes = kPage / 4 / 8;  // a bit for each float

// The fields of the research, for the log.
inline constexpr int kRadialFirst = 160;
inline constexpr int kRadialLast = 178;
inline constexpr int kRadialBlurStrength = 163;

// One game frame.
struct Record {
    int64_t ms = 0;  // QueryPerformanceCounter in ms
    uint64_t frame = 0;
    float timeScale = NAN;
    bool flag = false;      // the game's fight flag on Jin (roommove::GameFight)
    bool gameplay = false;  // the main view is Jin's play, not a cutscene or menu
    float nearest = -1.0f;  // m to the nearest census enemy, -1 none
    int attacking = 0;
    float fade = NAN;  // the full-screen fader's alpha
    float values[kTracked] = {};
    uint32_t gen = 0;  // which floats were followed (it changes when a look finishes)
};

// The last records, oldest first when read.
class Ring {
public:
    explicit Ring(size_t capacity = 2048) : items_(capacity) {}
    void Push(const Record& r) {
        items_[head_ % items_.size()] = r;
        ++head_;
    }
    size_t size() const { return head_ < items_.size() ? head_ : items_.size(); }
    // The records with from <= ms <= to, oldest first.
    std::vector<Record> Between(int64_t from, int64_t to) const {
        std::vector<Record> out;
        const size_t n = size();
        for (size_t i = 0; i < n; ++i) {
            const Record& r = items_[(head_ - n + i) % items_.size()];
            if (r.ms >= from && r.ms <= to) out.push_back(r);
        }
        return out;
    }

private:
    std::vector<Record> items_;
    size_t head_ = 0;
};

enum class Why : uint8_t { Flag, L3 };

inline const char* WhyName(Why why) { return why == Why::Flag ? "the fight flag rose" : "L3"; }

// The windows: one starts at a trigger (kBeforeMs back) and ends kAfterMs after the last
// trigger in it, at most kLongestMs long. Update gives true once, when a window is done.
class Windows {
public:
    struct Window {
        int64_t from = 0;
        int64_t to = 0;
        int64_t first = 0;  // the first trigger
        Why why = Why::Flag;
        int triggers = 0;
        int64_t at[8] = {};
        Why whys[8] = {};
    };

    void Trigger(int64_t ms, Why why) {
        if (!open_) {
            open_ = true;
            w_ = Window{};
            w_.from = ms - kBeforeMs;
            w_.first = ms;
            w_.why = why;
        }
        if (w_.triggers < 8) {
            w_.at[w_.triggers] = ms;
            w_.whys[w_.triggers] = why;
        }
        ++w_.triggers;
        w_.to = std::min(ms + kAfterMs, w_.from + kLongestMs);
    }
    bool Update(int64_t ms, Window* done) {
        if (!open_ || ms < w_.to) return false;
        open_ = false;
        if (done) *done = w_;
        return true;
    }
    bool open() const { return open_; }

private:
    bool open_ = false;
    Window w_;
};

// The flag's rising edge, as a trigger: a rise within kFlagQuietMs of its last fall is the
// same fight flickering, not a new one.
inline constexpr int64_t kFlagQuietMs = 1000;

class FlagEdge {
public:
    bool Update(bool flag, int64_t ms) {
        bool rose = false;
        if (flag && !was_) {
            rose = !fell_ || ms - fellAt_ >= kFlagQuietMs;
        }
        if (!flag && was_) {
            fell_ = true;
            fellAt_ = ms;
        }
        was_ = flag;
        return rose;
    }

private:
    bool was_ = false;
    bool fell_ = false;
    int64_t fellAt_ = 0;
};

// A float's course around a trigger (ms from it, the value): where it rested, its peak (the
// largest change from rest), when, and when it was back within `tolerance` of rest after
// that (-1: not within the series).
struct Summary {
    float rest = 0.0f;
    float peak = 0.0f;
    int64_t peakMs = 0;
    int64_t backMs = -1;
    bool moved = false;
};

struct Point {
    int64_t ms;
    float value;
};

inline Summary Summarize(const std::vector<Point>& series, float tolerance) {
    Summary s;
    if (series.empty()) return s;
    // Rest: the last finite value at or before the trigger, else the first one.
    bool restKnown = false;
    for (const Point& p : series) {
        if (!std::isfinite(p.value)) continue;
        if (p.ms <= 0 || !restKnown) {
            s.rest = p.value;
            restKnown = true;
        }
        if (p.ms > 0) break;
    }
    float most = 0.0f;
    size_t peakAt = 0;
    for (size_t i = 0; i < series.size(); ++i) {
        const Point& p = series[i];
        if (p.ms < 0 || !std::isfinite(p.value)) continue;
        const float d = std::fabs(p.value - s.rest);
        if (d > most) {
            most = d;
            s.peak = p.value;
            s.peakMs = p.ms;
            peakAt = i;
        }
    }
    s.moved = most > tolerance;
    if (!s.moved) {
        s.peak = s.rest;
        s.peakMs = 0;
        return s;
    }
    for (size_t i = peakAt + 1; i < series.size(); ++i) {
        if (std::isfinite(series[i].value) && std::fabs(series[i].value - s.rest) <= tolerance) {
            s.backMs = series[i].ms;
            break;
        }
    }
    return s;
}

// --- The live finder's pure parts ---------------------------------------------------------

// The exact-zero floats of a page (4 KB), a bit each.
inline void ZeroMask(const uint8_t* page, uint8_t mask[kMaskBytes]) {
    std::memset(mask, 0, kMaskBytes);
    for (uint32_t i = 0; i < kPage / 4; ++i) {
        uint32_t bits;
        std::memcpy(&bits, page + i * 4, 4);
        if (bits == 0) mask[i >> 3] |= static_cast<uint8_t>(1u << (i & 7));
    }
}

inline bool MaskHas(const uint8_t mask[kMaskBytes], uint32_t index) {
    return (mask[index >> 3] >> (index & 7)) & 1u;
}

// A float that was 0 and is now a plausible effect value.
inline bool Rose(float value) {
    const float a = std::fabs(value);
    return std::isfinite(value) && a >= kRiseLow && a <= kRiseHigh;
}

// Exactly 0 again (the bits, not -0.0f).
inline bool Fell(float value) {
    uint32_t bits;
    std::memcpy(&bits, &value, 4);
    return bits == 0;
}

// The indices (float slots) of a page that were 0 at rest and rose now (`out` has room for
// kPageRiseMost); -1 when more than kPageRiseMost did (a reused page: none taken).
inline int RisenInPage(const uint8_t* now, const uint8_t mask[kMaskBytes], uint16_t* out) {
    int n = 0;
    for (uint32_t i = 0; i < kPage / 4; ++i) {
        if (!MaskHas(mask, i)) continue;
        float v;
        std::memcpy(&v, now + i * 4, 4);
        if (!Rose(v)) continue;
        if (n >= kPageRiseMost) return -1;
        out[n++] = static_cast<uint16_t>(i);
    }
    return n;
}

// A candidate after a trigger: its course (the rise, +0.5, +1, +1.5, +2 s, +3 s).
inline constexpr int kChecks = 6;
inline constexpr int64_t kCheckMs[kChecks] = {0, 500, 1000, 1500, 2000, 3000};

struct Candidate {
    uintptr_t at = 0;
    float course[kChecks] = {};
    int hits = 0;        // triggers in which it rose and fell, this one included
    int neighbours = 0;  // others that rose and fell this time within kNear bytes
};

inline constexpr uintptr_t kNear = 32;

// Rose and fell: back at exactly 0 by the last check.
inline bool RoseAndFell(const Candidate& c) { return Fell(c.course[kChecks - 1]); }

// Neighbours within kNear bytes, for a list sorted by address.
inline void CountNeighbours(std::vector<Candidate>* list) {
    std::vector<Candidate>& v = *list;
    for (size_t i = 0; i < v.size(); ++i) {
        int n = 0;
        for (size_t j = i; j-- > 0 && v[i].at - v[j].at <= kNear;) ++n;
        for (size_t j = i + 1; j < v.size() && v[j].at - v[i].at <= kNear; ++j) ++n;
        v[i].neighbours = n;
    }
}

// The best first: rose and fell in more fights, then with a neighbour that did too, then the
// larger rise, then the lower address (a stable order).
inline bool Better(const Candidate& a, const Candidate& b) {
    if (a.hits != b.hits) return a.hits > b.hits;
    const bool an = a.neighbours > 0, bn = b.neighbours > 0;
    if (an != bn) return an;
    const float ar = std::fabs(a.course[0]), br = std::fabs(b.course[0]);
    if (ar != br) return ar > br;
    return a.at < b.at;
}

// When the candidate was last above 0 in its course, as ms after the trigger (-1: never).
inline int64_t LastUp(const Candidate& c) {
    int64_t last = -1;
    for (int i = 0; i < kChecks; ++i) {
        if (!Fell(c.course[i])) last = kCheckMs[i];
    }
    return last;
}

// The course's peak (the largest of its values) and when, and when it was back at 0 after it
// (-1: not by +3 s), for the log.
struct Course {
    float peak = 0.0f;
    int64_t peakMs = 0;
    int64_t backMs = -1;
};

inline Course CourseOf(const Candidate& c) {
    Course out;
    int at = 0;
    for (int i = 0; i < kChecks; ++i) {
        if (std::isfinite(c.course[i]) && std::fabs(c.course[i]) > std::fabs(out.peak)) {
            out.peak = c.course[i];
            at = i;
        }
    }
    out.peakMs = kCheckMs[at];
    for (int i = at + 1; i < kChecks; ++i) {
        if (Fell(c.course[i])) {
            out.backMs = kCheckMs[i];
            break;
        }
    }
    return out;
}

}  // namespace tsv::combatfxprobe
