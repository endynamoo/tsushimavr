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

// The rest of ENSURE's fields the loader (`bridge_load`) follows: the flow test it makes first
// (`lea rcx, [game]; call +0x59A9F0`: true = not now), the release of its old request
// (`add [rcx+8], -1; jne; call +0x7E0560`) and the flag it registers under (`mov rax, [+0x1EF0958];
// cmp byte [rax+4], 0`).
inline constexpr Rel kEnsureFlowArg = {9, 13};     // lea rcx, [the game object]
inline constexpr Rel kEnsureFlow = {17, 21};       // call the flow test
inline constexpr Rel kEnsureRelease = {94, 98};    // call Release
inline constexpr Rel kEnsureRegFlag = {113, 117};  // mov rax, [the registration flag's owner]

// The callees' first bytes, checked before the loader calls any of them (another build: refused).
inline constexpr char kNewReqPattern[] =
    "48 89 5C 24 08 57 48 83 EC 30 48 8B 1D ?? ?? ?? ?? 8B FA 0F 29 74 24 20 0F 28 F2";
inline constexpr char kRegisterPattern[] = "80 7A 5C 00 0F 85 ?? ?? ?? ?? C6 42 5C 01 4C 8B 49 08";
// The deduplicating add (+0x91CD10); the plain one (+0x91CC90) differs at `41 8B E9` (it has F1).
inline constexpr char kAddPattern[] =
    "48 89 6C 24 10 48 89 74 24 18 48 89 7C 24 20 41 56 48 83 EC 20 41 8B E9 49 8B F8 48 8B F2 4C "
    "8B F1 49 83 F8 FF";
// Release(req): test rcx, rcx; je; mov rax, [rcx]; mov edx, 1; jmp [rax+0x10] (the destructor).
inline constexpr char kReleasePattern[] = "48 85 C9 74 0C 48 8B 01 BA 01 00 00 00 48 FF 60 10";
// The flow test: add rcx, disp32; call; cmp eax, 3; je; cmp eax, 0x16.
inline constexpr char kFlowPattern[] = "48 83 EC 28 48 81 C1 ?? ?? ?? ?? E8 ?? ?? ?? ?? 83 F8 03 74 ?? 83 F8 16";
// A pack request's destructor (its vtable's third slot, +0x91C520): unlinks it when registered.
inline constexpr char kReqDtorPattern[] = "48 89 5C 24 08 57 48 83 EC 20 80 79 5C 00";

// What was found (RVAs; 0 = not found).
struct Found {
    uint32_t ensure = 0, requests = 0, ensureReq = 0, newReq = 0, registerReq = 0, packs = 0,
             findPack = 0, addPack = 0;
    uint32_t flow = 0, flowArg = 0, release = 0, regFlag = 0;
    uint32_t factorySet = 0, slots = 0;
    uint32_t isLegends = 0, modeByte = 0, inventory = 0, setMode = 0;
    int32_t modeField = 0;  // +0x91348 in the inventory
    bool isLegendsReadsMode = false;  // IsLegends' byte is the mode byte found
    bool calleesChecked = false;      // every callee the loader calls has its build's first bytes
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
    f->flowArg = Target(code, fn, kEnsureFlowArg);
    f->flow = Target(code, fn, kEnsureFlow);
    f->release = Target(code, fn, kEnsureRelease);
    f->regFlag = Target(code, fn, kEnsureRegFlag);
}

// --- `bridge_load <package>`: one Legends mission package asked for through our own request --
//
// The owner approved it on 2026-12-15 (docs/LEGENDS-BRIDGE.md section 6, "the next step"). The
// game side (LegendsBridgeGame.cpp) makes a request exactly as ENSURE_DEFAULT_CHARACTERS does
// (NewPackReq(requests, 1, 0.0), RegisterReq, the deduplicating AddPackToReq) with the missions'
// category 29, and drops it (its refcount to 0: the game's destructor unlinks it and marks the
// requests for the resolver) when the word goes, `bridge_unload` is written, the mode byte is no
// longer 0, or play stops. Never the mode byte, never a task, never anything online.

