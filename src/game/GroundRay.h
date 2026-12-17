#pragma once

// Finds the ground under dropped items with the game's own ray function (RE-NOTES.md).
//
// The function uses temporary memory that belongs to its thread, and Jin can be posed on
// any of the game's worker threads. So the pose code only posts questions here. The camera
// update answers them: on its own thread once that thread's scratch stack is there, or on any
// thread where the game has cast a ray itself (RayWatch.h MayCast, bout 239).

#include <cstdint>

#include "game/BladeLayers.h"
#include "game/NativeDrop.h"
#include "game/RayBatch.h"

namespace tsv::feature {
class Feature;
}  // namespace tsv::feature

namespace tsv::groundray {

// 0 the katana, 1 the scabbard, 2 the tanto, 3 its sheath, 4 a piece dropped from the VR menu
// (GearGame.cpp, GearDrop.h: one at a time, the oldest falling piece not yet asked).
inline constexpr int kItems = 5;
inline constexpr int kGearItem = 4;

// base: the game's image. If the game's code is not as expected, nothing is ever cast.
void Install(uintptr_t base);
void Remove();

// Any thread. Only the newest question for each item is kept. Null: there is none. id is
// new for every drop, so that an old answer is never used for a later one.
void Post(int item, uint32_t id, const nativedrop::GroundAsk* ask);

// Any thread. Each answer is given once, with its question.
bool Take(int item, uint32_t id, nativedrop::GroundAsk* ask,
          nativedrop::GroundAnswer* answer);

// The camera update only. Waiting is cheap: use it before finding out what to ignore.
bool Waiting();
// ignore: what the game's own ground check for Jin gives its filter, which leaves him out.
void AnswerAll(uintptr_t ignore);

// The camera update only, first in it: marks its thread as the camera's (RayWatch.h MayCast),
// and once every 10 s while that thread cannot cast (else once a minute) says why the rays
// find nothing (RayWatch.h, bout 234).
void Heartbeat();

// The camera update only: its thread with a scratch stack, or a thread where the game has cast
// a ray itself.
bool CanCast();
// The first thing between two points that a hand can touch, and the way it faces: walls,
// rocks, trees, people and horses, but not grass or water. Not Jin, or what he carries.
bool CastTouch(const float from[3], const float to[3], uintptr_t ignore, float at[3],
               float normal[3]);

// The same for the blade, and the collision part that it was, or 0.
struct BladeHit {
    float at[3] = {};
    float normal[3] = {};
    uintptr_t part = 0;
    int surface = -1;  // its surface type (NativeDrop.h), or -1 if it is not known
};
bool CastBlade(const float from[3], const float to[3], uintptr_t ignore, BladeHit* out);
// The same, and also what others than Jin carry: shields, for example.
bool CastCarried(const float from[3], const float to[3], uintptr_t ignore, uintptr_t jin,
                 BladeHit* out);

// Rays for a thread that may not cast (RayBatch.h, bout 163): a hook at the start of the
// game's ray function casts them on its own thread, when the game has cast there before, and
// before its own ray uses the thread's memory. Each answer has CastBlade's and CastProp's.
// Also the dropped items' questions above (AnswerAll), with the last `ignore` it was given.
bool CanDefer();  // the hook is in
void PostBlade(const raybatch::Ask& ask);
bool TakeBlade(uint32_t id, raybatch::Answer<BladeHit>* out);
// For the log: images cast by the hook, and questions dropped unanswered.
unsigned DeferredCast();
unsigned DeferredDropped();

// What stops the drawn sword (BladeTouch.h): things with any of `mask`'s flags (the hands
// use 0x2), but not people, horses or other animals (it cuts them, RealHit.cpp), not what
// anybody carries (shields and weapons guard in EnemyGuard.h), not Jin, grass or water.
// What has the surface type Body is gone through too, in case a kind of animal is not known.
// `surface` gets the surface type of what is met, or -1 if it is not known.
inline constexpr uint32_t kSolidFlag = 0x2;
// The flags that the game's ground filter for Jin keeps (+0x594F20 needs 1 or 4, RE-NOTES.md):
// a dropped item's rays along its path (weapon_physics.txt) give CastSolid these. The measured
// invisible wall has none of them.
inline constexpr uint32_t kGroundFlags = 0x1 | 0x4;

// What a ray met, for the log (docs/BLADE-TREES.md): the collision entry that the filter was
// given, its flags and its owner's vtable, from the image's base (0: no owner, or not known).
struct Met {
    uintptr_t entry = 0;
    int64_t flags = -1;  // -1: not known
    uintptr_t vtable = 0;
    int type = -1;       // its owner's type number (PropKind.h), -1 if not known
};
// passProps: breakable props (PropKind.h) are gone through, as a cut breaks them.
bool CastSolid(const float from[3], const float to[3], uintptr_t ignore, uint32_t mask,
               float at[3], float normal[3], int* surface, Met* met = nullptr,
               bool passProps = false);

// The type number of a game object (PropKind.h): what the getter at +0x20 of its vtable
// returns, read from the getter's code and not called. -1 if it is not such a getter.
int TypeOf(uintptr_t object);

// The first breakable prop (PropKind.h Breakable) between two points, whatever its flags,
// for prop_hits.txt: its object, and the hit as CastBlade gives it. 0 if none.
uintptr_t CastProp(const float from[3], const float to[3], uintptr_t ignore, BladeHit* out,
                   int* type);

// What the rays above go through, as metal ornaments (RE-NOTES.md): things with none of
// `mask`'s flags, nor grass's (0x200) or water's (0x4), and not people, horses, Jin or what
// anybody carries. Only one of a hard material (contactsparks::Hard) is met: up to two others
// on the way are gone through, and told in `passed` for the log.
struct Passed {
    int count = 0;
    int surface[2] = {-1, -1};
    int64_t flags[2] = {-1, -1};  // -1: not known
};
// rule (the blade, BladeLayers.h): it also stops at what has any of rule->extra's flags
// unless its surface type is soft, and never meets rule->skip's. Null: as above (the hands).
// met and why, if not null: what it stopped at, and why.
bool CastHard(const float from[3], const float to[3], uintptr_t ignore, uint32_t mask,
              float at[3], float normal[3], int* surface, int64_t* flags, Passed* passed,
              const bladelayers::Rule* rule = nullptr, Met* met = nullptr,
              bladelayers::Stop* why = nullptr);

// For the log only (bladeprobe:, docs/BLADE-TREES.md): what is on the way between two points,
// whatever its flags, other than Jin and what he carries. `asked`: the entries that the game
// asked the filter about in one ray that keeps none (up to kAsked, with how many in all).
// `crossed`: up to kCrossed things that a ray that keeps all of them meets, one after the
// other, with their surface types and how far along (cm).
struct Census {
    static constexpr int kAsked = 12;
    static constexpr int kCrossed = 4;
    int askedCount = 0;
    Met asked[kAsked];
    int crossedCount = 0;
    Met crossed[kCrossed];
    int surface[kCrossed] = {-1, -1, -1, -1};
    float along[kCrossed] = {};
};
bool Look(const float from[3], const float to[3], uintptr_t ignore, Census* out);

// The feature table's row (src/feature/Features.cpp, docs/FEATURE-BASE.md P3): its install and removal.
feature::Feature& TableRow();

}  // namespace tsv::groundray
