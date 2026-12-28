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
#include "feature/Feature.h"
#include "game/ArmourKeys.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/EnemyWeaponProbeGame.h"
#include "game/EquipmentGame.h"
#include "game/ForeignWeaponGame.h"
#include "game/GearDrop.h"
#include "game/GearLook.h"
#include "game/GroundRay.h"
#include "game/ItemBannerGame.h"
#include "game/JinBuffsGame.h"
#include "game/KiLevelGame.h"
#include "game/Loot.h"
#include "game/Sneak.h"
#include "game/SpawnSystem.h"
#include "game/Territory.h"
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
// A character's health and life state (DismemberGame.cpp, RealHit.cpp).
constexpr uintptr_t kHealth = 0x1974;
constexpr uintptr_t kLifeState = 0x3DFC;
constexpr int32_t kDead = 3;

constexpr uint64_t kProbeMs = 10000;
constexpr uint64_t kPollMs = 250;
constexpr float kFoeRadius = 3000.0f;      // cm: the foes followed for their deaths
constexpr float kTakeReach = 20.0f;        // cm from a hand to a pickup, for a press
constexpr float kFlyMs = 250.0f;           // a pulled pickup's flight to the hand
constexpr uint64_t kGroundMs = 15 * 60 * 1000;  // a pickup lies this long

uintptr_t g_base = 0;
std::atomic<bool> g_on{false};
std::atomic<bool> g_probe{false};
std::atomic<bool> g_armourProbe{false};  // gear.txt armour_probe (docs/ARMOUR.md)
std::atomic<bool> g_perks{true};         // perks.txt (equipment v2): on with no file
std::atomic<int (*)()> g_capSource{nullptr};  // the chapter's gear cap (SetGearCapSource)
std::atomic<int> g_gameMost[2] = {-1, -1};  // kunai, smoke
std::atomic<int> g_capacity[2] = {-1, -1};
CountAccess g_counts;

std::mutex g_mutex;
Config g_config;     // gear.txt as last read (g_mutex)
std::wstring g_dir;  // the game folder, with its separator
bool g_loaded = false;
bool g_dirty = false;
Inventory g_inv;
Rng g_rng(0);

struct Ground {
    Item item;
    float at[3] = {};
    float yaw = 0.0f;
    uint64_t born = 0;
    // A katana riding on a game blade (GearLook.h): the game draws it; the mod draws nothing.
    uintptr_t blade = 0;
    uint64_t boundAt = 0;
    float dropAt[3] = {};  // where it was dropped (the marker's place if the blade fails it)
    // A death's katana waiting a moment for his sword to be followed (GearLook.h Wait).
    bool waiting = false;
    uintptr_t owner = 0;
    // A piece dropped from the VR menu (GearDrop.h): it falls from in front of the player's view.
    // Its look is chosen when it lands.
    bool falling = false;
    geardrop::Fall fall;
    float eye[3] = {};     // the eye it was dropped from (the wall ray), world
    float start[3] = {};   // where it appeared, world
    float nearAt[3] = {};  // where it falls behind a wall, world
    float feetZ = 0.0f;    // the feet's height at the drop (the rays' sanity)
    enum class Rays : uint8_t { None, Asked, Done } rays = Rays::Done;
    uint32_t rayId = 0;    // its rays' question (GroundRay.h kGearItem)
    uint64_t stepAt = 0;   // its last step (ms)
    // The mod's marker only (never drawn by a game blade).
    bool Drawn() const { return !blade && !waiting; }
};
std::vector<Ground> g_ground;
// The gear's ray slot (GroundRay.h kGearItem): the question in the air, 0 none (g_mutex).
uint32_t g_rayAsked = 0;
uint64_t g_rayAskedAt = 0;
uint32_t g_rayNext = 1;

// The game's blades the mod follows (EnemyWeaponProbeGame.h AllFollowed), as of this image.
std::vector<BladeSeen> g_blades;  // g_mutex

// A katana riding on a game blade in a hand (enemy_weapons.txt take): the blade is the game's,
// held by ForeignWeapon; at its release the item equips, stashes or lies on the blade.
struct Carried {
    bool on = false;
    Item item;
    uintptr_t blade = 0;
    float hand[3] = {};  // the hand, his model space: the last known
    bool handKnown = false;
};
Carried g_carried[2];  // g_mutex

struct Held {
    bool on = false;
    Item item;
    bool flying = false;
    float from[3] = {};
    uint64_t start = 0;
    float at[3] = {};  // where it is now (world)
};
Held g_held[2];

struct Foe {
    uintptr_t who = 0;
    int32_t archetype = -1;
    float at[3] = {};
    uint64_t seen = 0;
};
std::vector<Foe> g_foes;

// The VR menu's asks (g_mutex), run on the game's thread in Update.
struct MenuAsk {
    MenuAction what = MenuAction::Wear;
    uint32_t id = 0;
    int perk = 0;  // equipment v2: Reroll and Revalue's perk place
};
std::atomic<uint32_t> g_ledgerLoads{0};  // LedgerLoads
// Equipment v2: the forge's bank (GearGame.h ForgeBank), the ledger while `read` is nullptr (g_mutex).
ForgeBank g_bank;
constexpr size_t kMostMenuAsks = 8;
std::vector<MenuAsk> g_menuAsks;
std::string g_menuResult;  // g_mutex
uintptr_t g_done[64] = {};
int g_doneNext = 0;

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

// --- Space -------------------------------------------------------------------------------
void ToWorld(const float world[16], const float m[3], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = world[12 + k] + m[0] * world[k] + m[1] * world[4 + k] + m[2] * world[8 + k];
    }
}
void ToModel(const float world[16], const float w[3], float out[3]) {
    const float d[3] = {w[0] - world[12], w[1] - world[13], w[2] - world[14]};
    for (int r = 0; r < 3; ++r) {
        out[r] = d[0] * world[r * 4] + d[1] * world[r * 4 + 1] + d[2] * world[r * 4 + 2];
    }
}
bool Finite3(const float v[3]) { return std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]); }

// A pickup's look: the mod's gadget meshes (render/GadgetMeshData.h): a kunai pouch the kunai
// pair in its strap, a smoke-bomb pouch the smoke bomb, a katana a kunai blade at twice its size
// (no katana mesh of the mod's own: a marker, the perk is what is picked up).
// An armour piece: a bundle, the smoke bomb's ball at three times its size (a marker of its
// rarity's colour; the piece's own look on the ground is for later).
// equip-loot: a kept weapon the katana's marker (a kunai blade at 2.2x), a charm the scroll.
int ShapeOf(Kind k) {
    return k == Kind::KunaiPouch                       ? gadgetmesh::kKunaiWorn
           : k == Kind::Katana || k == Kind::Taken     ? gadgetmesh::kKunai
           : k == Kind::Charm                          ? gadgetmesh::kScroll
                                                       : gadgetmesh::kSmoke;
}
float SizeOf(Kind k) {
    return k == Kind::KunaiPouch ? 0.8f : k == Kind::SmokePouch ? 1.2f : k == Kind::Armour ? 3.2f
           : k == Kind::Charm    ? 1.5f
                                 : 2.2f;
}
float LengthOf(Kind k) {
    return k == Kind::KunaiPouch ? 18.0f : k == Kind::SmokePouch ? 10.0f : k == Kind::Armour ? 24.0f
           : k == Kind::Charm    ? 12.0f
                                 : 40.0f;
}
const char* PullName(Kind k) {
    return k == Kind::KunaiPouch   ? "a kunai pouch"
           : k == Kind::SmokePouch ? "a smoke-bomb pouch"
           : k == Kind::Armour     ? "a piece of armour (gear)"
           : k == Kind::Taken      ? "a kept weapon (gear)"
           : k == Kind::Charm      ? "a charm (gear)"
                                   : "a katana (gear)";
}
const char* LitName(Kind k) {
    return k == Kind::KunaiPouch   ? "kunai pouch"
           : k == Kind::SmokePouch ? "smoke-bomb pouch"
           : k == Kind::Armour     ? "armour (gear)"
           : k == Kind::Taken      ? "kept weapon (gear)"
           : k == Kind::Charm      ? "charm (gear)"
                                   : "katana (gear)";
}

// A pickup lying on the ground: its +Z along the ground at `yaw`, its +Y up, 3 cm above it.
void GroundFrame(const Ground& g, float x[3], float y[3], float z[3], float o[3]) {
    z[0] = std::cos(g.yaw);
    z[1] = std::sin(g.yaw);
    z[2] = 0.0f;
    y[0] = 0.0f;
    y[1] = 0.0f;
    y[2] = 1.0f;
    x[0] = y[1] * z[2] - y[2] * z[1];  // y cross z
    x[1] = y[2] * z[0] - y[0] * z[2];
    x[2] = y[0] * z[1] - y[1] * z[0];
    o[0] = g.at[0];
    o[1] = g.at[1];
    o[2] = g.at[2] + 3.0f;
}

void Pulse(int side, float strength) { xr::PunchPulse(side, strength); }

void UpdateCapacities() {  // g_mutex held
    const int crafts[2] = {kCraftKunai, kCraftSmoke};
    for (int i = 0; i < 2; ++i) {
        g_capacity[i].store(Capacity(g_inv, crafts[i], g_gameMost[i].load(std::memory_order_relaxed)),
                            std::memory_order_relaxed);
    }
}

// The blades with those other pickups ride on marked as claimed.
void MarkClaimed(const Ground* except) {  // g_mutex held
    for (BladeSeen& b : g_blades) {
        b.claimed = false;
        for (const Ground& g : g_ground) b.claimed = b.claimed || (&g != except && g.blade && g.blade == b.weapon);
        for (const Carried& c : g_carried) b.claimed = b.claimed || (c.on && c.blade == b.weapon);
    }
}

const BladeSeen* FindBlade(uintptr_t weapon) {  // g_mutex held
    for (const BladeSeen& b : g_blades) {
        if (b.weapon == weapon) return &b;
    }
    return nullptr;
}

// Chooses the look of `g` (GearLook.h) and logs it unless it waits. True when decided.
bool ChooseFor(Ground& g, uint64_t now) {  // g_mutex held
    MarkClaimed(&g);
    const LookChoice c = ChooseLook(g.item.kind, g.owner, g.at, g_blades.data(), static_cast<int>(g_blades.size()),
                                    enemyweapons::Current().take, now - g.born);
    g.waiting = c.look == Look::Wait;
    if (g.waiting) return false;
    if (c.look == Look::GameBlade) {
        const BladeSeen& b = g_blades[static_cast<size_t>(c.index)];
        const float off = Distance(b.at, g.at);
        g.blade = b.weapon;
        g.boundAt = now;
        std::memcpy(g.at, b.at, sizeof(g.at));
        Log("gear: look of %s: %s %llX (%s, %.0f cm off, %s; drawn by the game, held as an enemy weapon)",
            Describe(g.item).c_str(), LookName(c.look), static_cast<unsigned long long>(b.weapon), c.why, off,
            b.loose ? "loose" : "still in his hand");
    } else {
        Log("gear: look of %s: %s (%s)", Describe(g.item).c_str(), LookName(c.look), c.why);
    }
    return true;
}

// `owner`: the enemy whose death dropped it (0: given back or let go). `blade`: a game blade it
// rides on already (the one let go from a hand), 0 to choose. `falling`: a piece dropped from the
// VR menu (DropInFront logs it; its look is chosen when it lands).
Ground& AddGround(const Item& item, const float at[3], const char* why, uintptr_t owner = 0,
                  uintptr_t blade = 0, bool falling = false) {  // g_mutex held
    if (g_ground.size() >= static_cast<size_t>(kMostGround)) {
        Log("gear: the oldest pickup (%s) is gone: %d kept in the world", Describe(g_ground.front().item).c_str(),
            kMostGround);
        g_ground.erase(g_ground.begin());
    }
    Ground g;
    g.item = item;
    std::memcpy(g.at, at, sizeof(g.at));
    g.yaw = g_rng.Unit() * 6.2831853f;
    g.born = GetTickCount64();
    g.owner = owner;
    std::memcpy(g.dropAt, at, sizeof(g.dropAt));
    if (!falling) Log("gear: %s lies at (%.0f, %.0f, %.0f): %s", Describe(item).c_str(), at[0], at[1], at[2], why);
    const BladeSeen* on = blade ? FindBlade(blade) : nullptr;
    if (falling) {
        g.falling = true;
        g.stepAt = g.born;
    } else if (on && item.kind == Kind::Katana) {
        g.blade = blade;
        g.boundAt = g.born;
        std::memcpy(g.at, on->at, sizeof(g.at));
        Log("gear: look of %s: %s %llX (the blade it was held as)", Describe(item).c_str(),
            LookName(Look::GameBlade), static_cast<unsigned long long>(blade));
    } else {
        ChooseFor(g, g.born);
    }
    g_ground.push_back(g);
    return g_ground.back();
}

