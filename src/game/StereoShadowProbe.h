#pragma once

// Native stereo, the right eye's shadow radius (docs/NATIVE-STEREO.md "B13-right-radius",
// branch fix/ns-right-radius): a read-only probe that compares, tick by tick, what the two renders
// give the sun's and the other shadow views' maps.
//
//   shadow_probe=1   (native_stereo.txt, read twice a second, live; nothing without the line)
//
// The owner (2026-12-14, native stereo on): tree shadows switch on and off at a radius in the
// RIGHT eye only; the left eye is right. Ruled out before this probe: the cascade fits (0 of 2104
// differed, cascades=left), the profile's `near` split, lod_scale=, shadow_maps=left (refused).
// What is still per render and was never compared:
// - each cascade's "draw this render" flag (its camera's +0x19B4, set by the fit, read by the
//   list +0x64CB50 and by the draw callback +0x652A00). cascades=left compares the camera's
//   +0x100..+0x69F, +0x660..+0x69F and +0x920..+0x97F only, never +0x19B4;
// - each cascade's caster range: the draw object [cascade+0xE8] +0x15D4 (first) and +0x15D8
//   (end), the renderables step's list for that cascade, read by the draw callback at +0x652A9B;
// - the shadow and light matrices the render uploads (the shadow manager +0x33B3080: the array
//   +0x14F78, its count +0x14F80; the upload +0x643E80 copies them into this counter's buffer);
// - the proxy instances (trees, rocks, foliage sets) the walk +0x785320 accepts for each kind of
//   view (its flags in r13d; the accept at +0x785A6E calls +0x785BF0).
// Equal in both renders: the right eye's maps are the left eye's, and the difference is in how the
// right eye samples them. Not equal: the line names the cascade or the view kind that differs.
// [static, build v1053.9.1110.1020; the places are checked by their bytes at start]

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/SyncStereo.h"

namespace tsv::syncstereo::shadowprobe {

// --- The places [static] -----------------------------------------------------------------------------
// The draw callback's read of the cascade's draw object (+0x652A00, a job per cascade drawn):
//   +0x652A8C  mov rcx, rbx ; call +0x650D00 ; +0x652A94 mov r15, [rbx+0xE8] ; mov r14, [r15+0x15D4]
// Hooked at +0x652A94: rbx is the cascade.
inline constexpr uint32_t kDrawCheck = 0x652A8C;
inline constexpr uint32_t kDrawSite = 0x652A94;
inline constexpr uint32_t kDrawSetup = 0x650D00;
inline constexpr uint32_t kDrawObject = 0xE8;   // the cascade's draw object
inline constexpr uint32_t kRangeFirst = 0x15D4;  // int: its casters' first index
inline constexpr uint32_t kRangeEnd = 0x15D8;    // int: one past the last
inline constexpr uint32_t kDrawnFlag = 0x19B4;   // byte in the cascade's camera: drawn this render
// The upload of the shadow and light matrices (+0x643E80, rcx the shadow manager): hooked at entry.
inline constexpr uint32_t kUploadSite = 0x643E80;
inline constexpr uint32_t kMatrixArray = 0x14F78;  // pointer
inline constexpr uint32_t kMatrixCount = 0x14F80;  // int
inline constexpr int kMostMatrices = 256;          // the buffers' room (made with 0x100 x 0x40)
inline constexpr size_t kMatrixBytes = 64;
// The proxy walk's accept (+0x785A6E, the instance set taken: +0x785BF0(set, item, ...)); r13d is
// the view's flags.
inline constexpr uint32_t kProxyCheck = 0x785A65;
inline constexpr uint32_t kProxySite = 0x785A6E;
inline constexpr uint32_t kProxyAdd = 0x785BF0;

struct ProbePiece {
    uint32_t rva;
    const char* pattern;
};
inline constexpr ProbePiece kProbePieces[] = {
    {kDrawCheck, "48 8B CB E8 ?? ?? ?? ?? 4C 8B BB E8 00 00 00 4D 8B B7 D4 15 00 00"},
    {kUploadSite, "48 89 5C 24 08 57 48 83 EC 20 8B 05 ?? ?? ?? ?? 48 8B F9 83 E0 01 48 81 C1 90 "
                  "4F 01 00 48 C1 E0 05 48 03 C8 48 63 9F 80 4F 01 00"},
    {kProxyCheck, "40 84 FF 75 04 84 C9 74 20 48 8B 7C 24 50 49 8B D4 4C 8B C7 48 8B CE E8"},
};

struct Places {
    bool draw = false;
    bool upload = false;
    bool proxy = false;
};

template <typename Fetch>
Places CheckPlaces(Fetch&& fetch) {
    Places p;
    const auto found = [&](const ProbePiece& g) {
        const size_t n = PatternSize(g.pattern);
        return n && Matches(fetch(g.rva, n), g.pattern);
    };
    p.draw = found(kProbePieces[0]) && RelTarget(kDrawCheck + 3, 1, 5, fetch) == kDrawSetup;
    p.upload = found(kProbePieces[1]) && RelTarget(kUploadSite + 10, 2, 6, fetch) == kFrameCounter;
    p.proxy = found(kProbePieces[2]) && RelTarget(kProxySite + 14, 1, 5, fetch) == kProxyAdd;
    return p;
}

// --- The word ----------------------------------------------------------------------------------------

struct Words {
    bool on = false;  // shadow_probe=1
};

// The same lines native_stereo.txt's ParseSwitch reads ('#' comments, `key=value` or `key value`,
// any case); only shadow_probe= is taken, the last one wins.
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
            if (split != std::string::npos && line.substr(0, split) == "shadow_probe") {
                const size_t from = line.find_first_not_of("= \t", split);
                const std::string value = from == std::string::npos ? "" : line.substr(from);
                if (value == "1" || value == "on" || value == "yes") w.on = true;
                else if (value == "0" || value == "off" || value == "no") w.on = false;
            }
        }
        if (end == text.size()) break;
    }
    return w;
}

