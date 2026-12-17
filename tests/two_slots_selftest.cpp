// The two slots and the two hands (src/game/ForeignWeaponGame.cpp itself, BackSlot.h, GripHold), run
// against stand-ins for the game's code: a block of memory laid out as its image, with the few
// functions and weapon objects that a taken enemy weapon uses. Bout 368 (2026-12-17): a saber on the
// back, a round shield in the left hand; stowing the shield threw the saber into the open left hand,
// and the right hand could not draw it.
//
//   build\bin\two_slots_selftest.exe

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "common/Log.h"
#include "game/ForeignWeaponGame.h"
#include "game/GearGame.h"

namespace fw = tsv::foreignweapon;
namespace bs = tsv::backslot;
namespace ew = tsv::enemyweapons;

namespace {
int g_checks = 0;
int g_failures = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}
std::vector<std::string> g_log;
std::set<uintptr_t> g_takenNow;
bool Logged(const char* what) {
    for (const std::string& l : g_log) {
        if (l.find(what) != std::string::npos) return true;
    }
    return false;
}
}  // namespace

// What ForeignWeaponGame.cpp calls in the mod.
namespace tsv {
void Log(const char* fmt, ...) {
    char text[2048];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(text, sizeof(text), fmt, args);
    va_end(args);
    g_log.push_back(text);
}
namespace gear {
void TakenScale(int32_t, float* hit, float* mass) { *hit = *mass = 1.0f; }
}  // namespace gear
namespace enemyweapons {
Switch Current() {
    Switch s;
    s.on = s.pull = s.take = s.poles = s.heavy = s.shields = true;
    return s;
}
void SetTaken(uintptr_t weapon, bool taken) {
    if (taken) {
        g_takenNow.insert(weapon);
    } else {
        g_takenNow.erase(weapon);
    }
}
}  // namespace enemyweapons
}  // namespace tsv

