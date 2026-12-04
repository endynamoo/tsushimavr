#pragma once

// More enemies in the big story battles (intro_horde.txt), such as the intro's beach fight:
// the island is invaded, yet bout 133 had at most 12 Mongols at once against Jin and the
// samurai, then waves of 1 to 6. The story's fights are not the open world's spawn pools
// (MoreEnemies.h), so more_enemies.txt does nothing there: their people are the members of
// the script's rosters (CRoster). This adds members to the Mongol rosters, as the roster's own
// start makes them, while samurai allies fight beside Jin, until the Mongols are about
// <ratio> times the allies, never more than <cap> at once and only while the frame rate has
// room. See "Story rosters" in docs/RE-NOTES.md and docs/INTRO-HORDE.md.
//
// The counting, caps, waves, frame gate and the choice of spawn spot are here, with no game
// or Windows code, so they can be tested on their own (intro_horde_selftest). The rest is in
// MoreEnemies.cpp.

#include <cmath>
#include <cstdint>
#include <cstdlib>

namespace tsv::horde {

// --- The game's (build v1053.9.1110.1020, static; the old build's in brackets) ----------------

// CRoster (class id 0x1AD, vtable +0x126E580 [+0x125C3E0]). Its start, vtable +0x60
// (+0xB4A890 [+0xB4A3A0]), makes one member for each entry of its data ([roster+0x28], entries
// +0x50, count +0x58, 0x30 bytes each): if the spawn manager ([+0x3504A90]) may spawn the
// entry's kind (+0xB93120 [+0xB92C30], with the entry's first 8 bytes), +0xB93BC0
// [+0xB936D0] (manager, &member, roster, entry, index) makes the member, and +0x5F5970
// [+0x5F5810] puts it in the roster's list (+0x220, count +0x228). Its end, vtable +0x130
// (+0xB4AE80 [+0xB4A990]), lets every member go.
inline constexpr uintptr_t kRosterVtable = 0x126E580;
inline constexpr uintptr_t kRosterStart = 0xB4A890;
inline constexpr uintptr_t kRosterEnd = 0xB4AE80;
inline constexpr uintptr_t kSpawnManager = 0x3504A90;
inline constexpr uintptr_t kMaySpawn = 0xB93120;
inline constexpr uintptr_t kMakeMember = 0xB93BC0;
inline constexpr uintptr_t kAddToList = 0x5F5970;
inline constexpr uintptr_t kRelease = 0x7E0560;   // a ref-counted object whose count is 0
inline constexpr uintptr_t kStartLoop = 0xB4A973;  // the start's code that makes a member
inline constexpr uintptr_t kRosterData = 0x28, kEntries = 0x50, kEntryCount = 0x58;
inline constexpr uintptr_t kEntryStride = 0x30;
inline constexpr uintptr_t kMembers = 0x220, kMemberCount = 0x228;
// A roster member (0xE0 bytes, made by +0x945020): +8 its ref count, +0x28 its roster, +0x40
// a copy of its entry (its first 8 bytes the kind), +0x70 its person once spawned (whose life
// state +0x3DFC the roster counts, +0x945730).
inline constexpr uintptr_t kRefs = 0x8, kMemberRoster = 0x28, kMemberKind = 0x40,
                           kMemberPerson = 0x70;
// A person's team (+0xB8, its byte +4), against the hero's team byte (+0x847D80 compares
// them); its place (+0x180, cm), health (+0x1974), life state (+0x3DFC: 0 alive, 2 downed,
// 3 dead) and archetype (+0x3E84).
inline constexpr uintptr_t kHeroTeam = 0x3496774;
inline constexpr uintptr_t kTeam = 0xB8, kTeamId = 0x4;
inline constexpr uintptr_t kPlace = 0x180, kHealth = 0x1974, kLife = 0x3DFC,
                           kArchetype = 0x3E84;
inline constexpr uintptr_t kLocalHero = 0x34DBC30;  // Jin
inline constexpr uintptr_t kClock = 0x149EDF4;      // 1440 a second, counts while playing

// --- Settings -------------------------------------------------------------------------------

// "<ratio> <cap> <min fps> <min allies> <wave> <gap> <most>", all optional.
struct Settings {
    float ratio = 2.0f;   // Mongols for each ally
    int cap = 22;         // the most enemies alive near Jin at once, with the game's own
    float minFps = 60.0f; // no new enemies while the game makes fewer frames a second
    int minAllies = 3;    // a big battle: at least this many allies fight near Jin
    int wave = 4;         // the most added at once
    float gap = 6.0f;     // seconds from one wave to the next
    int most = 40;        // the most added in one fight
};

inline constexpr float kMostRatio = 4.0f;
inline constexpr int kMostCap = 40;
inline constexpr float kMostMinFps = 144.0f;
inline constexpr int kMostWave = 8;
inline constexpr float kLeastGap = 2.0f, kMostGap = 120.0f;
inline constexpr int kMostMost = 200;

inline float Held(float value, float fallback, float low, float high) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    return value < low ? low : (value > high ? high : value);
}

