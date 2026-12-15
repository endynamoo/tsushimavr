#pragma once

// The Legends bridge, research probe (docs/LEGENDS-BRIDGE.md). Pure: no game or Windows code
// (tests/legends_bridge_selftest.cpp). The game side is LegendsBridgeGame.cpp.
//
// The owner (2026-12-15): "bridge their Legends code so single player knows where it's at for the
// certain things we want to use". This file only FINDS: the game's runtime pack request (the code
// behind the script's ENSURE_DEFAULT_CHARACTERS), its pack table, the Legends mode byte and the
// inventory's mode field, and the global factory slots (the ammo templates). It reads, never writes
// and never calls the game. oni.txt's development word `bridge_probe` turns the log on.
//
// [static, build v1053.9.1110.1020]
// - ENSURE_DEFAULT_CHARACTERS' body +0x657EA0(ctx, list of pack hashes): a pack request of its own
//   (`[+0x33C8B28]`) made by NewPackReq +0x91DF40(requests +0x180BE70, 1, 0.0), registered by
//   +0x91C5D0, each hash looked up in the pack table (+0x4ECBE0(packs +0x149BB60, hash) -> index,
//   0xFFFF if not listed) and added by +0x91CD10(requests, req, hash, category 8).
// - The pack table: [packs + 8] -> +0x10 count (int), +0x18 the sorted pack name hashes (int64,
//   signed order). A pack's hash is the name hash of "<name>.sprig" (m_lm_soul_link.sprig), or of
//   the plain name for the plain packages (hero, heroine).
// - The requests: requests +0x08 the first request, each request +0x28 the next, +0x38 its entries
//   (0x10 each: +0 the pack hash, +8 the category (0..35), +9 the state), +0x40 their count,
//   +0x58 its priority, +0x5C registered.
// - IsLegends +0x59A960 `cmp byte [mode], 1; sete al; ret`: the mode byte (+0x1D865F8) is the
//   inventory's (+0x1CF52B0) +0x91348: {u8 mode, u32 slot} at +0x91348, the pending mode +0x91350.
// - The factory slots +0x33C88E0 (60 weak refs), set by REGISTER_FACTORY's body +0x659130.

#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace tsv::legendsbridge {

// The game's name hash (h = h * 101 + c, 64 bits), as MainMenu.h and LegendsEnemies.h use it.
inline constexpr uint64_t NameHash(const char* s) {
    uint64_t h = 0;
    for (; *s; ++s) h = h * 101u + static_cast<uint8_t>(*s);
    return h;
}

// --- The packs the probe names -------------------------------------------------------------

struct PackName {
    const char* name;  // as logged
    bool sprig;        // its hash is of "<name>.sprig"
    bool legends;      // a Legends pack (counted in the summary)
};

// The 34 Legends mission packages (docs/LEGENDS-WORLD.md), the two sound packages the mode picks,
// the Legends raid's missions, and a few always-there packs to show the table is read right.
inline constexpr PackName kPacks[] = {
    {"m_lm_4p_survival_01", true, true},      {"m_lm_4p_survival_01_nm_a", true, true},
    {"m_lm_4p_survival_02", true, true},      {"m_lm_4p_survival_03", true, true},
    {"m_lm_4p_survival_04", true, true},      {"m_lm_4p_survival_05", true, true},
    {"m_lm_4p_survival_06", true, true},      {"m_lm_boats", true, true},
    {"m_lm_hero_attunement", true, true},     {"m_lm_hwacha", true, true},
    {"m_lm_invisible_enemies", true, true},   {"m_lm_menu", true, true},
    {"m_lm_radial_boon", true, true},         {"m_lm_raid_a_01", true, true},
    {"m_lm_raid_a_01_nm", true, true},        {"m_lm_raid_a_02", true, true},
    {"m_lm_raid_a_03", true, true},           {"m_lm_shieldman", true, true},
    {"m_lm_soul_link", true, true},           {"m_lm_spirit_arrow", true, true},
    {"m_lm_teamfight_01", true, true},        {"m_lm_teamfight_02", true, true},
    {"m_lm_teamfight_03", true, true},        {"m_lm_teamfight_04", true, true},
    {"m_lm_tengu", true, true},               {"m_lm_training", true, true},
    {"m_lm_trials_blood_ritual", true, true}, {"m_lm_trials_boss", true, true},
    {"m_lm_trials_fortress_front", true, true}, {"m_lm_trials_fortress_mid", true, true},
    {"m_lm_trials_obelisk", true, true},      {"m_lm_trials_overlook", true, true},
    {"m_lm_trials_ridge", true, true},        {"m_lm_trials_village", true, true},
    {"legends_mode_sound", true, true},       {"game_missions_raid_a", true, true},
    {"heroine", false, true},
    {"single_player_sound", true, false},     {"common_sound", true, false},
    {"core_common", true, false},             {"core_tsu", true, false},
    {"core_iki", true, false},                {"game", true, false},
    {"game_missions_tsu", true, false},       {"hero", false, false},
};
inline constexpr int kPackCount = static_cast<int>(sizeof(kPacks) / sizeof(kPacks[0]));

