#include "game/AppearanceGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/Appearance.h"
#include "game/SamuraiCreator.h"

namespace tsv::appearance {
namespace {

constexpr const char* kName = "appearance";

std::mutex g_lock;
Config g_config;  // g_lock
bool g_read = false;
std::atomic<bool> g_probeOn{false};  // the probe word, for the game's thread
std::atomic<bool> g_again{false};    // the switch changed: probe Jin again

// No C++ objects here: it must not need unwinding.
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
T Get(uintptr_t address, T fallback) {
    T v{};
    return Read(address, &v, sizeof(T)) ? v : fallback;
}

// Jin: [pawn+0x28] his model data (Dismember.h kDefAt), its rig [def+0x190] -> [+0x18]: the
// count +0x18, the name hashes +0x20 (DismemberGame.cpp Rig).
constexpr uintptr_t kDefAt = 0x28, kSkeletonAt = 0x190;
// His model's groups (LegendsEnemiesGame.cpp GroupOf, +0x58D4E0): [def+0x90], count [def+0x98],
// 0x40 bytes each, then a sorted {hash, group} index; the removed bits [pawn+0x4F0] by the
// group's u16 +0xC; another model at [pawn+0x580] (not followed).
constexpr uintptr_t kGroups = 0x90, kGroupCount = 0x98, kGroupSize = 0x40, kOtherModel = 0x580,
                    kRemovedBits = 0x4F0, kGroupBit = 0xC;
constexpr int32_t kMostGroups = 8192;

// The Legends byte and the gender, each read only where its code is as expected.
// +0x59A960: cmp byte [+0x1D865F8], 1; sete al; ret.
constexpr uint32_t kLegendsTest = 0x59A960, kLegendsByte = 0x1D865F8;
constexpr uint8_t kLegendsCode[] = {0x80, 0x3D};
// +0x522CF0: mov eax, [rcx+0x2814]; cmp eax, -1; ... (rcx = +0x1CF52B0 at +0x79C156).
constexpr uint32_t kGenderGetter = 0x522CF0, kGenderObject = 0x1CF52B0, kGenderAt = 0x2814;
constexpr uint8_t kGenderCode[] = {0x8B, 0x81, 0x14, 0x28, 0x00, 0x00, 0x83, 0xF8, 0xFF};

bool Same(uintptr_t at, const uint8_t* code, size_t n) {
    uint8_t got[16] = {};
    return n <= sizeof(got) && Read(at, got, n) && std::memcmp(got, code, n) == 0;
}

// The hero models the game has registered (+0x79C280, read the same way, nothing called): the
// list of kind 0xE2 at [+0x1ED1FD0 + 0x194C8 + 0xE2 * 0x10] (+0x85F2A0), each node's package
// name at [[node+0x28]+0xB8], the next node at [node+0x70]. "heroine" there means her model is
// loaded in this session.
constexpr uint32_t kHeroLookup = 0x79C280, kRegistry = 0x1ED1FD0, kKindLists = 0x194C8;
constexpr uint32_t kHeroKind = 0xE2, kNextAt = 0x70, kOwnerAt = 0x28, kPackageAt = 0xB8;
constexpr uint8_t kHeroLookupCode[] = {0xBE, 0xCE, 0xE5, 0x72, 0x06, 0xBB, 0xE2, 0x00, 0x00, 0x00};
constexpr uint32_t kHeroLookupCodeAt = 0x13;
constexpr uint32_t kKindListGetter = 0x85F2A0;
constexpr uint8_t kKindListCode[] = {0x48, 0x05, 0xC8, 0x94, 0x01, 0x00};
constexpr uint32_t kKindListCodeAt = 7;

const char* PackageName(uint64_t hash) {
    if (hash == kHeroPackage) return "hero";
    if (hash == kHeroinePackage) return "heroine";
    if (hash == kYoungHeroPackage) return "young_hero";
    return "another";
}

void HeroModels(uintptr_t base) {
    if (!Same(base + kHeroLookup + kHeroLookupCodeAt, kHeroLookupCode, sizeof(kHeroLookupCode)) ||
        !Same(base + kKindListGetter + kKindListCodeAt, kKindListCode, sizeof(kKindListCode))) {
        Log("%s: probe: the hero model list's code is not as expected: not read", kName);
        return;
    }
    uintptr_t node = Get<uintptr_t>(base + kRegistry + kKindLists + kHeroKind * 0x10, 0);
    int n = 0;
    bool heroine = false;
    for (; node >= 0x10000 && n < 32; ++n) {
        const uint64_t package = Get<uint64_t>(Get<uintptr_t>(node + kOwnerAt, 0) + kPackageAt, 0);
        heroine = heroine || package == kHeroinePackage;
        Log("%s: probe:   hero model %d: %llX, package %llX (%s)", kName, n,
            static_cast<unsigned long long>(node), static_cast<unsigned long long>(package),
            PackageName(package));
        node = Get<uintptr_t>(node + kNextAt, 0);
    }
    Log("%s: probe: %d hero model(s) registered; the heroine's %s", kName, n,
        heroine ? "IS loaded in this session" : "is not loaded");
}

uintptr_t RegisteredNode(uintptr_t base, uint64_t package) {
    if (!Same(base + kHeroLookup + kHeroLookupCodeAt, kHeroLookupCode, sizeof(kHeroLookupCode)) ||
        !Same(base + kKindListGetter + kKindListCodeAt, kKindListCode, sizeof(kKindListCode))) {
        return 0;
    }
    uintptr_t node = Get<uintptr_t>(base + kRegistry + kKindLists + kHeroKind * 0x10, 0);
    for (int n = 0; node >= 0x10000 && n < 32; ++n) {
        if (Get<uint64_t>(Get<uintptr_t>(node + kOwnerAt, 0) + kPackageAt, 0) == package) return node;
        node = Get<uintptr_t>(node + kNextAt, 0);
    }
    return 0;
}

bool Registered(uintptr_t base, uint64_t package) { return RegisteredNode(base, package) != 0; }

intptr_t GroupOf(uintptr_t pawn, uintptr_t def, uint64_t hash) {
    if (Get<uintptr_t>(pawn + kOtherModel, 0)) return -1;
    const uintptr_t groups = Get<uintptr_t>(def + kGroups, 0);
    const int32_t n = Get<int32_t>(def + kGroupCount, -1);
    if (!groups || n <= 0 || n > kMostGroups) return 0;
    const uintptr_t index = groups + static_cast<uintptr_t>(n) * kGroupSize;
    int lo = 0, hi = n;
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t at = 0;
        if (!Read(index + static_cast<uintptr_t>(mid) * 16, &at, sizeof(at))) return 0;
        if (at == hash) {
            return static_cast<intptr_t>(Get<uintptr_t>(index + static_cast<uintptr_t>(mid) * 16 + 8, 0));
        }
        if (static_cast<int64_t>(at) < static_cast<int64_t>(hash)) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return 0;
}

bool GroupRemoved(uintptr_t pawn, uintptr_t group) {
    const uint16_t bit = Get<uint16_t>(group + kGroupBit, 0xFFFF);
    const uintptr_t bits = Get<uintptr_t>(pawn + kRemovedBits, 0);
    if (bit == 0xFFFF || !bits) return false;
    return (Get<uint64_t>(bits + (bit >> 6) * 8, 0) >> (bit & 63)) & 1;
}

uintptr_t g_seenPawn = 0, g_seenDef = 0;  // the game's thread
int32_t g_seenCount = -1;
uint64_t g_hashes[kMostJoints];

void Probe(uintptr_t pawn) {
    const uintptr_t def = Get<uintptr_t>(pawn + kDefAt, 0);
    const uintptr_t skeleton = Get<uintptr_t>(def + kSkeletonAt, 0);
    const uintptr_t rig = Get<uintptr_t>(skeleton + 0x18, 0);
    const int32_t count = Get<int32_t>(rig + 0x18, -1);
    const uintptr_t hashes = Get<uintptr_t>(rig + 0x20, 0);
    const bool again = g_again.exchange(false);
    if (!again && pawn == g_seenPawn && def == g_seenDef && count == g_seenCount) return;
    g_seenPawn = pawn;
    g_seenDef = def;
    g_seenCount = count;

    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    int legends = -1;
    int32_t gender = -2;
    if (Same(base + kLegendsTest, kLegendsCode, sizeof(kLegendsCode))) {
        legends = Get<uint8_t>(base + kLegendsByte, 0xFF);
    }
    if (Same(base + kGenderGetter, kGenderCode, sizeof(kGenderCode))) {
        gender = Get<int32_t>(base + kGenderObject + kGenderAt, -2);
    }
    Log("%s: probe: Jin %llX, model data %llX: rig %d joints; Legends byte %d, Legends gender %d "
        "(-2 not read): the game would pick %s",
        kName, static_cast<unsigned long long>(pawn), static_cast<unsigned long long>(def), count,
        legends, gender, PickedModel(legends, gender));
    HeroModels(base);

    if (count > 0 && count <= static_cast<int32_t>(kMostJoints) &&
        Read(hashes, g_hashes, static_cast<size_t>(count) * 8)) {
        int16_t map[kRoleCount];
        const int found = MapRoles(g_hashes, static_cast<uint32_t>(count), map);
        int missing = 0, moved = 0;
        const RigKind kind = Classify(map, &missing, &moved);
        Log("%s: probe: %d of %d VR-body joints found by name, %d elsewhere than on Jin's rig, %d "
            "needed missing: %s",
            kName, found, kRoleCount, moved, missing, RigKindName(kind));
        for (int r = 0; r < kRoleCount; ++r) {
            if (map[r] == kRoles[r].jin) continue;
            Log("%s: probe:   %s: Jin's %d is %d here (the heroine's rig: %d)", kName,
                kRoles[r].what, static_cast<int>(kRoles[r].jin), static_cast<int>(map[r]),
                static_cast<int>(kRoles[r].heroine));
        }
    } else {
        Log("%s: probe: the rig's names not read (table %llX)", kName,
            static_cast<unsigned long long>(hashes));
    }

    const int32_t groups = Get<int32_t>(def + kGroupCount, -1);
    Log("%s: probe: his model has %d groups%s", kName, groups,
        Get<uintptr_t>(pawn + kOtherModel, 0) ? " (another model at +0x580: not read)" : "");
    for (int i = 0; i < kGroupNameCount; ++i) {
        const intptr_t group = GroupOf(pawn, def, NameHash(kGroupNames[i]));
        if (group <= 0) continue;
        Log("%s: probe:   %s: %s", kName, kGroupNames[i],
            GroupRemoved(pawn, static_cast<uintptr_t>(group)) ? "removed" : "shown");
    }
}

// The pawn's three group sets by state (docs/SAMURAI-CREATOR-RESEARCH.md 1, [static]):
// +0x68C400(pawn, i) adds the groups of the hash list at [pawn + 0x3F48 + i*0x30] (its count, an
// int, at +0x3F50) and removes those at [pawn + 0x3F60 + i*0x30] (count +0x3F68), each hash
// through AddGroup +0x587700 / RemoveGroup +0x58F150; filled by +0x6A10A0 from the script native
// +0xCFE770. What the three are is not known: the log says what they hold (the woman option's
// question: are the heroine's groups among them). Read only, nothing called.
constexpr uint32_t kGroupSetsAt = 0x3F48, kGroupSetStep = 0x30, kGroupSetRemove = 0x18;
constexpr int kGroupSets = 3;
constexpr int kMostSetHashes = 64;
// +0x68C45A: mov rbx,[r14+0x3F48]; movsxd rax,dword [r14+0x3F50] (and +0x68C485 for 0x3F60/0x3F68).
constexpr uint32_t kGroupSetsAdd = 0x68C45A, kGroupSetsRemoveCode = 0x68C485;
constexpr uint8_t kGroupSetsAddCode[] = {0x49, 0x8B, 0x9E, 0x48, 0x3F, 0x00, 0x00, 0x49, 0x63, 0x86, 0x50, 0x3F, 0x00, 0x00};
constexpr uint8_t kGroupSetsRemoveBytes[] = {0x49, 0x8B, 0x9E, 0x60, 0x3F, 0x00, 0x00, 0x49, 0x63, 0x86, 0x68, 0x3F, 0x00, 0x00};

// A group hash's mesh name when the mod knows it (the hero's meshes, the probe's list).
std::string GroupName(uint64_t hash) {
    for (int i = 0; i < creator::kHeroMeshCount; ++i) {
        if (creator::GroupHash(creator::kHeroMeshes[i]) == hash) return creator::kHeroMeshes[i];
    }
    for (int i = 0; i < kGroupNameCount; ++i) {
        if (NameHash(kGroupNames[i]) == hash) return kGroupNames[i];
    }
    char hex[24];
    std::snprintf(hex, sizeof(hex), "%016llX", static_cast<unsigned long long>(hash));
    return hex;
}

uint64_t g_setsSeen = ~0ull;  // the game's thread: the lists' pointers and counts, folded

void GroupSets(uintptr_t pawn) {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    static int code = -1;
    if (code < 0) {
        code = Same(base + kGroupSetsAdd, kGroupSetsAddCode, sizeof(kGroupSetsAddCode)) &&
               Same(base + kGroupSetsRemoveCode, kGroupSetsRemoveBytes, sizeof(kGroupSetsRemoveBytes));
        if (!code) Log("%s: probe: the group sets' code (+0x68C400) is not as expected: not read", kName);
    }
    if (!code) return;
    uintptr_t list[kGroupSets][2] = {};
    int32_t count[kGroupSets][2] = {};
    uint64_t fold = pawn;
    for (int i = 0; i < kGroupSets; ++i) {
        for (int k = 0; k < 2; ++k) {
            const uintptr_t at = pawn + kGroupSetsAt + static_cast<uintptr_t>(i) * kGroupSetStep + k * kGroupSetRemove;
            list[i][k] = Get<uintptr_t>(at, 0);
            count[i][k] = Get<int32_t>(at + 8, -1);
            fold = fold * 1099511628211ull ^ list[i][k];
            fold = fold * 1099511628211ull ^ static_cast<uint32_t>(count[i][k]);
        }
    }
    if (fold == g_setsSeen) return;
    g_setsSeen = fold;
    for (int i = 0; i < kGroupSets; ++i) {
        for (int k = 0; k < 2; ++k) {
            const int32_t n = count[i][k];
            std::string names;
            for (int j = 0; j < n && j < kMostSetHashes && list[i][k]; ++j) {
                const uint64_t h = Get<uint64_t>(list[i][k] + static_cast<uintptr_t>(j) * 8, 0);
                names += (j ? " " : "") + GroupName(h);
            }
            Log("%s: probe: group set %d (+0x68C400), %s list: %d group(s)%s%s", kName, i,
                k == 0 ? "add" : "remove", n, n > 0 ? ": " : "", n > kMostSetHashes ? (names + " ...").c_str() : names.c_str());
        }
    }
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"appearance.txt", &present);
    const Config c = Parse(present, text);
    {
        std::lock_guard guard(g_lock);
        if (g_read && c.on == g_config.on && c.probe == g_config.probe && c.unknown == g_config.unknown) {
            return;
        }
        g_config = c;
        g_read = true;
    }
    g_probeOn = c.on && c.probe;
    g_again = true;
    if (!c.on) {
        Log("%s: off (no appearance.txt)", kName);
        return;
    }
    Log("%s: appearance.txt there: probe %s%s (read only; the head and body choices are not "
        "built, docs/JIN-APPEARANCE.md)",
        kName, c.probe ? "on" : "off", c.unknown ? ", unknown words ignored" : "");
}

bool ProbeOn() { return g_probeOn.load(std::memory_order_relaxed); }

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "appearance"; }
    std::wstring_view Switch() const override { return L"appearance.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override { appearance::ReadSwitch(v.Dir()); }
    void OnImage(const feature::ImageCtx& c) override {
        if (c.jin && c.gameplay && ProbeOn()) {
            Probe(c.jin);
            GroupSets(c.jin);  // logged again whenever they change
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

bool ModelRegistered(uint64_t package) {
    return Registered(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), package);
}

uintptr_t RegisteredModel(uint64_t package) {
    return RegisteredNode(reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)), package);
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::appearance
