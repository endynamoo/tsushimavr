#include "game/ForeignWeaponGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "core/SigScan.h"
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

uintptr_t g_base = 0;
std::atomic<uint32_t> g_setKind{0};  // its offset, 0 when not found
std::atomic<bool> g_installed{false};

std::mutex g_lock;
Holder g_holder;           // g_lock
Foreign g_foreign;         // g_lock: the taken one's def
uint32_t g_take = 0;       // g_lock
float g_from[16] = {};     // g_lock: where it was taken (unit rows)
float g_was[16] = {};      // g_lock: its +0x150 as read at the take (its last column, its scale)
float g_lengths[3] = {1.0f, 1.0f, 1.0f};
int g_quatWay = 0;         // g_lock: QuaternionWay of its +0x110 at the take
int g_kindWas = -1;        // g_lock
float g_place[16] = {};    // g_lock: the last place the pose gave
bool g_placeKnown = false;
uint64_t g_placeTick = 0;
float g_letVelocity[3] = {};  // g_lock: the launch at the let-go
float g_letSpin[3] = {};
const char* g_letWhy = "";
uint64_t g_takenAt = 0;
uint64_t g_followSaid = 0;
float g_followMost = 0.0f;
unsigned g_writes = 0;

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

const char* SideName(int side) { return side == 0 ? "left" : "right"; }
const char* HoldName(weapon::Grip g) { return g == weapon::Grip::Reverse ? "reverse" : "forward"; }

// Its place written: +0x150 at its kept scale, its local place (+0x120) and turn (+0x110; it
// has no parent, so local is the world's). g_lock held.
bool WritePlaceLocked(uintptr_t w, const float place[16]) {
    float m[16];
    Scaled(place, g_lengths, g_was, m);
    bool ok = Write(w + kMatrix, m, sizeof(m));
    ok = Write(w + kLocalPlace, place + 12, 3 * sizeof(float)) && ok;
    if (g_quatWay != 0) {
        float q[4];
        QuaternionFor(g_quatWay, place, q);
        ok = Write(w + kLocalTurn, q, sizeof(q)) && ok;
    }
    ++g_writes;
    return ok;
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
    int32_t kindWas = -1;
    ReadValue(w + kMotionKind, &kindWas);
    g_quatWay = Read(w + kLocalTurn, turn, sizeof(turn)) ? QuaternionWay(turn, from) : 0;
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
    std::memcpy(g_was, was, sizeof(was));
    std::memcpy(g_lengths, lengths, sizeof(lengths));
    g_kindWas = kindWas;
    g_takenAt = now;
    g_followSaid = now;
    g_followMost = 0.0f;
    g_writes = 0;
    g_placeKnown = false;
    g_placeTick = now;  // the pose has kStaleMs to give its first place
    const bool letFirst = g_holder.phase() == Phase::Letting;
    g_holder.Taken();
    Log("%s: TOOK %llX (%s, type %d, box %.0f..%.0f, %.0f cm) into the %s hand, %s grip, from %.0f cm: "
        "Keyframed (motion kind was %d)%s; its place is written each image (scale %.2f %.2f %.2f, "
        "local turn %s); damage x%.2f%s",
        kName, static_cast<unsigned long long>(w), g_foreign.def.name, g_foreign.type, g_foreign.low,
        g_foreign.high, g_foreign.high - g_foreign.low, SideName(g_holder.side()), HoldName(g_holder.grip()),
        g_holder.distance(), kindWas, still ? ", stopped" : ", its velocity NOT zeroed", lengths[0], lengths[1],
        lengths[2], g_quatWay > 0 ? "as read" : g_quatWay < 0 ? "conjugate" : "NOT written (does not match)",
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
    if (ok && g_placeKnown) WritePlaceLocked(w, g_place);
    ok = ok && setKind && CallSetKind(g_base + setKind, w + kBody, kDynamic);  // the game's drop
    uintptr_t setVelocity = 0, setSpin = 0;
    alignas(16) float v[4] = {g_letVelocity[0], g_letVelocity[1], g_letVelocity[2], 0.0f};
    alignas(16) float s[4] = {g_letSpin[0], g_letSpin[1], g_letSpin[2], 0.0f};
    const bool launched = ok && Setters(w, &setVelocity, &setSpin) && CallSetVector(setVelocity, w, v) &&
                          CallSetVector(setSpin, w, s);
    int32_t now = -1;
    ReadValue(w + kMotionKind, &now);
    Log("%s: LET GO %llX (%s, %s): %s, motion kind %d, at %.0f cm/s, spin %.1f rad/s%s; held %.1f s, %u writes",
        kName, static_cast<unsigned long long>(w), g_foreign.def.name, g_letWhy,
        ok ? "the game's physics has it again" : "it could NOT be handed back", now,
        std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), std::sqrt(s[0] * s[0] + s[1] * s[1] + s[2] * s[2]),
        launched ? "" : " (the launch NOT set)", static_cast<double>(GetTickCount64() - g_takenAt) / 1000.0,
        g_writes);
    g_holder.Released();
    enemyweapons::SetTaken(w, false);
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
}