// The game's blades, read each image (outside g_mutex: the enemy weapons' own lock).
std::vector<BladeSeen> ReadBlades() {
    enemyweapons::FollowedBlade all[enemyweapons::kMostFollowed];
    const int n = enemyweapons::AllFollowed(all, enemyweapons::kMostFollowed);
    std::vector<BladeSeen> out;
    out.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        BladeSeen b;
        b.weapon = all[i].weapon;
        b.owner = all[i].owner;
        // A sword only: a gear katana rides on a dropped blade, never on a pole (P1).
        b.takeable = foreignweapon::Takeable(all[i].type, false);
        b.loose = all[i].loose;
        b.taken = all[i].taken;
        b.type = all[i].type;  // equip-loot
        std::memcpy(b.at, all[i].place, sizeof(b.at));
        out.push_back(b);
    }
    return out;
}

// Jin's feet, a little in front of him: where an item he gives back lies.
void AtFeet(const float world[16], float out[3]) {
    const float m[3] = {30.0f, -10.0f, 0.0f};
    ToWorld(world, m, out);
}

// --- Pieces dropped from the VR menu (GearDrop.h) ---------------------------------------------
// The marker each kind is drawn as (ShapeOf, SizeOf), for the drop's log line.
const char* MarkerName(Kind k) {
    return k == Kind::KunaiPouch   ? "the kunai pair in its strap"
           : k == Kind::SmokePouch ? "a smoke bomb"
           : k == Kind::Armour     ? "a bundle: the smoke bomb's ball at 3.2x"
           : k == Kind::Charm      ? "a scroll"
                                   : "a kunai blade at 2.2x";
}

// A piece dropped from the VR menu appears in front of the player's view at chest to waist height
// and falls to the ground (StepFalls: its rays, its fall, its look when it lands). `index`: the
// how-many-th dropped this image (they stand side by side). Before 2026-12-16 it lay on the ground
// 80 cm along Jin's root's forward, which in VR is often not where the player looks. g_mutex held.
void DropInFront(const Item& item, const Frame& f, int index, const char* why) {
    const geardrop::Start s = geardrop::StartAt(f.eye, f.look, f.lookUp, f.viewKnown, index);
    float start[3], nearAt[3], eye[3];
    ToWorld(f.world, s.at, start);
    ToWorld(f.world, s.nearAt, nearAt);
    ToWorld(f.world, s.eye, eye);
    const float feetZ = f.world[14];
    if (!Finite3(start) || !Finite3(nearAt) || !Finite3(eye) || !std::isfinite(feetZ)) {
        float feet[3];
        AtFeet(f.world, feet);
        AddGround(item, feet, "dropped from the VR menu (Jin's place not read: at the feet)");
        return;
    }
    Ground& g = AddGround(item, start, why, 0, 0, true);
    g.fall = geardrop::Begin(start[2], feetZ);
    std::memcpy(g.eye, eye, sizeof(g.eye));
    std::memcpy(g.start, start, sizeof(g.start));
    std::memcpy(g.nearAt, nearAt, sizeof(g.nearAt));
    g.feetZ = feetZ;
    g.rays = f.groundRays ? Ground::Rays::None : Ground::Rays::Done;
    Log("gear: DROPPED %s %s: it appears at (%.0f, %.0f, %.0f), %.0f cm in front of your eye by %s (%.0f deg from "
        "Jin's forward; %.0f cm to the side), %.0f cm over your feet, and falls to %s; drawn as the mod's marker (%s), "
        "picked up by a grip or the force pull",
        Describe(item).c_str(), why, start[0], start[1], start[2], geardrop::kAhead, geardrop::HeadingName(s.from),
        s.offDeg, geardrop::SideOf(index), start[2] - feetZ,
        f.groundRays ? "the ground there (rays asked)" : "your feet's height (no_ground_rays.txt: no rays)",
        MarkerName(item.kind));
}

// The rays' answer for `g` (GearDrop.h Resolve). g_mutex held.
void Answered(Ground& g, const nativedrop::GroundAnswer& a) {
    g.rays = Ground::Rays::Done;
    if (g.blade) return;  // landed and rides a game blade: the blade is where it is
    const geardrop::Landing l = geardrop::Resolve(a.hit[geardrop::kWallRay], a.hit[geardrop::kStartRay],
                                                  a.height[geardrop::kStartRay], a.hit[geardrop::kNearRay],
                                                  a.height[geardrop::kNearRay], g.start[2], g.feetZ);
    if (l.wall) {
        g.at[0] = g.nearAt[0];
        g.at[1] = g.nearAt[1];
    }
    const bool used = geardrop::SetGround(&g.fall, l);
    g.at[2] = g.fall.z;
    if (!g.fall.landed) g.falling = true;  // the ground under where it lay at the feet's height: on
    char wall[128] = "";
    if (l.wall) {
        std::snprintf(wall, sizeof(wall), "a wall in the way at (%.0f, %.0f, %.0f): it falls %.0f cm in front of you; ",
                      a.at[geardrop::kWallRay][0], a.at[geardrop::kWallRay][1], a.at[geardrop::kWallRay][2],
                      geardrop::kNear);
    }
    Log("gear: the ground under %s: %s%s %+.0f cm from your feet%s", Describe(g.item).c_str(), wall,
        used ? "found by a ray," : "no ground found by the rays: your feet's height,",
        g.fall.floor - g.feetZ, g.falling ? "" : " (it had landed: put on it)");
}

// The pieces dropped from the VR menu, each image (g_mutex held): their rays (one question at a
// time in the gear's slot, GroundRay.h kGearItem, answered about an image later by the camera
// update), then their fall; one that lands gets its look (GearLook.h).
void StepFalls(uint64_t now) {
    if (g_rayAsked) {
        Ground* asked = nullptr;
        for (Ground& g : g_ground) {
            if (g.rays == Ground::Rays::Asked && g.rayId == g_rayAsked) asked = &g;
        }
        nativedrop::GroundAsk ask;
        nativedrop::GroundAnswer answer;
        if (groundray::Take(groundray::kGearItem, g_rayAsked, &ask, &answer)) {
            if (asked) Answered(*asked, answer);
            g_rayAsked = 0;
        } else if (!asked) {
            groundray::Post(groundray::kGearItem, g_rayAsked, nullptr);  // picked up before its answer
            g_rayAsked = 0;
        } else if (now - g_rayAskedAt >= geardrop::kRayWaitMs) {
            groundray::Post(groundray::kGearItem, g_rayAsked, nullptr);
            asked->rays = Ground::Rays::Done;
            Log("gear: no ground ray answered for %s in %.1f s: it lies at your feet's height",
                Describe(asked->item).c_str(), static_cast<float>(geardrop::kRayWaitMs) / 1000.0f);
            g_rayAsked = 0;
        }
    }
    if (!g_rayAsked) {
        for (Ground& g : g_ground) {
            if (g.rays != Ground::Rays::None) continue;
            const geardrop::Rays r = geardrop::RaysFor(g.eye, g.start, g.nearAt);
            nativedrop::GroundAsk ask{};
            for (int i = 0; i < geardrop::kDropRays; ++i) {
                ask.use[i] = true;
                ask.sweep[i] = r.sweep[i];
                std::memcpy(ask.from[i], r.from[i], sizeof(ask.from[i]));
                std::memcpy(ask.to[i], r.to[i], sizeof(ask.to[i]));
                ask.level[i] = g.start[2];
            }
            ask.z = g.start[2];
            g.rayId = g_rayNext++;
            if (!g_rayNext) g_rayNext = 1;
            g.rays = Ground::Rays::Asked;
            g_rayAsked = g.rayId;
            g_rayAskedAt = now;
            groundray::Post(groundray::kGearItem, g.rayId, &ask);
            break;
        }
    }
    for (Ground& g : g_ground) {
        if (!g.falling) continue;
        const float dt = now > g.stepAt ? static_cast<float>(now - g.stepAt) / 1000.0f : 0.0f;
        g.stepAt = std::max(g.stepAt, now);
        geardrop::Step(&g.fall, dt);
        g.at[2] = g.fall.z;
        if (!g.fall.landed) continue;
        g.falling = false;
        std::memcpy(g.dropAt, g.at, sizeof(g.dropAt));
        Log("gear: %s LANDED at (%.0f, %.0f, %.0f) after %.2f s, on %s%s", Describe(g.item).c_str(), g.at[0], g.at[1],
            g.at[2], g.fall.time, geardrop::FloorName(g.fall.by),
            g.rays == Ground::Rays::Asked ? " (its rays not answered yet)" : "");
        ChooseFor(g, now);  // a katana may ride a loose game sword near; else the mod's marker
    }
}

// --- Deaths and drops --------------------------------------------------------------------
uint32_t FlagsOf(int32_t archetype) {
    uint32_t flags = 0;
    if (animal::Known(archetype)) {
        if (!g_base || !ReadValue(g_base + animal::kFlagsTable + static_cast<uintptr_t>(archetype) * 4, &flags)) {
            flags = animal::kTable[archetype].flags;
        }
    }
    return flags;
}
hitskill::Kind ClassOf(int32_t archetype) { return hitskill::KindOf(FlagsOf(archetype), archetype); }

bool Done(uintptr_t who) {
    for (const uintptr_t d : g_done) {
        if (d == who) return true;
    }
    return false;
}

void OnDeath(const Foe& foe, int fort, const char* fortWhere) {  // g_mutex held
    g_done[g_doneNext] = foe.who;
    g_doneNext = (g_doneNext + 1) % 64;
    const hitskill::Kind kind = ClassOf(foe.archetype);
    // equip-loot: the loot table v1 (Loot.h): his own weapon's type when the mod follows it.
    // Equipment v2: the fortress level of the held place he died at (the territory book's, PollDeaths),
    // and his piece's secondary perks (perks.txt).
    int32_t own = 0;
    for (const BladeSeen& b : g_blades) {
        if (b.owner == foe.who && b.type > 0) own = b.type;
    }
    const int kFort = loot::ClampFort(fort);
    Item item = loot::RollLoot(g_rng, kind, g_inv.nextId ? g_inv.nextId : 1, SourceOf(FlagsOf(foe.archetype), kind),
                               own, kFort, g_perks.load(std::memory_order_relaxed));
    if (!item.Valid()) {
        Log("gear: %llX died (%s, %s): no drop (a %.0f%% chance)", static_cast<unsigned long long>(foe.who),
            hitskill::Name(kind), animal::Name(foe.archetype), loot::Chance(kind, kFort) * 100.0f);
        return;
    }
    // ki levels (ki_levels.txt, docs/KI-LEVELS.md 7 and 6): the piece at his Ki, and the Ki-slot perk
    // where it may be. Without the word nothing here changes, not even the rolls (no units drawn).
    if (kilevel::On()) {
        const float levelUnit = g_rng.Unit();
        const float slotUnit = g_rng.Unit();
        kilevel::OnDrop(foe.who, foe.archetype, foe.at, levelUnit, slotUnit, &item);
    }
    item.id = g_inv.NewId();
    char why[256];
    std::snprintf(why, sizeof(why), "dropped by %llX (%s, %s; a %.0f%% chance; his weapon type %d; fort %d%s)",
                  static_cast<unsigned long long>(foe.who), hitskill::Name(kind), animal::Name(foe.archetype),
                  loot::Chance(kind, kFort) * 100.0f, static_cast<int>(own), kFort, fortWhere);
    AddGround(item, foe.at, why, foe.who);
}

