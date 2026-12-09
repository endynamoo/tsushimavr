#include "game/GearGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "xr/HeadTracking.h"

namespace tsv::gear {
namespace {

// [static, build v1053.9.1110.1020; docs/LEGENDS-GEAR.md 2.1 to 2.3] For the probe only: read,
// never written.
constexpr uintptr_t kInventory = 0x1CF52B0;     // the game's one inventory object
constexpr uintptr_t kAugmentList = 0x2D50;      // its augments: pointer, then the count at +8
constexpr uintptr_t kAugmentCount = 0x2D58;
constexpr uintptr_t kAugmentSize = 0x50;
constexpr uintptr_t kInfoRoot = 0x34EA180;      // [[+0x34EA180] + 0x28]: the augment info
constexpr uintptr_t kInfoAt = 0x28;
constexpr uintptr_t kModeByte = 0x1D865F8;      // the inventory's bank: 0, 1 (Legends?), 2
constexpr uintptr_t kHeroStats = 0x43A8;        // the hero's stat floats
constexpr uintptr_t kHeroMost = 0x40D8;         // Jin's most of each craft kind (0: not his yet)

constexpr uint64_t kProbeMs = 10000;

uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
std::atomic<bool> g_probe{false};
std::atomic<int> g_gameMost[2] = {-1, -1};  // kunai, smoke
std::atomic<int> g_capacity[2] = {-1, -1};
CountAccess g_counts;

std::mutex g_mutex;
std::wstring g_dir;  // the game folder, with its separator
bool g_loaded = false;
bool g_dirty = false;
Inventory g_inv;
Rng g_rng(0);

// --- Guarded reads -----------------------------------------------------------------------
template <typename T>
bool ReadValue(uintptr_t address, T* out) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(address), sizeof(T));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::string ReadText(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

void UpdateCapacities() {  // g_mutex held
    const int crafts[2] = {kCraftKunai, kCraftSmoke};
    for (int i = 0; i < 2; ++i) {
        g_capacity[i].store(Capacity(g_inv, crafts[i], g_gameMost[i].load(std::memory_order_relaxed)),
                            std::memory_order_relaxed);
    }
}

// --- The probe (gear.txt probe): the game's own augment system, read only -----------------
void Probe(uintptr_t jin, uint64_t now) {
    static uint64_t last = 0;
    if (!g_base || now - last < kProbeMs) return;
    last = now;
    const uintptr_t inv = g_base + kInventory;
    uintptr_t list = 0;
    uint64_t count = 0;
    const bool listRead = ReadValue(inv + kAugmentList, &list) && ReadValue(inv + kAugmentCount, &count);
    uint8_t mode = 0xFF;
    ReadValue(g_base + kModeByte, &mode);
    uintptr_t root = 0, info = 0, table = 0, second = 0;
    uint64_t tableCount = 0, secondCount = 0;
    const bool infoRead = ReadValue(g_base + kInfoRoot, &root) && ReadValue(root + kInfoAt, &info) && info;
    if (infoRead) {
        ReadValue(info + 0x50, &table);
        ReadValue(info + 0x58, &tableCount);
        ReadValue(info + 0x60, &second);
        ReadValue(info + 0x68, &secondCount);
    }
    Log("gear probe: the mode byte %u; augments %s: %llu at %llX; the info root %llX -> %llX: the item info "
        "table %llX x %u (0xF0 each), the second %llX x %u (0xC0 each)%s",
        mode, listRead ? "read" : "NOT read", static_cast<unsigned long long>(count & 0xFFFFFFFFull),
        static_cast<unsigned long long>(list), static_cast<unsigned long long>(root),
        static_cast<unsigned long long>(info), static_cast<unsigned long long>(table),
        static_cast<unsigned>(tableCount & 0xFFFFFFFFull), static_cast<unsigned long long>(second),
        static_cast<unsigned>(secondCount & 0xFFFFFFFFull),
        infoRead && (tableCount & 0xFFFFFFFFull) ? ": POPULATED" : ": empty or not there");
    const uint32_t shown = static_cast<uint32_t>(std::min<uint64_t>(count & 0xFFFFFFFFull, 4));
    for (uint32_t i = 0; listRead && list && i < shown; ++i) {
        const uintptr_t r = list + i * kAugmentSize;
        uint32_t id = 0, infoIndex = 0, kind = 0, rarity = 0, level = 0, slot = 0;
        uint64_t perk = 0;
        ReadValue(r + 0x00, &id);
        ReadValue(r + 0x04, &infoIndex);
        ReadValue(r + 0x10, &kind);
        ReadValue(r + 0x14, &rarity);
        ReadValue(r + 0x28, &level);
        ReadValue(r + 0x38, &perk);
        ReadValue(r + 0x48, &slot);
        Log("gear probe: augment %u: id %u, info %u, kind %u, +0x14 %u (rarity?), +0x28 %u (level?), +0x38 "
            "%016llX (perk?), +0x48 %u (slot?)",
            i, id, infoIndex, kind, rarity, level, static_cast<unsigned long long>(perk), slot);
    }
    if (jin) {
        const int stats[] = {120, 40, 105, 186, 224, 246};
        const char* names[] = {"MeleeDamageScale", "DoubleDamageChance", "KunaiClipSize", "SmokeBombClipSize",
                               "DamageVsOniScale", "LegendaryEquipCount"};
        char line[400];
        int at = 0;
        for (int i = 0; i < 6; ++i) {
            float v = NAN;
            ReadValue(jin + kHeroStats + 4 * static_cast<uintptr_t>(stats[i]), &v);
            at += std::snprintf(line + at, sizeof(line) - static_cast<size_t>(at), "%s%s (%d) %.3f",
                                i ? ", " : "", names[i], stats[i], v);
            if (at >= static_cast<int>(sizeof(line))) break;
        }
        int32_t kunaiMost = -1, smokeMost = -1;
        ReadValue(jin + kHeroMost + 4 * kCraftKunai, &kunaiMost);
        ReadValue(jin + kHeroMost + 4 * kCraftSmoke, &smokeMost);
        Log("gear probe: Jin's stats: %s; his most: kunai %d, smoke bombs %d", line, kunaiMost, smokeMost);
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    g_rng = Rng(static_cast<uint32_t>(GetTickCount64() ^ (base >> 12)));
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void SetCountAccess(const CountAccess& access) { g_counts = access; }

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = ReadText(dir + L"gear.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        const Config c = Parse(text, present);
        Log("gear: gear.txt %s: %s%s", present ? "read" : "not there", c.on ? "ON" : "off",
            c.on ? (c.probe ? " with the probe (the game's augments, read only, every 10 s)" : "") : "");
        g_on.store(c.on, std::memory_order_relaxed);
        g_probe.store(c.on && c.probe, std::memory_order_relaxed);
        lastText = text;
        lastPresent = present;
    }
    if (!g_on.load(std::memory_order_relaxed)) return;
    const std::wstring path = dir + L"tsushimavr_gear.json";
    bool loaded = false;
    {
        std::lock_guard lock(g_mutex);
        g_dir = dir;
        loaded = g_loaded;
    }
    if (!loaded) {
        bool there = false;
        const std::string save = ReadText(path, &there);
        Inventory inv;
        std::string error;
        int skipped = 0;
        if (!there) {
            Log("gear: no tsushimavr_gear.json yet: nothing of ours worn (the game's own gear)");
        } else if (!FromJson(save, &inv, &error, &skipped)) {
            std::error_code ec;
            std::filesystem::path bad(path);
            bad += L".bad";
            std::filesystem::rename(std::filesystem::path(path), bad, ec);
            Log("gear: tsushimavr_gear.json is BROKEN (%s): set aside as tsushimavr_gear.json.bad%s; starting "
                "with nothing of ours worn",
                error.c_str(), ec ? " (that FAILED: it will be written over)" : "");
            inv = Inventory{};
        } else {
            Log("gear: tsushimavr_gear.json read: katana %s; ghost1 %s; ghost2 %s; the satchel %d of %d%s",
                inv.In(Slot::Katana).Valid() ? Describe(inv.In(Slot::Katana)).c_str() : "the game's",
                inv.In(Slot::Gadget1).Valid() ? Describe(inv.In(Slot::Gadget1)).c_str() : "the game's",
                inv.In(Slot::Gadget2).Valid() ? Describe(inv.In(Slot::Gadget2)).c_str() : "the game's",
                static_cast<int>(inv.satchel.size()), kSatchelSize,
                skipped ? " (some entries made no sense and were left out)" : "");
        }
        std::lock_guard lock(g_mutex);
        g_inv = std::move(inv);
        g_loaded = true;
        UpdateCapacities();
        return;
    }
    std::string json;
    {
        std::lock_guard lock(g_mutex);
        if (!g_dirty) return;
        g_dirty = false;
        json = ToJson(g_inv);
    }
    std::string error;
    if (WriteAtomic(std::filesystem::path(path), json, &error)) {
        Log("gear: saved tsushimavr_gear.json (%zu bytes)", json.size());
    } else {
        Log("gear: saving tsushimavr_gear.json FAILED: %s (tried again on the next change)", error.c_str());
    }
}

int Update(const Frame& f, gadgetmesh::Placed* out, int most) {
    (void)out;
    (void)most;
    if (!g_on.load(std::memory_order_relaxed)) return 0;
    {
        std::lock_guard lock(g_mutex);
        if (!g_loaded) return 0;
    }
    if (g_probe.load(std::memory_order_relaxed)) Probe(f.jin, GetTickCount64());
    return 0;  // the drops, the pickups and the body slots come next
}

int LooseNear(const float jin[3], Loose* out, int most) {
    (void)jin;
    (void)out;
    (void)most;
    return 0;
}

void TakeByPull(int side, uint32_t id) {
    (void)side;
    (void)id;
}

float FloorScale(hitskill::Kind kind) {
    (void)kind;
    return 1.0f;
}

int ClampCount(int kind, int was, int wanted) {
    (void)kind;
    (void)was;
    return wanted;
}

}  // namespace tsv::gear