inline int HeldInt(float value, int fallback, int low, int high) {
    if (!std::isfinite(value)) {
        return fallback;
    }
    const float v = std::floor(value + 0.5f);
    return v < static_cast<float>(low) ? low : (v > static_cast<float>(high) ? high : static_cast<int>(v));
}

inline Settings Parse(const char* text) {
    Settings s;
    if (!text) {
        return s;
    }
    float read[7] = {};
    int n = 0;
    const char* at = text;
    while (n < 7 && *at) {
        char* end = nullptr;
        const float value = std::strtof(at, &end);
        if (end == at) {
            ++at;
            continue;
        }
        read[n++] = value;
        at = end;
    }
    const Settings d;
    if (n > 0) s.ratio = Held(read[0], d.ratio, 1.0f, kMostRatio);
    if (n > 1) s.cap = HeldInt(read[1], d.cap, 1, kMostCap);
    if (n > 2) s.minFps = Held(read[2], d.minFps, 0.0f, kMostMinFps);
    if (n > 3) s.minAllies = HeldInt(read[3], d.minAllies, 1, 50);
    if (n > 4) s.wave = HeldInt(read[4], d.wave, 1, kMostWave);
    if (n > 5) s.gap = Held(read[5], d.gap, kLeastGap, kMostGap);
    if (n > 6) s.most = HeldInt(read[6], d.most, 0, kMostMost);
    return s;
}

// --- How many -------------------------------------------------------------------------------

// Who fights near Jin now (people of the tracked rosters, alive, within kNearCm).
struct Count {
    int allies = 0;    // on the hero's team
    int enemies = 0;   // the others, the game's and ours
    int made = 0;      // added in this fight so far
};

inline constexpr float kNearCm = 6000.0f;  // 60 m: the fight around Jin

// How many enemies the fight should have: <ratio> times the allies, at most <cap>. 0 when it
// is not a big battle (fewer than <min allies> allies).
inline int Target(const Settings& s, int allies) {
    if (allies < s.minAllies || allies <= 0) {
        return 0;
    }
    const double want = std::ceil(static_cast<double>(allies) * s.ratio - 1e-6);
    return want >= s.cap ? s.cap : static_cast<int>(want);
}

// How many to add in the next wave: what is missing to the target, no more than a wave, the
// room under the cap, and what is left of the fight's most. Never negative.
inline int Wave(const Settings& s, const Count& c) {
    const int target = Target(s, c.allies);
    int n = target - c.enemies;
    const int room = s.cap - c.enemies;
    const int left = s.most - c.made;
    if (room < n) n = room;
    if (left < n) n = left;
    if (s.wave < n) n = s.wave;
    return n > 0 ? n : 0;
}

// --- When -----------------------------------------------------------------------------------

