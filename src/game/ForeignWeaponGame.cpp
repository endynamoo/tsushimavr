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
Holder g_holder;           // g_lock
Foreign g_foreign;         // g_lock: the taken one's def
uint32_t g_take = 0;       // g_lock
float g_from[16] = {};     // g_lock: where it was taken (unit rows)
int g_quatWay = 0;         // g_lock: QuaternionWay of its +0x110 at the take
int g_kindWas = -1;        // g_lock
float g_place[16] = {};    // g_lock: the last place the pose gave
bool g_placeKnown = false;
float g_written[3] = {};   // g_lock: the last place the game's thread wrote (its origin)
bool g_writtenKnown = false;
Follow g_follow;           // g_lock: the whole hold
Follow g_followWindow;     // g_lock: since the last follow line
bool g_followFirstSaid = false;
uint64_t g_placeTick = 0;
float g_letVelocity[3] = {};  // g_lock: the launch at the let-go
float g_letSpin[3] = {};
const char* g_letWhy = "";
uint64_t g_takenAt = 0;
uint64_t g_followSaid = 0;
unsigned g_writes = 0;

// back_slot.txt (BackSlot.h): the one in the slot, Keyframed and taken, its place written each
// image as a held one's is. g_lock.
struct SlotState {
    uintptr_t weapon = 0;
    Foreign foreign;
    int quatWay = 0;
    int kindWas = -1;
    weapon::Grip grip = weapon::Grip::Forward;
    bool forearm = false;
    float place[16] = {};  // the game's object frame (unit rows)
    bool placeKnown = false;
    uint64_t placeTick = 0;
    uint64_t since = 0;
    uint64_t said = 0;
    unsigned writes = 0;   // since the last line
    unsigned failed = 0;
    const char* dropWhy = "";
};
SlotState g_slot;         // g_lock
uint32_t g_openTake = 0;  // g_lock: the take swapped out of the slot into an open hand
uint32_t g_handLocalTake = 0;  // g_lock: the take handed over to a pole's second hand
float g_handLocal[16] = {};    // g_lock: its frame in that hand's joint
SlotState g_dropping[2];  // g_lock: let fall on the game's thread (DropSlotNow)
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
void DoTake(uint64_t now) {
    const uintptr_t w = g_holder.weapon();
    const auto refuse = [&](const char* why) {
        Log("%s: could NOT take %llX (%s): %s; it is left alone", kName, static_cast<unsigned long long>(w),
            g_foreign.def.name, why);
        g_holder.Refused();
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
    g_quatWay = Read(w + kLocalTurn, turn, sizeof(turn)) ? QuaternionWay(turn, from) : 0;
    if (g_quatWay == 0) return refuse("its local turn +0x110 does not match its rows (the game would keep it)");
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
    std::memcpy(g_from, from, sizeof(from));
    g_kindWas = kindWas;
    g_takenAt = now;
    g_followSaid = now;
    g_writes = 0;
    g_placeKnown = false;
    g_writtenKnown = false;
    g_follow.Clear();
    g_followWindow.Clear();
    g_followFirstSaid = false;
    g_placeTick = now;  // the pose has kStaleMs to give its first place
    const bool letFirst = g_holder.phase() == Phase::Letting;
    g_holder.Taken();
    Log("%s: TOOK %llX (%s, type %d, box %.0f..%.0f, %.0f cm) into the %s hand, %s grip, from %.0f cm: "
        "Keyframed (motion kind was %d)%s; its place is written each image as the game moves a thing "
        "(+0x120/+0x110, then TransformChanged; scale %.2f %.2f %.2f, local turn %s); damage x%.2f%s",
        kName, static_cast<unsigned long long>(w), g_foreign.def.name, g_foreign.type, g_foreign.low,
        g_foreign.high, g_foreign.high - g_foreign.low, SideName(g_holder.side()), HoldName(g_holder.grip()),
        g_holder.distance(), kindWas, still ? ", stopped" : ", its velocity NOT zeroed", lengths[0], lengths[1],
        lengths[2], g_quatWay > 0 ? "as read" : "conjugate",
        g_foreign.damage, letFirst ? "; already let go: it is let go at once" : "");
}

// The game's thread: the let-go (Dynamic, with the hand's launch). g_lock held.
void DoRelease() {
    const uintptr_t w = g_holder.weapon();
    if (!g_holder.touched()) {
        g_holder.Released();
        enemyweapons::SetTaken(w, false);
        return;
    }
    const uint32_t setKind = g_setKind.load(std::memory_order_acquire);
    bool ok = IsWeaponObject(w);
    ok = ok && setKind && CallSetKind(g_base + setKind, w + kBody, kDynamic);  // the game's drop
    uintptr_t setVelocity = 0, setSpin = 0;
    alignas(16) float v[4] = {g_letVelocity[0], g_letVelocity[1], g_letVelocity[2], 0.0f};
    alignas(16) float s[4] = {g_letSpin[0], g_letSpin[1], g_letSpin[2], 0.0f};
    const bool launched = ok && Setters(w, &setVelocity, &setSpin) && CallSetVector(setVelocity, w, v) &&
                          CallSetVector(setSpin, w, s);
    int32_t now = -1;
    ReadValue(w + kMotionKind, &now);
    Log("%s: LET GO %llX (%s, %s): %s, motion kind %d, at %.0f cm/s, spin %.1f rad/s%s; held %.1f s, %u writes "
        "(%u taken by the game, %u landed; +0x150 at most %.1f cm off after a write, %.1f cm between): %s",
        kName, static_cast<unsigned long long>(w), g_foreign.def.name, g_letWhy,
        ok ? "the game's physics has it again" : "it could NOT be handed back", now,
        std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]),
        launched ? "" : " (the launch NOT set)", static_cast<double>(GetTickCount64() - g_takenAt) / 1000.0,
        g_writes, g_follow.stamped, g_follow.landed, g_follow.worstAfter, g_follow.worstBetween,
        g_follow.Verdict());
    g_holder.Released();
    enemyweapons::SetTaken(w, false);
}