bool Ready() { return g_installed.load(std::memory_order_acquire) && g_setKind.load(std::memory_order_acquire) != 0; }

bool Busy(int side) {
    std::lock_guard guard(g_lock);
    return g_holder.Busy(side);
}

bool AskTake(int side, const enemyweapons::Loose& l, float distance, weapon::Grip grip,
             const enemyweapons::Switch& sw) {
    if (!Ready()) {
        Log("%s: the %s grip would take %llX, but the game's code is not as expected: nothing taken", kName,
            SideName(side), static_cast<unsigned long long>(l.weapon));
        return false;
    }
    const Foreign f = Make(l.type, l.low, l.high, sw.turn, sw.slide, sw.damage);
    if (!f.ok) {
        Log("%s: the %s grip at %llX (type %d, %s, box %.0f..%.0f): not taken: %s", kName, SideName(side),
            static_cast<unsigned long long>(l.weapon), l.type, enemyweapons::TypeName(l.type), l.low, l.high, f.why);
        return false;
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
    if (out->phase == Phase::Idle) return false;
    out->foreign = g_foreign;
    std::memcpy(out->from, g_from, sizeof(g_from));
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
    std::memcpy(g_place, world, sizeof(g_place));
    g_placeKnown = true;
    g_placeTick = GetTickCount64();
    WritePlaceLocked(g_holder.weapon(), g_place);
}

void Keep(uint32_t take) {
    std::lock_guard guard(g_lock);
    if (take != g_take || !g_holder.Holding() || !g_placeKnown) return;
    g_placeTick = GetTickCount64();
    WritePlaceLocked(g_holder.weapon(), g_place);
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

void Step(uintptr_t jin) {
    (void)jin;
    if (!g_installed.load(std::memory_order_acquire)) return;
    const bool takeOn = enemyweapons::Current().take;
    const uint64_t now = GetTickCount64();
    static uint64_t lastStep = 0;
    const bool resumed = lastStep != 0 && now - lastStep > kStaleMs;  // after a menu or a load
    lastStep = now;
    std::lock_guard guard(g_lock);
    if (resumed) {
        g_placeTick = now;  // the pose stopped with the camera update: it has kStaleMs again
    }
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
    // The write test (research P4), on every hold: how far the game's +0x150 is from the last
    // place written when the camera update comes. 0 cm: the game keeps what is written.
    float seen[16];
    if (Read(w + kMatrix, seen, sizeof(seen))) {
        const float d = std::sqrt((seen[12] - g_place[12]) * (seen[12] - g_place[12]) +
                                  (seen[13] - g_place[13]) * (seen[13] - g_place[13]) +
                                  (seen[14] - g_place[14]) * (seen[14] - g_place[14]));
        if (std::isfinite(d) && d > g_followMost) g_followMost = d;
    }
    if (now - g_followSaid >= kFollowSayMs) {
        Log("%s: %llX held in the %s hand: the game's +0x150 was at most %.1f cm from the place written (in "
            "%.0f s, %u writes)",
            kName, static_cast<unsigned long long>(w), SideName(g_holder.side()), g_followMost,
            static_cast<double>(now - g_followSaid) / 1000.0, g_writes);
        g_followSaid = now;
        g_followMost = 0.0f;
    }
    WritePlaceLocked(w, g_place);
}

}  // namespace tsv::foreignweapon