inline constexpr int kMissionCategory = 29;      // 0x1D: the warp's mission packages (+0x91AA24)
inline constexpr uint64_t kMissionBit = 1ull << kMissionCategory;
inline constexpr uint64_t kFastLogMs = 30000;    // every second for the first 30 s
inline constexpr uint64_t kFastEveryMs = 1000;
inline constexpr uint64_t kSlowEveryMs = 10000;  // then every 10 s

// The guard: bridge_load is refused unless every piece was found by its bytes (`why` says the
// first one missing).
inline bool GuardOk(const Found& f, const char** why) {
    const char* w = nullptr;
    if (!f.ensure || !f.requests || !f.packs) w = "the runtime pack request (ENSURE_DEFAULT_CHARACTERS) not found";
    else if (!f.newReq || !f.registerReq || !f.addPack || !f.findPack || !f.release || !f.flow || !f.flowArg ||
             !f.regFlag)
        w = "a callee of the pack request not found";
    else if (!f.calleesChecked) w = "a callee's first bytes differ from this build's";
    else if (!f.slots) w = "the factory slots not found";
    else if (!f.Mode()) w = "the mode byte / inventory field not found";
    else if (!f.isLegends || !f.isLegendsReadsMode) w = "IsLegends not found, or it reads another byte";
    else if (f.modeByte != f.inventory + static_cast<uint32_t>(f.modeField)) w = "the mode byte is not the inventory's field";
    if (why) *why = w ? w : "every piece found by its bytes";
    return w == nullptr;
}

// What a package word asks for: its hash and category, or why it is refused. Only the Legends
// mission packages (`m_lm_*`, category 29); never m_lm_menu (the Legends lobby's menu: session).
struct Plan {
    bool ok = false;
    const char* name = nullptr;  // as in kPacks
    uint64_t hash = 0;
    int category = -1;
    const char* why = "";
};

inline Plan PlanFor(const char* word) {
    Plan p;
    if (!word || !*word) {
        p.why = "no package named (write `bridge_load m_lm_soul_link`)";
        return p;
    }
    char low[64];
    size_t n = 0;
    for (; word[n] && n + 1 < sizeof(low); ++n) {
        const char c = word[n];
        low[n] = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    }
    low[n] = 0;
    if (n > 6 && std::strcmp(low + n - 6, ".sprig") == 0) low[n - 6] = 0;  // the file's name also works
    for (const PackName& k : kPacks) {
        if (std::strcmp(k.name, low) != 0) continue;
        p.name = k.name;
        if (!k.legends || !k.sprig || std::strncmp(k.name, "m_lm_", 5) != 0) {
            p.why = "not a Legends mission package (only m_lm_* are loaded)";
            return p;
        }
        if (std::strcmp(k.name, "m_lm_menu") == 0) {
            p.why = "m_lm_menu is the Legends lobby's menu (the session's): never loaded";
            return p;
        }
        p.ok = true;
        p.hash = PackHash(k);
        p.category = kMissionCategory;
        p.why = "a Legends mission package";
        return p;
    }
    p.why = "not a package the bridge knows (see kPacks: the m_lm_* names)";
    return p;
}

// The loader's state, one decision per tick (pure; the game side does what it says).
enum class LoadState : uint8_t { Off, Backup, Held, Refused, Dropped };
enum class LoadDo : uint8_t { Nothing, StartBackup, WaitBackup, WaitFlow, Request, Drop, Refuse, Forget };

inline const char* LoadStateName(LoadState s) {
    switch (s) {
        case LoadState::Off: return "off";
        case LoadState::Backup: return "backing up the save folder";
        case LoadState::Held: return "held";
        case LoadState::Refused: return "refused";
        case LoadState::Dropped: return "dropped";
    }
    return "?";
}