inline uint64_t PackHash(const PackName& p) {
    char full[96];
    std::snprintf(full, sizeof(full), "%s%s", p.name, p.sprig ? ".sprig" : "");
    return NameHash(full);
}

// The name of a pack hash, or nullptr.
inline const char* PackNameOf(uint64_t hash) {
    for (const PackName& p : kPacks) {
        if (PackHash(p) == hash) return p.name;
    }
    return nullptr;
}

// The pack table's lookup, as +0x4ECBE0 does it: a binary search of the sorted hashes in signed
// order. `at(i)` reads hash i (false: not readable). The index, or -1 (not listed, or unreadable).
template <typename At>
int FindPack(int count, uint64_t hash, At at) {
    if (count <= 0 || count > 100000) return -1;
    int lo = 0, hi = count;
    const int64_t want = static_cast<int64_t>(hash);
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        uint64_t got = 0;
        if (!at(mid, &got)) return -1;
        const int64_t g = static_cast<int64_t>(got);
        if (g == want) return mid;
        if (want < g) hi = mid;
        else lo = mid + 1;
    }
    return -1;
}

// --- The pieces of the game's code, found by their bytes -----------------------------------

// ENSURE_DEFAULT_CHARACTERS' body (+0x657EA0, 262 bytes): every rel32 a wildcard.
inline constexpr uint32_t kEnsure = 0x657EA0;
inline constexpr char kEnsurePattern[] =
    "40 57 48 83 EC 20 48 8D 0D ?? ?? ?? ?? 48 8B FA E8 ?? ?? ?? ?? 84 C0 0F 85 ?? ?? ?? ?? 48 83 "
    "3D ?? ?? ?? ?? 00 48 89 5C 24 30 75 ?? 0F 57 D2 48 8D 0D ?? ?? ?? ?? BA 01 00 00 00 E8 ?? ?? ?? "
    "?? 48 8B D8 48 85 C0 74 ?? FF 40 08 48 8B 0D ?? ?? ?? ?? 48 85 C9 74 ?? 83 41 08 FF 75 ?? E8 ?? "
    "?? ?? ?? 48 89 1D ?? ?? ?? ?? 48 85 DB 74 ?? 48 8B 05 ?? ?? ?? ?? 80 78 04 00 74 ?? 48 8B D3 48 "
    "8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8B 1F 48 63 47 08 48 8D 3C C3 48 3B DF 74 ?? 48 89 74 24 38 "
    "90 48 8B 33 48 8B 0D ?? ?? ?? ?? 48 8B D6 E8 ?? ?? ?? ?? 85 C0 79 ?? 48 8B D6 48 8D 0D ?? ?? ?? "
    "?? E8 ?? ?? ?? ?? 66 83 F8 FF 74 ?? 48 8B 15 ?? ?? ?? ?? 83 7A 40 07 7D ?? 41 B9 08 00 00 00 48 "
    "8D 0D ?? ?? ?? ?? 4C 8B C6 E8 ?? ?? ?? ?? 48 83 C3 08 48 3B DF 75 ?? 48 8B 74 24 38 48 8B 5C 24 "
    "30 48 83 C4 20 5F C3";
inline constexpr size_t kEnsureSize = 262;

// A rel32 field: where its 4 bytes are and where its instruction ends (both from the start).
struct Rel {
    uint8_t field;
    uint8_t end;
};
inline constexpr Rel kEnsureOwnReq = {32, 37};    // cmp qword [ENSURE's own request], 0
inline constexpr Rel kEnsureRequests = {50, 54};  // lea rcx, [requests]
inline constexpr Rel kEnsureNewReq = {60, 64};    // call NewPackReq
inline constexpr Rel kEnsureRegister = {134, 138};  // call RegisterReq
inline constexpr Rel kEnsurePacks = {188, 192};   // lea rcx, [packs]
inline constexpr Rel kEnsureFind = {193, 197};    // call FindPack
inline constexpr Rel kEnsureAdd = {233, 237};     // call AddPackToReq (deduped, category 8)

// REGISTER_FACTORY's body (+0x659130): `cmp r8d, 0x3B` (60 slots) ... `lea rcx, [slots]`.
inline constexpr uint32_t kFactorySet = 0x659130;
inline constexpr char kFactoryPattern[] =
    "41 83 F8 3B 77 ?? 53 48 83 EC 20 48 8B DA 48 85 D2 74 ?? 48 8B 42 28 80 B8 B8 00 00 00 04 75 ?? "
    "48 8D 0D ?? ?? ?? ??";
