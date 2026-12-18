#include "game/EnemyWeaponProbeGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/DeathProbe.h"
#include "game/WeaponTypes.h"

namespace tsv::enemyweapons {
namespace {

using deathprobe::kDrawn;
using deathprobe::kHolder;
using deathprobe::kHolderOwner;
using deathprobe::kItemCount;
using deathprobe::kItems;
using deathprobe::kLifeState;
using deathprobe::kPalette;
using deathprobe::kPlace;

constexpr float kAwayCm = 5000.0f;  // Jin this far from a weapon, then back: "after Jin was away"
constexpr float kTakeDropCm = 10000.0f;  // `take`: followed until gone, or Jin this far from it
constexpr int32_t kRightHand = 632;  // an enemy's joints (research 1.2: every drawn melee weapon)
constexpr int32_t kLeftHand = 634;   // the bow, the shield
constexpr uintptr_t kFacing = 0x150;  // a person's matrix: its first row is where he faces

uintptr_t g_base = 0;
std::atomic<bool> g_installed{false};
bool g_cleanupKnown = false;  // the game's cleanup code is as read (Install)
std::mutex g_lock;
Switch g_switch;  // g_lock
bool g_said = false;

// No C++ objects here: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    return Read(address, out, sizeof(T));
}

double Seconds() {
    static const double period = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return 1.0 / static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart) * period;
}