// --- One render's shot -------------------------------------------------------------------------------

inline constexpr int kViews = kShadowViewCount;  // the sun's, +0x33C8370, +0x33B2C50, +0x33C8580
inline constexpr int kCascades = kMostCascades;
inline constexpr int kFlagSlots = 8;             // view kinds (r13d) told apart; the last: others

struct Eye {
    bool valid = false;
    uint32_t counter = 0;
    int8_t drawn[kViews][kCascades];     // -1: no such cascade; 0/1 its camera's +0x19B4
    int32_t casters[kViews][kCascades];  // -1: its draw callback did not run in this render
    uint32_t flags[kFlagSlots];          // the view flags of each slot (0: unused)
    uint32_t proxy[kFlagSlots];          // proxy items accepted, by the slot's flags
    // The upload (the right render's: compared with the left's of the same tick).
    int lightLeft = -1, lightRight = -1;  // matrix counts; -1 not uploaded
    int lightDiffer = 0;                  // matrices that differ (of the common count)
    int lightFirst = -1;                  // the first that differs
    Eye() { Clear(0); }
    void Clear(uint32_t c) {
        valid = true;
        counter = c;
        std::memset(drawn, -1, sizeof(drawn));
        for (auto& v : casters) {
            for (int32_t& n : v) n = -1;
        }
        std::memset(flags, 0, sizeof(flags));
        std::memset(proxy, 0, sizeof(proxy));
        lightLeft = lightRight = -1;
        lightDiffer = 0;
        lightFirst = -1;
    }
};

// The matrices of two uploads: how many differ and the first (memcmp per matrix).
inline void CompareMatrices(const uint8_t* left, int nLeft, const uint8_t* right, int nRight,
                            int* differ, int* first) {
    *differ = 0;
    *first = -1;
    const int n = nLeft < nRight ? nLeft : nRight;
    for (int i = 0; i < n; ++i) {
        if (std::memcmp(left + i * kMatrixBytes, right + i * kMatrixBytes, kMatrixBytes) != 0) {
            if (*first < 0) *first = i;
            ++*differ;
        }
    }
}

// --- 10 s of ticks -----------------------------------------------------------------------------------

struct CascadeStats {
    uint64_t left = 0, right = 0;  // casters summed over the ticks both drew it
    uint32_t both = 0;             // ticks both renders drew it
    uint32_t differ = 0;           // of them, another caster count
    uint32_t leftOnly = 0, rightOnly = 0;  // drawn (flag or callback) in one render only
    int32_t worstLeft = 0, worstRight = 0;  // the tick with the largest gap
};

struct FlagStats {
    uint32_t flags = 0;
    uint64_t left = 0, right = 0;
    uint32_t differ = 0;
};

struct Stats {
    uint32_t ticks = 0;     // ticks compared
    uint32_t unpaired = 0;  // a left render without its right one (or another tick's)
    uint32_t lightTicks = 0, lightCount = 0, lightDiff = 0;
    int lightMost = 0, lightFirst = -1;
    CascadeStats cascade[kViews][kCascades];
    FlagStats flag[kFlagSlots];