struct LoadInput {
    bool wanted = false;     // `bridge_load <pkg>` and no `bridge_unload`
    bool playing = false;    // the samurai is played
    bool guardOk = false;    // GuardOk
    bool planOk = false;     // PlanFor(...).ok
    bool listed = false;     // the pack table lists it
    bool modeStory = false;  // the mode byte reads 0
    bool flowOk = false;     // the game's flow test says "now" (ENSURE's own test)
    int backup = 0;          // 0 running / not asked, 1 good, -1 failed
};

struct LoadDecision {
    LoadState next = LoadState::Off;
    LoadDo act = LoadDo::Nothing;
    const char* why = "";
};

// Refused and Dropped stay until the word goes (one request per word: a reload, a mode change or a
// failed backup never asks again by itself).
inline LoadDecision Decide(LoadState s, const LoadInput& in) {
    LoadDecision d;
    d.next = s;
    if (!in.wanted) {
        if (s == LoadState::Held) {
            d.next = LoadState::Off;
            d.act = LoadDo::Drop;
            d.why = "the word is gone (or `bridge_unload`)";
        } else if (s != LoadState::Off) {
            d.next = LoadState::Off;
            d.act = LoadDo::Forget;
            d.why = "the word is gone";
        }
        return d;
    }
    switch (s) {
        case LoadState::Off:
            if (!in.playing) return d;  // asked once the samurai is played
            d.next = LoadState::Refused;
            d.act = LoadDo::Refuse;
            if (!in.guardOk) d.why = "the guard: not every piece was found by its bytes (`bridge_probe`'s lines)";
            else if (!in.planOk) d.why = "the package word";
            else if (!in.listed) d.why = "the pack table does not list the package";
            else if (!in.modeStory) d.why = "the mode byte is not 0 (single player)";
            else {
                d.next = LoadState::Backup;
                d.act = LoadDo::StartBackup;
                d.why = "the save folder is backed up first";
            }
            return d;
        case LoadState::Backup:
            if (in.backup < 0) {
                d.next = LoadState::Refused;
                d.act = LoadDo::Refuse;
                d.why = "the save folder backup FAILED: nothing is loaded";
            } else if (in.backup == 0) {
                d.act = LoadDo::WaitBackup;
            } else if (!in.modeStory) {
                d.next = LoadState::Refused;
                d.act = LoadDo::Refuse;
                d.why = "the mode byte is not 0 (single player)";
            } else if (!in.playing || !in.flowOk) {
                d.act = LoadDo::WaitFlow;
            } else {
                d.next = LoadState::Held;
                d.act = LoadDo::Request;
                d.why = "backed up; the request is made";
            }
            return d;
        case LoadState::Held:
            if (!in.modeStory) {
                d.next = LoadState::Dropped;
                d.act = LoadDo::Drop;
                d.why = "the mode byte is no longer 0";
            } else if (!in.playing) {
                d.next = LoadState::Dropped;
                d.act = LoadDo::Drop;
                d.why = "play stopped (a load, the title)";
            }
            return d;
        case LoadState::Refused:
        case LoadState::Dropped:
            return d;
    }
    return d;
}