float Apart(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

bool IsWeaponObject(uintptr_t thing) {
    uintptr_t vtable = 0;
    return ReadValue(thing, &vtable) && vtable == g_base + kWeaponVtable;
}

// What is known of a weapon at its owner's death.
struct Followed {
    bool on = false;
    uintptr_t weapon = 0, owner = 0;
    int32_t archetype = -1;
    double start = 0.0, lastLine = 0.0;
    int32_t type = -1;
    float low[4] = {}, high[4] = {};
    float length = NAN;
    Class cls = Class::Other;
    bool drawn = false;
    Life life;
    bool fullSaid = false;
    float farthest = 0.0f;
    bool awaySaid = false;
    float place[3] = {NAN, NAN, NAN};
    float axis[3] = {0.0f, 0.0f, 1.0f};
    float frame[16] = {};
    bool frameKnown = false;
    Hold hold;  // `probe`: Jin's hold on it
    // `keep` (2026-12-12): the game's cleanup entry's deadline moved; said once each way.
    bool keptSaid = false;
    bool keepOverSaid = false;
    bool notListedSaid = false;
    float keptTo = -1.0f;  // s after the death it was last kept to
    double keepLook = -10.0;  // when its entry was last looked at (twice a second)
};
Followed g_followed[kMostFollowed];

// Taken by Jin (SetTaken, any thread).
// One in each hand and one in each slot (back_slot.txt, BackSlot.h: a weapon's, a shield's),
// and those of them still to fall (ForeignWeaponGame.cpp g_dropping).
std::mutex g_takenLock;
uintptr_t g_taken[8] = {};  // g_takenLock
bool IsTaken(uintptr_t w) {
    std::lock_guard guard(g_takenLock);
    for (const uintptr_t t : g_taken) {
        if (w != 0 && t == w) return true;
    }
    return false;
}

struct Watched {
    uintptr_t person = 0;
    int life = -1;
    int32_t archetype = -1;
    uint64_t seen = 0;
    Carried carried;      // bout 308: his weapon objects seen while he lives
    uint64_t noted = 0;   // when they were last read
};
Watched g_watched[64];
uint64_t g_lastScan = 0;
bool g_wasOn = false;

// The published loose ones, for the pull (any thread).
std::mutex g_looseLock;
Loose g_loose[kMostFollowed];  // g_looseLock
int g_looseCount = 0;
uint64_t g_looseTick = 0;  // g_looseLock: when the list was last made
enemyweapons::FollowedBlade g_seen[kMostFollowed];  // g_looseLock: every followed one (AllFollowed)
int g_seenCount = 0;

bool ReadLook(uintptr_t w, Look* l) {
    *l = Look{};
    if (!IsWeaponObject(w)) return false;
    l->readable = true;
    ReadValue(w + kParent, &l->parent);
    int32_t kind = -1;
    if (ReadValue(w + kMotionKind, &kind)) l->kind = kind;
    float m[16];
    if (Read(w + kMatrix, m, sizeof(m))) {
        l->place[0] = m[12];
        l->place[1] = m[13];
        l->place[2] = m[14];
    }
    float v[3];
    if (Read(w + kLinear, v, sizeof(v))) l->speed = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    return true;
}

// The full line, once it is loose: everything E1-E3 need about it.
void SayFull(Followed& f, float t, uintptr_t jin) {
    f.fullSaid = true;
    const uintptr_t w = f.weapon;
    uintptr_t def = 0, parent = 0, parts = 0;
    int32_t group = 0, joint = -1, partCount = 0, kind = -1, window = 0;
    uint8_t attached = 0;
    float m[16] = {}, scale[3] = {}, turn[4] = {}, local[3] = {}, v[3] = {}, spin[3] = {};
    ReadValue(w + kDef, &def);
    const bool groupRead = ReadValue(def + kDefGroup, &group);
    ReadValue(w + kParent, &parent);
    ReadValue(w + kJoint, &joint);
    ReadValue(w + kAttached, &attached);
    Read(w + kLocalScale, scale, sizeof(scale));
    Read(w + kLocalTurn, turn, sizeof(turn));
    Read(w + kLocalPlace, local, sizeof(local));
    Read(w + kMatrix, m, sizeof(m));
    Read(w + kLinear, v, sizeof(v));
    Read(w + kAngular, spin, sizeof(spin));
    ReadValue(w + kParts, &parts);
    ReadValue(w + kPartCount, &partCount);
    ReadValue(w + kMotionKind, &kind);
    ReadValue(w + kHitWindow, &window);
    float jinAt[3] = {}, handle[3] = {m[12], m[13], m[14]};
    const float fromJin = jin && Read(jin + kPlace, jinAt, sizeof(jinAt)) ? Apart(handle, jinAt) : NAN;
    for (int k = 0; k < 3; ++k) {
        f.place[k] = handle[k];
        f.axis[k] = m[8 + k];
    }
    Log("%s: %llX of %llX (archetype %d), %s: type %d (%s, %s), box %.0f..%.0f along its blade (%.0f "
        "cm long); its handle (the origin) at %.0f %.0f %.0f, %.0f cm from Jin; blade way %.2f %.2f %.2f, "
        "X %.2f %.2f %.2f; parent %llX, joint %d, attached %u, local scale %.2f %.2f %.2f, turn %.3f %.3f "
        "%.3f %.3f, place %.1f %.1f %.1f; drop group %s%d%s; %d collision part(s) at %llX; motion kind "
        "%d; moving %.0f cm/s, spin %.1f rad/s; hit window %d; let go at %.2f s, Dynamic at %.2f s",
        kName, static_cast<unsigned long long>(w), static_cast<unsigned long long>(f.owner), f.archetype,
        f.drawn ? "his drawn weapon" : "one of his things", f.type, TypeName(f.type), ClassName(f.cls),
        f.low[2], f.high[2], f.length, handle[0], handle[1], handle[2], fromJin, m[8], m[9], m[10], m[0],
        m[1], m[2], static_cast<unsigned long long>(parent), joint, attached, scale[0], scale[1], scale[2],
        turn[0], turn[1], turn[2], turn[3], local[0], local[1], local[2], groupRead ? "" : "NOT read ",
        group, groupRead && group == -1 ? " (-1: the game despawns it at the drop)" : "", partCount,
        static_cast<unsigned long long>(parts), kind, std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]),
        std::sqrt(spin[0] * spin[0] + spin[1] * spin[1] + spin[2] * spin[2]), window, f.life.letGo(),
        f.life.dynamic());
    (void)t;
}

// `probe`: a joint of his in the weapon's frame, as text ("joint 632 at x y z, N cm from the butt
// (P%)"), or why not.
void JointIn(uintptr_t palette, int32_t joint, const float m[16], const float low[4], const float high[4],
             char* out, size_t size) {
    float jm[16], rel[16];
    if (joint < 0 || joint >= 2048 || !Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40, jm, sizeof(jm)) ||
        !HandInWeapon(jm, m, rel)) {
        std::snprintf(out, size, "joint %d NOT read", joint);
        return;
    }
    std::snprintf(out, size, "joint %d at %.1f %.1f %.1f (%.0f cm from the butt, %.0f%% of it; its X %.2f %.2f %.2f)",
                  joint, rel[12], rel[13], rel[14], FromButt(rel[14], low[2], high[2]),
                  100.0f * AlongShare(rel[14], low[2], high[2]), rel[0], rel[1], rel[2]);
}

