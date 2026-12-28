#include "game/GhostClones.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/IntroHorde.h"
#include "game/MoreEnemies.h"
#include "game/RealHit.h"
#include "game/RoomMove.h"
#include "game/SpawnSystem.h"

namespace tsv::ghostclones {
namespace {

// A clone is waited for until the spawn system itself gives its member up (2026-12-11: at 6 s,
// all five of the owner's clones were retired before their persons were even asked).
static_assert(ghosthost::kAppearMs > spawnsys::kAppearMs,
              "Ghost Host must wait for a clone longer than the spawn system does");

// All of the game build v1053.9.1110.1020 (Steam 26564530), static; the research note has the
// reading of each.
struct Code {
    uintptr_t offset;
    uint8_t bytes[14];
};
// DEFAULT_HERO_RELATIONSHIP's setter: cmp [rcx+0x3674],edx; je; mov [rcx+0x3674],edx; jmp
// +0x69C520 (the recompute of +0x367C, which tells the hero).
constexpr Code kSetRelation{0x69F4B0, {0x39, 0x91, 0x74, 0x36, 0x00, 0x00, 0x74, 0x0B, 0x89, 0x91,
                                       0x74, 0x36, 0x00, 0x00}};
// RELATIONSHIP_TOWARDS (+0x69CBD0(person, other) -> the table's +0x955770: 1 allied, 2 hostile).
constexpr Code kTowards{0x69CBD0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20,
                                   0x48, 0x8B, 0xDA, 0x48}};
// CURRENT_FACTION's getter (+0x693260): [[+0x3E90]+0x28]+0xF0+0x70 if not -1, else +0x3670.
// Read here, not called; its bytes say the fields are where the research found them.
constexpr Code kFaction{0x693260, {0x48, 0x8B, 0x81, 0x90, 0x3E, 0x00, 0x00, 0x48, 0x85, 0xC0,
                                   0x74, 0x1A, 0x48, 0x8B}};
// The ability ask (+0x873320) and the kind-0 person target spec (+0x87E490, its weak link added
// +0x8427A0 and dropped +0x842890), as Mushin's dive asks them (RealHit.cpp AskDive).
constexpr Code kAsk{0x873320, {0x48, 0x83, 0xEC, 0x48, 0x4C, 0x8B, 0x91, 0xA8, 0x05, 0x00, 0x00,
                               0x45, 0x8B, 0xD9}};
constexpr Code kSpecCtor{0x87E490, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10,
                                    0x57, 0x48, 0x83, 0xEC}};
constexpr Code kWeakAdd{0x8427A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20,
                                   0x48, 0x83, 0x39, 0x00}};
constexpr Code kWeakDrop{0x842890, {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08, 0x48, 0xC7,
                                    0x01, 0x00, 0x00, 0x00}};

using SetRelationFn = void (*)(uintptr_t person, int32_t value);
using TowardsFn = int32_t (*)(uintptr_t person, uintptr_t other);
using AskFn = uint8_t (*)(uintptr_t gadget, const void* keys, uint8_t now, int reason,
                          uintptr_t spec, int64_t mustHold);
using SpecCtorFn = void (*)(void* spec, uintptr_t person);
using WeakFn = void (*)(uintptr_t list, uintptr_t entry);

// A person's fields (the research note; GhostHost.h's comment).
constexpr uintptr_t kPlace = 0x180;        // feet, the world (cm)
constexpr uintptr_t kFactionField = 0x3670;
constexpr uintptr_t kRelationBase = 0x3674;
constexpr uintptr_t kRelationNow = 0x367C;
constexpr uintptr_t kSpawnInfo = 0x3E90;   // [+0x28]: the member's data (+0xF0 overrides, +0x24C team)
constexpr uintptr_t kArchetype = 0x3E84;
constexpr uintptr_t kLife = 0x3DFC;        // 0 alive, 2 downed, 3 dead
constexpr uintptr_t kHealth = 0x1974;
constexpr uintptr_t kHolder = 0x9C8;       // its things: +0x40 the list, +0x48 the count
constexpr uintptr_t kItems = 0x40, kItemCount = 0x48;
constexpr uintptr_t kWeaponVtable = 0x1208CB0;
constexpr uintptr_t kStepVtable = 0x113FB70;
constexpr uintptr_t kCurrentRow = 0x5E8;   // a weapon's current ability row (its key at +0)
constexpr uintptr_t kWeaponData = 0x28, kRows = 0x350, kRowCount = 0x358, kRowSize = 0xE0;
constexpr uintptr_t kRowHitTag = 0x68;     // ~0: the ability hits nothing (no attack)
constexpr uintptr_t kGameClock = 0x149EDF4;
constexpr int kAskReason = 123;            // by its key, from the thing's own moves
constexpr size_t kSpecSize = 0x160;
constexpr int kMostRows = 512;
constexpr int kMostDonors = 24;