// A hold begins (a take, or one from the back slot): its follow counts afresh. g_lock held.
void StartHold(uint64_t now) {
    g_takenAt = now;
    g_followSaid = now;
    g_writes = 0;
    g_writtenKnown = false;
    g_follow.Clear();
    g_followWindow.Clear();
    g_followFirstSaid = false;
    g_placeTick = now;  // the pose has kStaleMs to give its first place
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

void QueueDrop(const char* why) {
    if (!g_slot.weapon) return;
    g_slot.dropWhy = why ? why : "";
    for (SlotState& d : g_dropping) {
        if (!d.weapon) {
            d = g_slot;
            g_slot = SlotState{};
            return;
        }
    }
    g_dropping[0] = g_slot;  // never more than two at once; the older one stays Keyframed
    g_slot = SlotState{};
}

// The game's thread, each image: the slot's weapon followed and written. The lock is let go
// round the game's call, as for the held one.
void SlotStep(uint64_t now, bool takeOn, std::unique_lock<std::mutex>& guard) {
    for (SlotState& d : g_dropping) {
        if (d.weapon) DropSlotNow(d);
    }
    if (!g_slot.weapon) return;
    const uintptr_t w = g_slot.weapon;
    if (!IsWeaponObject(w)) {
        Log("%s: back slot: %llX (%s) is GONE from %s: the game took it back (despawned or unloaded)", kName,
            static_cast<unsigned long long>(w), g_slot.foreign.def.name,
            g_slot.forearm ? "the forearm" : "the back");
        enemyweapons::SetTaken(w, false);
        g_slot = SlotState{};
        return;
    }
    int32_t kind = -1;
    if (!takeOn) {
        QueueDrop("(enemy_weapons.txt no longer says take)");
        DropSlotNow(g_dropping[0].weapon == w ? g_dropping[0] : g_dropping[1]);
        return;
    }
    if (ReadValue(w + kMotionKind, &kind) && kind != kKeyframed) {
        Log("%s: back slot: %llX: the game changed its motion kind to %d", kName,
            static_cast<unsigned long long>(w), kind);
        QueueDrop("(the game changed its motion kind)");
        DropSlotNow(g_dropping[0].weapon == w ? g_dropping[0] : g_dropping[1]);
        return;
    }
    if (now - g_slot.said >= kSlotSayMs) {
        Log("%s: back slot: %s %s for %.0f s: %u writes in the last %.1f s (%u not taken by the game)", kName,
            g_slot.foreign.def.name, g_slot.forearm ? "on the left forearm" : "on the back",
            static_cast<double>(now - g_slot.since) / 1000.0, g_slot.writes,
            static_cast<double>(now - g_slot.said) / 1000.0, g_slot.failed);
        g_slot.said = now;
        g_slot.writes = 0;
        g_slot.failed = 0;
    }
    if (!g_slot.placeKnown || now - g_slot.placeTick > kStaleMs) return;  // kept where it was
    float place[16];
    std::memcpy(place, g_slot.place, sizeof(place));
    const int quatWay = g_slot.quatWay;
    guard.unlock();
    const Written r = WriteToGame(w, place, quatWay);  // the game's call: not under g_lock
    guard.lock();
    if (g_slot.weapon != w) return;
    ++g_slot.writes;
    g_slot.failed += r.ok ? 0u : 1u;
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
    if (g_holder.touched() && setKind && IsWeaponObject(g_holder.weapon())) {
        CallSetKind(g_base + setKind, g_holder.weapon() + kBody, kDynamic);  // back to the game
    }
    if (g_holder.weapon()) enemyweapons::SetTaken(g_holder.weapon(), false);
    g_holder.Gone();
    // back_slot.txt: the slot's (and any still to fall) back to the game.
    QueueDrop("(the mod is unloading)");
    for (SlotState& d : g_dropping) {
        if (d.weapon) DropSlotNow(d);
    }
}

bool Ready() { return g_installed.load(std::memory_order_acquire) && g_setKind.load(std::memory_order_acquire) != 0; }

bool Busy(int side) {
    std::lock_guard guard(g_lock);
    return g_holder.Busy(side);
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
               sw.shieldFaceLeft + (l.type == 18 ? sw.tallFaceLeft : 0.0f), sw.shieldLong, sw.shieldLongLeft);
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
    std::lock_guard guard(g_lock);
    if (!g_holder.Ask(l.weapon, side, grip, distance)) {
        Log("%s: the %s grip at %llX: not taken: %s is %s", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), g_foreign.def.name, PhaseName(g_holder.phase()));
        return false;
    }
    g_foreign = f;
    ++g_take;
    g_placeKnown = false;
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