// `probe` (MORE-WEAPONS P0): a followed weapon at its owner's death: the box on all three axes,
// his hands along it, and a shield's face.
void SayProbe(uintptr_t person, uintptr_t palette, uintptr_t w, int32_t type, int32_t joint, bool drawn,
              const float low[4], const float high[4], const float m[16]) {
    const Axes a = AxesOf(low, high);
    const weapontypes::Row* row = weapontypes::Find(type);
    char right[160], left[160], hung[160];
    JointIn(palette, kRightHand, m, low, high, right, sizeof(right));
    JointIn(palette, kLeftHand, m, low, high, left, sizeof(left));
    JointIn(palette, joint, m, low, high, hung, sizeof(hung));
    Log("%s probe: %llX type %d (%s, the game's %s, %s)%s: box X %.1f..%.1f Y %.1f..%.1f Z %.1f..%.1f "
        "(%.1f x %.1f x %.1f cm; thin %c, long %c); his right hand %s; his left hand %s; it hangs on %s",
        kName, static_cast<unsigned long long>(w), type, TypeName(type), weapontypes::GameNameOf(type),
        row ? weapontypes::KindName(row->kind) : "unknown", drawn ? " DRAWN" : "", low[0], high[0], low[1],
        high[1], low[2], high[2], a.size[0], a.size[1], a.size[2], AxisName(a.thin), AxisName(a.longest),
        right, left, hung);
    if (!weapontypes::IsShield(type)) return;
    float facing[3] = {NAN, NAN, NAN};
    Read(person + kFacing, facing, sizeof(facing));
    const int k = a.thin;
    const float cosine = FaceCosine(m, k, facing);
    Log("%s probe: shield %llX (type %d, %s): its face is across %c, which points %.2f %.2f %.2f in the "
        "world; his facing %.2f %.2f %.2f; cosine %.2f (%s)",
        kName, static_cast<unsigned long long>(w), type, TypeName(type), AxisName(k),
        k >= 0 ? m[k * 4] : NAN, k >= 0 ? m[k * 4 + 1] : NAN, k >= 0 ? m[k * 4 + 2] : NAN, facing[0],
        facing[1], facing[2], cosine,
        !std::isfinite(cosine) ? "not known" : cosine > 0.5f ? "+ faces out, with him"
                                : cosine < -0.5f              ? "- faces out, + toward him"
                                                              : "sideways at the death");
}

// `keep` (2026-12-12): the game's cleanup entry of `w` (EnemyWeaponProbe.h kCleanup), its address,
// or 0 when it is in neither list.
uintptr_t CleanupEntryOf(uintptr_t w) {
    if (!g_cleanupKnown) return 0;
    const uintptr_t mgr = g_base + kCleanup;
    for (uintptr_t list : kCleanupListOffsets) {
        uintptr_t entries = 0;
        int32_t count = 0;
        if (!ReadValue(mgr + list, &entries) || !ReadValue(mgr + list + 8, &count) || count <= 0 ||
            count > kMostCleanupEntries || entries < 0x10000) {
            continue;
        }
        for (int32_t i = 0; i < count; ++i) {
            uintptr_t thing = 0;
            const uintptr_t e = entries + static_cast<uintptr_t>(i) * kCleanupEntry;
            if (ReadValue(e, &thing) && thing == w) return e;
        }
    }
    return 0;
}
bool WriteInt(uintptr_t address, int32_t v) {
    if (address < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile int32_t*>(address) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// His things now (the holder's list, and the drawn one if it is not in it): how many, into
// `things`; `drawn` his drawn one. -1 when his holder cannot be read.
int ThingsOf(uintptr_t person, uintptr_t* things, int most, uintptr_t* drawn) {
    uintptr_t holder = 0, owner = 0, items = 0;
    int32_t count = 0;
    *drawn = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + kHolderOwner, &owner) || owner != person) {
        return -1;
    }
    ReadValue(holder + kDrawn, drawn);
    int n = 0;
    if (ReadValue(holder + kItems, &items) && ReadValue(holder + kItemCount, &count) && count > 0 &&
        count <= kMostThings) {
        for (int32_t i = 0; i < count && n < most; ++i) {
            uintptr_t t = 0;
            if (ReadValue(items + static_cast<uintptr_t>(i) * 8, &t) && t >= 0x10000) things[n++] = t;
        }
    }
    bool drawnListed = false;
    for (int i = 0; i < n; ++i) drawnListed = drawnListed || things[i] == *drawn;
    if (*drawn >= 0x10000 && !drawnListed && n < most) things[n++] = *drawn;
    return n;
}

int32_t TypeOf(uintptr_t w) {
    uintptr_t def = 0;
    int32_t type = -1;
    return ReadValue(w + kDef, &def) && ReadValue(def + kDefType, &type) ? type : -1;
}

