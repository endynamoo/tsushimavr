#pragma once

// LOD flicker (2026-12-18, docs/LOD-FLICKER.md): a probe that counts how often the game's own LOD
// verdicts change back and forth, and one A/B word that gives them hysteresis. Pure helpers,
// tested in tests/lod_flicker_selftest.cpp; the hooks are in LodFlickerGame.cpp. Nothing here
// runs without native_stereo.txt `on` (the hooks are made with native stereo's second render).
//
// Words (native_stereo.txt, each on its own line, as B11's):
//   lod_probe=1   (off by default: it runs for every proxy entry, a lock each, so only for an A/B) count, per proxy entry and per proxy set, how often the game's
//                 range and occlusion verdicts change, and how many of those changes go back
//                 within a second (flicker), plus how far the LOD origin wanders; one line every
//                 10 s (`LOD flicker 10 s:`). lod_probe=0 stops the counting (the hooks stay).
//   lod_hold=<cm> (0, no line: the game's) the LOD origin follows the eye lazily: it moves only
//                 when the eye is more than <cm> from it, and then only by the part beyond. Head
//                 sway and head turns smaller than that no longer move any LOD or range
//                 boundary; walking moves them as before, <cm> behind. Applied where the proxy
//                 walk (+0x785320) and the mesh cull job (+0x9E6330) read the camera's position
//                 for their distances; the drawing, the frustum and the occlusion are untouched.
//                 0 to 100 cm. A/B: 10 or 25.
//
// Why [static, docs/LOD-FLICKER.md]: every range test read (the proxy walk +0x7857A8..+0x7859FF,
// the cull job's size and LOD tests +0xB00FEE..+0xB01581) is one compare against the distance
// from the camera's culling position (+0x8C0 / +0x880) in each render, with no band and no
// memory of the last verdict. The only memory is the proxies' fade stamp (about 125 ms). In the
// headset that position is the left eye, which never stands still: a head turn swings it by up
// to ~10 cm, and anything that sits on a boundary switches back and forth with it.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::lodflicker {

// --- The words -----------------------------------------------------------------------------------

inline constexpr float kHoldMaxCm = 100.0f;

struct Words {
    float holdCm = 0.0f;  // lod_hold= (0: the game's origin)
    bool probe = false;   // lod_probe= (off by default: a cost on the render thread)
};

inline bool SameWords(const Words& a, const Words& b) { return a.holdCm == b.holdCm && a.probe == b.probe; }

// lod_hold=: a number of cm, clamped to [0, 100]; off/no is 0; anything else leaves it.
inline void HoldValue(const std::string& value, float* cm) {
    if (value == "off" || value == "no") {
        *cm = 0.0f;
        return;
    }
    if (value.empty()) return;
    char* end = nullptr;
    const float v = std::strtof(value.c_str(), &end);
    if (!end || *end != '\0' || !std::isfinite(v)) return;
    *cm = v < 0.0f ? 0.0f : v > kHoldMaxCm ? kHoldMaxCm : v;
}

