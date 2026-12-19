#pragma once

#include <cmath>
#include <cstdint>
#include <cstddef>

// Jin's skeleton when it is not the grown man's (docs/FLASHBACK.md). Pure logic, tested in
// tests/hero_rig_selftest.cpp.
//
// The first mission's flashback (young Jin sparring with Lord Shimura under the maple, bout
// 174) plays young Jin with the hero's own pawn class and palette, but his pose job does not
// have the grown Jin's 655 joints. Every edit of the mod's (the head hidden, the arms, the
// legs, the sword) is made for those 655 and was left out, and with it the head the camera
// hangs on: the view fell back to the game's chase camera, and the cutscene POV said "Jin's
// skeleton is not posed".
//
// The view only needs his head. If the other rig keeps the grown one's body chain at its
// start (the hips at 3, the neck at 12, the skull at 17, the head at 18: the face's joints,
// the arms and the rest come after), joint 18 is the head; it is taken only if it looks like
// one: the top of the chain, at a person's height above his root, over his hips. Otherwise the
// view stays the game's, as before. Nothing of the rig is edited.
namespace tsv::herorig {

inline constexpr uint32_t kGrownJoints = 655;  // the grown Jin (CameraProbe.cpp kHeroJoints)
inline constexpr uint32_t kHips = 3;
inline constexpr uint32_t kHead = 18;
inline constexpr uint32_t kChain = kHead + 1;  // joints 0 to 18 are read
inline constexpr float kLowestHeadCm = 70.0f;   // a crouching child's head, at least
inline constexpr float kHighestHeadCm = 210.0f;
inline constexpr float kOverHipsCm = 60.0f;     // the head from the hips, across
inline constexpr float kBelowTopCm = 20.0f;     // the head under the chain's highest joint
// No hidden head on this rig: the eye goes this far in front of his face (along where the
// view faces), out of his skull and hair.
inline constexpr float kEyeForwardCm = 12.0f;

enum class Verdict : uint8_t {
    Grown,     // the grown Jin's 655: the mod's whole body path
    Head,      // another rig whose joint 18 is a head: the view only
    TooFew,    // fewer joints than the chain
    Unread,    // a joint could not be read, or is not a number
    NotAHead,  // joint 18 is not where a head is
};

inline const char* VerdictName(Verdict verdict) {
    switch (verdict) {
    case Verdict::Grown: return "the grown Jin's";
    case Verdict::Head: return "another rig: joint 18 is his head, the view only";
    case Verdict::TooFew: return "too few joints for a head";
    case Verdict::Unread: return "the chain could not be read";
    case Verdict::NotAHead: return "joint 18 is not a head: the view stays the game's";
    }
    return "?";
}

// `count`: the job's joints. `chain`: joints 0 to 18 in his model space (x forward, y left,
// z up, cm, from his root), or null when they could not be read.
inline Verdict Check(uint32_t count, const float (*chain)[3]) {
    if (count == kGrownJoints) {
        return Verdict::Grown;
    }
    if (count < kChain || count > 4096) {
        return Verdict::TooFew;
    }
    if (!chain) {
        return Verdict::Unread;
    }
    float top = -1.0e9f;
    for (uint32_t joint = 0; joint < kChain; ++joint) {
        for (int i = 0; i < 3; ++i) {
            if (!std::isfinite(chain[joint][i]) || std::fabs(chain[joint][i]) > 1000.0f) {
                return Verdict::Unread;
            }
        }
        top = std::fmax(top, chain[joint][2]);
    }
    const float* head = chain[kHead];
    const float* hips = chain[kHips];
    const bool high = head[2] >= kLowestHeadCm && head[2] <= kHighestHeadCm;
    const bool atTop = head[2] >= top - kBelowTopCm && head[2] > hips[2];
    const bool over = std::hypot(head[0] - hips[0], head[1] - hips[1]) <= kOverHipsCm;
    return high && atTop && over ? Verdict::Head : Verdict::NotAHead;
}

// --- Which pose jobs are Jin's (the ping-pong of 2026-12-10) -----------------------------------
//
// The owner, 2026-12-10: "something is causing Jin to ping pong in the headset, like his mesh is
// Z fighting". The log from the fifth world load on (13:49:09): `hero: Jin's skeleton has 650
// joints` and `... 655 joints` every ~10 ms, and the bubble flipping in and out of use several
// times a second. The pose hook takes a job as Jin's by its output (one of his palettes + 0x40).
// The palettes were kept in a ring of four that was never emptied, so after four loads the ring
// held three palettes of worlds gone, and the game's allocator gave one of those addresses to an
// enemy's palette (650 joints): his pose job was taken for Jin's, as "another rig".
//
// Two guards:
//  - PaletteRing: the palettes belong to the pawn they were read from. Another pawn empties the
//    ring; a palette not seen for kPaletteStaleMs is forgotten when a new one comes (two buffers
//    the game alternates are both seen every image, so they stay).
//  - RigFilter: a job of another rig on his palette counts as him (the view on its head) only
//    if it is a known young Jin's rig, the flashback can still be ahead (the spirit start has not
//    stamped the prologue), no grown Jin's job came for kGrownHoldMs, and it came kForeignJobs
//    times in a row. A grown Jin's job always wins at once.

inline constexpr size_t kPaletteSlots = 4;
inline constexpr uint64_t kPaletteStaleMs = 1000;

struct PaletteRing {
    uintptr_t pawn = 0;
    uintptr_t palette[kPaletteSlots] = {};
    uint64_t seen[kPaletteSlots] = {};
    size_t next = 0;