// Bout 308: his weapon objects while he lives (Carried), so those the game's finisher takes out
// of his list before his death are still known at it.
void NoteCarried(Watched& w) {
    uintptr_t things[kMostThings + 1], drawn = 0;
    const int n = ThingsOf(w.person, things, kMostThings + 1, &drawn);
    for (int i = 0; i < n; ++i) {
        if (!IsWeaponObject(things[i])) continue;
        const int32_t type = TypeOf(things[i]);
        if (ClassOfType(type, NAN) == Class::Other && things[i] != drawn) continue;  // bows and such
        w.carried.Note(things[i], type);
    }
}

// At his death: each weapon object among his things, with the game's grip (the joint it hangs on
// relative to the weapon). `carried`: what he was seen with while he lived (bout 308).
void Snapshot(uintptr_t person, int32_t archetype, const Switch& sw, double now, const Carried& carried) {
    uintptr_t holder = 0, owner = 0, items = 0, drawn = 0, palette = 0;
    int32_t count = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + kHolderOwner, &owner) || owner != person) {
        Log("%s: %llX died: his things NOT read (holder +0x9C8)", kName, static_cast<unsigned long long>(person));
        return;
    }
    ReadValue(holder + kDrawn, &drawn);
    ReadValue(person + kPalette, &palette);
    (void)items;
    (void)count;
    uintptr_t things[kMostThings + 1 + kMostCarried];
    int n = ThingsOf(person, things, kMostThings + 1, &drawn);
    if (n < 0) n = 0;
    const int listed = n;
    // Bout 308: the weapons he carried that left his list before his death (the game's finisher
    // or backstab takes his drawn weapon and his shield out of it): followed too, if each is
    // still the same weapon object (its vtable and its type).
    uintptr_t left[kMostCarried];
    int32_t leftTypes[kMostCarried];
    const int leftCount = LeftBefore(carried, things, listed, left, leftTypes, kMostCarried);
    for (int i = 0; i < leftCount; ++i) {
        const bool same = IsWeaponObject(left[i]) && TypeOf(left[i]) == leftTypes[i];
        Log("%s: %llX (type %d, %s) carried by %llX left his list before his death: %s", kName,
            static_cast<unsigned long long>(left[i]), leftTypes[i], TypeName(leftTypes[i]),
            static_cast<unsigned long long>(person),
            same ? "still his weapon object, FOLLOWED (a finisher's drop)" : "gone (not the same object): not followed");
        if (same) things[n++] = left[i];
    }
    char seen[400] = "";
    size_t used = 0;
    int followed = 0;
    for (int i = 0; i < n; ++i) {
        const uintptr_t w = things[i];
        if (!IsWeaponObject(w)) continue;
        uintptr_t def = 0;
        int32_t type = -1, joint = -1;
        float low[4] = {}, high[4] = {}, m[16] = {};
        ReadValue(w + kDef, &def);
        ReadValue(def + kDefType, &type);
        Read(def + kDefBox, low, sizeof(low));
        Read(def + kDefBox + 0x10, high, sizeof(high));
        Read(w + kMatrix, m, sizeof(m));
        ReadValue(w + kJoint, &joint);
        const float length = BoxLength(low, high);
        const Class cls = ClassOfType(type, length);
        // The game's grip: the joint it hangs on, in the weapon's frame.
        char grip[160] = "no joint";
        float jm[16];
        if (joint >= 0 && joint < 2048 &&
            Read(palette + static_cast<uintptr_t>(joint + 1) * 0x40, jm, sizeof(jm))) {
            float rel[16];
            if (HandInWeapon(jm, m, rel)) {
                std::snprintf(grip, sizeof(grip), "joint %d at %.1f %.1f %.1f in its frame (its X %.2f %.2f %.2f)",
                              joint, rel[12], rel[13], rel[14], rel[0], rel[1], rel[2]);
            }
        }
        const int k = std::snprintf(seen + used, sizeof(seen) - used, "%s%llX type %d (%s, %.0f cm)%s%s; %s",
                                    used ? " | " : "", static_cast<unsigned long long>(w), type, TypeName(type),
                                    length, w == drawn ? " DRAWN" : "", i >= listed ? " LEFT HIS LIST" : "", grip);
        used += k > 0 ? static_cast<size_t>(k) : 0;
        if (used >= sizeof(seen)) used = sizeof(seen) - 1;
        if (cls == Class::Other && w != drawn) continue;  // bows and such: listed, not followed
        int active = 0;
        for (const Followed& f : g_followed) active += f.on ? 1 : 0;
        Followed* slot = nullptr;
        for (Followed& f : g_followed) {
            if (f.on && f.weapon == w) slot = &f;  // already followed
        }
        if (slot) continue;
        if (active >= sw.most && (sw.take || sw.probe)) {
            // `take` and `probe` keep them until they are gone: the oldest one not in Jin's hand
            // makes room.
            Followed* oldest = nullptr;
            for (Followed& f : g_followed) {
                if (f.on && !IsTaken(f.weapon) && (!oldest || f.start < oldest->start)) oldest = &f;
            }
            if (oldest) {
                Log("%s: %llX (type %d) no longer followed: the oldest, for a new death", kName,
                    static_cast<unsigned long long>(oldest->weapon), oldest->type);
                *oldest = Followed{};
                --active;
            }
        }
        if (active >= sw.most) continue;
        for (Followed& f : g_followed) {
            if (!f.on) {
                slot = &f;
                break;
            }
        }
        if (!slot) continue;
        *slot = Followed{};
        slot->on = true;
        slot->weapon = w;
        slot->owner = person;
        slot->archetype = archetype;
        slot->start = now;
        slot->lastLine = now;
        slot->type = type;
        std::memcpy(slot->low, low, sizeof(low));
        std::memcpy(slot->high, high, sizeof(high));
        slot->length = length;
        slot->cls = cls;
        slot->drawn = w == drawn;
        ++followed;
        if (sw.probe) SayProbe(person, palette, w, type, joint, w == drawn, low, high, m);
    }
    Log("%s: %llX (archetype %d) died with %d thing(s), drawn %llX; weapon objects: %s; %d followed", kName,
        static_cast<unsigned long long>(person), archetype, n, static_cast<unsigned long long>(drawn),
        used ? seen : "none", followed);
}

