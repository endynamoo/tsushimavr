#include "game/ForeignWeaponGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "game/GearGame.h"  // equip-loot: TakenScale
#include "core/SigScan.h"
#include "feature/Feature.h"
#include "game/Dismember.h"  // Matches, PatternSize

namespace tsv::foreignweapon {
namespace {

using enemyweapons::kAngular;
using enemyweapons::kLinear;
using enemyweapons::kLocalPlace;
using enemyweapons::kLocalTurn;
using enemyweapons::kMatrix;
using enemyweapons::kMotionKind;
using enemyweapons::kParent;
using enemyweapons::kWeaponVtable;

constexpr uint64_t kStaleMs = 500;      // no place from the pose this long: let it go
constexpr uint64_t kFollowSayMs = 5000;  // the write's follow line at most this often

using SetKindFn = void(__fastcall*)(uintptr_t body, int kind);
using SetVectorFn = void(__fastcall*)(uintptr_t thing, const float* v);
using TransformChangedFn = void(__fastcall*)(uintptr_t thing);

uintptr_t g_base = 0;
std::atomic<uint32_t> g_setKind{0};  // its offset, 0 when not found
std::atomic<bool> g_installed{false};

std::mutex g_lock;
// What one hand has (g_lock): each hand its own, so a shield in the left never keeps the right from
// taking (bout 368). An idle one is all empty.
struct HandState {
    Holder holder;
    Foreign foreign;           // the taken one's def
    uint32_t take = 0;         // its number (g_takes), 0 none
    float from[16] = {};       // where it was taken (unit rows)
    int quatWay = 0;           // QuaternionWay of its +0x110 at the take
    int kindWas = -1;
    float place[16] = {};      // the last place the pose gave
    bool placeKnown = false;
    float written[3] = {};     // the last place the game's thread wrote (its origin)
    bool writtenKnown = false;
    Follow follow;             // the whole hold
    Follow followWindow;       // since the last follow line
    bool followFirstSaid = false;
    uint64_t placeTick = 0;
    float letVelocity[3] = {};  // the launch at the let-go
    float letSpin[3] = {};
    const char* letWhy = "";
    uint64_t takenAt = 0;
    uint64_t followSaid = 0;
    unsigned writes = 0;
    bool handLocal = false;    // handed over to a pole's second hand: held at `local` in its joint
    float local[16] = {};
};
HandState g_hand[2];      // g_lock: the left, the right
uint32_t g_takes = 0;     // g_lock: the last take's number (one count for both hands)
// The hand whose take is `take`, or null (let go, slung, taken again). g_lock held.
HandState* OfTake(uint32_t take) {
    for (HandState& h : g_hand) {
        if (take != 0 && h.take == take && h.holder.phase() != Phase::Idle) return &h;
    }
    return nullptr;
}

// back_slot.txt (BackSlot.h): the one in a slot, Keyframed and taken, its place written each
// image as a held one's is. g_lock.
struct SlotState {
    uintptr_t weapon = 0;
    Foreign foreign;
    int quatWay = 0;
    int kindWas = -1;
    weapon::Grip grip = weapon::Grip::Forward;
    float place[16] = {};  // the game's object frame (unit rows)
    bool placeKnown = false;
    uint64_t placeTick = 0;
    uint64_t since = 0;
    uint64_t said = 0;
    unsigned writes = 0;   // since the last line
    unsigned failed = 0;
    const char* dropWhy = "";
};
SlotState g_slots[backslot::kSlots];  // g_lock: the weapon's, the shield's (backslot::Slot)
SlotState g_dropping[4];  // g_lock: let fall on the game's thread (DropSlotNow)
constexpr uint64_t kSlotSayMs = 10000;

// No C++ objects in the functions with __try: they must not need unwinding.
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
bool Write(uintptr_t address, const void* in, size_t size) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), in, size);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallSetKind(uintptr_t fn, uintptr_t body, int kind) {
    __try {
        reinterpret_cast<SetKindFn>(fn)(body, kind);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallTransformChanged(uintptr_t fn, uintptr_t thing) {
    __try {
        reinterpret_cast<TransformChangedFn>(fn)(thing);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool CallSetVector(uintptr_t fn, uintptr_t thing, const float* v) {
    __try {
        reinterpret_cast<SetVectorFn>(fn)(thing, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool ImageText(uintptr_t base, uint32_t* begin, uint32_t* size) {
    IMAGE_DOS_HEADER dos{};
    if (!ReadValue(base, &dos) || dos.e_magic != IMAGE_DOS_SIGNATURE) return false;
    IMAGE_NT_HEADERS64 nt{};
    const uintptr_t ntAt = base + static_cast<uint32_t>(dos.e_lfanew);
    if (!ReadValue(ntAt, &nt) || nt.Signature != IMAGE_NT_SIGNATURE) return false;
    const uintptr_t sections = ntAt + offsetof(IMAGE_NT_HEADERS64, OptionalHeader) + nt.FileHeader.SizeOfOptionalHeader;
    for (int i = 0; i < nt.FileHeader.NumberOfSections; ++i) {
        IMAGE_SECTION_HEADER s{};
        if (!ReadValue(sections + i * sizeof(IMAGE_SECTION_HEADER), &s)) return false;
        if (std::memcmp(s.Name, ".text\0\0\0", 8) == 0) {
            *begin = s.VirtualAddress;
            *size = s.Misc.VirtualSize;
            return true;
        }
    }
    return false;
}

bool IsWeaponObject(uintptr_t thing) {
    uintptr_t vtable = 0;
    return ReadValue(thing, &vtable) && vtable == g_base + kWeaponVtable;
}

// The weapon's velocity and spin setters, if its vtable holds the ones expected.
bool Setters(uintptr_t w, uintptr_t* velocity, uintptr_t* spin) {
    uintptr_t vtable = 0;
    return ReadValue(w, &vtable) && ReadValue(vtable + kSetVelocitySlot, velocity) &&
           ReadValue(vtable + kSetSpinSlot, spin) && *velocity == g_base + kSetVelocity &&
           *spin == g_base + kSetSpin;
}

// The weapon's TransformChanged (vtable +0x160), if it is the one expected.
bool TransformSetter(uintptr_t w, uintptr_t* fn) {
    uintptr_t vtable = 0;
    return ReadValue(w, &vtable) && ReadValue(vtable + kTransformChangedSlot, fn) &&
           *fn == g_base + kTransformChanged;
}

const char* SideName(int side) { return side == 0 ? "left" : "right"; }

// 2026-12-15: a shield's held frame in the hand that holds it, once per take (HoldShield).
void LogShieldHold(const Foreign& f, int side) {
    char text[512];
    DescribeShieldHold(f, side, text, sizeof(text));
    Log("%s: %s: %s", kName, f.def.name, text);
}
const char* HoldName(weapon::Grip g) { return g == weapon::Grip::Reverse ? "reverse" : "forward"; }

// The game's thread only (bout 240): its place written as the game moves a thing, its local
// place (+0x120) and turn (+0x110; it has no parent, so local is the world's), then the game's
// TransformChanged, which rebuilds +0x150, its joints (what the mesh is drawn from), its
// physics body and its render proxy. Writing +0x150 alone, from the pose's thread, moved none
// of them. Not under g_lock: the game's call may wait on what the pose's thread holds.
struct Written {
    bool ok = false;
    float after = 1.0e9f;  // cm from the place written, +0x150 just after
    bool stamped = false;  // its transform number moved
};
Written WriteToGame(uintptr_t w, const float place[16], int quatWay) {
    Written r;
    uintptr_t changed = 0;
    uint8_t flags = 0;
    uint32_t stampWas = 0, stampNow = 0;
    if (quatWay == 0 || !TransformSetter(w, &changed) || !ReadValue(w + kWorldFlags, &flags) ||
        !(flags & kInWorld) || !ReadValue(w + kTransformStamp, &stampWas)) {
        return r;
    }
    float q[4];
    QuaternionFor(quatWay, place, q);
    if (!Write(w + kLocalPlace, place + 12, 3 * sizeof(float)) || !Write(w + kLocalTurn, q, sizeof(q)) ||
        !CallTransformChanged(changed, w)) {
        return r;
    }
    float seen[16];
    r.ok = true;
    r.stamped = ReadValue(w + kTransformStamp, &stampNow) && stampNow != stampWas;
    if (Read(w + kMatrix, seen, sizeof(seen))) {
        const float d = Distance3(seen + 12, place + 12);
        r.after = std::isfinite(d) ? d : 1.0e9f;
    }
    return r;
}

// The game's thread: the take (Keyframed, no velocity or spin). g_lock held.
void DoTake(HandState& h, uint64_t now) {
    const uintptr_t w = h.holder.weapon();
    const auto refuse = [&](const char* why) {
        Log("%s: could NOT take %llX (%s): %s; it is left alone", kName, static_cast<unsigned long long>(w),
            h.foreign.def.name, why);
        h.holder.Refused();
        enemyweapons::SetTaken(w, false);
    };
    const uint32_t setKind = g_setKind.load(std::memory_order_acquire);
    if (!setKind) return refuse("the game's SetMotionKind was not found");
    if (!IsWeaponObject(w)) return refuse("its vtable is not a weapon's (gone?)");
    uintptr_t parent = 1;
    if (!ReadValue(w + kParent, &parent) || parent != 0) return refuse("it still hangs on someone (parent not 0)");
    float was[16], from[16], lengths[3], turn[4];
    if (!Read(w + kMatrix, was, sizeof(was)) || !RowLengths(was, lengths) || !Unscaled(was, from)) {
        return refuse("its matrix +0x150 is not a frame");
    }
    uintptr_t setVelocity = 0, setSpin = 0;
    if (!Setters(w, &setVelocity, &setSpin)) return refuse("its velocity setters are not the ones expected");
    uintptr_t changed = 0;
    if (!TransformSetter(w, &changed)) return refuse("its TransformChanged (vtable +0x160) is not the one expected");
    uint8_t flags = 0;
    if (!ReadValue(w + kWorldFlags, &flags) || !(flags & kInWorld)) return refuse("it is not in the world (+0xE2)");
    int32_t kindWas = -1;
    ReadValue(w + kMotionKind, &kindWas);
    h.quatWay = Read(w + kLocalTurn, turn, sizeof(turn)) ? QuaternionWay(turn, from) : 0;
    if (h.quatWay == 0) return refuse("its local turn +0x110 does not match its rows (the game would keep it)");
    if (!CallSetKind(g_base + setKind, w + kBody, kKeyframed)) return refuse("SetMotionKind faulted");
    int32_t kind = -1;
    if (!ReadValue(w + kMotionKind, &kind) || kind != kKeyframed) {
        if (kindWas >= 0 && kindWas <= 3) CallSetKind(g_base + setKind, w + kBody, kindWas);
        char why[96];
        std::snprintf(why, sizeof(why), "its motion kind stayed %d (was %d)", kind, kindWas);
        return refuse(why);
    }
    alignas(16) const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    const bool still = CallSetVector(setVelocity, w, zero) && CallSetVector(setSpin, w, zero);
    std::memcpy(h.from, from, sizeof(from));
    h.kindWas = kindWas;
    h.takenAt = now;
    h.followSaid = now;
    h.writes = 0;
    h.placeKnown = false;
    h.writtenKnown = false;
    h.follow.Clear();
    h.followWindow.Clear();
    h.followFirstSaid = false;
    h.placeTick = now;  // the pose has kStaleMs to give its first place
    const bool letFirst = h.holder.phase() == Phase::Letting;
    h.holder.Taken();
    Log("%s: TOOK %llX (%s, type %d, box %.0f..%.0f, %.0f cm) into the %s hand, %s grip, from %.0f cm: "
        "Keyframed (motion kind was %d)%s; its place is written each image as the game moves a thing "
        "(+0x120/+0x110, then TransformChanged; scale %.2f %.2f %.2f, local turn %s); damage x%.2f%s",
        kName, static_cast<unsigned long long>(w), h.foreign.def.name, h.foreign.type, h.foreign.low,
        h.foreign.high, h.foreign.high - h.foreign.low, SideName(h.holder.side()), HoldName(h.holder.grip()),
        h.holder.distance(), kindWas, still ? ", stopped" : ", its velocity NOT zeroed", lengths[0], lengths[1],
        lengths[2], h.quatWay > 0 ? "as read" : "conjugate",
        h.foreign.damage, letFirst ? "; already let go: it is let go at once" : "");
}

// The game's thread: the let-go (Dynamic, with the hand's launch). g_lock held.
void DoRelease(HandState& h) {
    const uintptr_t w = h.holder.weapon();
    if (!h.holder.touched()) {
        h.holder.Released();
        enemyweapons::SetTaken(w, false);
        return;
    }
    const uint32_t setKind = g_setKind.load(std::memory_order_acquire);
    bool ok = IsWeaponObject(w);
    ok = ok && setKind && CallSetKind(g_base + setKind, w + kBody, kDynamic);  // the game's drop
    uintptr_t setVelocity = 0, setSpin = 0;
    alignas(16) float v[4] = {h.letVelocity[0], h.letVelocity[1], h.letVelocity[2], 0.0f};
    alignas(16) float s[4] = {h.letSpin[0], h.letSpin[1], h.letSpin[2], 0.0f};
    const bool launched = ok && Setters(w, &setVelocity, &setSpin) && CallSetVector(setVelocity, w, v) &&
                          CallSetVector(setSpin, w, s);
    int32_t now = -1;
    ReadValue(w + kMotionKind, &now);
    Log("%s: LET GO %llX (%s, %s): %s, motion kind %d, at %.0f cm/s, spin %.1f rad/s%s; held %.1f s, %u writes "
        "(%u taken by the game, %u landed; +0x150 at most %.1f cm off after a write, %.1f cm between): %s",
        kName, static_cast<unsigned long long>(w), h.foreign.def.name, h.letWhy,
        ok ? "the game's physics has it again" : "it could NOT be handed back", now,
        std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]),
        launched ? "" : " (the launch NOT set)", static_cast<double>(GetTickCount64() - h.takenAt) / 1000.0,
        h.writes, h.follow.stamped, h.follow.landed, h.follow.worstAfter, h.follow.worstBetween,
        h.follow.Verdict());
    h.holder.Released();
    enemyweapons::SetTaken(w, false);
}

// A hold begins (a take, or one from a slot): its follow counts afresh. g_lock held.
void StartHold(HandState& h, uint64_t now) {
    h.takenAt = now;
    h.followSaid = now;
    h.writes = 0;
    h.writtenKnown = false;
    h.follow.Clear();
    h.followWindow.Clear();
    h.followFirstSaid = false;
    h.placeTick = now;  // the pose has kStaleMs to give its first place
}

// The game's thread: one from the slot let fall (Dynamic, still), no longer taken. g_lock held.
void DropSlotNow(SlotState& s) {
    const uintptr_t w = s.weapon;
    const uint32_t setKind = g_setKind.load(std::memory_order_acquire);
    bool ok = IsWeaponObject(w);
    ok = ok && setKind && CallSetKind(g_base + setKind, w + kBody, kDynamic);
    uintptr_t setVelocity = 0, setSpin = 0;
    alignas(16) const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    if (ok && Setters(w, &setVelocity, &setSpin)) {
        CallSetVector(setVelocity, w, zero);
        CallSetVector(setSpin, w, zero);
    }
    Log("%s: back slot: DROPPED %llX (%s) %s: %s; it was slung %.1f s",
        kName, static_cast<unsigned long long>(w), s.foreign.def.name, s.dropWhy,
        ok ? "the game's physics has it again" : "it could NOT be handed back (gone?)",
        static_cast<double>(GetTickCount64() - s.since) / 1000.0);
    enemyweapons::SetTaken(w, false);
    s = SlotState{};
}

// A slot's one let fall at the game's thread's next step; the slot is empty at once. g_lock held.
void QueueDrop(SlotState& s, const char* why) {
    if (!s.weapon) return;
    s.dropWhy = why ? why : "";
    for (SlotState& d : g_dropping) {
        if (!d.weapon) {
            d = s;
            s = SlotState{};
            return;
        }
    }
    g_dropping[0] = s;  // never more than four at once; the older one stays Keyframed
    s = SlotState{};
}

// The game's thread, each image: a slot's weapon followed and written. The lock is let go
// round the game's call, as for a held one.
void SlotStep(backslot::Slot slot, uint64_t now, bool takeOn, std::unique_lock<std::mutex>& guard) {
    SlotState& s = g_slots[static_cast<int>(slot)];
    if (!s.weapon) return;
    const uintptr_t w = s.weapon;
    if (!IsWeaponObject(w)) {
        Log("%s: back slot: %llX (%s) is GONE from %s: the game took it back (despawned or unloaded)", kName,
            static_cast<unsigned long long>(w), s.foreign.def.name, backslot::SlotName(slot));
        enemyweapons::SetTaken(w, false);
        s = SlotState{};
        return;
    }
    int32_t kind = -1;
    if (!takeOn) {
        s.dropWhy = "(enemy_weapons.txt no longer says take)";
        DropSlotNow(s);
        return;
    }
    if (ReadValue(w + kMotionKind, &kind) && kind != kKeyframed) {
        Log("%s: back slot: %llX: the game changed its motion kind to %d", kName,
            static_cast<unsigned long long>(w), kind);
        s.dropWhy = "(the game changed its motion kind)";
        DropSlotNow(s);
        return;
    }
    if (now - s.said >= kSlotSayMs) {
        Log("%s: back slot: %s on %s for %.0f s: %u writes in the last %.1f s (%u not taken by the game)", kName,
            s.foreign.def.name, backslot::SlotName(slot), static_cast<double>(now - s.since) / 1000.0, s.writes,
            static_cast<double>(now - s.said) / 1000.0, s.failed);
        s.said = now;
        s.writes = 0;
        s.failed = 0;
    }
    if (!s.placeKnown || now - s.placeTick > kStaleMs) return;  // kept where it was
    float place[16];
    std::memcpy(place, s.place, sizeof(place));
    const int quatWay = s.quatWay;
    guard.unlock();
    const Written r = WriteToGame(w, place, quatWay);  // the game's call: not under g_lock
    guard.lock();
    if (s.weapon != w) return;
    ++s.writes;
    s.failed += r.ok ? 0u : 1u;
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    uint32_t textBegin = 0, textSize = 0;
    uint32_t found = 0;
    if (base && ImageText(base, &textBegin, &textSize)) {
        const size_t n = dismember::PatternSize(kSetMotionKindPattern);
        if (n && kSetMotionKind >= textBegin && kSetMotionKind + n <= textBegin + textSize &&
            dismember::Matches(reinterpret_cast<const uint8_t*>(base + kSetMotionKind), kSetMotionKindPattern)) {
            found = kSetMotionKind;
        } else {
            sigs::Pattern p;
            size_t where[2] = {};
            const size_t hits = sigs::Parse(kSetMotionKindPattern, p)
                                    ? sigs::FindAll(reinterpret_cast<const uint8_t*>(base + textBegin), textSize, p,
                                                    where, 2)
                                    : 0;
            found = hits == 1 ? textBegin + static_cast<uint32_t>(where[0]) : 0;
        }
    }
    g_setKind.store(found, std::memory_order_release);
    g_installed.store(true, std::memory_order_release);
    Log("%s: SetMotionKind %s (+0x%X%s)%s", kName, found ? "found" : "NOT found", found ? found : kSetMotionKind,
        found && found != kSetMotionKind ? ", by its signature" : "",
        found ? "" : ": enemy_weapons.txt `take` takes nothing");
}

void Remove() {
    g_installed.store(false, std::memory_order_release);
    std::lock_guard guard(g_lock);
    const uint32_t setKind = g_setKind.load(std::memory_order_acquire);
    for (HandState& h : g_hand) {
        const uintptr_t w = h.holder.weapon();
        if (h.holder.touched() && setKind && IsWeaponObject(w)) {
            CallSetKind(g_base + setKind, w + kBody, kDynamic);  // back to the game
        }
        if (w) enemyweapons::SetTaken(w, false);
        h = HandState{};
    }
    // back_slot.txt: the slots' (and any still to fall) back to the game.
    for (SlotState& s : g_slots) {
        s.dropWhy = "(the mod is unloading)";
        if (s.weapon) DropSlotNow(s);
    }
    for (SlotState& d : g_dropping) {
        if (d.weapon) DropSlotNow(d);
    }
}

bool Ready() { return g_installed.load(std::memory_order_acquire) && g_setKind.load(std::memory_order_acquire) != 0; }

bool Busy(int side) {
    std::lock_guard guard(g_lock);
    return side >= 0 && side < 2 && g_hand[side].holder.Busy(side);
}

bool AskTake(int side, const enemyweapons::Loose& l, float distance, weapon::Grip grip,
             const enemyweapons::Switch& sw, float holdAt) {
    if (!Ready()) {
        Log("%s: the %s grip would take %llX, but the game's code is not as expected: nothing taken", kName,
            SideName(side), static_cast<unsigned long long>(l.weapon));
        return false;
    }
    if (const char* why = NotTakenWhy(l.type, sw)) {
        Log("%s: the %s grip at %llX (type %d, %s): not taken: %s", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), l.type, enemyweapons::TypeName(l.type), why);
        return false;
    }
    Foreign f = Make(l.type, l.low, l.high, sw.turn, sw.slide, sw.damage, holdAt, sw.poleHeadLow);
    if (!f.ok) {
        Log("%s: the %s grip at %llX (type %d, %s, box %.0f..%.0f): not taken: %s", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), l.type, enemyweapons::TypeName(l.type), l.low, l.high, f.why);
        return false;
    }
    // 2026-12-16: a shield in the solved hold (its long axis along the controller's handle, its
    // outer face ahead), with the live trims (enemy_weapons.txt shield_roll, shield_pitch).
    HoldShield(f, sw.shieldRoll, sw.shieldRollLeft, sw.shieldPitch, sw.shieldPitchLeft, sw.shieldSpin,
               sw.shieldSpinLeft,  // and the round shield spun round its face (shield_spin)
               sw.shieldFace + (l.type == 18 ? sw.tallFace : 0.0f),  // shield_face, and the tall shield's tall_face
               sw.shieldFaceLeft + (l.type == 18 ? sw.tallFaceLeft : 0.0f),
               l.type == 18 ? sw.LongFor(sw.shieldLong, sw.tallFace) : sw.shieldLong,
               l.type == 18 ? sw.LongFor(sw.shieldLongLeft, sw.tallFaceLeft) : sw.shieldLongLeft);
    // equip-loot (docs/EQUIPMENT-LOOT.md 1): your gear's kept weapon of this type and charms scale
    // its hit share and its weight.
    float hit = 1.0f, mass = 1.0f;
    gear::TakenScale(l.type, &hit, &mass);
    if (hit != 1.0f || mass != 1.0f) {
        f.damage *= hit;
        f.thrust *= hit;
        f.haft *= hit;
        f.def.spec.mass *= mass;
        Log("%s: your gear on the %s (type %d): its hit x%.2f, its weight x%.2f", kName, enemyweapons::TypeName(l.type),
            l.type, hit, mass);
    }
    if (side < 0 || side > 1) return false;
    std::lock_guard guard(g_lock);
    HandState& h = g_hand[side];
    const HandState& other = g_hand[1 - side];
    if (other.holder.weapon() == l.weapon) {
        Log("%s: the %s grip at %llX: not taken: the %s hand has it (%s)", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), SideName(1 - side), PhaseName(other.holder.phase()));
        return false;
    }
    if (!h.holder.Ask(l.weapon, side, grip, distance)) {
        Log("%s: the %s grip at %llX: not taken: %s is %s in that hand", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), h.foreign.def.name, PhaseName(h.holder.phase()));
        return false;
    }
    h.foreign = f;
    h.take = ++g_takes;
    h.placeKnown = false;
    h.handLocal = false;
    if (other.holder.Busy(1 - side)) {
        Log("%s: two taken weapons at once: %s in the %s hand, %s to the %s", kName, other.foreign.def.name,
            SideName(1 - side), f.def.name, SideName(side));
    }
    enemyweapons::SetTaken(l.weapon, true);
    Log("%s: the %s grip takes %llX (%s, %.0f cm long) from %.0f cm, %s grip: asked (the game's thread makes "
        "it Keyframed)",
        kName, SideName(side), static_cast<unsigned long long>(l.weapon), f.def.name, f.high - f.low, distance,
        HoldName(grip));
    if (f.shield) {
        // 2026-12-12: a shield, held to guard that side (ShieldGuard.h), never a hit.
        Log("%s: PICKUP: %s (type %d, %.0f cm) into the %s hand: held at its middle, the enemy's way; it "
            "guards that side (a block held still, a parry swung into the attack), %.0f cm round its long axis; "
            "no hits of its own; weight %.2f of the katana's",
            kName, f.def.name, l.type, f.high - f.low, SideName(side), f.radius, f.def.spec.mass);
        LogShieldHold(f, side);
    } else if (f.pole) {
        // docs/MORE-WEAPONS.md P1: what the row made of it, for the bout's log.
        Log("%s: %s%s (type %d, %.0f cm): forward grip at %.1f cm on the haft (%.1f to %.1f), the head from "
            "%.1f cm; a %s with the head %.2f, a thrust %.2f, the haft %.2f of the katana's hit; weight %.2f; "
            "both hands steer it%s",
            kName, f.heavy ? "PICKUP: " : "", f.def.name, l.type, f.high - f.low, f.def.spec.hand,
            f.def.handle.from, f.def.handle.to, f.def.headFrom, f.blunt ? "blow" : "cut", f.damage, f.thrust,
            f.haft, f.def.spec.mass,
            f.heavy ? " (a brute's heavy weapon: in one hand all its weight trails; two hands carry 0.6 of it)"
                    : "");
    }
    return true;
}

bool NowTaken(int side, Now* out) {
    *out = Now{};
    if (side < 0 || side > 1) return false;
    std::lock_guard guard(g_lock);
    const HandState& h = g_hand[side];
    out->phase = h.holder.phase();
    if (out->phase == Phase::Idle) return false;
    out->side = h.holder.side();
    out->weapon = h.holder.weapon();
    out->grip = h.holder.grip();
    out->distance = h.holder.distance();
    out->take = h.take;
    out->handLocal = h.handLocal;
    if (out->handLocal) std::memcpy(out->local, h.local, sizeof(out->local));
    out->foreign = h.foreign;
    ForSide(out->foreign, out->side);  // a shield: the holding hand's hold (HoldShield)
    FlipFrame(h.foreign.flipped, h.from, out->from);  // the def's frame (P1b `pole_head low`)
    return true;
}

void Arrived(uint32_t take) {
    std::lock_guard guard(g_lock);
    HandState* h = OfTake(take);
    if (h && h->holder.Arrived()) {
        Log("%s: %llX is in the %s hand (%.2f s after the take)", kName,
            static_cast<unsigned long long>(h->holder.weapon()), SideName(h->holder.side()),
            static_cast<double>(GetTickCount64() - h->takenAt) / 1000.0);
    }
}

void Place(uint32_t take, const float world[16]) {
    std::lock_guard guard(g_lock);
    HandState* h = OfTake(take);
    if (!h || !h->holder.Holding() || !nativesword::Rigid(world)) return;
    FlipFrame(h->foreign.flipped, world, h->place);  // the game's object frame (P1b `pole_head low`)
    h->placeKnown = true;
    h->placeTick = GetTickCount64();  // the game's thread writes it (Step)
}

void Keep(uint32_t take) {
    std::lock_guard guard(g_lock);
    HandState* h = OfTake(take);
    if (!h || !h->holder.Holding() || !h->placeKnown) return;
    h->placeTick = GetTickCount64();  // the game's thread writes the last place again
}

void Let(uint32_t take, const float velocity[3], const float spin[3], const char* why) {
    std::lock_guard guard(g_lock);
    HandState* h = OfTake(take);
    if (!h || !h->holder.Let()) return;
    for (int k = 0; k < 3; ++k) {
        h->letVelocity[k] = velocity && std::isfinite(velocity[k]) ? velocity[k] : 0.0f;
        h->letSpin[k] = spin && std::isfinite(spin[k]) ? spin[k] : 0.0f;
    }
    h->letWhy = why ? why : "";
}

bool Sling(uint32_t take, bool gripClosed, Swapped* out) {
    if (out) *out = Swapped{};
    std::lock_guard guard(g_lock);
    HandState* held = OfTake(take);
    if (!held || held->holder.phase() != Phase::Held || !held->placeKnown) return false;
    HandState& h = *held;
    const uint64_t now = GetTickCount64();
    const backslot::Slot slot = backslot::SlotOf(h.foreign.shield);
    SlotState& s = g_slots[static_cast<int>(slot)];
    const SlotState was = s;
    const int side = h.holder.side();
    const backslot::Into into = backslot::SlingInto(was.weapon != 0, gripClosed);
    SlotState next;
    next.weapon = h.holder.weapon();
    next.foreign = h.foreign;
    next.quatWay = h.quatWay;
    next.kindWas = h.kindWas;
    next.grip = h.holder.grip();
    std::memcpy(next.place, h.place, sizeof(next.place));
    next.placeKnown = true;
    next.placeTick = now;
    next.since = now;
    next.said = now;
    const uint64_t takenAt = h.takenAt;
    if (!h.holder.Slung()) return false;
    h = HandState{};  // the pose's hold of it is over
    Log("%s: back slot: SLUNG %llX (%s, type %d) from the %s hand %s; held %.1f s; it stays Keyframed and "
        "taken (never dropped: the game's cleanup keeps it)%s",
        kName, static_cast<unsigned long long>(next.weapon), next.foreign.def.name, next.foreign.type,
        SideName(side),
        slot == backslot::Slot::Shield ? "onto the back (it does not guard there)" : "behind the right shoulder",
        static_cast<double>(now - takenAt) / 1000.0, was.weapon ? "; that slot was full: a SWAP" : "");
    if (into == backslot::Into::SwapToHand) {
        // The swap with the grip closed again: the old one into it, gliding from where it hung.
        const float apart = Distance3(was.place + 12, next.place + 12);
        const float distance = std::isfinite(apart) ? apart : 40.0f;
        if (h.holder.Resume(was.weapon, side, was.grip, distance)) {
            h.foreign = was.foreign;
            h.quatWay = was.quatWay;
            h.kindWas = was.kindWas;
            std::memcpy(h.from, was.place, sizeof(h.from));
            h.take = ++g_takes;
            StartHold(h, now);
            s = next;
            if (h.foreign.shield) LogShieldHold(h.foreign, side);
            Log("%s: back slot: SWAP: %llX (%s) off %s into the %s hand (its grip is closed), %s grip, from %.0f cm",
                kName, static_cast<unsigned long long>(was.weapon), was.foreign.def.name, backslot::SlotName(slot),
                SideName(side), HoldName(was.grip), distance);
        }
    }
    if (was.weapon && s.weapon == was.weapon) {
        Log("%s: back slot: SWAP: %llX (%s) falls from %s: the %s hand is open, nothing comes into it", kName,
            static_cast<unsigned long long>(was.weapon), was.foreign.def.name, backslot::SlotName(slot),
            SideName(side));
        QueueDrop(s, "(swapped for another)");
    }
    s = next;
    if (out) {
        out->into = !was.weapon ? backslot::Into::Put
                    : h.holder.weapon() == was.weapon ? backslot::Into::SwapToHand
                                                      : backslot::Into::SwapFalls;
        out->old = was.weapon ? was.foreign.def.name : "";
    }
    return true;
}

bool Unsling(int side, backslot::Slot slot) {
    if (side < 0 || side > 1) return false;
    std::lock_guard guard(g_lock);
    HandState& h = g_hand[side];
    const SlotState s = g_slots[static_cast<int>(slot)];
    if (!s.weapon || h.holder.phase() != Phase::Idle) return false;
    if (!h.holder.Resume(s.weapon, side, s.foreign.shield ? weapon::Grip::Forward : s.grip, 40.0f)) return false;
    g_slots[static_cast<int>(slot)] = SlotState{};
    h.foreign = s.foreign;
    h.quatWay = s.quatWay;
    h.kindWas = s.kindWas;
    std::memcpy(h.from, s.place, sizeof(h.from));
    h.placeKnown = false;
    h.handLocal = false;
    h.take = ++g_takes;
    const uint64_t now = GetTickCount64();
    StartHold(h, now);
    const HandState& other = g_hand[1 - side];
    Log("%s: back slot: UNSLUNG %llX (%s) from %s into the %s hand, %s grip; it was slung %.1f s%s%s", kName,
        static_cast<unsigned long long>(s.weapon), s.foreign.def.name, backslot::SlotName(slot), SideName(side),
        HoldName(h.holder.grip()), static_cast<double>(now - s.since) / 1000.0,
        other.holder.Busy(1 - side) ? "; the other hand keeps " : "",
        other.holder.Busy(1 - side) ? other.foreign.def.name : "");
    if (h.foreign.shield) LogShieldHold(h.foreign, side);
    return true;
}

bool Slung(backslot::Slot slot, SlungNow* out) {
    std::lock_guard guard(g_lock);
    const SlotState& s = g_slots[static_cast<int>(slot)];
    if (!s.weapon) return false;
    out->weapon = s.weapon;
    out->foreign = s.foreign;
    out->grip = s.grip;
    return true;
}

void PlaceSlung(backslot::Slot slot, const float world[16]) {
    std::lock_guard guard(g_lock);
    SlotState& s = g_slots[static_cast<int>(slot)];
    if (!s.weapon || !nativesword::Rigid(world)) return;
    FlipFrame(s.foreign.flipped, world, s.place);  // the game's object frame
    s.placeKnown = true;
    s.placeTick = GetTickCount64();
}

bool HandOver(uint32_t take, int side, const float local[16]) {
    std::lock_guard guard(g_lock);
    HandState* held = OfTake(take);
    if (!held || !local || side < 0 || side > 1) return false;
    const int was = held->holder.side();
    HandState& to = g_hand[side];
    if (&to == held || to.holder.phase() != Phase::Idle || !held->holder.HandOver(side)) return false;
    to = *held;
    *held = HandState{};
    to.take = ++g_takes;
    std::memcpy(to.local, local, sizeof(to.local));
    to.handLocal = true;
    Log("%s: %s: the %s hand let go, the %s hand still holds the haft: it keeps it (the second hand lets go "
        "last)",
        kName, to.foreign.def.name, SideName(was), SideName(side));
    return true;
}

void DropSlung(backslot::Slot slot, const char* why) {
    std::lock_guard guard(g_lock);
    QueueDrop(g_slots[static_cast<int>(slot)], why);
}

namespace {

// The game's thread: one hand's weapon taken, followed, written, let go. The lock is let go round
// the game's write.
void HandStep(HandState& h, uint64_t now, bool takeOn, std::unique_lock<std::mutex>& guard) {
    const uintptr_t w = h.holder.weapon();
    switch (h.holder.phase()) {
        case Phase::Idle:
            return;
        case Phase::Asked:
            if (!takeOn) {
                h.holder.Refused();
                enemyweapons::SetTaken(w, false);
                return;
            }
            DoTake(h, now);
            if (h.holder.phase() == Phase::Letting) DoRelease(h);
            return;
        case Phase::Letting:
            DoRelease(h);
            return;
        case Phase::Coming:
        case Phase::Held:
            break;
    }
    if (!IsWeaponObject(w)) {
        Log("%s: %llX (%s) is GONE from the %s hand: the game took it back (despawned or unloaded)", kName,
            static_cast<unsigned long long>(w), h.foreign.def.name, SideName(h.holder.side()));
        h.holder.Gone();
        enemyweapons::SetTaken(w, false);
        return;
    }
    const char* why = nullptr;
    int32_t kind = -1;
    if (!takeOn) {
        why = "enemy_weapons.txt no longer says take";
    } else if (now - h.placeTick > kStaleMs) {
        why = "the pose stopped giving its place (a menu, a cutscene, a load)";
    } else if (ReadValue(w + kMotionKind, &kind) && kind != kKeyframed) {
        Log("%s: %llX: the game changed its motion kind to %d while it was held", kName,
            static_cast<unsigned long long>(w), kind);
        why = "the game changed its motion kind";
    }
    if (why) {
        if (h.holder.Let()) {
            h.letVelocity[0] = h.letVelocity[1] = h.letVelocity[2] = 0.0f;
            h.letSpin[0] = h.letSpin[1] = h.letSpin[2] = 0.0f;
            h.letWhy = why;
            DoRelease(h);
        }
        return;
    }
    if (!h.placeKnown) return;
    // The follow test (bout 240), on every hold: how far the game's +0x150 is from the last place
    // written when the camera update comes again (something else moved it between: the physics,
    // an attachment), and just after each write (the game took it: its transform number moved).
    float seen[16];
    if (h.writtenKnown && Read(w + kMatrix, seen, sizeof(seen))) {
        const float d = Distance3(seen + 12, h.written);
        h.follow.Kept(d);
        h.followWindow.Kept(d);
    }
    float place[16];
    std::memcpy(place, h.place, sizeof(place));
    const int quatWay = h.quatWay;
    const uint32_t take = h.take;
    guard.unlock();
    const Written r = WriteToGame(w, place, quatWay);  // the game's call: not under g_lock
    guard.lock();
    if (take != h.take || h.holder.weapon() != w) return;  // let go or taken again meanwhile
    ++h.writes;
    h.follow.Wrote(r.ok ? r.after : 1.0e9f, r.ok && r.stamped);
    h.followWindow.Wrote(r.ok ? r.after : 1.0e9f, r.ok && r.stamped);
    std::memcpy(h.written, place + 12, sizeof(h.written));
    h.writtenKnown = r.ok;
    const bool first = !h.followFirstSaid && now - h.takenAt >= 1000;
    if (first || now - h.followSaid >= kFollowSayMs) {
        Log("%s: %llX held in the %s hand: %u writes in %.1f s, %u taken by the game (its transform number "
            "moved), %u landed; +0x150 at most %.1f cm from the place just after a write, %.1f cm before the "
            "next: %s",
            kName, static_cast<unsigned long long>(w), SideName(h.holder.side()), h.followWindow.writes,
            static_cast<double>(now - h.followSaid) / 1000.0, h.followWindow.stamped, h.followWindow.landed,
            h.followWindow.worstAfter, h.followWindow.worstBetween, h.followWindow.Verdict());
        h.followFirstSaid = true;
        h.followSaid = now;
        h.followWindow.Clear();
    }
}

}  // namespace

void Step(uintptr_t jin) {
    (void)jin;
    if (!g_installed.load(std::memory_order_acquire)) return;
    const bool takeOn = enemyweapons::Current().take;
    const uint64_t now = GetTickCount64();
    static uint64_t lastStep = 0;
    const bool resumed = lastStep != 0 && now - lastStep > kStaleMs;  // after a menu or a load
    lastStep = now;
    std::unique_lock guard(g_lock);
    if (resumed) {
        for (HandState& h : g_hand) {
            h.placeTick = now;  // the pose stopped with the camera update: it has kStaleMs again
        }
    }
    for (SlotState& d : g_dropping) {
        if (d.weapon) DropSlotNow(d);
    }
    // back_slot.txt: the slots' own, whatever the hands do. Each at its own time, read with the
    // lock held: the pose gives places while a write has it open, and a place newer than `now`
    // would read as a stale one.
    SlotStep(backslot::Slot::Back, GetTickCount64(), takeOn, guard);
    SlotStep(backslot::Slot::Shield, GetTickCount64(), takeOn, guard);
    HandStep(g_hand[0], GetTickCount64(), takeOn, guard);
    HandStep(g_hand[1], GetTickCount64(), takeOn, guard);
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "foreignweapon"; }
    // Its `take` (E3).
    bool Install(const feature::InstallCtx& c) override {
        foreignweapon::Install(c.base);
        return true;
    }
    void Remove() override {
        foreignweapon::Remove();
    }
    // The image's body block (P5): a taken enemy weapon's game calls, after enemyweapons'.
    void OnBody(const feature::BodyCtx& c) override {
        foreignweapon::Step(c.jin);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::foreignweapon