    enum class Change : uint8_t {
        Known,    // already in the ring: only its time is new
        Added,    // a new palette for the same pawn
        NewPawn,  // another pawn: the ring was emptied for it
    };

    // The palette `palette` was read from Jin's pawn `pawn` at `nowMs`. `forgotten`, if given,
    // gets how many palettes were dropped.
    Change Remember(uintptr_t newPawn, uintptr_t newPalette, uint64_t nowMs,
                    int* forgotten = nullptr) {
        int dropped = 0;
        Change change = Change::Added;
        if (newPawn != pawn) {
            for (size_t i = 0; i < kPaletteSlots; ++i) {
                dropped += palette[i] != 0;
                palette[i] = 0;
                seen[i] = 0;
            }
            pawn = newPawn;
            next = 0;
            change = Change::NewPawn;
        } else {
            for (size_t i = 0; i < kPaletteSlots; ++i) {
                if (palette[i] == newPalette) {
                    seen[i] = nowMs;
                    if (forgotten) *forgotten = 0;
                    return Change::Known;
                }
            }
            for (size_t i = 0; i < kPaletteSlots; ++i) {
                if (palette[i] && nowMs - seen[i] >= kPaletteStaleMs) {
                    palette[i] = 0;
                    seen[i] = 0;
                    ++dropped;
                }
            }
        }
        size_t slot = kPaletteSlots;
        for (size_t i = 0; i < kPaletteSlots && slot == kPaletteSlots; ++i) {
            if (!palette[(next + i) % kPaletteSlots]) slot = (next + i) % kPaletteSlots;
        }
        if (slot == kPaletteSlots) slot = next % kPaletteSlots;  // four fresh ones: the oldest
        palette[slot] = newPalette;
        seen[slot] = nowMs;
        next = (slot + 1) % kPaletteSlots;
        if (forgotten) *forgotten = dropped;
        return change;
    }

    bool Holds(uintptr_t p) const {
        if (!p) return false;
        for (const uintptr_t known : palette) {
            if (known == p) return true;
        }
        return false;
    }
};

inline constexpr uint32_t kYoungJoints = 634;  // young Jin in the training flashback (bout 253)
inline constexpr uint64_t kGrownHoldMs = 500;
inline constexpr int kForeignJobs = 10;

enum class Use : uint8_t {
    Grown,    // the grown Jin's job: the mod's whole body path
    Foreign,  // young Jin's: the view on his head only (Check decides if it is a head)
    Ignore,   // not taken as Jin's: nothing published, nothing edited
    Mapped,   // the worn model's rig, mapped by name (RigMap.h): the whole body path on a copy in his order
};

inline const char* UseName(Use use) {
    switch (use) {
    case Use::Grown: return "the grown Jin";
    case Use::Foreign: return "young Jin (the view only)";
    case Use::Ignore: return "ignored";
    case Use::Mapped: return "the worn model's rig by name (the whole body)";
    }
    return "?";
}

struct RigFilter {
    uint64_t lastGrownMs = 0;
    bool grownSeen = false;
    int foreignRun = 0;
    Use state = Use::Grown;  // what the view goes by, Grown, Mapped or Foreign
    uint64_t ignored = 0;    // jobs ignored since the last change of `state`

    // One pose job on Jin's palette: `count` joints, at `nowMs`. `flashbackAhead`: the training
    // flashback can still be played in this world. `mapped`: the joint count of the worn model's
    // rig when it is mapped by name and usable (RigMap.h Usable; 0 none): its jobs are the body's as
    // the grown Jin's are (never 655 or young Jin's 634). Returns what to do with this job;
    // `changed`, if given, is set when the state changed with it.
    Use Note(uint32_t count, uint64_t nowMs, bool flashbackAhead, bool* changed = nullptr, uint32_t mapped = 0) {
        const Use before = state;
        Use use = Use::Ignore;
        const bool mappedJob = mapped != 0 && mapped != kGrownJoints && mapped != kYoungJoints && count == mapped;
        if (count == kGrownJoints || mappedJob) {
            lastGrownMs = nowMs;
            grownSeen = true;
            foreignRun = 0;
            state = mappedJob ? Use::Mapped : Use::Grown;
            use = state;
        } else if (!flashbackAhead || count != kYoungJoints ||
                   (grownSeen && nowMs - lastGrownMs < kGrownHoldMs)) {
            foreignRun = 0;
        } else if (state == Use::Foreign || ++foreignRun >= kForeignJobs) {
            state = Use::Foreign;
            use = Use::Foreign;
        }
        if (use == Use::Ignore) ++ignored;
        const bool change = state != before;
        if (change) ignored = 0;
        if (changed) *changed = change;
        return use;
    }
};

}  // namespace tsv::herorig