void Publish(const Switch& sw) {
    Loose list[kMostFollowed];
    int n = 0;
    enemyweapons::FollowedBlade seen[kMostFollowed];
    int seenCount = 0;
    for (const Followed& f : g_followed) {
        if (!f.on || f.life.Gone() || !std::isfinite(f.place[0] + f.place[1] + f.place[2])) continue;
        enemyweapons::FollowedBlade& s = seen[seenCount++];
        s.weapon = f.weapon;
        s.owner = f.owner;
        s.type = f.type;
        s.cls = f.cls;
        s.loose = f.life.Loose();
        s.taken = IsTaken(f.weapon);
        std::memcpy(s.place, f.place, sizeof(s.place));
    }
    for (const Followed& f : g_followed) {
        if (!sw.pull || !f.on || !f.life.Loose() || !Pullable(f.cls) || !std::isfinite(f.place[0]) ||
            IsTaken(f.weapon)) {
            continue;
        }
        Loose& l = list[n++];
        l.weapon = f.weapon;
        l.type = f.type;
        l.cls = f.cls;
        for (int k = 0; k < 3; ++k) {
            l.from[k] = f.place[k] - f.axis[k] * 10.0f;
            l.to[k] = f.place[k] + f.axis[k] * 10.0f;
        }
        std::memcpy(l.frame, f.frame, sizeof(l.frame));
        if (!f.frameKnown) {
            for (int k = 0; k < 16; ++k) l.frame[k] = NAN;
        }
        l.low = f.low[2];
        l.high = f.high[2];
    }
    std::lock_guard guard(g_looseLock);
    std::memcpy(g_loose, list, sizeof(Loose) * static_cast<size_t>(n));
    g_looseCount = n;
    g_looseTick = GetTickCount64();
    std::memcpy(g_seen, seen, sizeof(seen[0]) * static_cast<size_t>(seenCount));
    g_seenCount = seenCount;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    // `keep`: the game's cleanup code as read (EnemyWeaponProbe.h kCleanup), else nothing is kept.
    uint8_t clockBytes[sizeof(kTickClockBytes)] = {}, compareBytes[sizeof(kTickCompareBytes)] = {};
    g_cleanupKnown = base && Read(base + kTickClockRead, clockBytes, sizeof(clockBytes)) &&
                     Read(base + kTickCompare, compareBytes, sizeof(compareBytes)) &&
                     std::memcmp(clockBytes, kTickClockBytes, sizeof(clockBytes)) == 0 &&
                     std::memcmp(compareBytes, kTickCompareBytes, sizeof(compareBytes)) == 0;
    Log("%s: the game's cleanup of dropped things %s (+0x%X, its clock +0x%X)", kName,
        g_cleanupKnown ? "found: `keep` moves a dropped weapon's deadline" : "NOT as read: `keep` keeps nothing",
        kCleanup, kCleanupClock);
    g_installed.store(true, std::memory_order_release);
}