bool NowTaken(Now* out) {
    std::lock_guard guard(g_lock);
    out->phase = g_holder.phase();
    out->side = g_holder.side();
    out->weapon = g_holder.weapon();
    out->grip = g_holder.grip();
    out->distance = g_holder.distance();
    out->take = g_take;
    out->open = g_openTake != 0 && g_openTake == g_take;
    out->handLocal = g_handLocalTake != 0 && g_handLocalTake == g_take;
    if (out->handLocal) std::memcpy(out->local, g_handLocal, sizeof(out->local));
    if (out->phase == Phase::Idle) return false;
    out->foreign = g_foreign;
    ForSide(out->foreign, out->side);  // a shield: the holding hand's hold (HoldShield)
    FlipFrame(g_foreign.flipped, g_from, out->from);  // the def's frame (P1b `pole_head low`)
    return true;
}

void Arrived(uint32_t take) {
    std::lock_guard guard(g_lock);
    if (take == g_take && g_holder.Arrived()) {
        Log("%s: %llX is in the %s hand (%.2f s after the take)", kName,
            static_cast<unsigned long long>(g_holder.weapon()), SideName(g_holder.side()),
            static_cast<double>(GetTickCount64() - g_takenAt) / 1000.0);
    }
}

void Place(uint32_t take, const float world[16]) {
    std::lock_guard guard(g_lock);
    if (take != g_take || !g_holder.Holding() || !nativesword::Rigid(world)) return;
    FlipFrame(g_foreign.flipped, world, g_place);  // the game's object frame (P1b `pole_head low`)
    g_placeKnown = true;
    g_placeTick = GetTickCount64();  // the game's thread writes it (Step)
}

void Keep(uint32_t take) {
    std::lock_guard guard(g_lock);
    if (take != g_take || !g_holder.Holding() || !g_placeKnown) return;
    g_placeTick = GetTickCount64();  // the game's thread writes the last place again
}

void Let(uint32_t take, const float velocity[3], const float spin[3], const char* why) {
    std::lock_guard guard(g_lock);
    if (take != g_take || !g_holder.Let()) return;
    for (int k = 0; k < 3; ++k) {
        g_letVelocity[k] = velocity && std::isfinite(velocity[k]) ? velocity[k] : 0.0f;
        g_letSpin[k] = spin && std::isfinite(spin[k]) ? spin[k] : 0.0f;
    }
    g_letWhy = why ? why : "";
}