uintptr_t g_base = 0;
bool g_ready = false;        // every byte above as expected
bool g_towardsOk = false;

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

template <typename T>
T Get(uintptr_t address, T fallback) {
    T value{};
    return ReadValue(address, &value) ? value : fallback;
}

bool Same(const Code& code) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(g_base + code.offset), code.bytes,
                           sizeof(code.bytes)) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool IsPerson(uintptr_t who) {
    return who && Get<uintptr_t>(who, 0) == g_base + kStepVtable;
}

bool Alive(uintptr_t who) {
    return IsPerson(who) && Get<int32_t>(who + kLife, 3) == 0 && Get<float>(who + kHealth, 0.0f) > 0.0f;
}

// The roster override of a field in the member's data (+0xF0 block), or -1.
int32_t Override(uintptr_t who, uintptr_t at) {
    const uintptr_t info = Get<uintptr_t>(who + kSpawnInfo, 0);
    const uintptr_t data = info ? Get<uintptr_t>(info + 0x28, 0) : 0;
    return data ? Get<int32_t>(data + 0xF0 + at, -1) : -1;
}

int32_t TeamId(uintptr_t who) {
    const uintptr_t info = Get<uintptr_t>(who + kSpawnInfo, 0);
    const uintptr_t data = info ? Get<uintptr_t>(info + 0x28, 0) : 0;
    return data ? Get<int32_t>(data + 0x24C, -1) : -1;
}

// His side by the game's side test (horde::SideOf), for the log. Until fix/sides-everywhere this
// read "the hero's team byte" (his team byte equal to +0x3496774), which is the ENEMIES' side.
const char* SideName(uintptr_t who) {
    switch (horde::SideOf(realhit::SideOfPerson(who), realhit::HostileSide())) {
        case horde::Side::Ally: return "Jin's side";
        case horde::Side::Enemy: return "the enemies' side";
        default: return "no side";
    }
}