void Remove() {
    g_installed.store(false, std::memory_order_release);
    std::lock_guard guard(g_looseLock);
    g_looseCount = 0;
    g_seenCount = 0;
}

void SetFile(bool exists, const std::string& text) {
    const Switch next = ParseSwitch(exists, text);
    std::lock_guard guard(g_lock);
    if (g_said && next == g_switch) return;
    g_said = true;
    g_switch = next;
    char words[2048];  // 2026-12-16: the shield spin and the shield bash's words too (2026-12-18: the brace)
    DescribeSwitch(next, words, sizeof(words));
    Log("%s: %s%s", kName, words, exists ? " (enemy_weapons.txt)" : " (no enemy_weapons.txt)");
}

Switch Current() {
    std::lock_guard guard(g_lock);
    return g_switch;
}

void Step(uintptr_t jin) {
    if (!g_installed.load(std::memory_order_acquire)) return;
    const Switch sw = Current();
    if (!sw.on) {
        if (g_wasOn) {
            g_wasOn = false;
            for (Followed& f : g_followed) f = Followed{};
            for (Watched& w : g_watched) w = Watched{};
            Publish(sw);
        }
        return;
    }
    g_wasOn = true;
    const double now = Seconds();
    const uint64_t tick = GetTickCount64();
    if (tick - g_lastScan >= 200) {
        g_lastScan = tick;
        debugtools::NearFoe foes[48];
        const int n = debugtools::AllFoesNear(foes, 48, sw.range, nullptr);
        for (int i = 0; i < n; ++i) {
            const uintptr_t p = foes[i].who;
            if (!p) continue;
            Watched* free = nullptr;
            bool known = false;
            for (Watched& w : g_watched) {
                if (w.person == p) {
                    w.seen = tick;
                    known = true;
                    break;
                }
                if (!w.person && !free) free = &w;
            }
            if (!known && free) {
                int32_t life = -1;
                free->person = p;
                free->seen = tick;
                free->archetype = foes[i].archetype;
                free->life = ReadValue(p + kLifeState, &life) ? life : -1;
            }
        }
    }
    for (Watched& w : g_watched) {
        if (!w.person) continue;
        int32_t life = -1;
        if (!ReadValue(w.person + kLifeState, &life)) {
            w = Watched{};
            continue;
        }
        if (life != w.life) {
            if (life >= 2 && w.life >= 0 && w.life < 2) Snapshot(w.person, w.archetype, sw, now, w.carried);
            w.life = life;
        }
        if (life >= 0 && life < 2 && tick - w.noted >= 100) {
            w.noted = tick;
            NoteCarried(w);
        }
        if (life >= 2 || tick - w.seen > 5000) w = Watched{};
    }
    float jinAt[3] = {};
    const bool jinKnown = jin && Read(jin + kPlace, jinAt, sizeof(jinAt));
    for (Followed& f : g_followed) {
        if (!f.on) continue;
        const float t = static_cast<float>(now - f.start);
        Look l;
        ReadLook(f.weapon, &l);
        // In Jin's hand (E3 `take`): only whether it is still there; its life resumes once it
        // is let go.
        const bool taken = IsTaken(f.weapon);
        const Event e = taken ? (l.readable ? Event::None : f.life.Update(t, l)) : f.life.Update(t, l);
        if (sw.probe) {
            const float since = f.hold.since();
            switch (f.hold.Update(t, taken, l.readable)) {
                case HoldEvent::Taken:
                    Log("%s: %llX (type %d, %s) taken by Jin at %.1f s", kName, static_cast<unsigned long long>(f.weapon),
                        f.type, TypeName(f.type), t);
                    break;
                case HoldEvent::StillMine:
                    Log("%s: %llX (type %d) still mine at %.1f s (held since %.1f s)", kName,
                        static_cast<unsigned long long>(f.weapon), f.type, t, f.hold.since());
                    break;
                case HoldEvent::LetGo:
                    Log("%s: %llX (type %d) let go by Jin at %.1f s, after %.1f s held", kName,
                        static_cast<unsigned long long>(f.weapon), f.type, t, f.hold.last());
                    break;
                case HoldEvent::GoneWhileHeld:
                    Log("%s: %llX (type %d, %s) GONE while held at %.1f s (held since %.1f s)", kName,
                        static_cast<unsigned long long>(f.weapon), f.type, TypeName(f.type), t, since);
                    break;
                default: break;
            }
        }
        if (l.readable && std::isfinite(l.place[0])) std::memcpy(f.place, l.place, sizeof(f.place));
        float m[16];
        if (l.readable && Read(f.weapon + kMatrix, m, sizeof(m))) {
            for (int k = 0; k < 3; ++k) f.axis[k] = m[8 + k];
            std::memcpy(f.frame, m, sizeof(m));
            f.frameKnown = true;
        }
        if ((e == Event::LetGo || e == Event::Dynamic) && !f.fullSaid) SayFull(f, t, jin);
        // `keep` (2026-12-12): its deadline in the game's cleanup moved to `keep` s after the
        // death (30 s ahead while in a hand); then the game's own rule.
        if (l.readable && (f.life.Loose() || taken) && sw.keep > 0.0f && g_cleanupKnown &&
            now - f.keepLook >= 0.5) {
            f.keepLook = now;
            int32_t clock = 0, deadline = 0;
            const uintptr_t entry = CleanupEntryOf(f.weapon);
            if (entry && ReadValue(g_base + kCleanupClock, &clock) && ReadValue(entry + kEntryDeadline, &deadline)) {
                const KeepPlan plan = PlanKeep(clock, deadline, t, sw.keep, taken);
                if (plan.extend && WriteInt(entry + kEntryDeadline, plan.deadline)) {
                    const float to = t + SecondsTo(clock, plan.deadline);
                    if (!f.keptSaid) {
                        f.keptSaid = true;
                        Log("%s: KEPT %llX (type %d, %s): the game's cleanup had it due %.1f s after the death; "
                            "now %.0f s (keep %.0f%s)",
                            kName, static_cast<unsigned long long>(f.weapon), f.type, TypeName(f.type),
                            t + SecondsTo(clock, deadline), to, sw.keep, taken ? ", in a hand" : "");
                    }
                    f.keptTo = to;
                } else if (!plan.within && f.keptSaid && !f.keepOverSaid) {
                    f.keepOverSaid = true;
                    Log("%s: %llX (type %d) keep over at %.0f s: the game's own cleanup has it now (once out of "
                        "sight or far away)",
                        kName, static_cast<unsigned long long>(f.weapon), f.type, t);
                }
            } else if (!entry && !f.notListedSaid && f.life.Loose()) {
                f.notListedSaid = true;
                Log("%s: %llX (type %d) is in neither of the game's cleanup lists: nothing to keep", kName,
                    static_cast<unsigned long long>(f.weapon), f.type);
            }
        }
        if (e == Event::Rest || e == Event::Moved || e == Event::Gone) {
            char kept[96] = "";
            if (e == Event::Gone && f.keptSaid) {
                std::snprintf(kept, sizeof(kept), " (the game cleared it; kept to %.0f s)", f.keptTo);
            }
            Log("%s: %llX (type %d, of %llX) %s at %.2f s%s%s", kName, static_cast<unsigned long long>(f.weapon),
                f.type, static_cast<unsigned long long>(f.owner), EventName(e), t,
                e == Event::Rest ? " (still for 0.3 s)" : "", kept);
        }
        if (e == Event::Gone && sw.probe) {
            Log("%s probe: %llX type %d (%s, %.0f cm) removed by the game %.2f s after the death; let go at "
                "%.2f s, at rest from %.2f s; held by Jin %d time(s), %.1f s in all%s",
                kName, static_cast<unsigned long long>(f.weapon), f.type, TypeName(f.type), f.length, t,
                f.life.letGo(), f.life.rest(), f.hold.times(), f.hold.total(),
                f.hold.goneHeld() ? ", IN HIS HAND when it went" : "");
        }
        const float fromJin = jinKnown && std::isfinite(f.place[0]) ? Apart(f.place, jinAt) : NAN;
        if (std::isfinite(fromJin)) {
            if (fromJin > f.farthest) f.farthest = fromJin;
            if (f.farthest >= kAwayCm && fromJin <= sw.range && !f.awaySaid && !f.life.Gone()) {
                f.awaySaid = true;
                Log("%s: %llX (type %d) STILL THERE at %.0f s after Jin was %.0f m away", kName,
                    static_cast<unsigned long long>(f.weapon), f.type, t, f.farthest / 100.0f);
            }
        }
        // `take`: followed while it is there and Jin is within kTakeDropCm, so it stays pullable.
        // `probe`: the same, so the game's own removal is seen.
        const bool over = sw.take || sw.probe ? (std::isfinite(fromJin) && fromJin > kTakeDropCm && !taken)
                                              : t >= sw.watch;
        if (f.life.Gone() || over) {
            if (!f.life.Gone()) {
                Log("%s: %llX (type %d) done at %.0f s: still there (%s), %.0f cm from Jin", kName,
                    static_cast<unsigned long long>(f.weapon), f.type, t,
                    f.life.Loose() ? (f.life.AtRest() ? "loose, at rest" : "loose") : "never let go", fromJin);
            }
            f = Followed{};
            continue;
        }
        if (now - f.lastLine >= sw.every && t < sw.watch && !taken) {
            f.lastLine = now;
            Log("%s: %llX (type %d) at %.1f s: %s, parent %llX, motion kind %d, %.0f cm/s, %.0f cm from Jin",
                kName, static_cast<unsigned long long>(f.weapon), f.type, t,
                f.life.Loose() ? (f.life.AtRest() ? "loose, at rest" : "loose") : "still held",
                static_cast<unsigned long long>(l.parent), l.kind, l.speed, fromJin);
        }
    }
    Publish(sw);
}