inline constexpr size_t kFactorySize = 39;
inline constexpr Rel kFactorySlots = {35, 39};
inline constexpr int kFactorySlotCount = 60;

// The mode's reader +0x59C1BB (in +0x59C180): movzx eax, byte [mode]; ... lea rcx, [inventory];
// ... call SetMode (+0x52CCC0, whose `cmp [rcx+disp32], dl` gives the mode field's place).
inline constexpr uint32_t kModeRead = 0x59C1BB;
inline constexpr char kModePattern[] =
    "48 8B 8B 48 E9 01 00 0F B6 05 ?? ?? ?? ?? 48 83 C1 04 88 44 24 30 E8 ?? ?? ?? ?? 89 44 24 34 48 "
    "8D 0D ?? ?? ?? ?? 48 8B 54 24 30 E8 ?? ?? ?? ??";
inline constexpr size_t kModeSize = 48;
inline constexpr Rel kModeByte = {10, 14};
inline constexpr Rel kModeInventory = {34, 38};
inline constexpr Rel kModeSetter = {44, 48};
// SetMode's first bytes: push rbx; sub rsp, 0x20; mov rbx, rcx; cmp [rcx+disp32], dl.
inline constexpr char kSetModePattern[] = "40 53 48 83 EC 20 48 8B D9 38 91 ?? ?? ?? ?? 75";
inline constexpr size_t kSetModeSize = 16;
inline constexpr size_t kSetModeField = 11;  // the disp32: the mode field (+0x91348)

// IsLegends +0x59A960: cmp byte [rip+disp32], 1; sete al; ret.
inline constexpr uint32_t kIsLegends = 0x59A960;
inline constexpr char kIsLegendsPattern[] = "80 3D ?? ?? ?? ?? 01 0F 94 C0 C3";
inline constexpr size_t kIsLegendsSize = 11;
inline constexpr Rel kIsLegendsByte = {2, 7};

// The target of a rel32 field in code read at `fn` (an RVA).
inline uint32_t Target(const uint8_t* code, uint32_t fn, Rel r) {
    int32_t d = 0;
    std::memcpy(&d, code + r.field, 4);
    return static_cast<uint32_t>(static_cast<int64_t>(fn) + r.end + d);
}

// What was found (RVAs; 0 = not found).
struct Found {
    uint32_t ensure = 0, requests = 0, ensureReq = 0, newReq = 0, registerReq = 0, packs = 0,
             findPack = 0, addPack = 0;
    uint32_t factorySet = 0, slots = 0;
    uint32_t isLegends = 0, modeByte = 0, inventory = 0, setMode = 0;
    int32_t modeField = 0;  // +0x91348 in the inventory
    bool Packs() const { return requests && packs && ensure; }
    bool Mode() const { return modeByte && inventory && modeField > 0; }
};

// Follows ENSURE_DEFAULT_CHARACTERS' bytes (already matched) at `fn`.
inline void FollowEnsure(const uint8_t* code, uint32_t fn, Found* f) {
    f->ensure = fn;
    f->ensureReq = Target(code, fn, kEnsureOwnReq);
    f->requests = Target(code, fn, kEnsureRequests);
    f->newReq = Target(code, fn, kEnsureNewReq);
    f->registerReq = Target(code, fn, kEnsureRegister);
    f->packs = Target(code, fn, kEnsurePacks);
    f->findPack = Target(code, fn, kEnsureFind);
    f->addPack = Target(code, fn, kEnsureAdd);
}

// --- What the log says ----------------------------------------------------------------------

inline const char* ModeName(int mode) {
    switch (mode) {
        case 0: return "single player";
        case 1: return "Legends";
        case 2: return "the third mode (2)";
    }
    return "?";
}

// A pack hash as text: its name when the probe knows it, else its hex.
inline const char* PackText(uint64_t hash, char* buf, size_t size) {
    const char* n = PackNameOf(hash);
    if (n) return n;
    std::snprintf(buf, size, "%016llX", static_cast<unsigned long long>(hash));
    return buf;
}

// Appends to `out` (size `size`, used `*at`): never past the end.
inline void Append(char* out, size_t size, size_t* at, const char* fmt, ...) {
    if (*at >= size) return;
    va_list args;
    va_start(args, fmt);
    const int w = std::vsnprintf(out + *at, size - *at, fmt, args);
    va_end(args);
    if (w > 0) *at = (*at + static_cast<size_t>(w) < size) ? *at + static_cast<size_t>(w) : size - 1;
}

}  // namespace tsv::legendsbridge