bool Sling(uint32_t take, bool forearm, bool* swapped) {
    if (swapped) *swapped = false;
    std::lock_guard guard(g_lock);
    if (take != g_take || g_holder.phase() != Phase::Held || !g_placeKnown) return false;
    const uint64_t now = GetTickCount64();
    SlotState was = g_slot;
    SlotState next;
    next.weapon = g_holder.weapon();
    next.foreign = g_foreign;
    next.quatWay = g_quatWay;
    next.kindWas = g_kindWas;
    next.grip = g_holder.grip();
    next.forearm = forearm;
    std::memcpy(next.place, g_place, sizeof(next.place));
    next.placeKnown = true;
    next.placeTick = now;
    next.since = now;
    next.said = now;
    const int side = g_holder.side();
    if (!g_holder.Slung()) return false;
    g_slot = next;
    ++g_take;  // the pose's hold of it is over
    g_placeKnown = false;
    Log("%s: back slot: SLUNG %llX (%s, type %d) from the %s hand %s; held %.1f s; it stays Keyframed and "
        "taken (never dropped: the game's cleanup keeps it)%s",
        kName, static_cast<unsigned long long>(next.weapon), next.foreign.def.name, next.foreign.type,
        SideName(side), forearm ? "onto the left forearm (it guards there)" : "behind the right shoulder",
        static_cast<double>(now - g_takenAt) / 1000.0, was.weapon ? "; the slot was full: a SWAP" : "");
    if (!was.weapon) return true;
    // The swap: the old one into the hand that slung, gliding from where it hung.
    const float distance = Distance3(was.place + 12, g_slot.place + 12);
    if (!g_holder.Resume(was.weapon, side, was.grip, std::isfinite(distance) ? distance : 40.0f)) {
        g_slot = was;  // QueueDrop takes the slot's: put the old one there for it, then back
        QueueDrop("(swapped out, and the hand could not take it)");
        g_slot = next;
        return true;
    }
    g_foreign = was.foreign;
    g_quatWay = was.quatWay;
    g_kindWas = was.kindWas;
    std::memcpy(g_from, was.place, sizeof(g_from));
    ++g_take;
    g_openTake = g_take;  // the hand is open: it waits for the grip (GripHold)
    StartHold(now);
    if (swapped) *swapped = true;
    if (g_foreign.shield) LogShieldHold(g_foreign, side);
    Log("%s: back slot: SWAP: %llX (%s) out of the slot into the %s hand, %s grip, from %.0f cm", kName,
        static_cast<unsigned long long>(was.weapon), was.foreign.def.name, SideName(side), HoldName(was.grip),
        std::isfinite(distance) ? distance : 40.0f);
    return true;
}

bool Unsling(int side) {
    std::lock_guard guard(g_lock);
    if (!g_slot.weapon || g_holder.phase() != Phase::Idle) return false;
    const SlotState s = g_slot;
    if (!g_holder.Resume(s.weapon, side, s.foreign.shield ? weapon::Grip::Forward : s.grip, 40.0f)) return false;
    g_slot = SlotState{};
    g_foreign = s.foreign;
    g_quatWay = s.quatWay;
    g_kindWas = s.kindWas;
    std::memcpy(g_from, s.place, sizeof(g_from));
    g_placeKnown = false;
    ++g_take;
    const uint64_t now = GetTickCount64();
    StartHold(now);
    Log("%s: back slot: UNSLUNG %llX (%s) from %s into the %s hand, %s grip; it was slung %.1f s", kName,
        static_cast<unsigned long long>(s.weapon), s.foreign.def.name,
        s.forearm ? "the left forearm" : "behind the right shoulder", SideName(side), HoldName(g_holder.grip()),
        static_cast<double>(now - s.since) / 1000.0);
    if (g_foreign.shield) LogShieldHold(g_foreign, side);
    return true;
}

bool Slung(SlungNow* out) {
    std::lock_guard guard(g_lock);
    if (!g_slot.weapon) return false;
    out->weapon = g_slot.weapon;
    out->foreign = g_slot.foreign;
    out->forearm = g_slot.forearm;
    out->grip = g_slot.grip;
    return true;
}

void PlaceSlung(const float world[16]) {
    std::lock_guard guard(g_lock);
    if (!g_slot.weapon || !nativesword::Rigid(world)) return;
    FlipFrame(g_slot.foreign.flipped, world, g_slot.place);  // the game's object frame
    g_slot.placeKnown = true;
    g_slot.placeTick = GetTickCount64();
}