int AllLoose(const float wrist[3], Loose* out, int most, uint64_t* tick) {
    {
        std::lock_guard guard(g_looseLock);
        *tick = g_looseTick;
    }
    return AllLoose(wrist, out, most);
}

int AllLoose(const float wrist[3], Loose* out, int most) {
    std::lock_guard guard(g_looseLock);
    int order[kMostFollowed];
    float d[kMostFollowed];
    int n = 0;
    for (int i = 0; i < g_looseCount; ++i) {
        float mid[3];
        for (int k = 0; k < 3; ++k) mid[k] = 0.5f * (g_loose[i].from[k] + g_loose[i].to[k]);
        d[i] = Apart(mid, wrist);
        int at = n++;
        while (at > 0 && d[order[at - 1]] > d[i]) {
            order[at] = order[at - 1];
            --at;
        }
        order[at] = i;
    }
    const int count = n < most ? n : most;
    for (int i = 0; i < count; ++i) out[i] = g_loose[order[i]];
    return count;
}

void SetTaken(uintptr_t weapon, bool taken) {
    {
        std::lock_guard guard(g_takenLock);
        if (taken) {
            uintptr_t* room = nullptr;
            bool there = false;
            for (uintptr_t& t : g_taken) {
                there = there || t == weapon;
                room = !room && t == 0 ? &t : room;
            }
            if (!there) {
                *(room ? room : &g_taken[7]) = weapon;  // never full: two hands, two slots, four falling
            }
        } else {
            for (uintptr_t& t : g_taken) {
                if (t == weapon) t = 0;
            }
        }
    }
    if (taken) {
        // Out of the published list at once, not at the next camera update.
        std::lock_guard guard(g_looseLock);
        for (int i = 0; i < g_looseCount; ++i) {
            if (g_loose[i].weapon == weapon) {
                g_loose[i] = g_loose[--g_looseCount];
                break;
            }
        }
    }
}