inline void ProbeValue(const std::string& value, bool* word) {
    if (value == "1" || value == "on" || value == "yes") *word = true;
    else if (value == "0" || value == "off" || value == "no") *word = false;
}

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key value`,
// any case); only these words are taken.
inline Words ParseWords(bool there, const std::string& text) {
    Words w;
    if (!there) return w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos) {
            line = LowerAscii(line.substr(first));
            line.resize(line.find_last_not_of(" \t") + 1);
            const size_t split = line.find_first_of("= \t");
            if (split != std::string::npos) {
                const std::string key = line.substr(0, split);
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (key == "lod_hold") HoldValue(value, &w.holdCm);
                else if (key == "lod_probe") ProbeValue(value, &w.probe);
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- lod_hold=: the lazy origin --------------------------------------------------------------------

// A jump this large between two renders (a cut, a teleport, fast travel) is taken at once.
inline constexpr float kHoldJumpCm = 300.0f;

struct Hold {
    bool valid = false;
    float in[3] = {};   // the last eye position given
    float out[3] = {};  // the origin handed to the game for it
};

inline float Distance(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// The origin for the eye position `in`: it stays where it is while `in` is within `d` cm of it,
// and is dragged along (by the part beyond `d`) when `in` goes further. d <= 0, the first call
// and a jump of kHoldJumpCm or more give `in` itself. The same `in` again (the second render of
// a pair, another set of the same render) gives the same origin without moving it.
inline void HoldStep(Hold* h, const float in[3], float d, float out[3]) {
    const bool same = h->valid && in[0] == h->in[0] && in[1] == h->in[1] && in[2] == h->in[2];
    if (!same) {
        const float jump = h->valid ? Distance(in, h->in) : 0.0f;
        if (!h->valid || !(d > 0.0f) || jump >= kHoldJumpCm) {
            for (int i = 0; i < 3; ++i) h->out[i] = in[i];
        } else {
            const float len = Distance(in, h->out);
            if (len > d) {
                const float k = (len - d) / len;
                for (int i = 0; i < 3; ++i) h->out[i] += (in[i] - h->out[i]) * k;
            }
        }
        for (int i = 0; i < 3; ++i) h->in[i] = in[i];
        h->valid = true;
    }
    for (int i = 0; i < 3; ++i) out[i] = h->out[i];
}

// --- lod_probe=: the flip counts --------------------------------------------------------------------

// A change that comes back within this long after the last change of the same thing is a flip.
inline constexpr uint32_t kFlipMs = 1000;
// A thing not looked at for more than this many ticks starts over (it was culled or not visited).
inline constexpr uint32_t kStaleTicks = 2;

enum class Visit : uint8_t { kFirst, kSame, kChange, kFlip, kStale };

struct FlipSlot {
    uint64_t key = 0;
    uint32_t tick = 0;      // the frame counter of the last visit
    uint32_t changeMs = 0;  // when it last changed
    uint16_t flips = 0;     // flips in this 10 s window
    uint8_t state = 0;
    uint8_t used = 0;
    uint8_t visited = 0;    // visited in this 10 s window
};

struct FlipWindow {
    uint64_t live = 0;       // things visited in the window
    uint64_t flickered = 0;  // ... that flipped at least twice
    uint64_t worst = 0;      // the most flips of one
};

// A fixed table, no allocation (the hooks run in the game's walk). N a power of two. When the
// probe's slots are all taken, the one visited longest ago gives way.
template <size_t N>
class FlipTable {
public:
    static_assert((N & (N - 1)) == 0, "N must be a power of two");
    static constexpr int kProbe = 8;

    Visit Note(uint64_t key, bool state, uint32_t tick, uint32_t ms) {
        const size_t at = Hash(key);
        FlipSlot* empty = nullptr;
        FlipSlot* oldest = nullptr;
        for (int i = 0; i < kProbe; ++i) {
            FlipSlot& s = slots_[(at + i) & (N - 1)];
            if (s.used && s.key == key) return Seen(&s, state, tick, ms);
            if (!s.used) {
                if (!empty) empty = &s;
            } else if (!oldest || static_cast<int32_t>(s.tick - oldest->tick) < 0) {
                oldest = &s;
            }
        }
        FlipSlot* s = empty ? empty : oldest;
        *s = FlipSlot{};
        s->key = key;
        s->tick = tick;
        s->changeMs = ms - kFlipMs - 1;  // a first change is not a flip
        s->state = state ? 1 : 0;
        s->used = 1;
        s->visited = 1;
        return Visit::kFirst;
    }

    // The window's summary; the flip counts start over.
    FlipWindow Take() {
        FlipWindow w;
        for (FlipSlot& s : slots_) {
            if (s.used && s.visited) {
                ++w.live;
                if (s.flips >= 2) ++w.flickered;
                if (s.flips > w.worst) w.worst = s.flips;
            }
            s.flips = 0;
            s.visited = 0;
        }
        return w;
    }

private:
    static size_t Hash(uint64_t key) {
        key ^= key >> 33;
        key *= 0xFF51AFD7ED558CCDull;
        key ^= key >> 33;
        return static_cast<size_t>(key);
    }

    static Visit Seen(FlipSlot* s, bool state, uint32_t tick, uint32_t ms) {
        const uint8_t now = state ? 1 : 0;
        const uint32_t gap = tick - s->tick;
        s->tick = tick;
        s->visited = 1;
        if (gap > kStaleTicks) {
            s->state = now;
            s->changeMs = ms - kFlipMs - 1;
            return Visit::kStale;
        }
        if (now == s->state) return Visit::kSame;
        const bool flip = ms - s->changeMs < kFlipMs;
        s->state = now;
        s->changeMs = ms;
        if (!flip) return Visit::kChange;
        if (s->flips < 0xFFFF) ++s->flips;
        return Visit::kFlip;
    }

    FlipSlot slots_[N] = {};
};

// The tallies of one 10 s window for one kind of verdict.
struct VerdictTally {
    uint64_t visits = 0;
    uint64_t changes = 0;  // every change of the verdict (flips included)
    uint64_t flips = 0;    // changes back within kFlipMs
    void Add(Visit v) {
        ++visits;
        if (v == Visit::kChange || v == Visit::kFlip) ++changes;
        if (v == Visit::kFlip) ++flips;
    }
};

// How far the eye (the LOD origin) wandered, and the held origin with it.
struct Sway {
    bool started = false;
    float start[3] = {};    // the eye at the window's start
    float lastIn[3] = {};
    float lastOut[3] = {};
    double path = 0.0;      // cm the eye moved, summed per render
    double heldPath = 0.0;  // cm the origin handed to the game moved
    double worstGap = 0.0;  // the most the two were apart
    uint64_t steps = 0;
    void Add(const float in[3], const float out[3]) {
        if (!started) {
            started = true;
            for (int i = 0; i < 3; ++i) start[i] = in[i];
        } else {
            const float jump = Distance(in, lastIn);
            if (jump < kHoldJumpCm) {
                path += jump;
                heldPath += Distance(out, lastOut);
            }
        }
        const double gap = Distance(in, out);
        if (gap > worstGap) worstGap = gap;
        for (int i = 0; i < 3; ++i) {
            lastIn[i] = in[i];
            lastOut[i] = out[i];
        }
        ++steps;
    }
    // The net move over the window (the rest of the path went back and forth).
    double Net() const { return started ? Distance(lastIn, start) : 0.0; }
    void Restart() {
        const bool had = started;
        const float keepIn[3] = {lastIn[0], lastIn[1], lastIn[2]};
        *this = Sway{};
        if (had) {
            started = true;
            for (int i = 0; i < 3; ++i) start[i] = lastIn[i] = lastOut[i] = keepIn[i];
        }
    }
};

// --- The places [static, build v1053.9.1110.1020] -----------------------------------------------------
// The proxy walk +0x785320(set rcx, view rdx): rdx is kept at [rsp+0x50] (+0x785348) and rbp is
// [view] (+0x78539C), whose +0x6E8 is the camera. +0x785742/+0x785756: the set's occlusion
// (+0x9E5E50, then +0xB02150, al = visible), tested at +0x78575B. +0x78579A loads the camera's
// culling position +0x8C0 into xmm6 (the fade hook at +0x7857A1 sees it there: lod_hold=). The
// entry loop decides dil = in range; with the main view's flag (r13b & 1, +0x785A13) it stamps,
// and +0x785A47 (`mov rax, [rsi+0x78]`) is where both stamp paths join: rsi the set, r15 the entry.
// The mesh cull job's set-up +0x9E6330 (view [rdx] in rbx): +0x9E6381 loads the camera
// [rbx+0x6E8], +0x9E6388 its +0x880 into xmm0, +0x9E638F stores it as the job's origin (every
// distance the job tests: size, the LOD bytes, +0xB0102D, +0xB012F4, +0xB01581).
inline constexpr uint32_t kWalk = 0x785320;
inline constexpr uint32_t kWalkEntry = 0x785A47;      // the hook: dil in range, rsi set, r15 entry
inline constexpr uint32_t kWalkOcclusion = 0x78575B;  // the hook: al visible, rsi set, rbp [view]
inline constexpr uint32_t kWalkViewSlot = 0x50;       // [rsp+0x50]: the view
inline constexpr uint32_t kViewCamera = 0x6E8;
inline constexpr uint32_t kWalkOrigin = 0x8C0;        // the camera's culling position (the walk's)
inline constexpr uint32_t kJobOriginAt = 0x880;       // ... and the cull job's
inline constexpr uint32_t kJobSetup = 0x9E6330;
inline constexpr uint32_t kJobOrigin = 0x9E638F;      // the hook: xmm0 the origin, rax the camera
inline constexpr uint32_t kOcclusionObject = 0x9E5E50;
inline constexpr uint32_t kOcclusionTest = 0xB02150;

inline constexpr Piece kPieces[] = {
    {kWalk, "4C 8B DC 56 57 48 81 EC A8 01 00 00"},
    {0x785348, "48 89 54 24 50"},                   // mov [rsp+0x50], rdx (the view)
    {0x78539C, "48 8B 2A"},                         // mov rbp, [rdx]
    {0x785735, "41 F6 C5 05 74 28 48 8D"},          // the occlusion's view flags
    {kWalkOcclusion, "84 C0 0F 84 ED 03 00 00"},    // test al, al; je skip the set
    {0x78579A, "0F 10 B0 C0 08 00 00"},             // movups xmm6, [rax+0x8C0]
    {0x785A13, "41 F6 C5 01 74 4C"},                // the main view's flag: stamps
    {0x785A19, "40 84 FF 74 10"},                   // test dil, dil (in range)
    {0x785A28, "42 89 0C BA"},                      // the stamp: [rdx + r15*4]
    {kWalkEntry, "48 8B 46 78 8B 0D"},              // mov rax, [rsi+0x78]; mov ecx, [counter]
    {0x785A6E, "48 8B 7C 24 50"},                   // mov rdi, [rsp+0x50] (the view, again)
    {0x9E6353, "48 8B 1A"},                         // mov rbx, [rdx] (the view)
    {0x9E6381, "48 8B 83 E8 06 00 00 0F 10 80 80 08 00 00 0F 11 07 41 8B 46 08"},
};

template <typename Fetch>
bool CheckPlaces(Fetch&& fetch) {
    for (const Piece& g : kPieces) {
        if (!Matches(fetch(g.delta, PatternSize(g.pattern)), g.pattern)) return false;
    }
    return RelTarget(0x785742, 1, 5, fetch) == kOcclusionObject &&
           RelTarget(0x785756, 1, 5, fetch) == kOcclusionTest &&
           RelTarget(kWalkEntry + 4, 2, 6, fetch) == kFrameCounter;
}

// The keys of the two tables: a set and an entry of it; a set alone.
inline uint64_t EntryKey(uint64_t set, uint64_t entry) { return (set << 16) ^ (entry & 0xFFFF) ^ (entry >> 16); }

}  // namespace tsv::syncstereo::lodflicker
