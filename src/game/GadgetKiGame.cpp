#include "game/GadgetKiGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <string>

#include "common/Log.h"
#include "game/InfiniteResolveGame.h"
#include "game/KiGame.h"
#include "game/ModSaveGame.h"
#include "game/PracticeYardGame.h"
#include "game/SaveBackup.h"

namespace tsv::gadgetki {
namespace {

// +0x8E87A0(person, id): does the player hold this permission (its bytes as DodgeWindowGame.cpp
// checks them). The game's own test of a quick-fire tool (+0x8E88B0) asks it for
// [+0x180B690 + ammo * 4]: 82 the kunai, 83 the smoke bomb, 84 the sticky bomb [static].
constexpr uintptr_t kHasPermission = 0x8E87A0;
constexpr uint8_t kHasPermissionBytes[12] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57,
                                             0x48, 0x83, 0xEC, 0x20, 0x8B, 0xFA};
constexpr uintptr_t kToolPermission = 0x180B690;
constexpr int kTools[] = {torsogadgets::kAmmoKunai, torsogadgets::kAmmoSmoke, torsogadgets::kAmmoSticky};
constexpr int kToolPermissions[] = {82, 83, 84};
constexpr int kToolCount = 3;
using HasPermissionFn = bool (*)(uintptr_t person, int id);

std::atomic<uint32_t> g_learned{0};  // bit i: kTools[i]
std::atomic<bool> g_permissionBroken{false};

std::atomic<bool> g_backupWanted{false};
std::atomic<bool> g_backedUp{false};
savebackup::Job g_backupJob;  // the game's thread (Tick)

bool SameBytes(uintptr_t address, const void* bytes, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(address), bytes, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 1 yes, 0 no, -1 it faulted.
int AskPermission(HasPermissionFn fn, uintptr_t person, int id) {
    __try {
        return fn(person, id) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

void ReadLearned(uintptr_t base, uintptr_t jin) {
    static const bool known =
        SameBytes(base + kHasPermission, kHasPermissionBytes, sizeof(kHasPermissionBytes)) &&
        SameBytes(base + kToolPermission + torsogadgets::kAmmoKunai * 4, kToolPermissions,
                  sizeof(kToolPermissions));
    static uint32_t said = ~0u;
    if (!known || g_permissionBroken.load(std::memory_order_relaxed)) {
        if (said == ~0u) {
            said = 0;
            Log("gadget ki: the game's test of a learned tool is NOT as expected: a gadget at 0 stays "
                "hidden until one is found, as before");
        }
        return;
    }
    const auto has = reinterpret_cast<HasPermissionFn>(base + kHasPermission);
    uint32_t bits = 0;
    for (int i = 0; i < kToolCount; ++i) {
        const int yes = AskPermission(has, jin, kToolPermissions[i]);
        if (yes < 0) {
            g_permissionBroken.store(true, std::memory_order_relaxed);
            Log("gadget ki: the game's test of a learned tool FAULTED: not asked again this session");
            return;
        }
        if (yes > 0) bits |= 1u << i;
    }
    g_learned.store(bits, std::memory_order_relaxed);
    if (bits != said) {
        said = bits;
        Log("gadget ki: learned, so always on the body while Ki pays: kunai %s, smoke bomb %s, sticky "
            "bomb %s",
            bits & 1 ? "yes" : "no", bits & 2 ? "yes" : "no", bits & 4 ? "yes" : "no");
    }
}

void Backup() {
    if (!g_backupWanted.load(std::memory_order_relaxed) || g_backedUp.load(std::memory_order_relaxed)) {
        return;
    }
    const std::wstring player = modsave::PlayerFolder();
    if (player.empty()) return;  // the game has not built its save folder yet: asked again
    if (g_backupJob.Step(true, modsave::SavesBase(), player, GetTickCount64(), "gadget ki",
                         [](const std::string& line) { Log("%s", line.c_str()); }) > 0) {
        g_backedUp.store(true, std::memory_order_relaxed);
        Log("gadget ki: the save folder is backed up to %ls: a count at 0 may be raised to 1",
            g_backupJob.Folder().c_str());
    }
}

}  // namespace

bool Active() { return ki::GadgetsPay() && !practiceyard::Running(); }

int HowMany(ki::Ability a, float reserved) {
    if (!Active()) return -1;
    return Payable(ki::The().Have(), reserved, ki::The().CostOf(a), ki::The().Free());
}

bool CanPay(ki::Ability a, float reserved) { return HowMany(a, reserved) != 0; }

float Price(ki::Ability a, int count) {
    if (!Active() || ki::The().Free() || count <= 0) return 0.0f;
    return ki::The().CostOf(a) * static_cast<float>(count);
}

void Refuse(ki::Ability a, const char* where, float reserved) {
    const float cost = ki::The().CostOf(a);
    Log("gadget ki: %s refused %s: nothing left the hand, nothing spent", ki::AbilityName(a), where);
    ki::Refuse(a, ki::Refusal::NotEnough, ki::The().Have(), cost + (reserved > 0.0f ? reserved : 0.0f));
}

bool Pay(ki::Ability a, const char* what) {
    if (!CanPay(a)) {
        Refuse(a, what);
        return false;
    }
    if (!ki::Pay(0, a, ki::The().CostOf(a))) return false;  // another thread was first: said there
    Log("gadget ki: %s: %s", ki::AbilityName(a), what);
    return true;
}

void Refund(ki::Ability a, const char* why) { ki::Refund(a, why); }

int KeepCount(int kind, int was, int wanted, uint64_t reason, bool spilled) {
    const int uses = Uses(kind, was, wanted, reason);
    if (uses == 0 || !Active()) return wanted;
    const ki::Ability a = OfKind(kind);
    const float price = ki::The().CostOf(a) * static_cast<float>(uses);
    const char* name = infinitearrows::KindName(kind);
    if (!ki::Pay(0, a, price)) {
        Log("gadget ki: %d %s already flew and Ki could NOT pay: the game's own ammunition has (%d -> %d%s, "
            "reason %016llX)",
            uses, name, was, wanted, spilled ? ", the horse's" : "", static_cast<unsigned long long>(reason));
        return wanted;
    }
    Log("gadget ki: %s: the game took %d %s (%d -> %d%s, reason %016llX%s): Ki paid, the count stays %d",
        ki::AbilityName(a), uses, name, was, wanted, spilled ? ", the horse's" : "",
        static_cast<unsigned long long>(reason), reason == kShotReason ? ", the bow's shot" : "", was);
    return was;
}

Heal BeginHeal(uintptr_t jin) {
    if (!Active()) return Heal::Games;
    if (!Pay(ki::Ability::Gourd, "a drink, as the game is asked for the heal")) return Heal::Refused;
    infiniteresolve::BeginPaidHeal(jin);
    return Heal::Paid;
}

void EndHeal(uintptr_t jin, bool took) {
    const bool spent = infiniteresolve::EndPaidHeal(jin);
    // Every heal in the logs took its Resolve inside the ask. A yes without it is no drink yet: if
    // the game spends it later, PayHealSpend pays then. Without the setter's hook nothing is seen:
    // a yes is a drink.
    if (!took || (!spent && infiniteresolve::PlaceKnown())) {
        gadgetki::Refund(ki::Ability::Gourd, took ? "the game said yes and took no Resolve: no drink seen"
                                                  : "the game gave no heal");
    }
}

bool PayHealSpend() {
    if (!Active()) return false;
    if (!ki::Pay(0, ki::Ability::Gourd, ki::The().CostOf(ki::Ability::Gourd))) {
        Log("gadget ki: a heal already started and Ki could NOT pay: its Resolve has");
        return false;
    }
    Log("gadget ki: Gourd: a drink, as the game takes the heal's Resolve");
    return true;
}

bool Learned(int ammo) {
    for (int i = 0; i < kToolCount; ++i) {
        if (kTools[i] == ammo) return (g_learned.load(std::memory_order_relaxed) >> i) & 1u;
    }
    return false;
}

bool MayLend() {
    if (g_backedUp.load(std::memory_order_relaxed)) return true;
    g_backupWanted.store(true, std::memory_order_relaxed);
    return false;
}

void Tick(uintptr_t base, uintptr_t jin) {
    static uint64_t next = 0;
    static int said = -1;
    const uint64_t now = GetTickCount64();
    if (now < next) return;
    next = now + 500;
    const bool active = Active();
    if (static_cast<int>(active) != said) {
        said = active;
        const auto cost = [](ki::Ability a) { return static_cast<double>(ki::The().CostOf(a)); };
        if (active) {
            Log("gadget ki: ON: gadgets cost Ki, not ammunition: an arrow %g, a kunai %g, a smoke bomb %g, "
                "another bomb %g, a drink %g (ki.txt `cost`, 0 free)%s; the game's counts and its Resolve "
                "stay as they are; ki.txt `gadgets ammo` uses the ammunition again",
                cost(ki::Ability::Arrow), cost(ki::Ability::Kunai), cost(ki::Ability::Smoke),
                cost(ki::Ability::Bomb), cost(ki::Ability::Gourd), ki::The().Free() ? "; FREE now" : "");
        } else {
            Log("gadget ki: not paying: gadgets use the game's ammunition, the gourd its Resolve (%s)",
                practiceyard::Running() ? "the training yard runs: nothing is used up there"
                                        : "ki.txt says `gadgets ammo` or `off`");
        }
    }
    if (active && base && jin) ReadLearned(base, jin);
    Backup();
}

}  // namespace tsv::gadgetki