// Whether a held request's status line is due: every second for the first 30 s, then every 10 s.
inline bool StatusDue(uint64_t sinceRequestMs, uint64_t sinceLastMs, bool never) {
    if (never) return true;
    return sinceLastMs >= (sinceRequestMs < kFastLogMs ? kFastEveryMs : kSlowEveryMs);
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

// The factory slots as a mask (bit i: slot i filled) and what changed.
inline void SlotChange(uint64_t was, uint64_t now, char* out, size_t size) {
    size_t at = 0;
    out[0] = 0;
    for (int i = 0; i < 60; ++i) {
        const bool a = (was >> i) & 1, b = (now >> i) & 1;
        if (a != b) {
            Append(out, size, &at, "%sslot %d %s", at ? ", " : "", i, b ? "FILLED" : "emptied");
        }
    }
    if (!at) Append(out, size, &at, "none");
}

// The category bit's phase. The warp waits at SpawnMissionWorld until bit 29 is clear in both
// +0x78 and +0x80 (+0x91AA4E); which of the two means loading is not known [guess].
inline const char* CategoryPhase(uint64_t maskA, uint64_t maskB, uint64_t bit) {
    if ((maskA & bit) && (maskB & bit)) return "busy (bit set in +0x78 and +0x80)";
    if (maskA & bit) return "busy (bit set in +0x78)";
    if (maskB & bit) return "busy (bit set in +0x80)";
    return "settled (bit clear in both: what the warp waits for)";
}

// --- `bridge_hub`: where the game is, for the Legends hub as the VR main menu ----------------
//
// docs/LEGENDS-HUB-MENU.md. Find-only: a worker thread reads, on each world change and every
// 10 s, the world the game object holds and the kinds its world record lists, and says whether a
// runtime pack request is allowed there by the game's own rule. [static, v1053.9.1110.1020]
// - The flow test ENSURE makes first (+0x59A9F0) is `add rcx, 0x1E988` (the game object's world
//   record) then +0x5102F0(record): the record's list (+0x08 the array, +0x10 the count; 0x18 a
//   row, the kind an int at +0x10) gives the FIRST row whose kind is 1, 3, 14 or 22 (-1: none).
//   ENSURE asks for packs only when that kind is 3 or 22.
// - The warp (+0x917411..+0x91743E) uses the same test on the world it goes to and the world it
//   leaves: both 3 or 22 -> flag bit 0; else bit 9 (FullyUnload). The title's own warp has bit 9
//   (0x200303), so the title world is very likely not 3 or 22 [guess, medium-high]: no runtime pack
//   request at the title, by the game's rule. The probe confirms it.
// - The record's +0x00 is the world's name (a refcounted string: its letters at +4), the same
//   pointer ENSURE's "registration flag" reads (`mov rax, [+0x1EF0958]; cmp byte [rax+4], 0`:
//   whether a world is named at all; +0x1EF0958 = the game object +0x1ED1FD0 + 0x1E988).
// - [game + 0x1E9C8] is the world's name hash (ghost_title 0x0362F519A3D60AEA; MainMenu.h).
inline constexpr size_t kFlowRecordField = 7;  // kFlowPattern's disp32: the world record (0x1E988)
inline constexpr uintptr_t kRecName = 0x00, kRecRows = 0x08, kRecCount = 0x10;
inline constexpr uintptr_t kRowSize = 0x18, kRowKind = 0x10;
inline constexpr uintptr_t kGameWorldHash = 0x1E9C8;
inline constexpr uint64_t kTitleWorldHash = 0x0362F519A3D60AEAull;  // NameHash("ghost_title")
inline constexpr int kMostRows = 32;
inline constexpr uint64_t kHubEveryMs = 10000;

// +0x5102F0's pick: the first kind of 1, 3, 14 or 22, else -1.
inline int FirstWorldKind(const int* kinds, int count) {
    for (int i = 0; i < count; ++i) {
        const int k = kinds[i];
        if (k == 1 || k == 3 || k == 14 || k == 22) return k;
    }
    return -1;
}

// ENSURE's rule: a runtime pack request only on a world whose first kind is 3 or 22.
inline bool PackRequestAllowed(int firstKind) { return firstKind == 3 || firstKind == 22; }

// The world's name hash as a short name the hub cares about.
inline const char* WorldNameOf(uint64_t hash) {
    if (hash == kTitleWorldHash) return "ghost_title (the title)";
    if (hash == NameHash("tsu")) return "tsu (the island: the story, and Legends' lobby with m_lm_menu)";
    if (hash == NameHash("iki")) return "iki";
    if (hash == NameHash("raid_a")) return "raid_a (Iyo's raid)";
    if (hash == ~0ull) return "none (no world)";
    return nullptr;
}

// Whether the hub's log is due: at the first look, when the world or the kinds changed, else
// every kHubEveryMs.
inline bool HubDue(bool never, bool changed, uint64_t sinceLastMs) {
    return never || changed || sinceLastMs >= kHubEveryMs;
}

}  // namespace tsv::legendsbridge