bool HandOver(uint32_t take, int side, const float local[16]) {
    std::lock_guard guard(g_lock);
    const int was = g_holder.side();
    if (take != g_take || !local || !g_holder.HandOver(side)) return false;
    ++g_take;
    std::memcpy(g_handLocal, local, sizeof(g_handLocal));
    g_handLocalTake = g_take;
    Log("%s: %s: the %s hand let go, the %s hand still holds the haft: it keeps it (the second hand lets go "
        "last)",
        kName, g_foreign.def.name, SideName(was), SideName(side));
    return true;
}

void DropSlung(const char* why) {
    std::lock_guard guard(g_lock);
    QueueDrop(why);
}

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
        g_placeTick = now;  // the pose stopped with the camera update: it has kStaleMs again
    }
    SlotStep(now, takeOn, guard);  // back_slot.txt: the slot's own, whatever the hands do
    const uintptr_t w = g_holder.weapon();
    switch (g_holder.phase()) {
        case Phase::Idle:
            return;
        case Phase::Asked:
            if (!takeOn) {
                g_holder.Refused();
                enemyweapons::SetTaken(w, false);
                return;
            }
            DoTake(now);
            if (g_holder.phase() == Phase::Letting) DoRelease();
            return;
        case Phase::Letting:
            DoRelease();
            return;
        case Phase::Coming:
        case Phase::Held:
            break;
    }
    if (!IsWeaponObject(w)) {
        Log("%s: %llX (%s) is GONE from the %s hand: the game took it back (despawned or unloaded)", kName,
            static_cast<unsigned long long>(w), g_foreign.def.name, SideName(g_holder.side()));
        g_holder.Gone();
        enemyweapons::SetTaken(w, false);
        return;
    }
    const char* why = nullptr;
    int32_t kind = -1;
    if (!takeOn) {
        why = "enemy_weapons.txt no longer says take";
    } else if (now - g_placeTick > kStaleMs) {
        why = "the pose stopped giving its place (a menu, a cutscene, a load)";
    } else if (ReadValue(w + kMotionKind, &kind) && kind != kKeyframed) {
        Log("%s: %llX: the game changed its motion kind to %d while it was held", kName,
            static_cast<unsigned long long>(w), kind);
        why = "the game changed its motion kind";
    }
    if (why) {
        if (g_holder.Let()) {
            g_letVelocity[0] = g_letVelocity[1] = g_letVelocity[2] = 0.0f;
            g_letSpin[0] = g_letSpin[1] = g_letSpin[2] = 0.0f;
            g_letWhy = why;
            DoRelease();
        }
        return;
    }
    if (!g_placeKnown) return;
    // The follow test (bout 240), on every hold: how far the game's +0x150 is from the last place
    // written when the camera update comes again (something else moved it between: the physics,
    // an attachment), and just after each write (the game took it: its transform number moved).
    float seen[16];
    if (g_writtenKnown && Read(w + kMatrix, seen, sizeof(seen))) {
        const float d = Distance3(seen + 12, g_written);
        g_follow.Kept(d);
        g_followWindow.Kept(d);
    }
    float place[16];
    std::memcpy(place, g_place, sizeof(place));
    const int quatWay = g_quatWay;
    const uint32_t take = g_take;
    guard.unlock();
    const Written r = WriteToGame(w, place, quatWay);  // the game's call: not under g_lock
    guard.lock();
    if (take != g_take || g_holder.weapon() != w) return;  // let go or taken again meanwhile
    ++g_writes;
    g_follow.Wrote(r.ok ? r.after : 1.0e9f, r.ok && r.stamped);
    g_followWindow.Wrote(r.ok ? r.after : 1.0e9f, r.ok && r.stamped);
    std::memcpy(g_written, place + 12, sizeof(g_written));
    g_writtenKnown = r.ok;
    const bool first = !g_followFirstSaid && now - g_takenAt >= 1000;
    if (first || now - g_followSaid >= kFollowSayMs) {
        Log("%s: %llX held in the %s hand: %u writes in %.1f s, %u taken by the game (its transform number "
            "moved), %u landed; +0x150 at most %.1f cm from the place just after a write, %.1f cm before the "
            "next: %s",
            kName, static_cast<unsigned long long>(w), SideName(g_holder.side()), g_followWindow.writes,
            static_cast<double>(now - g_followSaid) / 1000.0, g_followWindow.stamped, g_followWindow.landed,
            g_followWindow.worstAfter, g_followWindow.worstBetween, g_followWindow.Verdict());
        g_followFirstSaid = true;
        g_followSaid = now;
        g_followWindow.Clear();
    }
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