    void Add(const Eye& l, const Eye& r) {
        if (!l.valid || !r.valid || l.counter != r.counter) {
            ++unpaired;
            return;
        }
        ++ticks;
        for (int v = 0; v < kViews; ++v) {
            for (int c = 0; c < kCascades; ++c) {
                const bool lOn = l.drawn[v][c] > 0 || l.casters[v][c] >= 0;
                const bool rOn = r.drawn[v][c] > 0 || r.casters[v][c] >= 0;
                CascadeStats& s = cascade[v][c];
                if (lOn && !rOn) ++s.leftOnly;
                if (rOn && !lOn) ++s.rightOnly;
                if (l.casters[v][c] < 0 || r.casters[v][c] < 0) continue;
                ++s.both;
                s.left += static_cast<uint64_t>(l.casters[v][c]);
                s.right += static_cast<uint64_t>(r.casters[v][c]);
                if (l.casters[v][c] != r.casters[v][c]) {
                    ++s.differ;
                    const int32_t gap = l.casters[v][c] - r.casters[v][c];
                    const int32_t worst = s.worstLeft - s.worstRight;
                    if ((gap < 0 ? -gap : gap) > (worst < 0 ? -worst : worst)) {
                        s.worstLeft = l.casters[v][c];
                        s.worstRight = r.casters[v][c];
                    }
                }
            }
        }
        for (int i = 0; i < kFlagSlots; ++i) {
            const uint32_t f = l.flags[i] ? l.flags[i] : r.flags[i];
            if (!f) continue;
            // Both renders fill the slots in one shared table: the same slot is the same flags.
            FlagStats& s = flag[i];
            s.flags = f;
            s.left += l.proxy[i];
            s.right += r.proxy[i];
            if (l.proxy[i] != r.proxy[i]) ++s.differ;
        }
        if (r.lightLeft >= 0 && r.lightRight >= 0) {
            ++lightTicks;
            if (r.lightLeft != r.lightRight) ++lightCount;
            if (r.lightDiffer) {
                ++lightDiff;
                if (r.lightDiffer > lightMost) {
                    lightMost = r.lightDiffer;
                    lightFirst = r.lightFirst;
                }
            }
        }
    }

    // The 10 s line's text after "shadow_probe=1: ".
    std::string Text() const {
        std::string out;
        char buf[256];
        snprintf(buf, sizeof(buf),
                 "%u ticks compared (%u without both renders); shadow/light matrices: %u uploads "
                 "compared, %u with another count, %u with matrices that differ (up to %d, first "
                 "#%d); casters per cascade (view.cascade: left/right a tick, ticks differing, "
                 "worst L/R, drawn left only/right only):",
                 ticks, unpaired, lightTicks, lightCount, lightDiff, lightMost, lightFirst);
        out += buf;
        bool any = false;
        for (int v = 0; v < kViews; ++v) {
            for (int c = 0; c < kCascades; ++c) {
                const CascadeStats& s = cascade[v][c];
                if (!s.both && !s.leftOnly && !s.rightOnly) continue;
                any = true;
                const double n = s.both ? static_cast<double>(s.both) : 1.0;
                snprintf(buf, sizeof(buf), " %d.%d %.0f/%.0f %u", v, c,
                         static_cast<double>(s.left) / n, static_cast<double>(s.right) / n,
                         s.differ);
                out += buf;
                if (s.differ) {
                    snprintf(buf, sizeof(buf), " (%d/%d)", s.worstLeft, s.worstRight);
                    out += buf;
                }
                if (s.leftOnly || s.rightOnly) {
                    snprintf(buf, sizeof(buf), " drawn %u/%u", s.leftOnly, s.rightOnly);
                    out += buf;
                }
                out += ",";
            }
        }
        if (!any) out += " none drawn,";
        out.back() = ';';
        out += " proxy items accepted by view flags (flags: left/right a tick, ticks differing):";
        any = false;
        for (const FlagStats& s : flag) {
            if (!s.flags) continue;
            any = true;
            const double n = ticks ? static_cast<double>(ticks) : 1.0;
            snprintf(buf, sizeof(buf), " 0x%X %.0f/%.0f %u,", s.flags & 0x7FFFFFFFu,
                     static_cast<double>(s.left) / n, static_cast<double>(s.right) / n, s.differ);
            out += buf;
        }
        if (!any) out += " none seen (the proxy hook is made at the first shadow_probe=1),";
        out.pop_back();
        return out;
    }

    // Whether anything differs between the renders (the verdict at the line's end).
    bool AnyDiffers() const {
        if (lightCount || lightDiff) return true;
        for (const auto& v : cascade) {
            for (const CascadeStats& s : v) {
                if (s.differ || s.leftOnly || s.rightOnly) return true;
            }
        }
        for (const FlagStats& s : flag) {
            if (s.differ) return true;
        }
        return false;
    }
};

// The flags slot of a view kind in a table of kFlagSlots keys (key = flags | 0x80000000, 0 =
// empty), as the hooks fill it; the last slot takes every kind past the table's room. Pure model of
// the game side's lock-free insert, for the selftest.
inline int SlotOf(uint32_t* keys, uint32_t flags) {
    const uint32_t key = flags | 0x80000000u;
    for (int i = 0; i < kFlagSlots - 1; ++i) {
        if (keys[i] == key) return i;
        if (keys[i] == 0) {
            keys[i] = key;
            return i;
        }
    }
    keys[kFlagSlots - 1] = 0x80000000u | 0x7FFFFFFFu;
    return kFlagSlots - 1;
}

}  // namespace tsv::syncstereo::shadowprobe