// The game's frame time, from one game frame to the next (the clock moved), smoothed. A frame
// longer than kLongFrameMs is a pause or a load, not the fight: it is left out. Until
// kWarmFrames frames were seen the rate is not known, and no wave starts.
inline constexpr double kLongFrameMs = 250.0;
inline constexpr int kWarmFrames = 30;
inline constexpr double kSmooth = 0.05;  // about the last 20 frames

struct FrameRate {
    double ms = 0.0;
    int frames = 0;

    void Add(double frameMs) {
        if (!(frameMs > 0.0) || frameMs > kLongFrameMs) {
            return;
        }
        ms = frames == 0 ? frameMs : ms + (frameMs - ms) * kSmooth;
        ++frames;
    }
    double Fps() const { return frames > 0 && ms > 0.0 ? 1000.0 / ms : 0.0; }
    // Room for more people: the game makes at least <min fps> frames a second.
    bool Room(float minFps) const {
        if (!(minFps > 0.0f)) {
            return true;
        }
        return frames >= kWarmFrames && Fps() >= static_cast<double>(minFps);
    }
};

// A new wave: the frame rate has room, and <gap> seconds passed since the last one.
inline bool WaveDue(const Settings& s, const FrameRate& rate, uint64_t nowMs, uint64_t lastWaveMs) {
    if (!rate.Room(s.minFps)) {
        return false;
    }
    return lastWaveMs == 0 || nowMs - lastWaveMs >= static_cast<uint64_t>(s.gap * 1000.0f);
}

// --- Where ----------------------------------------------------------------------------------

// A new member appears where the roster's own people appeared (its entry's place). Of those
// places, the best is out of the player's view and at the edge of the fight: behind or to the
// side of where the head looks, or far away. Score: higher is better; below 0 is in view and
// near. The world is Z-up, in cm; `yaw` is where the head looks, in radians (0 is +X).
inline constexpr float kFarCm = 3500.0f;      // as far as this is "at the edge" even in view
inline constexpr float kNearestCm = 1200.0f;  // nearer than this is never chosen
inline constexpr float kViewHalf = 1.05f;     // 60 degrees each side: what the eyes see

inline float SpotScore(const float spot[3], const float eye[3], float yaw) {
    const float dx = spot[0] - eye[0], dy = spot[1] - eye[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (!std::isfinite(d) || d < kNearestCm) {
        return -1000.0f;
    }
    float off = std::atan2(dy, dx) - yaw;
    while (off > 3.14159265f) off -= 6.2831853f;
    while (off < -3.14159265f) off += 6.2831853f;
    const float angle = std::fabs(off);
    const bool unseen = angle > kViewHalf;
    const bool atEdge = d >= kFarCm;
    // Out of view counts most, then distance (up to 60 m).
    const float dist = (d > kNearCm ? kNearCm : d) / kNearCm;
    if (unseen) {
        return 2.0f + angle + dist;
    }
    if (atEdge) {
        return 1.0f + dist;
    }
    return -1.0f + dist;
}

// Whether a spot of that score may be used now: out of view or at the edge, or any spot that
// is not too near once the wave has waited kWaitInViewMs for a better one ("where possible").
inline constexpr uint64_t kWaitInViewMs = 8000;
inline bool SpotOk(float score, uint64_t waitedMs) {
    if (score >= 1.0f) {
        return true;
    }
    return score > -1000.0f && waitedMs >= kWaitInViewMs;
}

// --- Safety ---------------------------------------------------------------------------------

// A member of ours whose person did not appear in kAppearMs is taken out of the roster again
// (the roster would wait for it to be defeated). After kMostFailures of those in one fight,
// the fight gets no more.
inline constexpr uint64_t kAppearMs = 12000;
inline constexpr int kMostFailures = 3;
// A fight ends when no tracked roster has allies or enemies near Jin for kFightGapMs; the
// next one starts its count again.
inline constexpr uint64_t kFightGapMs = 30000;

}  // namespace tsv::horde