void PollDeaths(const float jin[3], uint64_t now) {  // g_mutex NOT held (the world's reads)
    static uint64_t last = 0;
    if (now - last < kPollMs) return;
    last = now;
    debugtools::NearFoe list[64];
    debugtools::FoeCount count;
    const int n = debugtools::AllFoesNear(list, 64, kFoeRadius, &count);
    std::vector<Foe> living;
    living.reserve(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        Foe f;
        f.who = list[i].who;
        f.archetype = list[i].archetype;
        f.at[0] = jin[0] + list[i].dx;
        f.at[1] = jin[1] + list[i].dy;
        f.at[2] = jin[2] + list[i].dz;
        f.seen = now;
        // Ghost Host's clones (spawnsys Faction::Ally) are Jin's side: no drops from them.
        if (f.who && !spawnsys::IsAllyPerson(f.who)) living.push_back(f);
    }
    std::vector<Foe> died;
    {
        std::lock_guard lock(g_mutex);
        for (const Foe& old : g_foes) {
            bool still = false;
            for (const Foe& f : living) still = still || f.who == old.who;
            if (still || Done(old.who) || now - old.seen > 1500) continue;
            died.push_back(old);
        }
        g_foes = std::move(living);
    }
    // Equipment v2 (docs/MACRO-LOOP.md 4.4): the held places' dig-in levels, read outside g_mutex
    // (the book has its own lock), only when someone died.
    std::vector<loot::HeldPlace> held;
    std::vector<std::string> heldNames;
    if (!died.empty()) {
        for (const territory::Place& p : territory::Global().Snapshot()) {
            if (p.kind != territory::Kind::Camp && p.kind != territory::Kind::Fortress) continue;
            if (p.state == territory::State::Freed) continue;
            held.push_back({p.x, p.y, p.fort});
            heldNames.push_back(p.name);
        }
    }
    for (const Foe& f : died) {
        float health = 1.0f;
        int32_t life = -1;
        const bool healthRead = ReadValue(f.who + kHealth, &health);
        ReadValue(f.who + kLifeState, &life);
        const bool dead = life == kDead || (healthRead && !(health > 0.0f));
        const bool inWorld = !count.hooked || debugtools::InWorld(f.who);
        if (dead && inWorld) {
            int which = -1;
            const int fort = loot::FortAt(held.data(), static_cast<int>(held.size()), f.at[0], f.at[1],
                                          loot::kFortRadiusCm, &which);
            char where[96] = "";
            if (which >= 0) {
                std::snprintf(where, sizeof(where), " at %s", heldNames[static_cast<size_t>(which)].substr(0, 60).c_str());
            }
            std::lock_guard lock(g_mutex);
            if (!Done(f.who)) OnDeath(f, fort, where);
        }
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

// --- The armour probe (gear.txt armour_probe; docs/ARMOUR.md): read only ------------------
// [static, build v1053.9.1110.1020; HEAD-MASK-HELMET-RESEARCH.md 2.2, ARMOUR.md 2]
// The gear manager is the object at +0x34D9050: 336 entries (one per gear kind, GEARK) of
// 0x20 bytes {def*, GearInstance** list, int count}. An instance: +0x28 its def (def+0x30 the
// resources holder, def+0x60 the kind, def+0x78 the look asset's hash), +0x108 the actor,
// +0x110 the slot (-1 not shown), +0x130 the tier, +0x138 the cosmetic (dye) id (-1 the
// default; +0x8DE560 sets it), +0x146 the hidden byte. The look asset, found by the hash in
// the def's resource table (16-byte rows {hash, object} sorted signed; +0x9D4D70), has its
// tiers at +0x50 (count +0x58) and its cosmetics at +0x60 (0x50 bytes each, the id first;
// count +0x68): +0x8D9210 checks a cosmetic against that list. The inventory keeps the
// equipped cosmetic per kind at inventory +0xE70 + 0x710 + 8 * kind (the other bank: +0x3160;
// +0x52CD90). The kinds' names are the exe's own (+0x17C07F0).
constexpr uintptr_t kGearMgr = 0x34D9050;
constexpr uintptr_t kGearKindNames = 0x17C07F0;
constexpr uintptr_t kCosmeticBank0 = 0xE70 + 0x710;
constexpr uintptr_t kCosmeticBank1 = 0x3160 + 0x710;
constexpr uint64_t kArmourProbeMs = 10000;

struct NameBuf {
    char text[40];
};

std::string KindName(int kind) {
    uintptr_t p = 0;
    NameBuf b{};
    if (!ReadValue(g_base + kGearKindNames + 8 * static_cast<uintptr_t>(kind), &p) || !ReadValue(p, &b)) return "?";
    b.text[sizeof(b.text) - 1] = 0;
    for (char& c : b.text) {
        if (c && (c < 32 || c > 126)) return "?";
    }
    return b.text;
}

// A sorted {hash, object} table (+0x9D4D70): the object, or 0.
uintptr_t TableFind(uintptr_t table, uint64_t hash) {
    uintptr_t rows = 0;
    int32_t count = 0;
    if (!table || !ReadValue(table + 0x30, &rows) || !ReadValue(table + 0x38, &count) || !rows || count <= 0 ||
        count > 1000000) {
        return 0;
    }
    int lo = 0, hi = count;
    const int64_t key = static_cast<int64_t>(hash);
    while (lo < hi) {
        const int mid = lo + (hi - lo) / 2;
        int64_t at = 0;
        if (!ReadValue(rows + 16 * static_cast<uintptr_t>(mid), &at)) return 0;
        if (key < at) {
            hi = mid;
        } else if (key > at) {
            lo = mid + 1;
        } else {
            uintptr_t object = 0;
            ReadValue(rows + 16 * static_cast<uintptr_t>(mid) + 8, &object);
            return object;
        }
    }
    return 0;
}

int CatalogueLine(uint64_t hash) {
    const auto* end = std::end(armour::kKeys);
    const auto* it = std::lower_bound(std::begin(armour::kKeys), end, hash,
                                      [](const armour::KeyRow& r, uint64_t h) { return r.hash < h; });
    return it != end && it->hash == hash ? it->line : 0;
}

struct LookInfo {
    uint64_t lookHash = 0;
    uintptr_t asset = 0;
    int tiers = -1;
    int cosmetics = -1;
    uintptr_t list = 0;
};

LookInfo Look(uintptr_t def) {
    LookInfo l;
    uintptr_t holder = 0, table = 0;
    if (!def || !ReadValue(def + 0x78, &l.lookHash) || l.lookHash == ~0ull) return l;
    if (ReadValue(def + 0x30, &holder) && holder) ReadValue(holder, &table);
    l.asset = TableFind(table, l.lookHash);
    if (l.asset) {
        int32_t t = -1, c = -1;
        ReadValue(l.asset + 0x58, &t);
        ReadValue(l.asset + 0x60, &l.list);
        ReadValue(l.asset + 0x68, &c);
        l.tiers = t;
        l.cosmetics = c;
    }
    return l;
}

std::string CosmeticIds(const LookInfo& l, int most) {
    std::string out;
    const int n = std::min(l.cosmetics, most);
    for (int i = 0; l.list && i < n; ++i) {
        uint64_t id = 0;
        if (!ReadValue(l.list + 0x50 * static_cast<uintptr_t>(i), &id)) break;
        char one[40];
        const int line = CatalogueLine(id);
        if (line) {
            std::snprintf(one, sizeof(one), "%s%016llX (csv %d)", i ? " " : "", static_cast<unsigned long long>(id), line);
        } else {
            std::snprintf(one, sizeof(one), "%s%016llX", i ? " " : "", static_cast<unsigned long long>(id));
        }
        out += one;
    }
    if (l.cosmetics > most) out += " ...";
    return out;
}

void ArmourNeeds(uintptr_t jin);

void ArmourProbe(uintptr_t jin, uint64_t now) {
    bool needs = false;
    static uint64_t last = 0;
    static uintptr_t lastJin = 0;
    static std::string lastWorn;
    if (!g_base || !jin || now - last < kArmourProbeMs) return;
    last = now;
    const uintptr_t mgr = g_base + kGearMgr;
    const uintptr_t inv = g_base + kInventory;

    // Once a hero: the whole catalogue as the game has it now (which kinds have a def, a look
    // asset found, its tiers and cosmetics), and which of our hashed rows his prefab carries.
    if (jin != lastJin) {
        lastJin = jin;
        lastWorn.clear();
        int defs = 0, looks = 0;
        for (int k = 0; k < kGearKinds; ++k) {
            const uintptr_t e = mgr + 0x20 * static_cast<uintptr_t>(k);
            uintptr_t def = 0, list = 0;
            int32_t count = 0;
            ReadValue(e, &def);
            ReadValue(e + 8, &list);
            ReadValue(e + 0x10, &count);
            if (!def) continue;
            ++defs;
            const LookInfo l = Look(def);
            if (l.asset) ++looks;
            uint64_t saved0 = 0, saved1 = 0;
            ReadValue(inv + kCosmeticBank0 + 8 * static_cast<uintptr_t>(k), &saved0);
            ReadValue(inv + kCosmeticBank1 + 8 * static_cast<uintptr_t>(k), &saved1);
            Log("armour probe: kind %d %s: def %llX, %d instances, look %016llX -> %s; tiers %d, cosmetics %d: %s; "
                "saved cosmetic %016llX (bank 2: %016llX)",
                k, KindName(k).c_str(), static_cast<unsigned long long>(def), count,
                static_cast<unsigned long long>(l.lookHash), l.asset ? "found" : "NOT found", l.tiers, l.cosmetics,
                CosmeticIds(l, 32).c_str(), static_cast<unsigned long long>(saved0),
                static_cast<unsigned long long>(saved1));
        }
        uintptr_t data = 0, holder = 0, table = 0;
        int32_t rows = 0;
        ReadValue(jin + 0x28, &data);
        if (data && ReadValue(data + 0x30, &holder) && holder) ReadValue(holder, &table);
        if (table) ReadValue(table + 0x38, &rows);
        int found = 0;
        std::string lines;
        for (const auto& r : armour::kKeys) {
            if (!TableFind(table, r.hash)) continue;
            ++found;
            if (lines.size() < 1800) lines += (lines.empty() ? "" : " ") + std::to_string(r.line);
        }
        Log("armour probe: %d of %d gear kinds have a def, %d a look asset; Jin's prefab %llX: %d rows in its "
            "table, %d of our %zu hashed catalogue rows in it (csv lines: %s)",
            defs, kGearKinds, looks, static_cast<unsigned long long>(data), rows, found, std::size(armour::kKeys),
            lines.empty() ? "none" : lines.c_str());
        needs = true;
    }

    // Every 10 s, logged when it changes: what Jin wears.
    std::string worn;
    for (int k = 0; k < kGearKinds; ++k) {
        const uintptr_t e = mgr + 0x20 * static_cast<uintptr_t>(k);
        uintptr_t list = 0;
        int32_t count = 0;
        if (!ReadValue(e + 8, &list) || !ReadValue(e + 0x10, &count) || !list || count <= 0) continue;
        for (int i = 0; i < std::min(count, 64); ++i) {
            uintptr_t g = 0, actor = 0, def = 0;
            if (!ReadValue(list + 8 * static_cast<uintptr_t>(i), &g) || !g) continue;
            if (!ReadValue(g + 0x108, &actor) || actor != jin) continue;
            int32_t slot = -2, tier = -1;
            uint64_t cosmetic = 0;
            uint8_t hidden = 0;
            ReadValue(g + 0x28, &def);
            ReadValue(g + 0x110, &slot);
            ReadValue(g + 0x130, &tier);
            ReadValue(g + 0x138, &cosmetic);
            ReadValue(g + 0x146, &hidden);
            const LookInfo l = Look(def);
            int index = -1;
            for (int c = 0; l.list && c < std::min(l.cosmetics, 256); ++c) {
                uint64_t id = 0;
                if (ReadValue(l.list + 0x50 * static_cast<uintptr_t>(c), &id) && id == cosmetic) {
                    index = c;
                    break;
                }
            }
            char one[260];
            std::snprintf(one, sizeof(one),
                          "\n  kind %d %s: slot %d, tier %d of %d, cosmetic %016llX (%s%d of %d), hidden %u, look %016llX",
                          k, KindName(k).c_str(), slot, tier, l.tiers, static_cast<unsigned long long>(cosmetic),
                          cosmetic == ~0ull ? "the default; " : "", index, l.cosmetics, hidden,
                          static_cast<unsigned long long>(l.lookHash));
            worn += one;
        }
    }
    if (worn != lastWorn) {
        lastWorn = worn;
        uint8_t mode = 0xFF;
        ReadValue(g_base + kModeByte, &mode);
        Log("armour probe: Jin %llX wears (the mode byte %u):%s", static_cast<unsigned long long>(jin), mode,
            worn.empty() ? " nothing found" : worn.c_str());
    }
    if (needs) ArmourNeeds(jin);
}

// --- Armour: the display-only look (docs/ARMOUR.md 2 and 4) ----------------------------------
// [static, build v1053.9.1110.1020, read in the pinned exe 2026-12-09] SetDisplayedGearInSlot's
// wrapper +0x590520(actor, slot, kind, cosmetic, tier): sub rsp,0x38; the tier from the stack;
// lea rcx,[gear manager +0x34D9050]; call +0x8DD9F0. The setter finds the actor's displayed
// records in the manager's map (count +0x2BA4, buckets +0x2BB0; a node {actor, records*, hash
// u32 +0x10, next +0x18}, the hash the actor's two halves xored), one record of 0x18 bytes a
// slot {int kind, u64 cosmetic +8, int tier +0x10}, writes the three and redraws (+0x8DD2A0).
// It never touches the inventory (the cosmetic and tier setters +0x8DE560 / +0x8DD7E0 do, and
// are never called here). The game rewrites the records at its own refreshes (an equip, a
// cosmetic or tier change, a load, a model swap): the mod looks every half second and puts its
// look back when the record is not it.
constexpr uintptr_t kDisplayGear = 0x590520;
constexpr uint8_t kDisplayGearCode[] = {0x48, 0x83, 0xEC, 0x38, 0x8B, 0x44, 0x24, 0x60, 0x89, 0x44, 0x24,
                                        0x28, 0x4C, 0x89, 0x4C, 0x24, 0x20, 0x45, 0x8B, 0xC8, 0x44, 0x8B,
                                        0xC2, 0x48, 0x8B, 0xD1, 0x48, 0x8D, 0x0D, 0x0F, 0x8B, 0xF4, 0x02,
                                        0xE8, 0xAA, 0xD4, 0x34, 0x00, 0x48, 0x83, 0xC4, 0x38, 0xC3};
constexpr uintptr_t kDisplaySetter = 0x8DD9F0;
constexpr uint8_t kDisplaySetterCode[] = {0x48, 0x85, 0xD2, 0x0F, 0x84, 0x7A, 0x01, 0x00,
                                          0x00, 0x48, 0x8B, 0xC4, 0x48, 0x89, 0x50, 0x10};
constexpr uint8_t kDisplayCountCode[] = {0x8B, 0x89, 0xA4, 0x2B, 0x00, 0x00};        // +0x8DDA20
constexpr uint8_t kDisplayBucketsCode[] = {0x48, 0x8B, 0x85, 0xB0, 0x2B, 0x00, 0x00};  // +0x8DDA41
constexpr uintptr_t kDisplayCount = 0x2BA4, kDisplayBuckets = 0x2BB0, kDisplayRecord = 0x18;
constexpr uint64_t kWearMs = 500;
constexpr int kGameSlots = 4;

using DisplayFn = void(__fastcall*)(uintptr_t actor, int slot, int kind, uint64_t cosmetic, int tier);
std::atomic<bool> g_displayReady{false};

bool CodeMatches(uintptr_t at, const uint8_t* code, size_t size) {
    __try {
        return std::memcmp(reinterpret_cast<const void*>(at), code, size) == 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool CallDisplay(uintptr_t actor, int slot, int kind, uint64_t cosmetic, int tier) {
    if (!g_base || !actor || !g_displayReady.load(std::memory_order_relaxed)) return false;
    const auto fn = reinterpret_cast<DisplayFn>(g_base + kDisplayGear);
    __try {
        fn(actor, slot, kind, cosmetic, tier);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_displayReady.store(false);
        return false;
    }
}

// The game's displayed record of `actor` in `slot` (false: none yet, or not read).
bool DisplayRecord(uintptr_t actor, int slot, int32_t* kind, uint64_t* cosmetic, int32_t* tier) {
    const uintptr_t mgr = g_base + kGearMgr;
    uint32_t count = 0;
    uintptr_t buckets = 0;
    if (!g_base || !actor || slot < 0 || slot > 0x18 || !ReadValue(mgr + kDisplayCount, &count) || count == 0 ||
        count > 1000000 || !ReadValue(mgr + kDisplayBuckets, &buckets) || !buckets) {
        return false;
    }
    const uint32_t hash = static_cast<uint32_t>(actor >> 32) ^ static_cast<uint32_t>(actor);
    uintptr_t node = 0;
    if (!ReadValue(buckets + 8 * static_cast<uintptr_t>(hash % count), &node)) return false;
    for (int hop = 0; node && hop < 256; ++hop) {
        uint32_t h = 0;
        uintptr_t key = 0, next = 0;
        if (!ReadValue(node + 0x10, &h) || !ReadValue(node, &key)) return false;
        if (h == hash && key == actor) {
            uintptr_t records = 0;
            if (!ReadValue(node + 8, &records) || !records) return false;
            const uintptr_t r = records + kDisplayRecord * static_cast<uintptr_t>(slot);
            return ReadValue(r, kind) && ReadValue(r + 8, cosmetic) && ReadValue(r + 0x10, tier);
        }
        if (!ReadValue(node + 0x18, &next)) return false;
        node = next;
    }
    return false;
}

// What the game's look of `gearKind` offers now: whether found, its tiers, up to `most` ids.
int LookCosmetics(int gearKind, bool* found, int* tiers, uint64_t* ids, int most) {
    *found = false;
    *tiers = -1;
    if (!g_base || gearKind < 0 || gearKind >= kGearKinds) return 0;
    uintptr_t def = 0;
    if (!ReadValue(g_base + kGearMgr + 0x20 * static_cast<uintptr_t>(gearKind), &def) || !def) return 0;
    const LookInfo l = Look(def);
    if (!l.asset) return 0;
    *found = true;
    *tiers = l.tiers;
    int n = 0;
    for (int i = 0; l.list && i < l.cosmetics && n < most; ++i) {
        uint64_t id = 0;
        if (!ReadValue(l.list + 0x50 * static_cast<uintptr_t>(i), &id)) break;
        ids[n++] = id;
    }
    return n;
}

LookState ResolveItem(const Item& item, const Config& config, WornLook* look) {
    bool found = false;
    int tiers = -1;
    uint64_t ids[64];
    const int n = item.kind == Kind::Armour ? LookCosmetics(item.gearKind, &found, &tiers, ids, 64) : 0;
    return ResolveLook(item, found, tiers, ids, n, SkinCosmeticOf(config, item.skin), look);
}

// What Jin wears of the game's own in display slot `gameSlot` (his instance there): as a piece
// to give back. False if none is found.
bool OwnInSlot(uintptr_t jin, int gameSlot, Item* own) {
    const uintptr_t mgr = g_base + kGearMgr;
    for (int k = 0; g_base && jin && k < kGearKinds; ++k) {
        if (GameSlotOf(k) != gameSlot) continue;
        uintptr_t list = 0;
        int32_t count = 0;
        const uintptr_t e = mgr + 0x20 * static_cast<uintptr_t>(k);
        if (!ReadValue(e + 8, &list) || !ReadValue(e + 0x10, &count) || !list || count <= 0) continue;
        for (int i = 0; i < std::min(count, 64); ++i) {
            uintptr_t g = 0, actor = 0;
            int32_t slot = -2, tier = 1;
            uint64_t cosmetic = kDefaultCosmetic;
            if (!ReadValue(list + 8 * static_cast<uintptr_t>(i), &g) || !g) continue;
            if (!ReadValue(g + 0x108, &actor) || actor != jin) continue;
            if (!ReadValue(g + 0x110, &slot) || slot != gameSlot) continue;
            ReadValue(g + 0x130, &tier);
            ReadValue(g + 0x138, &cosmetic);
            own->kind = Kind::Armour;
            own->gearKind = k;
            own->augment = KindName(k);
            own->name = "your own " + own->augment;
            own->cosmetic = cosmetic;
            own->dye = -1;
            own->tier = tier >= kLeastTier && tier <= 16 ? tier : kLeastTier;
            own->theme = Theme::Base;
            own->own = true;
            own->rarity = Rarity::Common;
            own->level = kLeastLevel;
            own->stat = Stat::None;
            return true;
        }
    }
    return false;
}

// The worn pieces' looks, by display slot (g_mutex).
struct Wear {
    uint32_t id = 0;  // the item's; 0 none
    LookState state = LookState::NotWorn;
    WornLook look;
    int applied = 0;
    bool said = false;
};
Wear g_wear[kGameSlots];

// The looks of the armour worn, worked out again (an equip, a load, gear.txt). g_mutex held.
void RefreshWear() {
    for (int gs = 0; gs < kGameSlots; ++gs) {
        const Item& item = g_inv.equipped[static_cast<int>(SlotOfGameSlot(gs))];
        Wear& w = g_wear[gs];
        if (!item.Valid() || item.kind != Kind::Armour) {
            w = Wear{};
            continue;
        }
        WornLook look;
        const LookState state = ResolveItem(item, g_config, &look);
        if (w.id != item.id || w.state != state || !SameLook(w.look, look.kind, look.cosmetic, look.tier)) {
            w = Wear{};
            w.id = item.id;
            w.state = state;
            w.look = look;
        }
        if (w.state != LookState::Ready && !w.said) {
            w.said = true;
            Log("gear: %s: %s; it stays worn in the mod's inventory (armour_probe in gear.txt says what is "
                "needed)%s",
                Describe(item).c_str(), LookStateName(w.state),
                g_displayReady.load() ? "" : "; and the display setter is NOT ready (code differs)");
        }
    }
}

// The game's thread: each worn look put (back) on Jin when his displayed record is not it.
void ApplyWear(uintptr_t jin, uint64_t now) {
    static uint64_t last = 0;
    if (!jin || now - last < kWearMs) return;
    last = now;
    struct Call {
        int slot, kind, tier, applied;
        uint64_t cosmetic;
        uint32_t id;
        bool first;
    };
    Call calls[kGameSlots];
    int n = 0;
    {
        std::lock_guard lock(g_mutex);
        if (g_wear[0].id == 0 && g_wear[1].id == 0 && g_wear[2].id == 0 && g_wear[3].id == 0) return;
        RefreshWear();  // a look loaded since (a dye list that was not there yet)
        for (int gs = 0; gs < kGameSlots; ++gs) {
            Wear& w = g_wear[gs];
            if (!w.id || w.state != LookState::Ready) continue;
            int32_t kind = -2, tier = -1;
            uint64_t cosmetic = 0;
            const bool read = DisplayRecord(jin, gs, &kind, &cosmetic, &tier);
            if (read && SameLook(w.look, kind, cosmetic, tier)) continue;
            calls[n++] = {gs, w.look.kind, w.look.tier, ++w.applied, w.look.cosmetic, w.id, w.applied == 1};
        }
    }
    for (int i = 0; i < n; ++i) {
        const Call& c = calls[i];
        const bool ok = CallDisplay(jin, c.slot, c.kind, c.cosmetic, c.tier);
        if (c.first || c.applied % 20 == 0 || !ok) {
            Log("gear: armour #%u %s on Jin (display only, slot %d: kind %d %s, cosmetic %016llX, tier %d)%s", c.id,
                ok ? (c.first ? "PUT" : "put BACK after the game's refresh") : "NOT put", c.slot, c.kind,
                KindName(c.kind).c_str(), static_cast<unsigned long long>(c.cosmetic), c.tier,
                c.first ? "" : (" (" + std::to_string(c.applied) + " times)").c_str());
        }
    }
}

// The armour probe's "what is needed" (once a hero): the setter, Jin's displayed records, the
// Ash Samurai's candidates on ChestSamurai's look, and every piece whose look is pending.
void ArmourNeeds(uintptr_t jin) {
    Log("armour probe: the display setter +0x590520 (SetDisplayedGearInSlot) %s",
        g_displayReady.load() ? "READY (its code, the call and the record map as read in the pinned exe)"
                              : "NOT ready: its code differs in this build (needed: the wrapper's and +0x8DD9F0's bytes)");
    for (int gs = 0; gs < kGameSlots; ++gs) {
        int32_t kind = -2, tier = -1;
        uint64_t cosmetic = 0;
        if (DisplayRecord(jin, gs, &kind, &cosmetic, &tier)) {
            Log("armour probe: Jin's displayed record, slot %d: kind %d %s, cosmetic %016llX, tier %d", gs, kind,
                kind >= 0 ? KindName(kind).c_str() : "(none)", static_cast<unsigned long long>(cosmetic), tier);
        } else {
            Log("armour probe: Jin's displayed record, slot %d: NOT found (none yet, or the map is not as read)", gs);
        }
    }
    bool found = false;
    int tiers = -1;
    uint64_t ids[64];
    const int n = LookCosmetics(kChestSamurai, &found, &tiers, ids, 64);
    std::string list;
    for (int i = 0; i < n; ++i) {
        char one[24];
        std::snprintf(one, sizeof(one), "%s%d:%016llX", i ? " " : "", i, static_cast<unsigned long long>(ids[i]));
        list += one;
    }
    Config config;
    {
        std::lock_guard lock(g_mutex);
        config = g_config;
    }
    const uint64_t ash = SkinCosmeticOf(config, kAshSkin);
    Log("armour probe: NEEDED for the Ash Samurai (WarriorDamage01, the menu's and the Legendary drop): "
        "ChestSamurai's look %s, %d tiers, %d cosmetics [%s]. The story's Samurai Clan dyes are 7 (5 + Iki's 2): "
        "ids past those are the Legends candidates; try each with gear.txt cosmetic:WarriorDamage01=<id> (and "
        "WarriorDamage02 Blood, 03 Ink) and look in the headset. Now: %s",
        found ? "found" : "NOT found (not loaded)", tiers, n, list.empty() ? "none" : list.c_str(),
        ash == kDefaultCosmetic ? "not set" : "set");
    std::lock_guard lock(g_mutex);
    for (int gs = 0; gs < kGameSlots; ++gs) {
        const Wear& w = g_wear[gs];
        if (w.id && w.state != LookState::Ready) {
            Log("armour probe: worn piece #%u (slot %d, kind %d %s): %s", w.id, gs, w.look.kind,
                KindName(w.look.kind).c_str(), LookStateName(w.state));
        }
    }
}

// --- The hands ---------------------------------------------------------------------------
struct CountSet {
    int kind = -1;
    int value = 0;
    std::string what;
};

// The hand of `side` let go of `item` at `hand` (model) / `handWorld`. `blade`: the game blade it
// was held as (0: the mod's marker), which falls where the hand let it go and keeps the item when
// it is not equipped or stashed.
void ReleaseItem(int side, const Item& item, uintptr_t blade, const Frame& f, const float hand[3],
             const float handWorld[3], std::vector<CountSet>* sets) {
    float ground[3] = {handWorld[0], handWorld[1], f.world[14]};  // on the ground below the hand
    Spot spot = Spot::Count;
    const Release r = Decide(item, hand, f.places, &spot);
    if (r == Release::Equip) {
        const int craft = CraftOf(item.kind);
        const int most = craft == kCraftKunai ? g_gameMost[0].load() : craft == kCraftSmoke ? g_gameMost[1].load() : -1;
        if (const char* why = Refusal(item, most)) {
            Pulse(side, 1.0f);
            Log("gear: equip REFUSED at %s: %s: %s (it drops)", SpotName(spot), Describe(item).c_str(), why);
            AddGround(item, ground, "refused, let go", 0, blade);
            return;
        }
        Item old;
        Equip(g_inv, item, &old);
        // Armour into a slot of the game's own: Jin's own piece there drops, to wear again.
        if (item.kind == Kind::Armour && !old.Valid() && OwnInSlot(f.jin, GameSlotOf(item.gearKind), &old)) {
            old.id = g_inv.NewId();
        }
        g_dirty = true;
        UpdateCapacities();
        if (item.kind == Kind::Armour) RefreshWear();
        Pulse(side, 0.5f);
        Log("gear: EQUIPPED %s at %s (slot %s)%s%s", Describe(item).c_str(), SpotName(spot),
            SlotName(SlotOfItem(item)), old.Valid() ? "; the old one drops: " : "",
            old.Valid() ? Describe(old).c_str() : "");
        if (old.Valid()) {
            float feet[3];
            AtFeet(f.world, feet);
            AddGround(old, feet, "given back by the swap");
        }
        if (craft >= 0) {
            const int cap = Capacity(g_inv, craft, most);
            if (cap >= 0) {
                sets->push_back({craft, cap, Describe(item)});
            } else {
                Log("gear: Jin's most of %s is not known: the count is the game's", item.augment.c_str());
            }
        } else if (item.kind == Kind::Katana) {
            Log("gear: the katana's perk is on: %s on the hits-to-kill floor (the blade stays Jin's%s)",
                StatName(item.stat), blade ? "; the enemy's blade falls, an enemy weapon again" : "");
        } else if (item.kind == Kind::Armour) {
            const Wear& w = g_wear[GameSlotOf(item.gearKind)];
            Log("gear: the armour's look: %s (display only: the game's save is never written)",
                LookStateName(w.state));
        }
        return;
    }
    if (r == Release::Stash) {
        if (Stash(g_inv, item)) {
            g_dirty = true;
            Pulse(side, 0.35f);
            Log("gear: STASHED %s in the inventory at %s (%d of %d)%s", Describe(item).c_str(), SpotName(spot),
                static_cast<int>(g_inv.satchel.size()), kSatchelSize, item.fresh ? " (new: banner)" : "");
            if (item.fresh) itembanner::Show(DisplayName(item), "New: ");  // equip-loot
        } else {
            Pulse(side, 1.0f);
            Log("gear: the satchel is FULL (%d): %s refused (it drops)", kSatchelSize, Describe(item).c_str());
            AddGround(item, ground, "the satchel was full", 0, blade);
        }
        return;
    }
    AddGround(item, ground, "let go", 0, blade);
}

// "Legendary katana, Masamune's Edge": the menu's and the banner's name of a piece.
std::string MenuName(const Item& item) { return DisplayName(item); }  // equip-loot: Gear.h's

// equip-loot: the game weapon types on you now (in a hand, or slung): a kept weapon goes on the
// back only with one of its type (Gear.h TakenRefusal). Outside g_mutex (ForeignWeapon's lock).
constexpr int kMostPresent = 4;  // each hand's and each slot's
int PresentTypes(int32_t out[kMostPresent]) {
    int n = 0;
    for (int side = 0; side < 2; ++side) {
        foreignweapon::Now now;
        if (foreignweapon::NowTaken(side, &now) && now.foreign.type > 0 &&
            (now.phase == foreignweapon::Phase::Held || now.phase == foreignweapon::Phase::Coming)) {
            out[n++] = now.foreign.type;
        }
    }
    for (const backslot::Slot slot : {backslot::Slot::Back, backslot::Slot::Shield}) {
        foreignweapon::SlungNow slung;
        if (foreignweapon::Slung(slot, &slung) && slung.weapon && slung.foreign.type > 0) {
            out[n++] = slung.foreign.type;
        }
    }
    return n;
}
int32_t g_present[kMostPresent] = {};  // g_mutex: as of this image
int g_presentCount = 0;
std::string g_onBack;       // g_mutex: the back slot's weapon by name ("" none)

std::string OnBackNow() {  // outside g_mutex
    std::string s;
    for (const backslot::Slot slot : {backslot::Slot::Back, backslot::Slot::Shield}) {
        foreignweapon::SlungNow slung;
        if (!foreignweapon::Slung(slot, &slung) || !slung.weapon) continue;
        s += (s.empty() ? "" : ", ") + std::string(foreignweapon::NameOf(slung.foreign.type)) + " slung";
    }
    return s;
}

// A pouch no longer worn: Jin's count back under the game's own most (the pouch's clip is gone).
void PouchOff(const Item& item, std::vector<CountSet>* sets) {
    const int craft = CraftOf(item.kind);
    if (craft < 0) return;
    const int most = craft == kCraftKunai ? g_gameMost[0].load() : g_gameMost[1].load();
    const int now = g_counts.get ? g_counts.get(craft) : -1;
    if (most >= 0 && now > most) sets->push_back({craft, most, MenuName(item) + " taken off"});
}

// --- Equipment v2: the smith's work (GearForge.h), on the game's thread (g_mutex held) ----------

// The forge's purse now (the bank's, else the ledger's stock). False: the bank could not be read. What the ledger
// still holds from before the bank (salvage, villages) counts too, and moves over with the next trade (SettleLedger).
bool ReadPurse(forge::Purse* p) {
    *p = forge::Purse{};
    if (g_bank.read && !g_bank.read(p)) return false;
    for (int m = 0; m < kMaterials; ++m) p->have[m] += g_inv.stock[m];
    return true;
}
forge::Purse PurseNow() {
    forge::Purse p;
    if (!ReadPurse(&p)) p = forge::Purse{};
    return p;
}
const char* BankName() { return g_bank.read && g_bank.name ? g_bank.name : "the ledger"; }
// The ledger's stock into the bank, once: all of it, or it stays where it is and is asked again at the next trade.
void SettleLedger() {
    forge::Cost all;
    for (int m = 0; m < kMaterials; ++m) all.n[m] = g_inv.stock[m];
    if (!g_bank.give || all.Empty() || !g_bank.give(all)) return;
    for (int m = 0; m < kMaterials; ++m) g_inv.stock[m] = 0;
    g_dirty = true;
    Log("forge: the ledger's %s moved into %s", forge::CostText(all).c_str(), BankName());
}
bool Pay(const forge::Cost& c) {
    if (g_bank.read) {
        SettleLedger();
        return g_bank.pay && g_bank.pay(c);
    }
    return forge::PayFrom(g_inv.stock, c);
}
bool Give(const forge::Cost& c) {
    if (g_bank.read) {
        SettleLedger();
        return g_bank.give && g_bank.give(c);
    }
    forge::GiveTo(g_inv.stock, c);
    return true;
}
std::string StockText() {
    const forge::Purse p = PurseNow();
    forge::Cost all;
    for (int m = 0; m < kMaterials; ++m) all.n[m] = p.have[m];
    return forge::CostText(all);
}

// Where piece `id` is (worn or in the satchel); nullptr when it is not there.
Item* FindPiece(uint32_t id, bool* worn) {
    const Slot s = WornSlot(g_inv, id);
    if (s != Slot::Count) {
        *worn = true;
        return &g_inv.equipped[static_cast<int>(s)];
    }
    const int i = SatchelIndex(g_inv, id);
    *worn = false;
    return i < 0 ? nullptr : &g_inv.satchel[static_cast<size_t>(i)];
}

// One forge ask (Upgrade, Reroll, Revalue, Salvage). Paid first, all or nothing; the piece changes
// only once it is paid. A worn piece's stats are pushed again at the next image (PushStats sees the
// change); a worn pouch's count follows its new clip.
void RunForge(const MenuAsk& a, std::vector<CountSet>* sets) {
    const char* what = MenuActionName(a.what);
    if (!g_perks.load(std::memory_order_relaxed)) {
        g_menuResult = "The smith's work is off (perks.txt).";
        Log("forge: the VR menu's %s of #%u REFUSED: perks.txt is off", what, a.id);
        Pulse(1, 1.0f);
        return;
    }
    bool worn = false;
    Item* piece = FindPiece(a.id, &worn);
    if (!piece) {
        g_menuResult = "That piece is no longer there.";
        Log("forge: the VR menu's %s of #%u: not in the inventory (nothing done)", what, a.id);
        return;
    }
    const Item before = *piece;
    const std::string stockBefore = StockText();
    const auto refuse = [&](const char* why, const forge::Cost* cost) {
        const std::string lack = cost ? forge::ShortText(PurseNow(), *cost) : std::string();
        g_menuResult = std::string("Not done: ") + why + (lack.empty() ? "" : " (short of " + lack + ")") + ".";
        Log("forge: %s of %s REFUSED: %s%s%s (the purse, %s: %s)", what, Describe(before).c_str(), why,
            lack.empty() ? "" : "; short of ", lack.c_str(), BankName(), stockBefore.c_str());
        Pulse(1, 1.0f);
    };
    if (a.what == MenuAction::Salvage) {
        if (const char* why = forge::SalvageRefusal(before, worn)) {
            refuse(why, nullptr);
            return;
        }
        const forge::Cost yield = forge::SalvageYield(before, g_rng.Unit());
        if (!Give(yield)) {
            refuse("the purse would not take the materials", nullptr);
            return;
        }
        const int i = SatchelIndex(g_inv, a.id);
        if (i >= 0) g_inv.satchel.erase(g_inv.satchel.begin() + i);
        g_dirty = true;
        g_menuResult = MenuName(before) + " broken down: " + forge::CostText(yield) + ".";
        Log("forge: SALVAGED %s for %s (%s: %s -> %s)", Describe(before).c_str(), forge::CostText(yield).c_str(),
            BankName(), stockBefore.c_str(), StockText().c_str());
        itembanner::Show(forge::CostText(yield), "Salvaged: ");
        Pulse(1, 0.5f);
        return;
    }
    const bool upgrade = a.what == MenuAction::Upgrade;
    const bool valueOnly = a.what == MenuAction::Revalue;
    const int cap = GearCap();
    const char* why = upgrade ? forge::UpgradeRefusal(before, cap) : forge::RerollRefusal(before, a.perk, valueOnly);
    if (why) {
        refuse(why, nullptr);
        return;
    }
    const forge::Cost cost = upgrade ? forge::UpgradeCost(before) : forge::RerollCost(before, valueOnly);
    if (!PurseNow().Covers(cost)) {
        refuse("not enough materials", &cost);
        return;
    }
    if (!Pay(cost)) {
        refuse("the purse refused the payment", &cost);
        return;
    }
    Item after = before;
    const bool done = upgrade ? forge::Upgrade(&after, cap) : forge::Reroll(g_rng, &after, a.perk, valueOnly);
    if (!done) {  // (refused above: never here) the payment goes back
        Give(cost);
        refuse("the smith could not", nullptr);
        return;
    }
    if (after.kind == Kind::Charm && !upgrade && a.perk == 0) after.name = loot::CharmName(after.stat);
    *piece = after;
    g_dirty = true;
    if (worn) {
        UpdateCapacities();
        const int craft = CraftOf(after.kind);
        const int most = craft == kCraftKunai ? g_gameMost[0].load() : craft == kCraftSmoke ? g_gameMost[1].load() : -1;
        const int capacity = craft >= 0 ? Capacity(g_inv, craft, most) : -1;
        if (capacity >= 0) sets->push_back({craft, capacity, Describe(after)});
    }
    if (upgrade) {
        g_menuResult = MenuName(after) + ": Ki " + std::to_string(before.level) + " -> " + std::to_string(after.level) +
                       " for " + forge::CostText(cost) + ".";
        Log("forge: %s #%u Ki %d -> %d for %s (the cap %d, its drop Ki %d; %s: %s -> %s): %s", KindName(after.kind),
            after.id, before.level, after.level, forge::CostText(cost).c_str(), cap, BaseLevelOf(after), BankName(),
            stockBefore.c_str(), StockText().c_str(), Describe(after).c_str());
        itembanner::Show(MenuName(after) + ", Ki " + std::to_string(after.level), "Upgraded: ");
    } else {
        const Perk was = PerkAt(before, a.perk), now = PerkAt(after, a.perk);
        g_menuResult = "Perk " + std::to_string(a.perk + 1) + ": " + PerkLog(now) + " (was " + PerkLog(was) + ") for " +
                       forge::CostText(cost) + ".";
        Log("forge: %s #%u perk %d %s: %s -> %s for %s (reroll %d; %s: %s -> %s): %s", KindName(after.kind), after.id,
            a.perk + 1, valueOnly ? "value rerolled" : "rerolled", PerkLog(was).c_str(), PerkLog(now).c_str(),
            forge::CostText(cost).c_str(), static_cast<int>(after.rerolls), BankName(), stockBefore.c_str(),
            StockText().c_str(), Describe(after).c_str());
        itembanner::Show(PerkLog(now), "Rerolled: ");
    }
    Pulse(1, 0.5f);
}

// The VR menu's asks, on the game's thread (g_mutex held). The same rules as the hands: a pouch
// for a gadget not unlocked is refused; armour into a slot of the game's own gives back the own
// piece (into the satchel, else in front of the player); a pouch's count follows its capacity. A
// drop appears in front of the player's view and falls (DropInFront, GearDrop.h).
void RunMenuAsks(const Frame& f, std::vector<CountSet>* sets) {
    if (g_menuAsks.empty()) return;
    const std::vector<MenuAsk> asks = std::move(g_menuAsks);
    g_menuAsks.clear();
    int drops = 0;  // pieces put in front of the player this image (side by side)
    for (const MenuAsk& a : asks) {
        const char* what = MenuActionName(a.what);
        if (a.what == MenuAction::Seen) {  // equip-loot: the "new" marker off, nothing else
            if (MarkSeen(g_inv, a.id)) {
                g_dirty = true;
                Log("gear: #%u opened on the Equipment page: no longer new", a.id);
            }
            continue;
        }
        if (a.what == MenuAction::Upgrade || a.what == MenuAction::Reroll || a.what == MenuAction::Revalue ||
            a.what == MenuAction::Salvage) {
            RunForge(a, sets);  // equipment v2: the smith's work needs no place in the world
            continue;
        }
        if (!f.dead && !f.jin && a.what == MenuAction::Drop) {
            // Nowhere to put it in the world: the drop removes it (the Inventory page's rule).
            Item gone;
            bool wasWorn = false;
            if (!TakeAway(g_inv, a.id, &gone, &wasWorn)) {
                g_menuResult = "That piece is no longer there.";
                continue;
            }
            g_dirty = true;
            if (wasWorn) {
                UpdateCapacities();
                if (gone.kind == Kind::Armour) RefreshWear();
                PouchOff(gone, sets);
            }
            g_menuResult = MenuName(gone) + " is gone (no place in the world to drop it).";
            Log("gear: DROPPED %s from the VR menu with no world to put it in (Jin not known): removed from the "
                "inventory (%s)",
                Describe(gone).c_str(), wasWorn ? "it was worn" : "the satchel");
            continue;
        }
        if (f.dead || !f.jin) {
            g_menuResult = std::string("Not now (") + (f.dead ? "you are dead" : "you are not in the world") + ").";
            Log("gear: the VR menu's %s of #%u REFUSED: %s", what, a.id, f.dead ? "Jin is dead" : "Jin not known");
            Pulse(1, 1.0f);
            continue;
        }
        if (a.what == MenuAction::Wear) {
            const int i = SatchelIndex(g_inv, a.id);
            if (i < 0) {
                g_menuResult = "That piece is no longer in the satchel.";
                Log("gear: the VR menu's wear of #%u: not in the satchel (nothing done)", a.id);
                continue;
            }
            const Item item = g_inv.satchel[static_cast<size_t>(i)];
            const int craft = CraftOf(item.kind);
            const int most = craft == kCraftKunai ? g_gameMost[0].load() : craft == kCraftSmoke ? g_gameMost[1].load() : -1;
            const char* why = Refusal(item, most);
            if (!why) why = TakenRefusal(item, g_present, g_presentCount);  // equip-loot
            if (why) {
                g_menuResult = "Not worn: " + std::string(why) + ".";
                Log("gear: equip REFUSED from the VR menu: %s: %s (it stays in the satchel)", Describe(item).c_str(), why);
                Pulse(1, 1.0f);
                continue;
            }
            Item worn, old;
            if (!WearFromSatchel(g_inv, a.id, &worn, &old)) {
                g_menuResult = "Not a piece you can wear.";
                Log("gear: equip REFUSED from the VR menu: %s: not a piece that is worn", Describe(item).c_str());
                Pulse(1, 1.0f);
                continue;
            }
            Item own;
            if (worn.kind == Kind::Armour && !old.Valid() && OwnInSlot(f.jin, GameSlotOf(worn.gearKind), &own)) {
                own.id = g_inv.NewId();
                if (Stash(g_inv, own)) {
                    Log("gear: your own %s goes into the satchel (given back by the VR menu's swap)", own.augment.c_str());
                } else {
                    DropInFront(own, f, drops++, "given back by the VR menu's swap (the satchel was full)");
                }
            }
            g_dirty = true;
            UpdateCapacities();
            if (worn.kind == Kind::Armour) RefreshWear();
            if (old.Valid()) PouchOff(old, sets);
            if (craft >= 0) {
                const int cap = Capacity(g_inv, craft, most);
                if (cap >= 0) sets->push_back({craft, cap, Describe(worn)});
            }
            Log("gear: EQUIPPED %s from the VR menu (slot %s)%s%s", Describe(worn).c_str(), SlotName(SlotOfItem(worn)),
                old.Valid() ? "; the old one goes into the satchel: " : "", old.Valid() ? Describe(old).c_str() : "");
            g_menuResult = "Wearing " + MenuName(worn) + (old.Valid() ? "; the old one is in the inventory." : ".");
            itembanner::Show(MenuName(worn));
            Pulse(1, 0.5f);
            continue;
        }
        if (a.what == MenuAction::Stash) {
            Item moved;
            if (WornSlot(g_inv, a.id) == Slot::Count) {
                g_menuResult = "That piece is no longer worn.";
                Log("gear: the VR menu's stash of #%u: not worn (nothing done)", a.id);
                continue;
            }
            if (!StashWorn(g_inv, a.id, &moved)) {
                g_menuResult = "The inventory is full.";
                Log("gear: the VR menu's stash of #%u REFUSED: the satchel is full (%d)", a.id, kSatchelSize);
                Pulse(1, 1.0f);
                continue;
            }
            g_dirty = true;
            UpdateCapacities();
            if (moved.kind == Kind::Armour) RefreshWear();
            PouchOff(moved, sets);
            Log("gear: STASHED %s from the VR menu (%d of %d; the slot is the game's own again%s)", Describe(moved).c_str(),
                static_cast<int>(g_inv.satchel.size()), kSatchelSize,
                moved.kind == Kind::Armour ? ": the game's look comes back at its next refresh" : "");
            g_menuResult = MenuName(moved) + " is in the inventory.";
            Pulse(1, 0.35f);
            continue;
        }
        Item dropped;
        bool wasWorn = false;
        if (!TakeAway(g_inv, a.id, &dropped, &wasWorn)) {
            g_menuResult = "That piece is no longer there.";
            Log("gear: the VR menu's drop of #%u: not in the inventory (nothing done)", a.id);
            continue;
        }
        g_dirty = true;
        if (wasWorn) {
            UpdateCapacities();
            if (dropped.kind == Kind::Armour) RefreshWear();
            PouchOff(dropped, sets);
        }
        DropInFront(dropped, f, drops++,
                    wasWorn ? "from the VR menu (it was worn)" : "from the VR menu (the satchel)");
        g_menuResult = MenuName(dropped) + " fell in front of you.";
        Pulse(1, 0.35f);
    }
}

// equip-loot (docs/EQUIPMENT-LOOT.md 3): the first weapon of a type taken in hand or slung goes
// into the inventory as a kept item (Common; better ones drop). g_mutex held.
void KeepFirstTakes(const int32_t* present, int count) {
    static int32_t said[16] = {};  // types already told "full" (said once)
    for (int i = 0; i < count; ++i) {
        const int32_t type = present[i];
        if (type <= 0 || !foreignweapon::Takeable(type) || HasTaken(g_inv, type)) continue;
        const Item kept = loot::KeptFromTake(type, g_inv.NewId());
        if (Stash(g_inv, kept)) {
            g_dirty = true;
            Log("gear: KEPT the first %s you took: %s into the inventory (%d of %d)", loot::TakenName(type).c_str(),
                Describe(kept).c_str(), static_cast<int>(g_inv.satchel.size()), kSatchelSize);
            itembanner::Show(DisplayName(kept), "New: ");
            continue;
        }
        bool told = false;
        for (const int32_t t : said) told = told || t == type;
        if (!told) {
            for (int32_t& t : said) {
                if (t == 0) {
                    t = type;
                    break;
                }
            }
            Log("gear: the first %s you took is NOT kept: the inventory is full (%d)", loot::TakenName(type).c_str(),
                kSatchelSize);
        }
    }
}

// equip-loot: the worn pieces' Defence and Resolve to Jin's buffs, when they change (outside
// g_mutex: Jin's buffs have their own lock). The floor and the taken weapons read theirs live.
// g_statsPushed false: pushed again at the next image (gear.txt turned off takes them away).
std::atomic<bool> g_statsPushed{false};
void PushStats() {
    Totals t;
    {
        std::lock_guard lock(g_mutex);
        if (!g_loaded) return;
        t = TotalsOf(g_inv);
    }
    static Totals last;
    const bool pushed = g_statsPushed.exchange(true);
    if (pushed && t == last) return;
    // Equipment v2: Healing and the perfect parry and dodge windows as hero stats (the war table's
    // way, Jin's buffs' stat getter), Quiet as the noticing's multiplier (Sneak.h GearQuiet).
    StatPush rules[3];
    const int ruleCount = GearStatRules(t, rules);
    StatPush lastRules[3];
    const bool wasOn = pushed && (last.defence > 0.0f || last.resolve > 0.0f || GearStatRules(last, lastRules) > 0);
    last = t;
    jinbuffs::Settings s;
    s.on = t.defence > 0.0f || t.resolve > 0.0f || ruleCount > 0;
    s.damageTaken = DamageTakenScale(t);
    s.resolveGain = ResolveScale(t);
    for (int i = 0; i < ruleCount && s.statCount < jinbuffs::kMostStats; ++i) {
        s.stats[s.statCount++] = {rules[i].id, rules[i].op, rules[i].value};
    }
    if (s.on || wasOn) jinbuffs::SetExtra(s, "your gear");
    sneak::GearQuiet().store(QuietScale(t), std::memory_order_relaxed);
    Log("gear: your gear's stats: hit +%.1f%% (+%.1f%% on the Oni) over the katana's, damage taken x%.2f, Resolve "
        "gains x%.2f, a taken weapon's hit +%.1f%% and weight -%.1f%%",
        t.melee * 100.0f, t.oni * 100.0f, s.damageTaken, s.resolveGain, t.takenHit * 100.0f, t.takenLight * 100.0f);
    Log("gear: your gear's v2 stats: quiet %.0f%% (noticing x%.2f), healing +%.0f%%, parry window +%.0f%%, dodge "
        "window +%.0f%%; rolled and shown only until their parts read them: muffled %.0f%%, opening +%.1f s, swift "
        "+%.0f s, command +%d, rally %.0f%%; plunder %.0f%% (the villages' stock and the caches, economy.txt)",
        t.quiet * 100.0f, QuietScale(t), t.healing * 100.0f, t.parry * 100.0f, t.dodge * 100.0f, t.muffled * 100.0f,
        t.opening, t.swift, CommandOf(t), t.rally * 100.0f, t.plunder * 100.0f);
}

void LetGo(int side, const Frame& f, const float hand[3], const float handWorld[3], std::vector<CountSet>* sets) {
    const Item item = g_held[side].item;
    g_held[side] = Held{};
    ReleaseItem(side, item, 0, f, hand, handWorld, sets);
}

// The pickups riding on game blades, each image (g_mutex held): a waiting one decides, one whose
// blade a hand took is carried, a carried one whose blade was let go is released, one whose blade
// is gone shows the marker where it was.
void FollowBlades(const Frame& f, uint64_t now, std::vector<CountSet>* sets) {
    uintptr_t inHand[2] = {};  // the game's blade each hand has
    for (int side = 0; side < 2; ++side) {
        foreignweapon::Now taken;
        if (foreignweapon::NowTaken(side, &taken) && taken.phase != foreignweapon::Phase::Letting) {
            inHand[side] = taken.weapon;
        }
    }
    for (int side = 0; side < 2; ++side) {
        Carried& c = g_carried[side];
        if (!c.on) continue;
        if (c.blade && inHand[side] == c.blade) {
            if (f.valid[side]) {
                std::memcpy(c.hand, f.grips[side], sizeof(c.hand));
                c.handKnown = true;
            }
            Spot spot = Spot::Count;
            if (c.handKnown && Decide(c.item.kind, c.hand, f.places, &spot) != Release::Drop) {
                xr::TouchBuzz(side, 0.2f);  // at a place that takes it
            }
            continue;
        }
        const Carried was = c;
        c = Carried{};
        float handWorld[3];
        if (was.handKnown) {
            ToWorld(f.world, was.hand, handWorld);
        } else {
            std::memcpy(handWorld, f.world + 12, sizeof(handWorld));
        }
        const float none[3] = {1e6f, 1e6f, 1e6f};  // not known: never at a body slot
        Log("gear: the %s hand let go of %s (the game's blade %llX)", side ? "right" : "left",
            Describe(was.item).c_str(), static_cast<unsigned long long>(was.blade));
        ReleaseItem(side, was.item, was.blade, f, was.handKnown ? was.hand : none, handWorld, sets);
    }
    for (size_t i = 0; i < g_ground.size();) {
        Ground& g = g_ground[i];
        if (g.waiting) {
            ChooseFor(g, now);
            ++i;
            continue;
        }
        if (!g.blade) {
            ++i;
            continue;
        }
        const BladeSeen* b = FindBlade(g.blade);
        const Ride ride = RideOf(b);
        if (ride == Ride::Gone) {
            Log("gear: the game's blade %llX under %s is gone: the mod's marker where it lay",
                static_cast<unsigned long long>(g.blade), Describe(g.item).c_str());
            g.blade = 0;
            ++i;
            continue;
        }
        if (!b->loose && StillHeldTooLong(now - g.boundAt)) {
            Log("gear: the game's blade %llX under %s stayed in its dead owner's hand %.0f s: the mod's marker "
                "where it dropped",
                static_cast<unsigned long long>(g.blade), Describe(g.item).c_str(), kStillHeldMs / 1000.0f);
            g.blade = 0;
            std::memcpy(g.at, g.dropAt, sizeof(g.at));
            ++i;
            continue;
        }
        if (b->loose) g.boundAt = now;
        std::memcpy(g.at, b->at, sizeof(g.at));
        const int side = inHand[0] == g.blade ? 0 : inHand[1] == g.blade ? 1 : -1;
        if (ride == Ride::InHand && side >= 0 && side <= 1 && !g_carried[side].on) {
            Carried& c = g_carried[side];
            c.on = true;
            c.item = g.item;
            c.blade = g.blade;
            c.handKnown = f.valid[side];
            if (c.handKnown) std::memcpy(c.hand, f.grips[side], sizeof(c.hand));
            Pulse(side, 0.4f);
            Log("gear: PICKED UP %s with the %s hand: the game's blade %llX (let go at the katana's hilt or "
                "the left hip to equip its perk, at the satchel to stash it)",
                Describe(g.item).c_str(), side ? "right" : "left", static_cast<unsigned long long>(g.blade));
            g_ground.erase(g_ground.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        ++i;
    }
}

// equip-loot (docs/EQUIPMENT-LOOT.md 6): the inventory kept per save, beside equipment.txt's
// record (EquipmentGame Attach). Both run in the save hooks with equipment's lock held.
std::string SaveForRecord() {
    if (!g_on.load(std::memory_order_relaxed)) return {};
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return {};
    return ToJson(g_inv);
}

void LoadForRecord(const std::string* text, bool apply, const std::string& key) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    if (!text) {
        Log("gear: the save read (key %s) has no gear file (a save from before this build): your inventory carries "
            "over",
            key.c_str());
        return;
    }
    Inventory inv;
    std::string error;
    int skipped = 0;
    if (!FromJson(*text, &inv, &error, &skipped)) {
        Log("gear: the save read (key %s) has a BROKEN gear file (%s): NOT used; your inventory carries over",
            key.c_str(), error.c_str());
        return;
    }
    int worn = 0;
    for (const Item& i : inv.equipped) worn += i.Valid() ? 1 : 0;
    if (!apply) {
        Log("gear: probe: the save read (key %s) has a gear file (%d worn, %d in the inventory): NOT applied "
            "(equipment.txt probe)",
            key.c_str(), worn, static_cast<int>(inv.satchel.size()));
        return;
    }
    std::lock_guard lock(g_mutex);
    if (inv.nextId < g_inv.nextId) inv.nextId = g_inv.nextId;  // never an id a pickup has
    g_inv = std::move(inv);
    g_loaded = true;
    g_dirty = true;
    g_ledgerLoads.fetch_add(1, std::memory_order_relaxed);
    UpdateCapacities();
    RefreshWear();
    Log("gear: the save read (key %s): its gear file is your inventory now (%d worn, %d of %d in the inventory%s)",
        key.c_str(), worn, static_cast<int>(g_inv.satchel.size()), kSatchelSize,
        skipped ? "; some entries made no sense and were left out" : "");
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    equipment::Attachment a;  // equip-loot
    a.ext = L".gear.json";
    a.name = "the gear inventory";
    a.save = SaveForRecord;
    a.load = LoadForRecord;
    equipment::Attach(a);
    g_rng = Rng(static_cast<uint32_t>(GetTickCount64() ^ (base >> 12)));
    const bool display = CodeMatches(base + kDisplayGear, kDisplayGearCode, sizeof(kDisplayGearCode)) &&
                         CodeMatches(base + kDisplaySetter, kDisplaySetterCode, sizeof(kDisplaySetterCode)) &&
                         CodeMatches(base + 0x8DDA20, kDisplayCountCode, sizeof(kDisplayCountCode)) &&
                         CodeMatches(base + 0x8DDA41, kDisplayBucketsCode, sizeof(kDisplayBucketsCode));
    g_displayReady.store(display);
    Log("gear: armour's display-only look (SetDisplayedGearInSlot +0x590520): %s",
        display ? "ready" : "NOT ready (its code differs): worn armour is kept, its look pending");
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void SetCountAccess(const CountAccess& access) { g_counts = access; }

void ReadSwitch(const std::wstring& dir) {
    kilevel::ReadSwitch(dir);  // ki_levels.txt (KiLevelGame.h): the pieces' Ki as a level; off without it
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
        if (!c.on) {  // equip-loot: your gear's buffs go with it
            jinbuffs::SetExtra(jinbuffs::Settings{}, "your gear");
            sneak::GearQuiet().store(1.0f, std::memory_order_relaxed);  // equipment v2: and its Quiet
            g_statsPushed.store(false);
        }
        g_armourProbe.store(c.armourProbe, std::memory_order_relaxed);
        if (c.armourProbe) Log("gear: armour_probe on: Jin's worn gear and the game's armour catalogue, read only");
        for (const SkinCosmetic& sc : c.skins) {
            Log("gear: the Legends skin %s's cosmetic is %016llX (gear.txt)", sc.skin.c_str(),
                static_cast<unsigned long long>(sc.cosmetic));
        }
        {
            std::lock_guard lock(g_mutex);
            g_config = c;
            for (Wear& w : g_wear) w.said = false;
            RefreshWear();
        }
        lastText = text;
        lastPresent = present;
    }
    // Equipment v2 (perks.txt, docs/MACRO-LOOP.md 4): on with no file; the word "off" turns it off.
    {
        bool perksThere = false;
        const std::string perksText = ReadText(dir + L"perks.txt", &perksThere);
        static std::string lastPerks = "?";
        static bool lastPerksThere = false;
        if (perksText != lastPerks || perksThere != lastPerksThere) {
            const bool on = PerksSwitchOn(perksText);
            g_perks.store(on, std::memory_order_relaxed);
            Log("gear: perks.txt %s: %s", perksThere ? "read" : "not there",
                on ? "ON (drops roll 1 to 3 perks by rarity; upgrade, reroll and salvage on the item pages)"
                   : "off (one perk a drop; no smith's work; the perks on your pieces stay)");
            lastPerks = perksText;
            lastPerksThere = perksThere;
        }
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
        for (int s = static_cast<int>(Slot::Head); s <= static_cast<int>(Slot::Chest); ++s) {
            if (inv.equipped[s].Valid()) {
                Log("gear: worn %s: %s", SlotName(static_cast<Slot>(s)), Describe(inv.equipped[s]).c_str());
            }
        }
        std::lock_guard lock(g_mutex);
        g_inv = std::move(inv);
        g_loaded = true;
        UpdateCapacities();
        RefreshWear();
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
    const uint64_t now = GetTickCount64();
    static bool was[2] = {};
    if (g_armourProbe.load(std::memory_order_relaxed)) ArmourProbe(f.jin, now);
    if (!g_on.load(std::memory_order_relaxed)) {
        was[0] = was[1] = false;
        return 0;
    }
    {
        std::lock_guard lock(g_mutex);
        if (!g_loaded) return 0;
    }
    if (g_probe.load(std::memory_order_relaxed)) Probe(f.jin, now);
    if (!f.dead) ApplyWear(f.jin, now);  // the worn armour's look, display only
    // Jin's most of each pouch's gadget (0: not his yet).
    if (f.jin) {
        int32_t kunai = -1, smoke = -1;
        g_gameMost[0].store(ReadValue(f.jin + kHeroMost + 4 * kCraftKunai, &kunai) && kunai >= 0 && kunai < 1000 ? kunai : -1);
        g_gameMost[1].store(ReadValue(f.jin + kHeroMost + 4 * kCraftSmoke, &smoke) && smoke >= 0 && smoke < 1000 ? smoke : -1);
    }
    std::vector<BladeSeen> blades = ReadBlades();
    int32_t present[kMostPresent] = {};
    const int presentCount = f.dead ? 0 : PresentTypes(present);  // equip-loot
    std::string onBack = OnBackNow();
    {
        std::lock_guard lock(g_mutex);
        g_blades = std::move(blades);
        std::memcpy(g_present, present, sizeof(g_present));
        g_presentCount = presentCount;
        g_onBack = std::move(onBack);
        KeepFirstTakes(present, presentCount);
    }
    PushStats();
    const float* jin = f.world + 12;
    if (!f.dead && Finite3(jin)) PollDeaths(jin, now);
    std::vector<CountSet> sets;
    int count = 0;
    {
        std::lock_guard lock(g_mutex);
        UpdateCapacities();
        FollowBlades(f, now, &sets);
        RunMenuAsks(f, &sets);
        StepFalls(now);  // the VR menu's drops: their rays and their fall
        // Old pickups go.
        for (size_t i = 0; i < g_ground.size();) {
            if (now - g_ground[i].born > kGroundMs) {
                Log("gear: %s lay %llu min: gone", Describe(g_ground[i].item).c_str(),
                    static_cast<unsigned long long>(kGroundMs / 60000));
                g_ground.erase(g_ground.begin() + static_cast<std::ptrdiff_t>(i));
            } else {
                ++i;
            }
        }
        for (int side = 0; side < 2; ++side) {
            const bool grip = f.gripHeld[side] && f.valid[side] && !f.dead;
            const bool pressed = grip && !was[side];
            const bool released = !grip && was[side];
            was[side] = grip;
            float handWorld[3] = {};
            if (f.valid[side]) ToWorld(f.world, f.grips[side], handWorld);
            Held& h = g_held[side];
            if (h.on && !f.valid[side]) std::memcpy(handWorld, h.at, sizeof(handWorld));
            if (h.on && released) {
                float hand[3];
                ToModel(f.world, handWorld, hand);
                LetGo(side, f, hand, handWorld, &sets);
                continue;
            }
            if (h.on) {
                if (h.flying) {
                    const float t = std::min(1.0f, static_cast<float>(now - h.start) / kFlyMs);
                    for (int k = 0; k < 3; ++k) h.at[k] = h.from[k] + (handWorld[k] - h.from[k]) * t;
                    if (t >= 1.0f) {
                        h.flying = false;
                        Log("gear: %s in the %s hand (pulled)", Describe(h.item).c_str(), side ? "right" : "left");
                    }
                } else {
                    std::memcpy(h.at, handWorld, sizeof(h.at));
                }
                Spot spot = Spot::Count;
                if (Decide(h.item, f.grips[side], f.places, &spot) != Release::Drop) {
                    xr::TouchBuzz(side, 0.2f);  // at a place that takes it
                }
                continue;
            }
            if (!pressed || f.busy[side]) continue;
            // A press: the nearest pickup within reach, else the satchel.
            int best = -1;
            float bestCm = kTakeReach;
            for (size_t i = 0; i < g_ground.size(); ++i) {
                if (!g_ground[i].Drawn()) continue;  // a game blade's: taken as an enemy weapon
                float x[3], y[3], z[3], o[3];
                GroundFrame(g_ground[i], x, y, z, o);
                const float d = Distance(handWorld, o);
                if (d <= bestCm) {
                    bestCm = d;
                    best = static_cast<int>(i);
                }
            }
            if (best >= 0) {
                h.on = true;
                h.item = g_ground[static_cast<size_t>(best)].item;
                std::memcpy(h.at, handWorld, sizeof(h.at));
                g_ground.erase(g_ground.begin() + best);
                Pulse(side, 0.4f);
                Log("gear: PICKED UP %s with the %s hand (%.0f cm)", Describe(h.item).c_str(), side ? "right" : "left",
                    bestCm);
            } else if (InSatchel(f.grips[side], f.places)) {
                Item item;
                if (TakeOut(g_inv, &item)) {
                    g_dirty = true;
                    h.on = true;
                    h.item = item;
                    std::memcpy(h.at, handWorld, sizeof(h.at));
                    Pulse(side, 0.4f);
                    Log("gear: TAKEN out of the satchel: %s (%d left)", Describe(item).c_str(),
                        static_cast<int>(g_inv.satchel.size()));
                } else {
                    Pulse(side, 0.8f);
                    Log("gear: the satchel is empty");
                }
            }
        }
        // The meshes: the hands' first, then the nearest pickups.
        for (int side = 0; side < 2 && count < most; ++side) {
            const Held& h = g_held[side];
            if (!h.on) continue;
            gadgetmesh::Placed& p = out[count++];
            p.shape = ShapeOf(h.item.kind);
            const float s = SizeOf(h.item.kind);
            for (int k = 0; k < 3; ++k) {
                p.origin[k] = h.at[k];
                p.x[k] = f.world[k] * s;      // his forward
                p.y[k] = f.world[4 + k] * s;  // his left
                p.z[k] = f.world[8 + k] * s;  // up
            }
            RarityTint(h.item.rarity, p.tint);
        }
        std::vector<std::pair<float, size_t>> order;
        for (size_t i = 0; i < g_ground.size(); ++i) {
            if (g_ground[i].Drawn()) order.push_back({Distance(jin, g_ground[i].at), i});
        }
        std::sort(order.begin(), order.end());
        for (const auto& [d, i] : order) {
            if (count >= most) break;
            float x[3], y[3], z[3], o[3];
            GroundFrame(g_ground[i], x, y, z, o);
            gadgetmesh::Placed& p = out[count++];
            p.shape = ShapeOf(g_ground[i].item.kind);
            const float s = SizeOf(g_ground[i].item.kind);
            for (int k = 0; k < 3; ++k) {
                p.origin[k] = o[k];
                p.x[k] = x[k] * s;
                p.y[k] = y[k] * s;
                p.z[k] = z[k] * s;
            }
            RarityTint(g_ground[i].item.rarity, p.tint);
        }
    }
    // A pouch equipped: Jin's count to its capacity, through the game's own adjust (outside the
    // lock: the count setter's hook asks ClampCount).
    for (const CountSet& s : sets) {
        const int before = g_counts.get ? g_counts.get(s.kind) : -1;
        const bool ok = g_counts.set && f.jin && g_counts.set(f.jin, s.kind, s.value);
        const int after = g_counts.get ? g_counts.get(s.kind) : -1;
        Log("gear: %s: Jin's %s %d -> %d (the pouch holds %d)%s", s.what.c_str(),
            s.kind == kCraftKunai ? "kunai" : "smoke bombs", before, after, s.value, ok ? "" : ": NOT set");
    }
    return count;
}

const char* MenuActionName(MenuAction a) {
    switch (a) {
        case MenuAction::Wear: return "wear";
        case MenuAction::Stash: return "stash";
        case MenuAction::Drop: return "drop";
        case MenuAction::Seen: return "open";
        case MenuAction::Upgrade: return "upgrade";
        case MenuAction::Reroll: return "reroll";
        case MenuAction::Revalue: return "reroll the value of";
        case MenuAction::Salvage: return "salvage";
    }
    return "?";
}

void TakenScale(int32_t type, float* hit, float* mass) {
    *hit = 1.0f;
    *mass = 1.0f;
    if (!g_on.load(std::memory_order_relaxed)) return;
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return;
    TakenScales(g_inv, type, hit, mass);
}

bool MenuInventory(Inventory* out) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return false;
    *out = g_inv;
    return true;
}

bool RequestFromMenu(MenuAction what, uint32_t id, int perk) {
    if (!g_on.load(std::memory_order_relaxed) || !id) return false;
    std::lock_guard lock(g_mutex);
    if (!g_loaded || g_menuAsks.size() >= kMostMenuAsks) return false;
    g_menuAsks.push_back({what, id, perk});
    Log("gear: the VR menu asks to %s #%u%s (run on the game's thread)", MenuActionName(what), id,
        what == MenuAction::Reroll || what == MenuAction::Revalue ? (" perk " + std::to_string(perk + 1)).c_str() : "");
    return true;
}

bool PerksOn() { return g_perks.load(std::memory_order_relaxed); }

void SetForgeBank(const ForgeBank& bank) {
    std::lock_guard lock(g_mutex);
    g_bank = bank.read ? bank : ForgeBank{};
    Log("forge: the smith's work pays through %s", g_bank.read && g_bank.name ? g_bank.name : "the ledger (the gear save)");
}

bool MenuPurse(forge::Purse* out, std::string* bank) {
    if (!g_on.load(std::memory_order_relaxed)) return false;
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return false;
    if (bank) *bank = g_bank.read && g_bank.name ? g_bank.name : "the ledger";
    if (g_bank.read) {
        *out = PurseNow();
        return true;
    }
    for (int m = 0; m < kMaterials; ++m) out->have[m] = g_inv.stock[m];
    return true;
}

Given GiveMaterials(const forge::Cost& items) {
    Given out;
    if (!g_on.load(std::memory_order_relaxed)) return out;
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return out;
    out.bank = BankName();
    out.inGameSave = g_bank.read && g_bank.inGameSave;
    out.before = PurseNow();
    // All of it or nothing: a village whose payment failed keeps its stock, so a part of it left in the
    // purse would be had again at every try.
    const forge::Moved moved = forge::GiveThrough(items, ReadPurse, Give, Pay);
    out.ok = moved.why == nullptr;
    out.after = PurseNow();
    if (!moved.back) {
        Log("gear: %s could not be given (%s), and what had moved could NOT be put back", forge::CostText(items).c_str(), BankName());
    }
    if (out.ok) g_dirty = true;
    return out;
}

Given TradeMaterials(const forge::Cost& pay, const forge::Cost& get, std::string* why) {
    Given out;
    const auto refuse = [&](const char* text) {
        if (why) *why = text;
        return out;
    };
    if (!g_on.load(std::memory_order_relaxed)) return refuse("the mod's gear is off");
    std::lock_guard lock(g_mutex);
    if (!g_loaded) return refuse("your gear is not read yet");
    out.bank = BankName();
    out.inGameSave = g_bank.read && g_bank.inGameSave;
    out.before = PurseNow();
    const forge::Moved moved = forge::TradeThrough(pay, get, ReadPurse, Give, Pay);
    out.after = PurseNow();
    if (moved.why) {
        Log("gear: a trade of %s for %s refused by %s: %s; %s", forge::CostText(pay).c_str(), forge::CostText(get).c_str(),
            BankName(), moved.why, moved.back ? "nothing changed hands" : "what had moved could NOT be put back");
        return refuse(moved.back ? moved.why : "it went wrong: check what you carry");
    }
    out.ok = true;
    g_dirty = true;
    return out;
}

float WornPlunder() {
    if (!g_on.load(std::memory_order_relaxed)) return 0.0f;
    std::lock_guard lock(g_mutex);
    return g_loaded ? TotalsOf(g_inv).plunder : 0.0f;
}

uint32_t LedgerLoads() { return g_ledgerLoads.load(std::memory_order_relaxed); }

void SetGearCapSource(int (*cap)()) {
    g_capSource.store(cap, std::memory_order_relaxed);
    Log("forge: the chapter's gear cap %s", cap ? "comes from its part now" : "is 120 again (no source)");
}

int GearCap() {
    int (*source)() = g_capSource.load(std::memory_order_relaxed);
    const int cap = source ? source() : kMostLevel;
    return cap < kLeastLevel ? kLeastLevel : cap > kMostLevel ? kMostLevel : cap;
}

void MenuOnYou(std::vector<int32_t>* present, std::string* onBack) {
    std::lock_guard lock(g_mutex);
    present->assign(g_present, g_present + g_presentCount);
    *onBack = g_onBack;
}

std::string LastMenuResult() {
    std::lock_guard lock(g_mutex);
    return g_menuResult;
}

int LooseNear(const float jin[3], Loose* out, int most) {
    if (!g_on.load(std::memory_order_relaxed) || most <= 0) return 0;
    std::lock_guard lock(g_mutex);
    std::vector<std::pair<float, size_t>> order;
    for (size_t i = 0; i < g_ground.size(); ++i) {
        // A game blade's is the enemy weapons' entry (the pull takes the blade, the item rides on it).
        if (g_ground[i].Drawn()) order.push_back({Distance(jin, g_ground[i].at), i});
    }
    std::sort(order.begin(), order.end());
    int n = 0;
    for (const auto& [d, i] : order) {
        if (n >= most || d > 3000.0f) break;
        const Ground& g = g_ground[i];
        Loose& l = out[n++];
        l = Loose{};
        l.id = g.item.id;
        float x[3], y[3], z[3], o[3];
        GroundFrame(g, x, y, z, o);
        const float half = 0.5f * LengthOf(g.item.kind);
        for (int k = 0; k < 3; ++k) {
            l.from[k] = o[k] - z[k] * half;
            l.to[k] = o[k] + z[k] * half;
            l.place[k] = x[k];
            l.place[4 + k] = y[k];
            l.place[8 + k] = z[k];
            l.place[12 + k] = o[k];
        }
        l.place[15] = 1.0f;
        l.low = -half;
        l.high = half;
        l.name = PullName(g.item.kind);
        l.lit = LitName(g.item.kind);
        l.hue = RarityHue(g.item.rarity);
    }
    return n;
}

float HueOfBlade(uintptr_t weapon) {
    if (!weapon || !g_on.load(std::memory_order_relaxed)) return 0.0f;
    std::lock_guard lock(g_mutex);
    for (const Ground& g : g_ground) {
        if (g.blade == weapon) return RarityHue(g.item.rarity);
    }
    return 0.0f;
}

void TakeByPull(int side, uint32_t id) {
    if (side < 0 || side > 1) return;
    std::lock_guard lock(g_mutex);
    Held& h = g_held[side];
    if (h.on) return;
    for (size_t i = 0; i < g_ground.size(); ++i) {
        if (g_ground[i].item.id != id || !g_ground[i].Drawn()) continue;
        float x[3], y[3], z[3], o[3];
        GroundFrame(g_ground[i], x, y, z, o);
        h.on = true;
        h.item = g_ground[i].item;
        h.flying = true;
        h.start = GetTickCount64();
        std::memcpy(h.from, o, sizeof(h.from));
        std::memcpy(h.at, o, sizeof(h.at));
        g_ground.erase(g_ground.begin() + static_cast<std::ptrdiff_t>(i));
        Pulse(side, 0.4f);
        Log("gear: FORCE PULL: %s flies to the %s hand", Describe(h.item).c_str(), side ? "right" : "left");
        return;
    }
}

float FloorScale(hitskill::Kind kind) {
    if (!g_on.load(std::memory_order_relaxed)) return 1.0f;
    Item katana;
    float unit = 0.0f;
    float charms = 1.0f;
    {
        std::lock_guard lock(g_mutex);
        katana = g_inv.In(Slot::Katana);
        charms = CharmFloorScale(TotalsOf(g_inv), kind);  // equip-loot: the charms on top
        if (!katana.Valid() && charms == 1.0f) return 1.0f;
        unit = g_rng.Unit();
    }
    bool doubled = false;
    const float scale = FloorScale(katana, kind, unit, &doubled) * charms;
    if (scale != 1.0f) {
        Log("gear: the katana's %s and the charms (x%.2f): the hits-to-kill floor x%.2f on a %s%s",
            katana.Valid() ? PerksLog(katana).c_str() : "none", charms, scale, hitskill::Name(kind),
            doubled ? " (double damage)" : "");
    }
    return scale;
}

bool ShowMenuSamurai(uintptr_t actor) {
    static uintptr_t saidFor = 0;
    static int saidWhy = -1;
    Item ash;
    ash.id = 1;
    ash.kind = Kind::Armour;
    ash.gearKind = kChestSamurai;
    ash.augment = "ChestSamurai";
    ash.name = "Legends Samurai, Ash";
    ash.theme = Theme::Crossover;
    ash.skin = kAshSkin;
    Config config;
    {
        std::lock_guard lock(g_mutex);
        config = g_config;
    }
    WornLook look;
    const LookState state = ResolveItem(ash, config, &look);
    const bool ready = g_displayReady.load(std::memory_order_relaxed);
    const int why = !actor ? 0 : !ready ? 1 : state != LookState::Ready ? 2 : 3;
    if (why != 3) {
        if (actor != saidFor || why != saidWhy) {
            saidFor = actor;
            saidWhy = why;
            Log("gear: menu Samurai look (the Ash, WarriorDamage01 / hero_samurai_armor_legends_ash) on %llX: STUB, "
                "not shown: %s",
                static_cast<unsigned long long>(actor),
                why == 0   ? "no body given"
                : why == 1 ? "the display setter +0x590520 is not ready (its code differs)"
                           : LookStateName(state));
        }
        return false;
    }
    int32_t kind = -2, tier = -1;
    uint64_t cosmetic = 0;
    if (DisplayRecord(actor, look.slot, &kind, &cosmetic, &tier) && SameLook(look, kind, cosmetic, tier)) {
        return true;  // already shown
    }
    const bool ok = CallDisplay(actor, look.slot, look.kind, look.cosmetic, look.tier);
    if (actor != saidFor || saidWhy != 3 || !ok) {
        saidFor = actor;
        saidWhy = ok ? 3 : -1;
        Log("gear: menu Samurai look on %llX: %s (display only: ChestSamurai, cosmetic %016llX, tier %d)",
            static_cast<unsigned long long>(actor), ok ? "SHOWN" : "the call FAILED",
            static_cast<unsigned long long>(look.cosmetic), look.tier);
    }
    return ok;
}

void HideMenuSamurai(uintptr_t actor) {
    // Nothing to undo in the save (display only): the game's next refresh of that body (its
    // equip, a load, a model swap) draws its own look again; the menu simply stops asking.
    Log("gear: menu Samurai look on %llX: no longer shown (the game's next refresh puts its own back)",
        static_cast<unsigned long long>(actor));
}

int ClampCount(int kind, int was, int wanted) {
    if (!g_on.load(std::memory_order_relaxed)) return wanted;
    const int i = kind == kCraftKunai ? 0 : kind == kCraftSmoke ? 1 : -1;
    if (i < 0) return wanted;
    const int kept = ClampCount(was, wanted, g_gameMost[i].load(std::memory_order_relaxed),
                                g_capacity[i].load(std::memory_order_relaxed));
    if (kept != wanted) {
        static std::atomic<uint64_t> said{0};
        const uint64_t now = GetTickCount64();
        uint64_t last = said.load(std::memory_order_relaxed);
        if (now - last >= 1000 && said.compare_exchange_strong(last, now)) {
            Log("gear: the game sets Jin's %s %d -> %d: the pouch makes it %d (it holds %d)",
                i == 0 ? "kunai" : "smoke bombs", was, wanted, kept, g_capacity[i].load(std::memory_order_relaxed));
        }
    }
    return kept;
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "gear"; }
    std::wstring_view Switch() const override { return L"gear.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        gear::ReadSwitch(v.Dir());
    }
    bool Install(const feature::InstallCtx& c) override {
        gear::Install(c.base);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::gear