// The game's RELATIONSHIP_TOWARDS (1 allied, 2 hostile, 0 none), or -1.
int32_t Towards(uintptr_t who, uintptr_t other) {
    if (!g_towardsOk || !IsPerson(who) || !other) return -1;
    __try {
        return reinterpret_cast<TowardsFn>(g_base + kTowards.offset)(who, other);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

const char* RelationName(int32_t r) {
    switch (r) {
        case 0: return "Buddy";
        case 1: return "BuddyIndependent";
        case 2: return "Enemy";
        default: return "?";
    }
}

const char* FactionName(int32_t f) {
    static const char* const kNames[] = {"Japanese", "Mongol", "BanditDefault", "BanditMongolAlly",
                                         "Predator", "Prey"};
    return f >= 0 && f <= 5 ? kNames[f] : "?";
}

const char* TowardsName(int32_t t) {
    return t == 1 ? "allied" : t == 2 ? "hostile" : t == 0 ? "none" : "?";
}

// The team byte of a person's team component ([+0xB8] + 4, Sides.h), or -1.
int TeamByte(uintptr_t who) {
    const uintptr_t team = who ? Get<uintptr_t>(who + 0xB8, 0) : 0;
    return team >= 0x10000 ? static_cast<int>(Get<uint8_t>(team + 4, 0xFF)) : -1;
}

// The team probe (docs/JUTSU.md 3.3): the clone's side and team byte against its enemy's.
void TeamProbe(uintptr_t clone, uintptr_t foe, char* out, size_t size) {
    const int mine = realhit::SideOfPerson(clone), theirs = foe ? realhit::SideOfPerson(foe) : -1;
    std::snprintf(out, size, "team probe: side %d (team byte %d) vs its enemy's side %d (team byte %d), "
                  "the hostile side %d: %s",
                  mine, TeamByte(clone), theirs, foe ? TeamByte(foe) : -1, realhit::HostileSide(),
                  ghosthost::TeamsName(ghosthost::TeamsOf(mine, theirs)));
}

// One line about a person's sides, for the log.
void Sides(uintptr_t who, uintptr_t jin, uintptr_t foe, char* out, size_t size) {
    const int32_t faction = Get<int32_t>(who + kFactionField, -1);
    const int32_t fo = Override(who, 0x70);
    const int32_t rel = Get<int32_t>(who + kRelationNow, -1);
    const int32_t ro = Override(who, 0x68);
    std::snprintf(out, size,
                  "faction %d %s%s, hero relationship %d %s (base %d%s), team %d (%s), archetype %d; "
                  "the game says %s to Jin%s%s",
                  faction, FactionName(faction), fo >= 0 ? " (the roster overrides it)" : "", rel,
                  RelationName(rel), Get<int32_t>(who + kRelationBase, -1),
                  ro >= 0 ? ", the roster overrides it" : "", TeamId(who),
                  SideName(who), Get<int32_t>(who + kArchetype, -1),
                  TowardsName(Towards(who, jin)), foe ? ", " : "",
                  foe ? (Towards(who, foe) == 2 ? "hostile to its enemy"
                         : Towards(who, foe) == 1 ? "ALLIED to its enemy"
                                                  : "no side to its enemy")
                      : "");
}

// --- Attack keys -----------------------------------------------------------------------------

std::mutex g_keysLock;
ghosthost::AttackKeys g_keys;  // under g_keysLock

// --- The clones ------------------------------------------------------------------------------

struct Slot {
    uintptr_t foe = 0;
    uintptr_t roster = 0;
    uintptr_t member = 0;
    uintptr_t person = 0;
    ghosthost::Clone state = ghosthost::Clone::None;
    uint64_t askedAt = 0;
    uint32_t asks = 0;     // attacks asked
    uint32_t taken = 0;    // that the game took
    bool told = false;     // its sides logged after the turn
    uint64_t turnedAt = 0;
    alignas(16) uint8_t spec[kSpecSize] = {};
    bool specBuilt = false;
    uintptr_t specTarget = 0;
};
Slot g_slots[ghosthost::kMostGhosts];  // the camera update's own
std::atomic<uintptr_t> g_clonePeople[ghosthost::kMostGhosts];  // for IsClone, any thread
bool g_live = false;
int g_made = 0, g_failed = 0;

void Publish() {
    for (int i = 0; i < ghosthost::kMostGhosts; ++i) {
        const Slot& s = g_slots[i];
        g_clonePeople[i].store(s.state == ghosthost::Clone::Turned ? s.person : 0,
                               std::memory_order_relaxed);
    }
}

// No C++ objects here (__try). Points the slot's spec at `foe` (building it the first time).
bool PointSpec(Slot& s, uintptr_t foe) {
    __try {
        const uintptr_t entry = (reinterpret_cast<uintptr_t>(s.spec) + 0x28) | 1;
        if (!s.specBuilt) {
            reinterpret_cast<SpecCtorFn>(g_base + kSpecCtor.offset)(s.spec, foe);
            *reinterpret_cast<uint32_t*>(s.spec + 8) = 0x10000000;  // never released
            s.specBuilt = true;
            s.specTarget = foe;
        } else if (s.specTarget != foe || *reinterpret_cast<uintptr_t*>(s.spec + 0x38) != foe) {
            uintptr_t* object = reinterpret_cast<uintptr_t*>(s.spec + 0x38);
            if (*object) reinterpret_cast<WeakFn>(g_base + kWeakDrop.offset)(*object + 0x10, entry);
            *reinterpret_cast<int32_t*>(s.spec + 0x30) = 0;  // kind: a person
            *object = foe;
            reinterpret_cast<WeakFn>(g_base + kWeakAdd.offset)(foe + 0x10, entry);
            s.specTarget = foe;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// Lets the slot's spec go of its target (the spell ends; the buffer stays ours).
void DropSpec(Slot& s) {
    if (!s.specBuilt) return;
    __try {
        const uintptr_t entry = (reinterpret_cast<uintptr_t>(s.spec) + 0x28) | 1;
        uintptr_t* object = reinterpret_cast<uintptr_t*>(s.spec + 0x38);
        if (*object) reinterpret_cast<WeakFn>(g_base + kWeakDrop.offset)(*object + 0x10, entry);
        *object = 0;
        s.specTarget = 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// No C++ objects here (__try). The ask: -1 if it threw, else the game's answer (0, 1).
int CallAsk(uint8_t* spec, uintptr_t weapon, uint64_t key) {
    const uint64_t keys[1] = {key};
    struct {
        const uint64_t* keys;
        int32_t count;
        int32_t pad;
    } list{keys, 1, 0};
    int answer = -1;
    __try {
        int32_t* due = reinterpret_cast<int32_t*>(spec + 0x150);
        int32_t now = 0;
        std::memcpy(&now, reinterpret_cast<const void*>(g_base + kGameClock), sizeof(now));
        *due = now + 1;  // so the game describes the move (as the dive)
        answer = reinterpret_cast<AskFn>(g_base + kAsk.offset)(
                     weapon, &list, 1, kAskReason, reinterpret_cast<uintptr_t>(spec),
                     int64_t{-1}) != 0;
        *due = -14400;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        answer = -1;
    }
    return answer;
}

// No C++ objects here (__try). The game's own setter of the hero relationship.
bool CallSetRelation(uintptr_t who, int32_t value) {
    __try {
        reinterpret_cast<SetRelationFn>(g_base + kSetRelation.offset)(who, value);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool WriteFaction(uintptr_t who, int32_t value) {
    __try {
        *reinterpret_cast<int32_t*>(who + kFactionField) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// A weapon's row with `key`, or 0; with key 0, the `turn`th row that hits (an attack).
uintptr_t RowOf(uintptr_t weapon, uint64_t key, uint32_t turn, uint64_t* found) {
    const uintptr_t data = Get<uintptr_t>(weapon + kWeaponData, 0);
    const uintptr_t table = data ? Get<uintptr_t>(data + kRows, 0) : 0;
    const int32_t rows = data ? Get<int32_t>(data + kRowCount, 0) : 0;
    if (!table || rows <= 0 || rows > kMostRows) return 0;
    uintptr_t hitting[16] = {};
    int n = 0;
    for (int32_t i = 0; i < rows; ++i) {
        const uintptr_t row = table + static_cast<uintptr_t>(i) * kRowSize;
        const uint64_t k = Get<uint64_t>(row, 0);
        if (key) {
            if (k == key) {
                *found = k;
                return row;
            }
        } else if (k && Get<uint64_t>(row + kRowHitTag, ~0ull) != ~0ull && n < 16) {
            hitting[n++] = row;
        }
    }
    if (key || n == 0) return 0;
    const uintptr_t row = hitting[turn % static_cast<uint32_t>(n)];
    *found = Get<uint64_t>(row, 0);
    return row;
}

// The clone's weapon that has `key` (or, with 0, any that has an attack), and the key to ask.
uintptr_t WeaponFor(uintptr_t who, uint64_t key, uint32_t turn, uint64_t* ask) {
    const uintptr_t holder = Get<uintptr_t>(who + kHolder, 0);
    const uintptr_t items = holder ? Get<uintptr_t>(holder + kItems, 0) : 0;
    const int32_t count = holder ? Get<int32_t>(holder + kItemCount, 0) : 0;
    for (int32_t i = 0; items && i < count && i < 64; ++i) {
        const uintptr_t item = Get<uintptr_t>(items + static_cast<uintptr_t>(i) * 8, 0);
        if (!item || Get<uintptr_t>(item, 0) != g_base + kWeaponVtable) continue;
        uint64_t found = 0;
        if (RowOf(item, key, turn, &found)) {
            *ask = found;
            return item;
        }
    }
    return 0;
}

bool ReadFlat(uintptr_t who, float out[2]) {
    float at[3] = {};
    if (!ReadValue(who + kPlace, &at) || !std::isfinite(at[0] + at[1])) return false;
    out[0] = at[0];
    out[1] = at[1];
    return true;
}

// The anchor in front of `foe` (X, Y, cm).
bool AnchorOf(uintptr_t jin, uintptr_t foe, float anchorCm, float out[2]) {
    float a[2], b[2];
    return ReadFlat(jin, a) && ReadFlat(foe, b) && ghosthost::Anchor(a, b, anchorCm, out);
}

Slot* SlotOf(uintptr_t foe) {
    for (Slot& s : g_slots) {
        if (s.foe && s.foe == foe) return &s;
    }
    return nullptr;
}

// The donors for a clone standing for `foe`, scored (GhostHost.h DonorScore). The best's
// index into `donors`, or -1.
int PickDonor(uintptr_t jin, uintptr_t foe, enemies::CloneDonor* donors, int* count) {
    float at[3] = {};
    if (!ReadValue(jin + kPlace, &at)) return -1;
    const int n = enemies::CloneDonors(at, donors, kMostDonors);
    *count = n;
    uintptr_t foeRoster = 0;
    enemies::RosterMemberOf(foe, &foeRoster);
    ghosthost::Donor scored[kMostDonors];
    for (int i = 0; i < n; ++i) {
        const enemies::CloneDonor& d = donors[i];
        ghosthost::Donor& g = scored[i];
        g.alive = d.alive;
        g.fighter = d.fighter;
        g.ally = d.heroTeam || (d.faction == ghosthost::kJapanese && d.relation >= 0 &&
                                d.relation <= 1);
        g.japanese = d.faction == ghosthost::kJapanese;
        g.sameAsFoe = foeRoster && d.roster == foeRoster;
        g.maySpawn = d.maySpawn;
        const float dx = d.at[0] - at[0], dy = d.at[1] - at[1];
        g.meters = std::sqrt(dx * dx + dy * dy) / 100.0f;
    }
    return ghosthost::BestDonor(scored, n);
}

void AskClone(const ghosthost::Config& c, uintptr_t jin, Slot& s, uint64_t now) {
    enemies::CloneDonor donors[kMostDonors];
    int n = 0;
    const int best = PickDonor(jin, s.foe, donors, &n);
    if (best < 0) {
        s.state = ghosthost::Clone::Failed;
        ++g_failed;
        int ours = 0;
        for (int i = 0; i < n; ++i) ours += donors[i].heroTeam ? 1 : 0;
        Log("%s: no clone for %llX: none of %d roster(s) near (%d of Jin's side) has a fighter "
            "the game may spawn (the echo stands in)",
            ghosthost::kName, static_cast<unsigned long long>(s.foe), n, ours);
        return;
    }
    const enemies::CloneDonor& d = donors[best];
    const char* why = "";
    const uintptr_t member = enemies::MakeClone(d.roster, d.member, &why);
    if (!member) {
        s.state = ghosthost::Clone::Failed;
        ++g_failed;
        Log("%s: no clone for %llX: %s (roster %llX, kind %016llX; the echo stands in)",
            ghosthost::kName, static_cast<unsigned long long>(s.foe), why,
            static_cast<unsigned long long>(d.roster), static_cast<unsigned long long>(d.kind));
        return;
    }
    s.roster = d.roster;
    s.member = member;
    s.state = ghosthost::Clone::Asked;
    s.askedAt = now;
    ++g_made;
    (void)c;
    float jinAt[3] = {};
    ReadValue(jin + kPlace, &jinAt);
    const float meters = std::hypot(d.at[0] - jinAt[0], d.at[1] - jinAt[1]) / 100.0f;
    Log("%s: a clone for %llX asked of roster %llX (a copy of archetype %d, faction %d %s, %s, "
        "kind %016llX, %.0f m from Jin): member %llX; waited for up to %.0f s (the spawn system asks "
        "its person once its encounter has been whole for 3 s)",
        ghosthost::kName, static_cast<unsigned long long>(s.foe),
        static_cast<unsigned long long>(d.roster), d.archetype, d.faction, FactionName(d.faction),
        d.heroTeam ? "of Jin's side" : "not of Jin's side",
        static_cast<unsigned long long>(d.kind), meters, static_cast<unsigned long long>(member),
        ghosthost::kAppearMs / 1000.0);
}

// The clone appeared: turned to Jin's side.
void Turn(uintptr_t jin, Slot& s, uint64_t now) {
    char before[320];
    Sides(s.person, jin, s.foe, before, sizeof(before));
    const int32_t pinned = Override(s.person, 0x70);
    const bool wrote = pinned < 0 && WriteFaction(s.person, ghosthost::kJapanese);
    const bool set = CallSetRelation(s.person, ghosthost::kBuddy);
    s.state = ghosthost::Clone::Turned;
    s.turnedAt = now;
    Log("%s: clone %llX for %llX appeared %.1f s after it was asked: %s. Turned: faction %s, "
        "hero relationship Buddy %s",
        ghosthost::kName, static_cast<unsigned long long>(s.person),
        static_cast<unsigned long long>(s.foe), (now - s.askedAt) / 1000.0, before,
        wrote ? "Japanese written" : (pinned >= 0 ? "NOT written (the roster overrides it)"
                                                    : "NOT written (it threw)"),
        set ? "set (the game's setter)" : "NOT set (it threw)");
}

void Release(Slot& s, const char* why) {
    if (s.person) roommove::Unlead(s.person);
    DropSpec(s);
    if (s.member) {
        // The spawn system's Release: never freed (bout 241's crash); defeated by the game's
        // code if it lives, retired in its roster if it never appeared.
        const char* done = spawnsys::Release(s.member, "ghost host");
        Log("%s: clone %llX (member %llX) for %llX %s: %s", ghosthost::kName,
            static_cast<unsigned long long>(s.person), static_cast<unsigned long long>(s.member),
            static_cast<unsigned long long>(s.foe), why, done);
    }
    const bool built = s.specBuilt;
    uint8_t spec[kSpecSize];
    std::memcpy(spec, s.spec, sizeof(spec));
    s = Slot{};
    // The spec buffer stays built (its count is pinned; the game may still hold it).
    if (built) {
        std::memcpy(s.spec, spec, sizeof(spec));
        s.specBuilt = true;
    }
}

void Probe(uintptr_t jin, const uintptr_t* foes, int n) {
    char line[320];
    for (int i = 0; i < n; ++i) {
        uintptr_t roster = 0;
        const uintptr_t member = enemies::RosterMemberOf(foes[i], &roster);
        Sides(foes[i], jin, 0, line, sizeof(line));
        Log("%s probe: enemy %llX: %s; %s", ghosthost::kName,
            static_cast<unsigned long long>(foes[i]), line,
            member ? "a roster member" : "in no roster the hooks keep (a systemic spawn?)");
    }
    float at[3] = {};
    ReadValue(jin + kPlace, &at);
    enemies::CloneDonor donors[kMostDonors];
    const int d = enemies::CloneDonors(at, donors, kMostDonors);
    for (int i = 0; i < d; ++i) {
        const enemies::CloneDonor& x = donors[i];
        const float dx = x.at[0] - at[0], dy = x.at[1] - at[1];
        Log("%s probe: donor %d: roster %llX member %llX person %llX kind %016llX archetype %d, "
            "faction %d %s, hero relationship %d %s, %s, %s, %s, may spawn: %s, %.0f m from Jin",
            ghosthost::kName, i, static_cast<unsigned long long>(x.roster),
            static_cast<unsigned long long>(x.member), static_cast<unsigned long long>(x.person),
            static_cast<unsigned long long>(x.kind), x.archetype, x.faction,
            FactionName(x.faction), x.relation, RelationName(x.relation),
            x.alive ? "alive" : "not alive", x.fighter ? "a fighter" : "no fighter",
            x.heroTeam ? "of Jin's side" : "not of Jin's side", x.maySpawn ? "yes" : "no",
            std::sqrt(dx * dx + dy * dy) / 100.0f);
    }
    int keys = 0;
    {
        std::lock_guard lock(g_keysLock);
        keys = g_keys.Total();
    }
    Log("%s probe: %d donor roster(s) near, %d attack key(s) learned from enemies' attacks on Jin",
        ghosthost::kName, d, keys);
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    const bool relation = Same(kSetRelation), faction = Same(kFaction);
    const bool ask = Same(kAsk) && Same(kSpecCtor) && Same(kWeakAdd) && Same(kWeakDrop);
    g_towardsOk = Same(kTowards);
    g_ready = relation && faction && ask;
    Log("%s: visible clones %s (the relationship setter %s, the faction fields %s, the ability ask "
        "%s, the relationship query %s)",
        ghosthost::kName, g_ready ? "ready" : "NOT ready: \"visible\" stays the echo",
        relation ? "found" : "NOT found", faction ? "found" : "NOT found",
        ask ? "found" : "NOT found", g_towardsOk ? "found" : "NOT found");
}

SideRead ReadSide(uintptr_t person, uintptr_t other) {
    SideRead r;
    r.person = IsPerson(person);
    if (!r.person) return r;
    r.faction = Get<int32_t>(person + kFactionField, -1);
    r.relation = Get<int32_t>(person + kRelationNow, -1);
    r.team = TeamId(person);
    r.archetype = Get<int32_t>(person + kArchetype, -1);
    r.towards = Towards(person, other);
    r.side = realhit::SideOfPerson(person);
    r.enemySide = horde::SideOf(r.side, realhit::HostileSide()) == horde::Side::Enemy;
    return r;
}

bool SidesReady() { return g_ready && g_towardsOk; }

namespace {
Slot g_askers[kMostAskers];  // the game's thread: only their specs are used
}  // namespace

int AskAttack(int asker, uintptr_t person, uintptr_t foe, uint32_t turn, char* said, size_t size) {
    const auto no = [&](const char* why) {
        std::snprintf(said, size, "%s", why);
        return -1;
    };
    if (!g_ready || asker < 0 || asker >= kMostAskers) return no("the ability ask is not ready");
    if (!Alive(person) || !Alive(foe)) return no("one of them is not alive");
    uint64_t key = 0;
    {
        std::lock_guard lock(g_keysLock);
        key = g_keys.Pick(Get<int32_t>(person + kArchetype, -1), turn);
    }
    uint64_t ask = 0;
    uintptr_t weapon = WeaponFor(person, key, turn, &ask);
    const bool learned = weapon && key;
    if (!weapon && key) weapon = WeaponFor(person, 0, turn, &ask);
    if (!weapon || !ask) return no("no weapon of theirs has an attack");
    Slot& s = g_askers[asker];
    if (!PointSpec(s, foe)) return no("the target spec threw");
    const int answer = CallAsk(s.spec, weapon, ask);
    std::snprintf(said, size, "attack %016llX (%s): %s", static_cast<unsigned long long>(ask),
                  learned ? "learned" : "their weapon's own",
                  answer == 1 ? "the game took it" : answer == 0 ? "the game said no" : "it threw");
    return answer;
}

void DropAttack(int asker) {
    if (asker >= 0 && asker < kMostAskers) DropSpec(g_askers[asker]);
}

bool TurnToJin(uintptr_t person, char* said, size_t size) {
    if (!g_ready || !IsPerson(person)) {
        std::snprintf(said, size, "%s", !g_ready ? "the turn's code is not as expected"
                                                 : "not a person");
        return false;
    }
    const int32_t pinned = Override(person, 0x70);
    const bool wrote = pinned < 0 && WriteFaction(person, ghosthost::kJapanese);
    const bool set = CallSetRelation(person, ghosthost::kBuddy);
    std::snprintf(said, size, "faction %s, hero relationship Buddy %s",
                  wrote ? "Japanese written"
                        : (pinned >= 0 ? "NOT written (the roster overrides it)" : "NOT written (it threw)"),
                  set ? "set (the game's setter)" : "NOT set (it threw)");
    return wrote || set;
}

bool IsClone(uintptr_t person) {
    if (!person) return false;
    for (const auto& p : g_clonePeople) {
        if (p.load(std::memory_order_relaxed) == person) return true;
    }
    return false;
}

void Begin(const ghosthost::Config& c, uintptr_t jin, const uintptr_t* foes, int n, uint64_t now) {
    if (c.visibleProbe) Probe(jin, foes, n);
    if (!c.visible || c.dry) return;
    if (!g_ready) {
        Log("%s: \"visible\", but the game's code is not as expected: the ghosts stay the echo",
            ghosthost::kName);
        return;
    }
    End("a new cast");
    g_live = true;
    g_made = g_failed = 0;
    Step(c, jin, foes, n, now);
}

// The spawn system's notes of the clones (appeared, down, never appeared, roster gone): logged.
void Notes() {
    spawnsys::Note notes[16];
    const int k = spawnsys::TakeNotes(spawnsys::Caller::Clones, notes, 16);
    for (int i = 0; i < k; ++i) {
        const spawnsys::Note& e = notes[i];
        Log("%s: the spawn system: clone member %llX (%s) %s, %.1f s after it was made", ghosthost::kName,
            static_cast<unsigned long long>(e.member), spawnsys::FactionName(e.faction),
            spawnsys::EventName(e.event), e.ms > e.madeMs ? (e.ms - e.madeMs) / 1000.0 : 0.0);
    }
}

void Step(const ghosthost::Config& c, uintptr_t jin, const uintptr_t* foes, int n, uint64_t now) {
    Notes();
    if (!g_live) return;
    // New ghosts get a clone; slots whose enemy is no longer a ghost go.
    for (Slot& s : g_slots) {
        if (!s.foe) continue;
        bool still = false;
        for (int i = 0; i < n && !still; ++i) still = foes[i] == s.foe;
        if (!still) Release(s, "its enemy is no longer in the fight");
    }
    for (int i = 0; i < n; ++i) {
        if (!foes[i] || SlotOf(foes[i])) continue;
        Slot* free = nullptr;
        for (Slot& s : g_slots) {
            if (!s.foe) {
                free = &s;
                break;
            }
        }
        if (!free) break;
        free->foe = foes[i];
        AskClone(c, jin, *free, now);
    }
    for (Slot& s : g_slots) {
        if (!s.foe) continue;
        if (s.state == ghosthost::Clone::Asked) s.person = enemies::ClonePerson(s.member);
        float anchor[2] = {}, at[2] = {};
        const bool placed = AnchorOf(jin, s.foe, c.anchor, anchor);
        float from = NAN;
        if (placed && s.person && ReadFlat(s.person, at)) {
            from = std::hypot(at[0] - anchor[0], at[1] - anchor[1]);
        }
        switch (ghosthost::CloneNext(s.state, now - s.askedAt, s.person != 0, Alive(s.person),
                                     from)) {
            case ghosthost::CloneDo::Turn:
                Turn(jin, s, now);
                if (placed) roommove::Lead(s.person, anchor);
                break;
            case ghosthost::CloneDo::Lead:
                if (placed) roommove::Lead(s.person, anchor);
                break;
            case ghosthost::CloneDo::GiveUp: {
                ++g_failed;
                const uintptr_t foe = s.foe;
                Release(s, "did not appear in time (the echo stands in)");
                s.foe = foe;  // not asked again in this cast
                s.state = ghosthost::Clone::Failed;
                break;
            }
            case ghosthost::CloneDo::Echo:
                if (s.state == ghosthost::Clone::Turned) {
                    s.state = ghosthost::Clone::Gone;
                    roommove::Unlead(s.person);
                    Log("%s: clone %llX for %llX is %s: the echo stands in", ghosthost::kName,
                        static_cast<unsigned long long>(s.person),
                        static_cast<unsigned long long>(s.foe), s.person ? "down" : "gone");
                }
                break;
            default:
                if (s.state == ghosthost::Clone::Turned && placed) roommove::Lead(s.person, anchor);
                break;
        }
        // Its sides, once, a second after the turn. The game keeps each pair's answer until its table is
        // rebuilt (+0x954430's entry, the byte +0xC, cleared by +0x94C280 only), and Turn's own log line has
        // just asked. Until 2026-12-28 this second was counted from the ask, some 3 to 6 s before the turn: all
        // six clones of bout 384 were judged in the image they were turned in, by the old answer.
        if (s.state == ghosthost::Clone::Turned && !s.told && now - s.turnedAt >= 1000) {
            s.told = true;
            char line[320];
            Sides(s.person, jin, s.foe, line, sizeof(line));
            char teams[320];
            TeamProbe(s.person, s.foe, teams, sizeof(teams));
            Log("%s: clone %llX now: %s; %s", ghosthost::kName,
                static_cast<unsigned long long>(s.person), line, teams);
            // Still Jin's enemy to the game: it would fight him, and his blade passes it by (it
            // counts as an ally). Sent away; the echo stands in.
            if (Towards(s.person, jin) == 2) {
                const uintptr_t foe = s.foe;
                ++g_failed;
                Release(s, "is still hostile to Jin after the turn: sent away");
                s.foe = foe;
                s.state = ghosthost::Clone::Failed;
            }
        }
    }
    Publish();
}

int Swing(const ghosthost::Config& c, uint32_t number) {
    if (!g_live) return 0;
    int took = 0;
    for (Slot& s : g_slots) {
        if (s.state != ghosthost::Clone::Turned || !Alive(s.person) || !Alive(s.foe)) continue;
        const int32_t archetype = Get<int32_t>(s.person + kArchetype, -1);
        uint64_t key = c.attackKey;
        if (!key) {
            std::lock_guard lock(g_keysLock);
            key = g_keys.Pick(archetype, s.asks);
        }
        uint64_t ask = 0;
        uintptr_t weapon = WeaponFor(s.person, key, s.asks, &ask);
        const char* from = c.attackKey ? "ghost_host.txt's" : "learned";
        if (!weapon && key) {  // not one of its weapons' own: any attack of its own
            weapon = WeaponFor(s.person, 0, s.asks, &ask);
            from = "its own weapon's (the key was not its)";
        } else if (!key) {
            from = "its own weapon's (none learned yet)";
        }
        ++s.asks;
        if (!weapon || !ask) {
            Log("%s: swing %u: clone %llX has no weapon with an attack: not asked", ghosthost::kName,
                number, static_cast<unsigned long long>(s.person));
            continue;
        }
        if (!PointSpec(s, s.foe)) {
            Log("%s: swing %u: clone %llX: the target spec threw: not asked", ghosthost::kName,
                number, static_cast<unsigned long long>(s.person));
            continue;
        }
        const int answer = CallAsk(s.spec, weapon, ask);
        if (answer == 1) {
            ++s.taken;
            ++took;
        }
        Log("%s: swing %u: clone %llX asked attack %016llX (%s) at %llX: %s", ghosthost::kName,
            number, static_cast<unsigned long long>(s.person), static_cast<unsigned long long>(ask),
            from, static_cast<unsigned long long>(s.foe),
            answer == 1 ? "the game took it" : answer == 0 ? "the game said no" : "it threw");
    }
    return took;
}

uintptr_t CloneFor(uintptr_t foe) {
    if (!g_live) return 0;
    const Slot* s = SlotOf(foe);
    return s && s->state == ghosthost::Clone::Turned && Alive(s->person) ? s->person : 0;
}

void End(const char* why) {
    if (!g_live) return;
    int asks = 0, taken = 0;
    for (Slot& s : g_slots) {
        asks += static_cast<int>(s.asks);
        taken += static_cast<int>(s.taken);
        if (s.foe || s.member) Release(s, why);
    }
    g_live = false;
    Publish();
    Log("%s: the clones end (%s): %d made, %d not, %d attack(s) asked, %d taken by the game",
        ghosthost::kName, why, g_made, g_failed, asks, taken);
}

void NoteAttack(uintptr_t attacker, uintptr_t weapon) {
    if (!g_base || !IsPerson(attacker) || !weapon) return;
    const uintptr_t row = Get<uintptr_t>(weapon + kCurrentRow, 0);
    const uint64_t key = row ? Get<uint64_t>(row, 0) : 0;
    const int32_t archetype = Get<int32_t>(attacker + kArchetype, -1);
    if (!key || archetype < 0) return;
    bool fresh = false;
    {
        std::lock_guard lock(g_keysLock);
        const int before = g_keys.Count(archetype);
        g_keys.Note(archetype, key, GetTickCount64());
        fresh = g_keys.Count(archetype) > before;
    }
    if (fresh) {
        Log("%s: learned an attack of archetype %d: %016llX (for its clones)", ghosthost::kName,
            archetype, static_cast<unsigned long long>(key));
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "ghostclones"; }
    bool Install(const feature::InstallCtx& c) override {
        ghostclones::Install(c.base);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::ghostclones
