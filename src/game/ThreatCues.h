#pragma once

#include <cstdint>

// The sources of the peripheral cues (xr/PeripheralCues.h, docs/HUD-PERIPHERAL-CUES.md 6.3), from
// the hooks that already read them. The hooks only store (atomics); the headset's thread takes a
// snapshot once a frame, with each source's place in the world from guarded reads.
namespace tsv::threatcues {

inline constexpr int kSeenSlots = 8;
inline constexpr int kWindowSlots = 8;
inline constexpr int kArrowSlots = 32;  // ArrowDeflect.cpp kTracked
inline constexpr int kMostAttackers = 16;

// The AI's threads (SneakNotice.cpp OnRate): an onlooker's awareness meter of the samurai filled to
// `meter` (0 to 1). Only fills come here (a drain does not), so a glow fades by itself.
void NoteSeen(uintptr_t who, float meter);
// The game's thread (RealHit.cpp OnWindow): an enemy's weapon's hit window opened.
void NoteWindow(uintptr_t owner);
// The game's thread (HitLog.cpp OnDamage): a hit with damage on the samurai, by `by` (0: none).
void NoteHitOnJin(uintptr_t by);
// The camera's thread (ArrowDeflect.cpp Follow): the arrow in slot `slot` (the object `object`)
// flies at the samurai, now at `place` (cm), landing in `eta` s.
void NoteArrow(int slot, uintptr_t object, const float place[3], float eta);

// One source, where it is now.
struct Source {
    uintptr_t who = 0;
    float at[3] = {};    // cm, the game's space: feet for a person, the arrow itself
    float value = 0.0f;  // seen: the meter; arrows: s to land
    bool edge = false;   // attackers: his hit window opened since the last snapshot
};

struct Snapshot {
    bool jin = false;  // the samurai read
    float jinAt[3] = {};
    float health = 0.0f;
    float most = 0.0f;
    int seen = 0;
    Source seenBy[kSeenSlots];  // filled within the last 250 ms
    int attackers = 0;
    Source attacker[kMostAttackers];  // the game's ring of attacks on him (not waiting), and
                                      // hit windows opened within 300 ms, within 8 m
    int arrows = 0;
    Source arrow[kArrowSlots];  // noted within the last 100 ms
    // The attacker of the last hit with damage, when it was noted (GetTickCount64), and where he
    // is (if he could be read).
    uintptr_t hitBy = 0;
    uint64_t hitTick = 0;
    bool hitByRead = false;
    float hitByAt[3] = {};
};

// The headset's thread, once a frame: the sources as they are now (`now`: GetTickCount64).
void Take(Snapshot* out, uint64_t now);

}  // namespace tsv::threatcues