int AllFollowed(FollowedBlade* out, int most) {
    std::lock_guard guard(g_looseLock);
    const int n = g_seenCount < most ? g_seenCount : most;
    for (int i = 0; i < n; ++i) out[i] = g_seen[i];
    return n < 0 ? 0 : n;
}

bool NearestLoose(const float wrist[3], Loose* out) {
    std::lock_guard guard(g_looseLock);
    int best = -1;
    float bestD = 1e30f;
    for (int i = 0; i < g_looseCount; ++i) {
        float mid[3];
        for (int k = 0; k < 3; ++k) mid[k] = 0.5f * (g_loose[i].from[k] + g_loose[i].to[k]);
        const float d = Apart(mid, wrist);
        if (d < bestD) {
            bestD = d;
            best = i;
        }
    }
    if (best < 0) return false;
    *out = g_loose[best];
    return true;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "enemyweapons"; }
    // enemy_weapons.txt.
    bool Install(const feature::InstallCtx& c) override {
        enemyweapons::Install(c.base);
        return true;
    }
    void Remove() override {
        enemyweapons::Remove();
    }
    // The image's body block (P5): dead enemies' weapons followed.
    void OnBody(const feature::BodyCtx& c) override {
        enemyweapons::Step(c.jin);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        // enemy_weapons.txt (off without it); the hub read it in one loop with ragdoll.txt,
        // after it.
        {
            switches::Stream file(v.Dir(), L"enemy_weapons.txt");
            const bool exists = static_cast<bool>(file);
            std::string text;
            if (exists) {
                text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                if (text.size() > 4096) {
                    text.resize(4096);
                }
            }
            enemyweapons::SetFile(exists, text);
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::enemyweapons