namespace {

// --- The stand-in game ---------------------------------------------------------------------------
uint8_t* g_image = nullptr;

// Its TransformChanged: the world's matrix from the local place, and the number moved.
void __fastcall TransformChanged(uint8_t* w) {
    std::memcpy(w + ew::kMatrix + 48, w + ew::kLocalPlace, 12);
    ++*reinterpret_cast<uint32_t*>(w + fw::kTransformStamp);
}

void BuildGame() {
    constexpr size_t kSize = 0x1300000;
    g_image = static_cast<uint8_t*>(VirtualAlloc(nullptr, kSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(g_image);
    dos->e_magic = IMAGE_DOS_SIGNATURE;
    dos->e_lfanew = 0x100;
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(g_image + 0x100);
    nt->Signature = IMAGE_NT_SIGNATURE;
    nt->FileHeader.NumberOfSections = 1;
    nt->FileHeader.SizeOfOptionalHeader = sizeof(IMAGE_OPTIONAL_HEADER64);
    auto* text = reinterpret_cast<IMAGE_SECTION_HEADER*>(reinterpret_cast<uint8_t*>(&nt->OptionalHeader) +
                                                         sizeof(IMAGE_OPTIONAL_HEADER64));
    std::memcpy(text->Name, ".text\0\0\0", 8);
    text->VirtualAddress = 0x1000;
    text->Misc.VirtualSize = 0x1000000;
    // SetMotionKind: the bytes the mod looks for (they set the kind at body +0x3C), then a return.
    const uint8_t setKind[] = {0x83, 0xFA, 0x03, 0x77, 0x18, 0x48, 0x63, 0x41, 0x58, 0x44, 0x8B, 0x44, 0xC1, 0x34, 0x89,
                               0x51, 0x3C, 0x48, 0x63, 0x41, 0x58, 0x44, 0x39, 0x44, 0xC1, 0x34, 0xC3, 0xC3, 0xC3, 0xC3};
    std::memcpy(g_image + fw::kSetMotionKind, setKind, sizeof(setKind));
    g_image[fw::kSetVelocity] = 0xC3;
    g_image[fw::kSetSpin] = 0xC3;
    uint8_t* jump = g_image + fw::kTransformChanged;  // mov rax, TransformChanged; jmp rax
    jump[0] = 0x48;
    jump[1] = 0xB8;
    const uint64_t to = reinterpret_cast<uint64_t>(&TransformChanged);
    std::memcpy(jump + 2, &to, 8);
    jump[10] = 0xFF;
    jump[11] = 0xE0;
    const auto slot = [](uintptr_t at, uint32_t fn) {
        *reinterpret_cast<uint8_t**>(g_image + ew::kWeaponVtable + at) = g_image + fn;
    };
    slot(fw::kSetVelocitySlot, fw::kSetVelocity);
    slot(fw::kSetSpinSlot, fw::kSetSpin);
    slot(fw::kTransformChangedSlot, fw::kTransformChanged);
}

struct Weapon {
    alignas(16) uint8_t bytes[0x800] = {};
    int32_t type = 0;
    float low = 0.0f, high = 0.0f;
    uintptr_t at() const { return reinterpret_cast<uintptr_t>(bytes); }
    int kind() const { return *reinterpret_cast<const int32_t*>(bytes + ew::kMotionKind); }
    float x() const { return *reinterpret_cast<const float*>(bytes + ew::kMatrix + 48); }
    ew::Loose loose() const {
        ew::Loose l;
        l.weapon = at();
        l.type = type;
        l.low = low;
        l.high = high;
        std::memcpy(l.frame, bytes + ew::kMatrix, sizeof(l.frame));
        return l;
    }
};
void Make(Weapon* w, int32_t type, float low, float high) {
    const float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const float q[4] = {0, 0, 0, 1};
    *reinterpret_cast<uint8_t**>(w->bytes) = g_image + ew::kWeaponVtable;
    std::memcpy(w->bytes + ew::kMatrix, m, sizeof(m));
    std::memcpy(w->bytes + ew::kLocalTurn, q, sizeof(q));
    w->bytes[fw::kWorldFlags] = fw::kInWorld;
    *reinterpret_cast<int32_t*>(w->bytes + ew::kMotionKind) = fw::kDynamic;
    w->type = type;
    w->low = low;
    w->high = high;
}

// --- The pose, as CameraProbe.cpp PoseForeign and DriveBackSlot have it ---------------------------
struct Pose {
    bool grip[2] = {};
    bool known[2] = {true, true};  // the hand is tracked
    bool behind[2] = {};           // the hand is behind the right shoulder
    bool was[2] = {};
    uint64_t now = 1000;           // ms, for the watchdog
    fw::GripHold hold[2];
    fw::Swapped swapped;
    bool watchdog = false;

    // One image of 11 ms: the slots' press, the hands, the game's step.
    void Image() {
        now += 11;
        fw::SlungNow slung;
        bool full[2] = {fw::Slung(bs::Slot::Back, &slung), fw::Slung(bs::Slot::Shield, &slung)};
        for (int side = 0; side < 2; ++side) {
            const bool pressed = grip[side] && !was[side];
            was[side] = grip[side];
            bs::Slot from = bs::Slot::Back;
            if (pressed && bs::TakeFrom(side, full[0], full[1], &from) &&
                bs::MayUnsling(bs::Config{}, true, !fw::Busy(side), pressed, behind[side] ? 5.0f : -1.0f) &&
                fw::Unsling(side, from)) {
                full[static_cast<int>(from)] = false;
            }
        }
        watchdog = false;
        for (int side = 0; side < 2; ++side) {
            fw::Now n;
            if (!fw::NowTaken(side, &n) || (n.phase != fw::Phase::Coming && n.phase != fw::Phase::Held)) continue;
            fw::HandsNow hands;
            hands.gripHeld[side] = !hold[side].Update(n.take, grip[side], known[side], now);
            watchdog = watchdog || hold[side].watchdog();
            if (const char* why = fw::MustLetGo(hands, side)) {
                if (!(behind[side] && fw::Sling(n.take, grip[side], &swapped))) fw::Let(n.take, nullptr, nullptr, why);
                continue;
            }
            if (!known[side]) {
                fw::Keep(n.take);
                continue;
            }
            if (n.phase == fw::Phase::Coming) fw::Arrived(n.take);
            float world[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, side ? 50.0f : -50.0f, 0, 0, 1};
            fw::Place(n.take, world);
        }
        fw::Step(0);
    }
    void Images(int n) {
        for (int i = 0; i < n; ++i) Image();
    }
    // A pull into the hand: the press claims the weapon lying there.
    bool Take(int side, const Weapon& w) {
        behind[side] = false;
        grip[side] = true;
        was[side] = true;
        const bool asked = fw::AskTake(side, w.loose(), 10.0f, tsv::weapon::Grip::Forward, ew::Current());
        Images(3);
        return asked;
    }
    void Release(int side, bool atShoulder) {
        behind[side] = atShoulder;
        grip[side] = false;
        Images(3);
        behind[side] = false;
    }
    void Reach(int side) {
        behind[side] = true;
        grip[side] = true;
        Images(3);
        behind[side] = false;
    }
};

uintptr_t InHand(int side) {
    fw::Now n;
    return fw::NowTaken(side, &n) && n.phase == fw::Phase::Held ? n.weapon : 0;
}
uintptr_t InSlot(bs::Slot slot) {
    fw::SlungNow s;
    return fw::Slung(slot, &s) ? s.weapon : 0;
}

void Bout368() {
    g_log.clear();
    Weapon saber, shield;
    Make(&saber, 8, -14.0f, 77.0f);
    Make(&shield, 17, -31.0f, 31.0f);
    Pose p;
    // 08:18:12: the saber onto the back; 08:18:22: the shield into the left hand.
    Check("368: the saber taken", p.Take(1, saber) && InHand(1) == saber.at() && saber.kind() == fw::kKeyframed);
    p.Release(1, true);
    Check("368: slung on the back", InSlot(bs::Slot::Back) == saber.at() && !InHand(1) && !fw::Busy(1));
    Check("368: the shield into the left hand", p.Take(0, shield) && InHand(0) == shield.at());
    // 08:18:57: the right grip at the slot, the shield in the left hand: refused then.
    p.Reach(1);
    Check("368: drawn by the right hand with the shield in the left",
          InHand(1) == saber.at() && InHand(0) == shield.at() && !InSlot(bs::Slot::Back));
    Check("368: each written at its own hand", saber.x() == 50.0f && shield.x() == -50.0f);
    Check("368: both stay taken", g_takenNow.count(saber.at()) && g_takenNow.count(shield.at()));
    p.Release(1, true);
    // 08:19:15: the shield let go there too: the saber came into the open left hand then.
    p.Release(0, true);
    Check("368: the shield goes into its own slot, the weapon untouched",
          InSlot(bs::Slot::Shield) == shield.at() && InSlot(bs::Slot::Back) == saber.at());
    Check("368: no swap", p.swapped.into == bs::Into::Put && !Logged("SWAP"));
    Check("368: both hands free", !fw::Busy(0) && !fw::Busy(1));
    // With both full: the sword by the right hand, the shield by the left, in either order.
    p.Reach(0);
    p.Reach(1);
    Check("both full: the shield to the left hand, the saber to the right",
          InHand(0) == shield.at() && InHand(1) == saber.at());
    // A sword slung beside a stowed shield.
    p.Release(0, true);
    p.Release(1, true);
    Check("a sword slung with a shield stowed: both there",
          InSlot(bs::Slot::Shield) == shield.at() && InSlot(bs::Slot::Back) == saber.at() && !Logged("SWAP"));
    // Only the shield there: either hand takes it.
    p.Reach(1);
    p.Release(1, false);
    Check("let go away from the shoulder: it falls", saber.kind() == fw::kDynamic && !g_takenNow.count(saber.at()));
    p.Reach(1);
    Check("only the shield left: the right hand takes it", InHand(1) == shield.at());
    p.Release(1, false);
    Check("nothing left", !InHand(0) && !InHand(1) && !InSlot(bs::Slot::Back) && !InSlot(bs::Slot::Shield) &&
                              g_takenNow.empty());
}

void SameSlot() {
    g_log.clear();
    Weapon one, two;
    Make(&one, 8, -14.0f, 77.0f);
    Make(&two, 8, -14.0f, 77.0f);
    Pose p;
    p.Take(1, one);
    p.Release(1, true);
    p.Take(1, two);
    p.Release(1, true);  // the let-go: the grip is open
    Check("same slot, the grip open: the new one goes on", InSlot(bs::Slot::Back) == two.at());
    Check("same slot, the grip open: nothing comes into the hand",
          !fw::Busy(1) && !fw::Busy(0) && p.swapped.into == bs::Into::SwapFalls);
    Check("same slot, the grip open: the old one falls", one.kind() == fw::kDynamic && !g_takenNow.count(one.at()));
    // The grip closed again in the same instant: the old one into it, and let go as any.
    p.Take(1, one);
    fw::Now n;
    fw::NowTaken(1, &n);
    fw::Swapped s;
    Check("same slot, the grip closed: slung", fw::Sling(n.take, true, &s) && s.into == bs::Into::SwapToHand);
    p.Images(3);
    Check("same slot, the grip closed: the old one in that hand",
          InHand(1) == two.at() && InSlot(bs::Slot::Back) == one.at());
    p.Release(1, false);
    Check("then let go by an open grip", !InHand(1) && two.kind() == fw::kDynamic);
    fw::DropSlung(bs::Slot::Back, "(the test)");
    p.Images(2);
    Check("dropped from the slot", !InSlot(bs::Slot::Back) && one.kind() == fw::kDynamic && g_takenNow.empty());
}

void Ground() {
    g_log.clear();
    Weapon saber, shield, other;
    Make(&saber, 8, -14.0f, 77.0f);
    Make(&shield, 17, -31.0f, 31.0f);
    Make(&other, 17, -31.0f, 31.0f);
    Pose p;
    p.Take(0, shield);
    Check("ground: the right hand takes with a shield in the left",
          p.Take(1, saber) && InHand(1) == saber.at() && InHand(0) == shield.at());
    Check("ground: said", Logged("two taken weapons at once"));
    Check("ground: a hand with one takes no other", !fw::AskTake(1, other.loose(), 10.0f, tsv::weapon::Grip::Forward,
                                                                 ew::Current()));
    Check("ground: nor what the other hand has", !fw::AskTake(1, shield.loose(), 10.0f, tsv::weapon::Grip::Forward,
                                                              ew::Current()));
    p.Release(1, false);
    Check("ground: one let go, the other kept", !InHand(1) && InHand(0) == shield.at() &&
                                                    shield.kind() == fw::kKeyframed && saber.kind() == fw::kDynamic);
    p.Release(0, false);
    // Two hands on a pole: it goes over only to an empty hand.
    Weapon spear;
    Make(&spear, 15, -120.0f, 100.0f);
    p.Take(1, spear);
    fw::Now n;
    fw::NowTaken(1, &n);
    const float local[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    p.Take(0, shield);
    Check("pole: never over to a hand with a shield", !fw::HandOver(n.take, 0, local) && InHand(1) == spear.at());
    p.Release(0, false);
    p.grip[0] = true;
    p.was[0] = true;
    Check("pole: over to the empty hand", fw::HandOver(n.take, 0, local));
    p.grip[1] = false;
    p.Images(3);
    Check("pole: held there", InHand(0) == spear.at() && !fw::Busy(1));
    p.Release(0, false);
    Check("pole: and let go", !InHand(0) && g_takenNow.empty());
}

void Watchdog() {
    Weapon saber;
    Make(&saber, 8, -14.0f, 77.0f);
    Pose p;
    p.Take(1, saber);
    p.known[1] = false;  // the hand lost, and the grip let go meanwhile: kept, as the katana is
    p.grip[1] = false;
    p.Images(60);
    Check("watchdog: a lost hand keeps it", InHand(1) == saber.at());
    p.known[1] = true;
    p.Images(20);  // 220 ms
    Check("watchdog: back, the grip open under 250 ms: kept yet", InHand(1) == saber.at());
    bool fired = false;
    for (int i = 0; i < 6; ++i) {
        p.Image();
        fired = fired || p.watchdog;
    }
    Check("watchdog: then let go", fired && !fw::Busy(1) && saber.kind() == fw::kDynamic);
}

}  // namespace

int main() {
    BuildGame();
    fw::Install(reinterpret_cast<uintptr_t>(g_image));
    Check("the stand-in game is as expected", fw::Ready());
    Bout368();
    SameSlot();
    Ground();
    Watchdog();
    fw::Remove();
    if (g_failures) {
        for (const std::string& l : g_log) std::printf("  log: %s\n", l.c_str());
    }
    std::printf("two_slots_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
