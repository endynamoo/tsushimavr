#include "game/RealHit.h"
#include "core/PerfHook.h"  // perf/game-thread
#include "game/TrainingYardGame.h"
#include "game/PracticeYardGame.h"
#include "game/ThreatCues.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <utility>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "debug/AllFoes.h"
#include "debug/DebugTools.h"
#include "feature/Feature.h"
#include "game/AirDash.h"
#include "game/AnimalKind.h"
#include "game/ArrowDeflect.h"
#include "game/Backstab.h"
#include "game/Sneak.h"
#include "game/SkillTreeGame.h"
#include "game/SneakNotice.h"
#include "game/StabAnim.h"
#include "game/BladeReach.h"
#include "game/BlockCooldown.h"
#include "game/BlockHit.h"
#include "game/Broken.h"
#include "game/CombatArbiter.h"
#include "game/ContactSparks.h"
#include "game/ForeignWeapon.h"
#include "game/ShieldGuard.h"
#include "game/ShieldSoundGame.h"
#include "game/BloodGame.h"
#include "game/DamagePowerGame.h"
#include "game/DeathProbeGame.h"
#include "game/DirectAsk.h"
#include "game/DirectBlock.h"
#include "game/LiveRagdoll.h"
#include "game/RagdollGame.h"
#include "game/HitReactBodyGame.h"
#include "game/BladeBodyGame.h"
#include "game/ShieldStopGame.h"
#include "game/HitReactGame.h"
#include "game/DismemberGame.h"
#include "platform/SliceProbe.h"
#include "game/DodgeCounter.h"
#include "game/DodgeWindowGame.h"
#include "game/ParryCounter.h"
#include "game/EliteBoss.h"
#include "game/TantoImpale.h"
#include "game/FakeAttack.h"
#include "game/GashGame.h"
#include "game/EnemyDefendGame.h"
#include "game/EnemyDodge.h"
#include "game/EnemyAIReactGame.h"
#include "game/EnemyGuard.h"
#include "game/EnemyReactionGame.h"
#include "game/GameMove.h"
#include "game/ChiHomuraGame.h"
#include "game/EffectCatalogue.h"
#include "game/GhostClones.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/GhostHost.h"
#include "game/InfiniteResolveGame.h"
#include "game/KiGame.h"
#include "game/GadgetKiGame.h"
#include "game/GenjutsuGame.h"
#include "game/KanashibariGame.h"
#include "game/RescueGame.h"
#include "game/LockBreak.h"
#include "game/JutsuGame.h"
#include "game/CutsceneSkipGame.h"
#include "game/GrassTouchGame.h"
#include "game/GroundRay.h"
#include "game/GuardStagger.h"
#include "game/HeavySwing.h"
#include "game/Hachiman.h"
#include "game/IaiFxGame.h"
#include "game/IaiGame.h"
#include "game/KageKubi.h"
#include "game/KageKubiGame.h"
#include "game/KatanaFinish.h"
#include "game/KnockDown.h"
#include "game/KnockDownGame.h"
#include "game/HitRefusals.h"
#include "game/HitsToKillGame.h"
#include "game/Suffering.h"
#include "game/SufferingGame.h"
#include "game/GearGame.h"
#include "game/LegendsEnemies.h"
#include "game/LegendsEnemiesGame.h"
#include "game/MoreEnemies.h"
#include "game/JinArms.h"
#include "game/JinDown.h"
#include "game/Mushin.h"
#include "game/MushinGame.h"
#include "game/RaikenGame.h"
#include "game/Sides.h"
#include "game/PropKind.h"
#include "game/RoomMove.h"
#include "game/SecondTarget.h"
#include "game/ChallengeGame.h"
#include "game/RayBatch.h"
#include "game/Launch.h"
#include "game/Lunge.h"
#include "game/LungeGame.h"
#include "game/SwingGate.h"
#include "game/WalkupGame.h"
#include "game/SumigakureGame.h"
#include "game/UramiGame.h"
#include "game/jutsu/HitodamaGame.h"
#include "xr/InputPath.h"
#include "xr/ViGEmGamepad.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"
#include "game/CameraProbe.h"
#include "game/PoseFresh.h"

namespace tsv::realhit {
namespace {

// A sample stamped at one of Jin's poses is this image's: 100 ms, longer while the game's ticks
// are slow (game/PoseFresh.h; the arms went unposed at 9 fps after a death, bout 356).
bool PoseFresh(uint64_t tick, uint64_t now) {
    return posefresh::Fresh(tick, now, camera::PoseFreshMs());
}

// The game's own steps for a sword's hit, in the order that +0x875510 uses them.
struct Code {
    uintptr_t offset;
    uint8_t bytes[12];
};
constexpr Code kSetup{0x84BA70, {0x33, 0xC0, 0x89, 0x51, 0x04, 0x48, 0x89, 0x41, 0x18, 0x0F, 0x57, 0xC0}};
constexpr Code kTarget{0x85A0D0, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x57, 0x48}};
constexpr Code kWeapon{0x859F10, {0x48, 0x89, 0x5C, 0x24, 0x10, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x48, 0x89}};
constexpr Code kPlace{0x859BA0, {0x8B, 0x41, 0x08, 0xFF, 0xC0, 0x83, 0xF8, 0x01, 0x77, 0x4A, 0x41, 0x0F}};
constexpr Code kAmount{0x859420, {0x83, 0x79, 0x08, 0x01, 0x77, 0x13, 0x8B, 0x01, 0x84, 0xC0, 0x78, 0x0D}};
// (request, amount): block damage, the hit's +0x98 (request +0xB8, flag bit 10). Its game
// callers set it beside the amount, as above, when the value is more than 0.
constexpr Code kBlockAmount{0x8593E0, {0x83, 0x79, 0x08, 0x01, 0x77, 0x16, 0x8B, 0x01, 0x0F, 0xBA, 0xE0, 0x0B}};
// (person, block points): the game's own setter of what is left of them (+0x1980). It tells
// the game they changed (event 0xB), and starts their refill when they are whole again.
constexpr Code kSetBlock{0x69E000, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x00, 0x00}};
constexpr Code kTags{0x8599B0, {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79}};
constexpr Code kFlag{0x859C30, {0x8B, 0x41, 0x08, 0xFF, 0xC0, 0x83, 0xF8, 0x01, 0x77, 0x03, 0x88, 0x51}};
constexpr Code kSubmit{0x85AA40, {0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79}};
constexpr Code kRelease{0x842890, {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08, 0x48, 0xC7, 0x01, 0x00}};
// Adds one tag (a hash) to a request: the game's melee hit adds its move's this way
// (`+0x871442`). hit_tag.txt, an experiment toward enemies who guard (RE-NOTES.md "Tag
// 0x0027FF8070A4ED1C").
constexpr Code kAddTag{0x8594A0, {0x48, 0x8B, 0xC4, 0x53, 0x57, 0x48, 0x83, 0xEC, 0x58, 0x83, 0x79, 0x08}};
constexpr Code kFreeTags{0x4BE270, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0xE8, 0x62, 0x62}};
constexpr Code kSideOfTarget{0x847D80, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83, 0xB9, 0xB8, 0x00, 0x00}};
constexpr Code kSideOfWeapon{0x847DF0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xD9, 0x48, 0x85, 0xC9}};
constexpr Code kAllowed{0x846E00, {0x48, 0x63, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0x48, 0x63, 0xC2, 0x48, 0x8D}};
constexpr Code kPart{0x58D4E0, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0x81, 0x80, 0x05, 0x00}};
constexpr Code kNewId{0x84DEC0, {0x8B, 0x05, 0x52, 0xCC, 0xFB, 0x00, 0xFF, 0xC0, 0x89, 0x05, 0x4A, 0xCC}};
// (weapon, open): an attack's hit window. The mod only reads the weapon there.
constexpr Code kWindow{0x87C470, {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x44, 0x0F, 0xB6, 0xC2, 0x48, 0x8B}};

using SetupFn = void* (*)(void* request, uint32_t id);
using TargetFn = void (*)(void* request, uintptr_t target, uintptr_t part);
using WeaponFn = void (*)(void* request, uintptr_t weapon, uintptr_t part, int64_t joint);
using PlaceFn = void (*)(void* request, const float* at, const float* speed, const float* out);
using AmountFn = void (*)(void* request, float amount);
struct TagList {
    uintptr_t tags;
    int32_t count;
    int32_t unused;
};
using TagsFn = void (*)(void* request, const TagList* tags);
using FlagFn = void (*)(void* request, bool flag);
using SubmitFn = void (*)(void* request, int mode);
using ReleaseFn = void (*)(uintptr_t references, void* slot);
using FreeTagsFn = void (*)(uintptr_t tags);
using AddTagFn = void (*)(void* request, uint64_t hash);
std::atomic<uint64_t> g_extraTag{0};  // hit_tag.txt: added to every hit, 0 none
std::atomic<bool> g_addTagReady{false};
// The tag of a blocked hit: with it the game drops a hit's damage and shows the guard's
// sparks (bout 29); on a guarding enemy it plays a staggering hit (bout 34). The owner: that
// stagger is for strong two-hand swings into his guard; other stopped swings are no hit.
constexpr uint64_t kBlockedTag = 0x0027FF8070A4ED1Cull;
constexpr float kStaggerSpeed = 2500.0f;  // cm/s at the meeting point, both hands
std::atomic<bool> g_guardReact{true};  // guard_react.txt with 0 turns it off
// hit_kind.txt: the move kind at request +0x10 (the game's own attacks carry 9 there, the
// mod's 0; bout 41, `contact:` dumps). -1 leaves it. An experiment toward enemies who block
// the player's hits the game's way (RE-NOTES.md "The route of every melee hit").
std::atomic<int> g_hitKind{-1};
using SideFn = int (*)(uintptr_t object);
using AllowedFn = bool (*)(int weapon, int target);
using PartFn = uintptr_t (*)(uintptr_t weapon, int64_t which);
using NewIdFn = uint32_t (*)();
using SetBlockFn = void (*)(uintptr_t person, float left);

constexpr uintptr_t kWeaponVtable = 0x1208CB0;
constexpr uintptr_t kHeroVtable = 0x1214EF0;  // Jin
constexpr uintptr_t kPersonVtable = 0x113FB70;  // enemies and other people on foot
constexpr uintptr_t kHealth = 0x1974;
constexpr float kFastest = 1287.0f;  // cm/s: the most in 34 of the game's own hits
// Jin's things: [Jin + kHolder] has a list of them at kItems, and how many at kItemCount.
constexpr uintptr_t kHolder = 0x9C8;
constexpr uintptr_t kItems = 0x40;
constexpr uintptr_t kItemCount = 0x48;
constexpr int32_t kMostItems = 64;
constexpr int32_t kKatana = 7;  // the type of thing
// In the same holder: what is drawn. Read live for Jin. If it is not the same for others,
// their weapons do not guard, and the log says where they are instead.
constexpr uintptr_t kDrawn = 0x2B8;
constexpr uintptr_t kFirstPlace = 0x1E8, kLastPlace = 0x400;
constexpr uintptr_t kMatrix = 0x150;  // in a thing: rows X, Y, Z and its place
constexpr uintptr_t kAttack = 0x778;  // in a weapon: 1 while its attack can hit
constexpr uintptr_t kBox = 0x290;     // in a thing's data: its box, as x y z 1, twice
constexpr uintptr_t kPartsOf = 0x300;  // in an object: its collision parts
constexpr size_t kRequestSize = 0x140;  // the game's is less than 0x120

SafetyHookMid g_hook;
uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_on{false};
std::atomic<bool> g_guards{false};
// enemy_guards.txt `cut` (EnemyGuard.h): the power a swing needs to cut through a guard.
std::atomic<float> g_guardCutPower{enemyguard::kCutDefault};
// enemy_guards.txt `ai` (EnemyGuard.h, the guard rework): only his raised guard stops the blade.
std::atomic<bool> g_guardAi{false};
std::atomic<bool> g_guardBreak{false};
std::atomic<bool> g_failed{false};  // a call into the game failed: nothing more until a restart
std::atomic<bool> g_animals{false};       // animal_hits.txt
std::atomic<bool> g_animalsReady{false};  // the game's archetype flags are as expected
std::atomic<bool> g_props{false};         // prop_hits.txt
std::atomic<uintptr_t> g_jin{0};
std::atomic<bool> g_dead{false};
std::atomic<bool> g_downed{false};
// Jin's health and life state as last read (JinState): bit 0 health read, bit 1 life read.
std::atomic<float> g_jinHealth{0.0f};
std::atomic<int32_t> g_jinLife{0};
std::atomic<int> g_jinRead{0};
std::atomic<ULONGLONG> g_jinReadTick{0};
std::atomic<uintptr_t> g_seen{0};   // the newest weapon that Jin attacked with

std::mutex g_lock;  // the blade
float g_model[swing::kPoints][3] = {};
float g_world[swing::kPoints][3] = {};
ULONGLONG g_tick = 0;
bool g_mainTanto = false;  // the blade SetBlade has is the tanto
float g_mainForeign = 0.0f;  // or an enemy's weapon (ForeignWeapon.h): its damage scale, else 0
foreignweapon::Shares g_mainShares;  // a pole's (P1): by swing point and stroke, else off
// The second hand's blade (SetSecondBlade, dual_wield.txt), under its own lock.
std::mutex g_secondLock;
float g_model2[swing::kPoints][3] = {};
float g_world2[swing::kPoints][3] = {};
ULONGLONG g_tick2 = 0;
bool g_secondTanto = false;
float g_secondForeign = 0.0f;
foreignweapon::Shares g_secondShares;
// The camera update's own, while a blade is followed (Update): which one it is.
bool g_trackTanto = false;   // the tanto: its damage, and no game moves
float g_trackForeign = 0.0f;  // an enemy's weapon (E3): its damage scale, no game moves; else 0
foreignweapon::Shares g_trackShares;  // and a pole's zones (P1), when on
bool g_secondTrack = false;  // the second hand's: its own cuts only, no game moves, no telling

// What a request refers to keeps the address of the reference. So it is never on the stack,
// and is always released.
alignas(16) uint8_t g_request[kRequestSize];

template <typename T>
T Function(const Code& code) {
    return reinterpret_cast<T>(g_base + code.offset);
}

// No C++ objects in the functions with __try: they must not need unwinding.
bool Read(uintptr_t address, void* out, size_t size) {
    if (address < 0x10000) {
        return false;
    }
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

// A weapon that is in somebody's hands, and whose hands.
uintptr_t OwnerOfWeapon(uintptr_t weapon) {
    uintptr_t vtable = 0, holder = 0, owner = 0;
    return ReadValue(weapon, &vtable) && vtable == g_base + kWeaponVtable &&
                   ReadValue(weapon + 0x5A8, &holder) && ReadValue(holder + 0x28, &owner)
               ? owner
               : 0;
}

bool TypeOf(uintptr_t weapon, int32_t* type) {
    uintptr_t data = 0;
    return ReadValue(weapon + 0x28, &data) && ReadValue(data + 0x330, type);
}

// Jin's katana, from the list of his things, or 0.
uintptr_t FindKatana(uintptr_t jin) {
    uintptr_t holder = 0, owner = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(jin + kHolder, &holder) || !ReadValue(holder + 0x28, &owner) ||
        owner != jin || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems) {
        return 0;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0;
        int32_t type = 0;
        if (ReadValue(items + i * sizeof(item), &item) && OwnerOfWeapon(item) == jin &&
            TypeOf(item, &type) && type == kKatana) {
            return item;
        }
    }
    return 0;
}

void OnWindow(SafetyHookContext& ctx) {
    // Enemies' weapons come here too. Whose it is, is checked again for each hit.
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const bool open = (ctx.rdx & 0xFF) != 0;
    blockhit::WindowChanged(ctx.rcx, open);
    const uintptr_t owner = OwnerOfWeapon(ctx.rcx);
    uintptr_t vtable = 0;
    if (open && jin && owner && owner != jin && ReadValue(owner, &vtable) &&
        vtable == g_base + kPersonVtable) {
        roommove::NoteFoe(owner);  // somebody attacks: a fight, for Jin's pace
        if (!IsAlly(owner)) {
            threatcues::NoteWindow(owner);  // the peripheral cues' targeted pulse
        }
    }
    if (jin && owner == jin &&
        g_seen.exchange(ctx.rcx, std::memory_order_relaxed) != ctx.rcx) {
        Log("real hit: Jin's weapon is %llX", static_cast<unsigned long long>(ctx.rcx));
    }
}

struct Hit {
    uintptr_t weapon = 0;
    uintptr_t weaponPart = 0;
    uintptr_t target = 0;
    uintptr_t targetPart = 0;
    uint32_t id = 0;
    float amount = 0.0f;
    float block = 0.0f;  // block damage (Broken.h), or none
    TagList tags{};
    uint64_t extraTag = 0;  // one more tag for this hit only (+0x8594A0), or none
    // enemy_defend.txt: the hit tag of the game attack this hit stands for (EnemyDefend.h), or
    // none. Added as the game's melee hit adds it (+0x871442), with the mod's amounts kept.
    uint64_t defendTag = 0;
    // It cut through his guard (Mushin.h DecideGuard): never stamped Blocked for a reaction.
    bool throughGuard = false;
    bool endsSuffering = false;  // into a downed man (Suffering.h): the player's own end of it
    alignas(16) float at[4] = {};
    alignas(16) float speed[4] = {};
    alignas(16) float out[4] = {};
};

// The weapon's own data, as +0x875510 reads it. Why not, or null.
const char* ReadWeapon(uintptr_t weapon, Hit* hit) {
    uintptr_t data = 0, parts = 0, info = 0;
    int32_t kind = 0, count = 0;
    int64_t which = -1;
    uint8_t window = 1;
    if (!ReadValue(weapon + 0x778, &window) || window != 0) {
        return "a button attack is running";
    }
    if (!ReadValue(weapon + 0x28, &data) || !ReadValue(data + 0x330, &kind) || kind == 5 ||
        !ReadValue(data + 0x348, &which) || which == -1) {
        return "the weapon has no blade of its own";
    }
    uintptr_t entry = 0;
    __try {
        entry = Function<PartFn>(kPart)(weapon, which);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed.store(true);
        return "finding its blade FAILED";
    }
    uint16_t first = 0, end = 0, amount = 0;
    if (!ReadValue(entry + 4, &first) || !ReadValue(entry + 6, &end) || end != first + 1 ||
        !ReadValue(weapon + 0x318, &parts) || !ReadValue(weapon + 0x320, &count) ||
        first >= count) {
        return "the weapon's blade is not one part";
    }
    hit->weapon = weapon;
    hit->weaponPart = parts + first * uintptr_t{0x28};
    if (!ReadValue(hit->weaponPart, &info) || !ReadValue(info + 0xA6, &amount) ||
        !ReadValue(info + 0x90, &hit->tags.tags) || !ReadValue(info + 0x98, &hit->tags.count)) {
        return "the blade's data cannot be read";
    }
    hit->amount = static_cast<float>(amount & 0xFFF);
    return nullptr;
}

bool MayHit(uintptr_t weapon, uintptr_t target, bool* may) {
    __try {
        *may = Function<AllowedFn>(kAllowed)(Function<SideFn>(kSideOfWeapon)(weapon),
                                             Function<SideFn>(kSideOfTarget)(target));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's side of a person (Sides.h), or -1.
int SideOf(uintptr_t person) {
    if (!person || !g_ready.load(std::memory_order_relaxed)) {
        return -1;
    }
    __try {
        return Function<SideFn>(kSideOfTarget)(person);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
std::mutex g_sidesLock;
sides::Hostile g_hostile;  // under g_sidesLock; reset when Jin changes (a load)

bool ReactingToJin(uintptr_t foe);
bool SoloReactingNow(uintptr_t foe);
extern std::atomic<bool> g_pairOn;
extern std::atomic<bool> g_soloOn;

bool Ask(const Hit& hit) {
    __try {
        Function<SetupFn>(kSetup)(g_request, hit.id);
        Function<TargetFn>(kTarget)(g_request, hit.target, hit.targetPart);
        Function<WeaponFn>(kWeapon)(g_request, hit.weapon, hit.weaponPart, -1);
        Function<PlaceFn>(kPlace)(g_request, hit.at, hit.speed, hit.out);
        Function<AmountFn>(kAmount)(g_request, hit.amount);
        if (hit.block > 0.0f) {
            Function<AmountFn>(kBlockAmount)(g_request, hit.block);
        }
        Function<TagsFn>(kTags)(g_request, &hit.tags);
        if (hit.defendTag != 0 && g_addTagReady.load(std::memory_order_relaxed)) {
            // The tag brings its row of the game's hit table: its tags (what the enemies'
            // responses to being hit look for) and its own amounts, which are not wanted here:
            // the request's flags for them and +0xB0..+0xBF are put back as they were.
            constexpr uint32_t kAmountBits = 0x40 | 0x400 | 0x800;
            uint32_t bits = 0, after = 0;
            uint8_t amounts[16] = {};
            std::memcpy(&bits, g_request, sizeof(bits));
            std::memcpy(amounts, g_request + 0xB0, sizeof(amounts));
            Function<AddTagFn>(kAddTag)(g_request, hit.defendTag);
            std::memcpy(&after, g_request, sizeof(after));
            after = (after & ~kAmountBits) | (bits & kAmountBits);
            std::memcpy(g_request, &after, sizeof(after));
            std::memcpy(g_request + 0xB0, amounts, sizeof(amounts));
        }
        const uint64_t extra = g_extraTag.load(std::memory_order_relaxed);
        if (g_addTagReady.load(std::memory_order_relaxed)) {
            if (extra != 0) {
                Function<AddTagFn>(kAddTag)(g_request, extra);
            }
            if (hit.extraTag != 0 && hit.extraTag != extra) {
                Function<AddTagFn>(kAddTag)(g_request, hit.extraTag);
            }
        }
        Function<FlagFn>(kFlag)(g_request, true);
        int kind = g_hitKind.load(std::memory_order_relaxed);
        if (kind < 0 && !hit.throughGuard &&
            ((g_pairOn.load(std::memory_order_relaxed) && ReactingToJin(hit.target)) ||
                         (g_soloOn.load(std::memory_order_relaxed) && SoloReactingNow(hit.target)))) {
            kind = 9;  // Blocked: the script cancels it, as for X
        }
        if (kind >= 0) {
            const int32_t value = kind;
            std::memcpy(g_request + 0x10, &value, sizeof(value));
            // With the "linked move" bit, as +0x859CA0 stamps the game's own (bout 48: the
            // script cancels X attacks it blocks; the outcome reaches it only with this bit).
            uint32_t bits = 0;
            std::memcpy(&bits, g_request, sizeof(bits));
            bits |= 0x4000;
            std::memcpy(g_request, &bits, sizeof(bits));
        }
        Function<SubmitFn>(kSubmit)(g_request, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// As the game does after it has asked, in its order.
bool CleanUp() {
    __try {
        uintptr_t tags = 0;
        std::memcpy(&tags, g_request + 0xC0, sizeof(tags));
        Function<FreeTagsFn>(kFreeTags)(tags);
        for (const size_t slot : {0x48, 0x30, 0x28, 0x18}) {
            uintptr_t object = 0;
            std::memcpy(&object, g_request + slot, sizeof(object));
            if (object) {
                Function<ReleaseFn>(kRelease)(object + 0x10, g_request + slot);
            }
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool SetBlock(uintptr_t person, float left) {
    if (g_failed.load() || !std::isfinite(left)) {
        return false;
    }
    __try {
        Function<SetBlockFn>(kSetBlock)(person, left);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// damage.txt (HitsToKill.h): the strike Meet raised to its least (StrikeFloor), for MakeHit to
// note for the game's damage step. The game's thread.
uintptr_t g_leastTarget = 0;
uint32_t g_leastId = 0;
float g_least = 0.0f;

// The slow motion after a perfect parry or dodge (PerfectSlow.h) has the world now: the player's
// own hits in it, no game move (their times would run short in the slowed time).
bool PerfectSlowed() { return blockhit::Perfect().on; }
// The same, past the parry's own motion: a swing now is the player's answer, so nothing that
// keeps a parry's follow-through off an enemy holds it.
bool PerfectOpen() {
    const blockhit::PerfectNow p = blockhit::Perfect();
    return p.on && (p.dodge || p.since >= swing::kParryNoHitMs);
}

bool MakeHit(const Hit& hit) {
    std::memset(g_request, 0, sizeof(g_request));  // so that CleanUp is safe after any step
    // legends_enemies.txt: what this hit should do, for a swapped enemy's `hits`.
    legends::NoteSent(hit.target, hit.amount);
    shieldsound::NoteHit(hit.target);  // a blade's hit ends the shield's hold on the katana's sounds
    if (g_leastTarget && g_leastTarget == hit.target && g_leastId == hit.id && hit.amount > 0.0f) {
        hitskill::NoteLeast(hit.target, g_least);
        g_leastTarget = 0;
    }
    // Suffering.h: the mod's specials and any blow in a slow beat kill for real, never to the
    // game's downed state, where he would moan with no End Suffering in the focus.
    const bool focus =
        mushin::Active() || challenge::Slowed() || kagekubi::Slowed() || PerfectSlowed();
    if (hit.amount > 0.0f && suffering::KillsForReal(hit.throughGuard, focus, hit.endsSuffering)) {
        suffering::NoteBlow(hit.target, hit.endsSuffering    ? "the player's own blow into a downed man"
                                        : mushin::Active()    ? "a blow in Mushin's focus"
                                        : focus               ? "a blow in a slow beat"
                                                              : "a special blow of the mod's");
    }
    const bool asked = Ask(hit);
    const bool cleaned = CleanUp();
    if (!asked || !cleaned) {
        g_failed.store(true);
        Log("real hit: FAILED (asked %d, cleaned up %d): OFF until the game restarts", asked,
            cleaned);
    }
    return asked && cleaned;
}

// Every refused real hit, by reason, said once every 10 s (HitRefusals.h). The game's thread.
hitrefusals::Tally g_refusals;
void TallySay(uint64_t now) {
    if (!g_refusals.Due(now)) return;
    char text[512];
    g_refusals.Format(text, sizeof(text));
    Log("real hit: refused in the last %llu s (blade images, not swings): %d: %s",
        static_cast<unsigned long long>(hitrefusals::kEveryMs / 1000), g_refusals.total(), text);
    g_refusals.Clear(now);
}
void Tally(const char* why) {
    g_refusals.Add(why);
    TallySay(GetTickCount64());
}

// The attack cooldown after a block (BlockCooldown.h, real_hits.txt block_cooldown): how long,
// and the held hits counted for the line every 10 s (the camera update only).
std::atomic<uint32_t> g_blockCooldownMs{blockcooldown::kDefaultMs};
blockcooldown::Count g_heldCount;
struct HeldNow {
    bool holds = false;
    uint64_t since = ~0ull;  // ms since the guard that stopped an attack
    uint32_t ms = 0;         // block_cooldown
    blockhit::Stopped by;
};
// Whether a hit is held now: a guard of the player's stopped an attack within block_cooldown.
HeldNow BlockHeld() {
    HeldNow held;
    held.ms = g_blockCooldownMs.load(std::memory_order_relaxed);
    if (held.ms == 0 || PerfectOpen()) {
        return held;
    }
    held.by = blockhit::LastStopped();
    held.holds = blockcooldown::Holds(GetTickCount64(), held.by.tick, held.ms, &held.since);
    return held;
}
// One held hit: its line and its count. `weapon` and `note` are literals or the caller's text;
// `speed` (cm/s) below 0 when not known.
void HoldHit(const HeldNow& held, const char* weapon, uintptr_t target, float speed,
             const char* note) {
    g_heldCount.Add();
    char by[48] = "";
    if (held.by.attacker) {
        std::snprintf(by, sizeof(by), " of %llX's attack",
                      static_cast<unsigned long long>(held.by.attacker));
    }
    char fast[40] = "";
    if (speed >= 0.0f && std::isfinite(speed)) {
        std::snprintf(fast, sizeof(fast), " at %.0f cm/s", speed);
    }
    Log("hit held: %llu ms after a block (%s%s): %s%s on %llX: no damage, no stagger, no kill, "
        "and nobody more in this stroke (block_cooldown %u ms)%s",
        static_cast<unsigned long long>(held.since), held.by.what ? held.by.what : "a guard", by,
        weapon ? weapon : "a weapon", fast, static_cast<unsigned long long>(target), held.ms,
        note ? note : "");
}
// The blade followed now (the main track's or the second's, SwapTrack), for the log: literals.
const char* TrackWeapon() {
    if (g_secondTrack) {
        return g_trackForeign > 0.0f ? "an enemy's weapon (the other hand)"
               : g_trackTanto        ? "the tanto (the other hand)"
                                     : "the katana (the other hand)";
    }
    return g_trackForeign > 0.0f ? "an enemy's weapon" : g_trackTanto ? "the tanto" : "the katana";
}
// The camera update: the held hits of the last 10 s, while there were any.
void SayHeldCount(uint64_t now) {
    if (!g_heldCount.Due(now)) {
        return;
    }
    const int n = g_heldCount.Take(now);
    Log("block cooldown: %d hit%s held in the last %llu s (block_cooldown %u ms)", n,
        n == 1 ? "" : "s", static_cast<unsigned long long>(blockcooldown::kEveryMs / 1000),
        g_blockCooldownMs.load(std::memory_order_relaxed));
}

void Why(const char* why, uintptr_t target, uintptr_t vtable) {
    Tally(why);
    debugtools::SwingRefused(why, target);  // miss_mark.txt
    static ULONGLONG logged = 0;
    const ULONGLONG now = GetTickCount64();
    if (now - logged >= 500) {
        logged = now;
        Log("real hit: none, %s (target %llX, vtable +0x%llX)", why,
            static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(vtable > g_base ? vtable - g_base : 0));
    }
}

float Health(uintptr_t target) {
    float health = 0.0f;
    return ReadValue(target + kHealth, &health) && std::isfinite(health) ? health : 0.0f;
}

void ChargeClass(uintptr_t target, int32_t* archetype, uint32_t* flags, float* most);

// Ki for a kill (Ki.h Source::Kill, KiGame.h): once per enemy (a kill seen by two paths, a
// killing hit and the game's move after it, counts once). Any thread. The skill tree's Tama too
// (SkillTree.h): a kill or an assassination (KillDeed), and an elite or a boss down
// (EliteBoss.h).
void KiKill(uintptr_t target, const char* how) {
    static std::mutex lock;
    static uintptr_t seen[16] = {};
    static int next = 0;
    if (!target) return;
    {
        std::lock_guard guard(lock);
        for (const uintptr_t who : seen) {
            if (who == target) return;
        }
        seen[next] = target;
        next = (next + 1) % 16;
    }
    hitodama::NoteSlain(target);  // Hitodama II: the souls of the slain near the onryō
    char what[96];
    std::snprintf(what, sizeof(what), "%llX, %s", static_cast<unsigned long long>(target), how);
    ki::Earn(ki::Source::Kill, what);
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    skills::EarnKill(how, eliteboss::IsEliteOrBoss(flags, archetype), what);
}

// The hit pulse of a hit landed (xr/Haptics.h Landed): by the share of his health it took,
// `before` the hit, with a tail if it killed him (and Ki for the kill).
void FeelHit(float amount, float before, uintptr_t target) {
    const bool known = before > 0.0f && std::isfinite(before) && std::isfinite(amount);
    const bool kill = known && amount >= before;
    xr::HitLanded(known ? amount / before : -1.0f, kill);
    if (kill) KiKill(target, "a killing hit");
}

// Lowers his health to `to` (never raises it, never to 0: the game's own hit kills him).
void LowerHealth(uintptr_t target, float to) {
    const float now = Health(target);
    if (!(to > 0.0f) || !(now > to)) {
        return;
    }
    __try {
        *reinterpret_cast<float*>(target + kHealth) = to;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
}

// His guard, as the game keeps it (Broken.h). All 0 if it cannot be read.
broken::Guard GuardOf(uintptr_t target) {
    float fields[4] = {};
    return Read(target + broken::kHealth, fields, sizeof(fields)) ? broken::FromBytes(fields)
                                                                  : broken::Guard{};
}

// The game has broken his guard: he is alive and has no block points left.
bool Broken(uintptr_t target) { return broken::IsBroken(GuardOf(target)); }

// His life state (GameMove.h): 0 alive, 2 downed and suffering, 3 dead; -1 unreadable.
int32_t LifeOf(uintptr_t target) {
    int32_t life = -1;
    return ReadValue(target + gamemove::kLifeState, &life) ? life : -1;
}
bool Suffering(uintptr_t target) { return gamemove::Suffering(LifeOf(target), Health(target)); }
// Jin's action (GameMove.h kJinAction), or kUnknown.
int64_t JinAction(uintptr_t jin) {
    uint32_t action = 0;
    return jin && ReadValue(jin + gamemove::kJinAction, &action) ? static_cast<int64_t>(action)
                                                                 : gamemove::kUnknown;
}
float MoveValue(gamemove::Kind kind, uintptr_t target) {
    return gamemove::MoveValue(kind, Health(target), LifeOf(target));
}

// The camera update's own.
swing::Swing g_swing;

// --- Guard stagger (guard_stagger.txt, GuardStagger.h, docs/BRUTE-STAGGER.md) --------------------
// The camera update's own, but for the numbers (the control thread writes them).
std::mutex g_staggerLock;
guardstagger::Config g_staggerConfig = guardstagger::Parse("", false);  // under g_staggerLock
guardstagger::Book g_guardBook;
guardstagger::Config StaggerNow() {
    std::lock_guard guard(g_staggerLock);
    guardstagger::Config c = g_staggerConfig;
    // enemy_guards.txt absent: no guard stops a blade, so none is worn.
    c.on = c.on && g_guards.load(std::memory_order_relaxed);
    return c;
}
void ChargeClass(uintptr_t target, int32_t* archetype, uint32_t* flags, float* most);
bool CarriesShield(uintptr_t person, int32_t* type);

struct FoeNow {
    guardstagger::Foe foe = guardstagger::Foe::Normal;
    int32_t archetype = -1;
    float most = NAN;  // his most health
};
FoeNow FoeOf(uintptr_t target) {
    FoeNow f;
    uint32_t flags = 0;
    ChargeClass(target, &f.archetype, &flags, &f.most);
    switch (hitskill::KindOf(flags, f.archetype)) {
        case hitskill::Kind::Boss: f.foe = guardstagger::Foe::Boss; break;
        case hitskill::Kind::Elite: f.foe = guardstagger::Foe::Elite; break;
        case hitskill::Kind::Brute:
        case hitskill::Kind::OniBrute: f.foe = guardstagger::Foe::Brute; break;
        default: break;
    }
    return f;
}
// He guards with more than his weapon: a shield, or a brute's body. Those read only some of the
// player's swings (GuardStagger.h Reads).
bool HeavyGuard(uintptr_t target) {
    return CarriesShield(target, nullptr) || FoeOf(target).foe == guardstagger::Foe::Brute;
}

// What was done in the last 10 s, for one line.
struct StaggerTally {
    uint64_t since = 0;
    int samples = 0, up = 0;  // of shield bearers' and brutes' guard windows
    int told = 0, unread = 0;
    int light = 0, heavy = 0, broke = 0, quiet = 0;
};
StaggerTally g_staggerTally;

// Whether the swing now is told to him (Aim), so that he may raise his guard for it.
bool ReadsSwing(const guardstagger::Config& c, uintptr_t foe, uint64_t now) {
    guardstagger::State* s = g_guardBook.Of(foe, now);
    if (!guardstagger::Down(s, now) && !HeavyGuard(foe)) {
        return true;
    }
    const bool reads = guardstagger::Reads(c, s, foe, g_swing.number(), now);
    if (s->saidSwing != g_swing.number()) {  // once a swing
        s->saidSwing = g_swing.number();
        ++(reads ? g_staggerTally.told : g_staggerTally.unread);
        if (!reads) {
            Log("guard stagger: %llX does not read swing %u: %s",
                static_cast<unsigned long long>(foe), g_swing.number(),
                guardstagger::Down(s, now) ? "his guard is knocked down"
                : c.holdMs > 0 && guardstagger::UpFor(*s, now) >= c.holdMs
                    ? "he has guarded long enough (`hold`)"
                    : "he misses this one (`reads`)");
        }
    }
    return reads;
}

// aim_target.txt (SetAimTarget): the enemies Jin fought lately, and the one a VR swing aims at.
// Bout 133: in the intro's beach fight some 30 Mongols came and went near Jin; 8 left the
// newest attackers out of the aim and the fake attack's tell.
constexpr int kFoes = 16;
constexpr uintptr_t kAttackTarget = 0x530;  // in Jin's holder: X's target (bout 45 scan)
constexpr float kAimReach = 450.0f;         // cm from Jin
constexpr uint64_t kAimMs = 1500;           // how long a swing's aim stays
std::atomic<bool> g_aimOn{false};
std::atomic<uintptr_t> g_foes[kFoes];
std::atomic<uint32_t> g_foeNext{0};
uintptr_t g_aimed = 0;      // the foe we put there
uint64_t g_aimedTick = 0;
bool g_wasActive = false;
// The combat arbiter's word on the swing now (CombatArbiter.h, at its start): it may make
// enemies react only with the katana in the right hand and Jin's body the player's.
bool g_fightThisSwing = false;
bool g_toldThisSwing = false;  // enemies were told of it (once its tip came toward one)

// Heavy swings (HeavySwing.h): a big, hard swing is Jin's heavy attack. no_heavy_swing.txt
// turns it off, and every swing is his light attack again.
std::atomic<bool> g_heavyOn{true};
heavy::Latch g_heavy;  // the camera update's own
// The fake attack of the swing now: whom it told, whether as the heavy attack, and when the
// blade should meet them (GetTickCount64), so that a swing that becomes heavy can be told anew.
uintptr_t g_toldFoes[fakeattack::kMostFoes] = {};
int g_toldCount = 0;
bool g_toldHeavy = false;
uint64_t g_toldImpactMs = 0;
uint32_t g_metSwing = 0;  // the last swing whose blade met somebody (a hit or his guard)

// Who the blade met in the last few swings (a hit or his guard), for Ghost Host's echo: the
// enemy Jin's own blade met in a swing gets no echo of it. The camera update's own.
struct BladeMet {
    uint32_t swing = 0;
    uintptr_t target = 0;
};
BladeMet g_bladeMet[16];
int g_bladeMetNext = 0;

void NoteBladeMet(uint32_t swing, uintptr_t target) {
    g_bladeMet[g_bladeMetNext] = BladeMet{swing, target};
    g_bladeMetNext = (g_bladeMetNext + 1) % 16;
}

bool BladeMetIn(uint32_t swing, uintptr_t target) {
    for (const BladeMet& m : g_bladeMet) {
        if (m.swing == swing && m.target == target) return true;
    }
    return false;
}

// The swing now is Jin's heavy attack.
bool HeavyNow() {
    return g_heavyOn.load(std::memory_order_relaxed) && g_heavy.HeavyIn(g_swing.number());
}

// "a heavy swing: 4210 cm/s, 171 cm swept, both hands", for the log lines.
void HeavyWords(char* out, size_t size) {
    char what[64];
    heavy::Describe(g_heavy.verdict(), what, sizeof(what));
    std::snprintf(out, size, "a heavy swing: %s", what);
}

// damage_power.txt (DamagePower.h): the amount of a real hit from the game's MeleeDamage, by
// the swing's power and the body part, logged. False when it is off: the old way then.
float g_powerFactor = 1.0f;  // the last DamageByPower's power times part, for StrikeFloor

bool DamageByPower(float weapon, const damage::Landed& landed, bool thrust, float* amount) {
    const damagepower::Config config = damagepower::Current();
    float melee = NAN, scale = NAN;
    damagepower::ReadMelee(g_jin.load(std::memory_order_relaxed), &melee, &scale);
    if (!config.on) {
        Log("damage: the game's MeleeDamage %.1f (scale %.2f); damage_power.txt is off", melee,
            scale);
        return false;
    }
    damagepower::Swing swing;
    swing.speed = landed.speed;
    swing.height = landed.height;
    swing.thrust = thrust;
    swing.heavy = HeavyNow() && !thrust;
    swing.twoHands = g_heavy.number() == g_swing.number() && g_heavy.verdict().twoHands;
    const damagepower::Result result = damagepower::Compute(config, melee, weapon, swing);
    char words[320];
    damagepower::Describe(config, swing, result, melee, words, sizeof(words));
    Log("damage: %s (MeleeDamageScale %.2f)", words, scale);
    *amount = result.amount;
    g_powerFactor = result.factor;
    return true;
}

void ChargeClass(uintptr_t target, int32_t* archetype, uint32_t* flags, float* most);

// damage.txt (HitsToKill.h): a landed strike does at least his most health / N by his class (and
// more for a stronger one), whatever the divisors before made of it; its least is kept for
// MakeHit, which notes it for the game's damage step. Logged.
void StrikeFloorOwn(uintptr_t target, uint32_t id, float* amount) {
    g_leastTarget = 0;
    const float factor = g_powerFactor;
    g_powerFactor = 1.0f;
    const hitskill::Config c = hitskill::Current();
    if (!c.on || !(*amount > 0.0f)) {
        return;
    }
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const int difficulty = hitskill::GameDifficulty();
    hitskill::Kind kind = hitskill::Kind::Normal;
    const int own = hitskill::HitsFor(c, flags, archetype, difficulty, &kind);
    const int n = urami::Hits(own, kind);  // one strike sooner while Urami burns (Urami.h)
    // gear.txt: the worn katana's perk (GearGame.h, Gear.h FloorScale) times the floor.
    const float floor = hitskill::Floor(most, n) * gear::FloorScale(kind);
    if (!(floor > 0.0f)) {
        Log("hits to kill: %llX (%s): his most health is not known: the chain's %.1f",
            static_cast<unsigned long long>(target), animal::Name(archetype), *amount);
        return;
    }
    const float was = *amount;
    const float least = hitskill::Least(floor, factor, c.bonus, c.least);
    *amount = hitskill::Strike(was, floor, factor, c.bonus, c.least);
    g_leastTarget = target;
    g_leastId = id;
    g_least = least;
    Log("hits to kill: %llX %s (%s), N %d (difficulty %d): floor %.1f of %.0f most health, "
        "power x%.2f (weakest x%.2f): at least %.1f; the chain's %.1f, the strike %.1f",
        static_cast<unsigned long long>(target), hitskill::Name(kind), animal::Name(archetype), n,
        difficulty, floor, most, factor, c.least, least, was, *amount);
}

// The strike's floor, then Urami's (UramiGame.h StrikeTimes): the cut is noted for its mark, and one
// that will burst the grudge does its extra strike from here on, so what comes after (does it kill,
// the finisher, the cut limbs) is judged with it. Its least goes up with it.
void StrikeFloor(uintptr_t target, uint32_t id, float* amount) {
    StrikeFloorOwn(target, id, amount);
    const float times = urami::StrikeTimes(target);
    if (!(times > 1.0f) || !(*amount > 0.0f)) return;
    const float was = *amount;
    *amount *= times;
    if (g_leastTarget == target && g_leastId == id) g_least *= times;
    Log("hits to kill: %llX: Urami's burst: the strike %.1f, not %.1f", static_cast<unsigned long long>(target),
        *amount, was);
}

// The cuts that take no floor (Mushin's dash strike, the Iai Flash, a counter's dash, the challenge's
// chain): noted for Urami's mark, with the burst's extra strike. `special` (Mushin's and Iai's): III
// "Onryō-giri" (Urami.h OnryogiriAmount) on an enemy one mark from bursting. The camera update.
void GrudgeCut(uintptr_t target, float* amount, bool special, const char* what) {
    if (!(*amount > 0.0f)) return;
    const float was = *amount;
    if (special && urami::SpecialReady(target)) {
        int32_t archetype = -1;
        uint32_t flags = 0;
        float most = NAN;
        ChargeClass(target, &archetype, &flags, &most);
        const hitskill::Kind kind = hitskill::KindOf(flags, archetype);
        *amount = -urami::OnryogiriAmount(kind, most, -was);
        urami::NoteSpecial(target);
        Log("%s: III Onryo-giri: %s on %llX (%s %s, %.0f most health): %.1f, not %.1f", urami::kName, what,
            static_cast<unsigned long long>(target), hitskill::Name(kind), animal::Name(archetype), most, *amount, was);
        return;
    }
    *amount *= urami::StrikeTimes(target);
    if (*amount != was) {
        Log("%s: the burst in %s on %llX: %.1f, not %.1f", urami::kName, what, static_cast<unsigned long long>(target),
            *amount, was);
    }
}

// damage.txt `special` (HitsToKill.h SureAmount, 2026-12-15): a sure kill (`what`: the perfect
// counter, the challenge's flash or chain) on a brute, an Oni, an elite or a boss is at most
// `special` strikes' worth of his floor; a normal enemy keeps it. Logged when it is held.
float SureCap(uintptr_t target, float amount, const char* what) {
    const hitskill::Config c = hitskill::Current();
    if (!c.on || c.special <= 0 || !target) {
        return amount;
    }
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    hitskill::Kind kind = hitskill::Kind::Normal;
    const int own = hitskill::HitsFor(c, flags, archetype, hitskill::GameDifficulty(), &kind);
    const int n = urami::Hits(own, kind);  // as StrikeFloor's
    const float floor = hitskill::Floor(most, n) * gear::FloorScale(kind);
    const float out = hitskill::SureAmount(kind, amount, floor, c.special);
    if (out != amount) {
        Log("hits to kill: %llX %s (%s): %s held to %d strikes' worth: %.1f, not %.1f (N %d, "
            "floor %.1f of %.0f; damage.txt `special`)",
            static_cast<unsigned long long>(target), hitskill::Name(kind), animal::Name(archetype),
            what, c.special, out, amount, n, floor, most);
    }
    return out;
}

bool WriteTarget(uintptr_t slot, uintptr_t value) {
    if (slot < 0x10000) {
        return false;
    }
    __try {
        *reinterpret_cast<volatile uintptr_t*>(slot) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The game's "an attack is coming at you" (bout 46 static, RE-NOTES "Incoming attack"):
// +0xB211A0(defender's component, attacker, kind) is the script's TABDK_TEST_DODGE; it asks
// +0xB20F30 whether the defender reacts (block, deflect, dodge), and returns the reaction
// (-1: none, or the script took it through event 0x65). As +0xB14DA0 does for X, a reaction is
// stored on the defender (+0x564 the time, +0x56C which), and his own update plays it; in
// state 2 it starts at once (+0xB0C3E0).
using TestDodgeFn = int (*)(uintptr_t holder, uintptr_t attacker, int kind);
using ReactFn = void (*)(uintptr_t holder, int reaction);
constexpr Code kTestDodge{0xB211A0, {0x40, 0x53, 0x56, 0x57, 0x48, 0x81, 0xEC, 0x80, 0x00, 0x00, 0x00, 0x48}};
constexpr Code kReact{0xB0C3E0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x81, 0xEC, 0xD0, 0x09, 0x00}};
constexpr uintptr_t kGameClock = 0x149EDF4;  // ms, int
std::atomic<bool> g_dodgeReady{false};
// The drawn blade's tip speed in Jin's space (cm/s), and when (GetTickCount64): TipSpeed.
std::atomic<float> g_tipSpeed{0.0f};
std::atomic<uint64_t> g_tipTick{0};
std::atomic<float> g_gaze{0.0f};             // the player's head heading in the world, radians
std::atomic<uint64_t> g_gazeTick{0};
constexpr float kConeCos = 0.64f;            // about 50 degrees each side of the gaze

// The enemy's move update B1E1A0(holder, spec, ...) (old +0xB1DCB0, called from +0xB24841)
// asks who the spec's person is (+0x884B20) and reads his +0x9C8 with no check (+0xB1E614 ..
// +0xB1E620). Bouts 80 and 86 crashed there, reading 0x9C8: a spec whose person was gone.
// Returning at once is a path of its own (its +0xF08 / +0xF0A flags), and its caller uses no
// result; so when the person is gone the update is skipped, never the crash.
constexpr Code kSpecUpdate{0xB1E1A0, {0x40, 0x55, 0x57, 0x41, 0x56, 0x48, 0x8D, 0xAC, 0x24, 0xE0, 0xEC, 0xFF}};
constexpr uintptr_t kPersonOfSpec = 0x884B20;  // old +0x8846B0
using PersonOfSpecFn = uintptr_t (*)(uintptr_t spec);
SafetyHookInline g_specUpdateHook;
std::atomic<uint32_t> g_specSkips{0};

uintptr_t PersonOfSpec(uintptr_t spec) {
    __try {
        return reinterpret_cast<PersonOfSpecFn>(g_base + kPersonOfSpec)(spec);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}

void OnSpecUpdate(uintptr_t holder, uintptr_t spec, uintptr_t extra) {
    if (spec && !PersonOfSpec(spec)) {
        const uint32_t n = g_specSkips.fetch_add(1);
        if (n < 20 || n % 500 == 0) {
            // Whose: in bouts 95 to 108 it was always Jin's own move aimed at nobody (the B
            // dodge, key 0000000006336454), not an enemy's (docs/JANK-LIST.md, cause 7).
            uintptr_t owner = 0, vt = 0;
            const bool jin = ReadValue(holder + 0x28, &owner) && owner >= 0x10000 &&
                             ReadValue(owner, &vt) && vt == g_base + kHeroVtable;
            Log("guard: %s move update skipped: his spec %llX has no person (it would crash, "
                "+0xB1E620), %u so far",
                jin ? "Jin's" : "an enemy's", static_cast<unsigned long long>(spec), n + 1);
        }
        return;
    }
    g_specUpdateHook.call<void>(holder, spec, extra);
}

int TestDodge(uintptr_t holder, uintptr_t jin, int kind) {
    __try {
        return Function<TestDodgeFn>(kTestDodge)(holder, jin, kind);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed.store(true);
        return -2;
    }
}

void React(uintptr_t holder, int reaction) {
    __try {
        Function<ReactFn>(kReact)(holder, reaction);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed.store(true);
    }
}

// pair_react.txt (bout 50 + static): an enemy's block or parry of X is a pair move,
// +0xB1EE70 SetPairState(enemy's comp, 0, info) with info +0 Jin, +8 Jin's katana, +0x10 key
// pointer, +0x18 Jin's comp+0xA10 (+0 the reaction animation, +0x10 a sequence of 0xB0-byte
// parts, count at +0x420 of it), +0x20 sync segment and time, +0x28 a float, +0x30 tag pairs
// (count at +0x70). The enemy then plays it on his own clock (+0xB25180). Captured from real
// blocks per enemy class (+0x3E84), replayed on VR swings.
using PairFn = void (*)(uintptr_t comp, int state, const void* info);
constexpr Code kPair{0xB1EE70, {0x4C, 0x8B, 0xDC, 0x55, 0x56, 0x41, 0x54, 0x41, 0x55, 0x48, 0x8D, 0x6C}};
constexpr size_t kInfoSize = 0x80;
constexpr size_t kBlockSize = 0x460;
constexpr int kCaptures = 16;
struct Capture {
    int archetype = -1;
    uint64_t tick = 0;
    alignas(16) uint8_t info[kInfoSize] = {};
    alignas(16) uint8_t block[kBlockSize] = {};
};
Capture g_captures[kCaptures];
std::mutex g_captureMutex;
std::atomic<bool> g_pairOn{false};
std::atomic<bool> g_pairReady{false};
std::atomic<uintptr_t> g_katana{0};
std::atomic<bool> g_replaying{false};

void CallPair(uintptr_t comp, int state, const void* info) {
    __try {
        Function<PairFn>(kPair)(comp, state, info);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed.store(true);
    }
}

// Whether `foe` is in a pair move with Jin now (he is blocking or parrying him).
bool ReactingToJin(uintptr_t foe) {
    uintptr_t comp = 0, partner = 0, vt = 0;
    int pair = -1;
    return ReadValue(foe + kHolder, &comp) && ReadValue(comp + 0x10B0, &pair) && pair != -1 &&
           ReadValue(comp + 0x10B8, &partner) && ReadValue(partner, &vt) &&
           vt == g_base + kHeroVtable;
}

// Play the captured reaction of the foe's class on him. True if he plays it.
bool PlayReaction(uintptr_t foe, uintptr_t jin) {
    if (!g_pairOn.load(std::memory_order_relaxed) || !g_pairReady.load(std::memory_order_relaxed)) {
        return false;
    }
    uintptr_t comp = 0;
    int pair = 0, dead = 1, archetype = -1;
    if (!ReadValue(foe + kHolder, &comp) || comp < 0x10000 || !ReadValue(comp + 0x10B0, &pair) ||
        pair != -1 || !ReadValue(foe + 0x3DFC, &dead) || dead != 0 ||
        !ReadValue(foe + 0x3E84, &archetype)) {
        return false;
    }
    const uintptr_t katana = g_katana.load(std::memory_order_relaxed);
    uintptr_t vt = 0;
    if (!katana || !ReadValue(katana, &vt) || vt != g_base + kWeaponVtable) {
        return false;
    }
    static Capture use;
    {
        std::lock_guard lock(g_captureMutex);
        const Capture* best = nullptr;
        for (const Capture& c : g_captures) {
            if (c.tick && c.archetype == archetype && (!best || c.tick > best->tick)) {
                best = &c;
            }
        }
        if (!best) {
            static int missing = 0;
            if (missing++ < 20) {
                Log("guard: pair: no reaction captured yet for class %d (block one X attack of "
                    "his class first)", archetype);
            }
            return false;
        }
        use = *best;
    }
    std::memcpy(use.info, &jin, 8);
    std::memcpy(use.info + 8, &katana, 8);
    const uintptr_t block = reinterpret_cast<uintptr_t>(use.block);
    std::memcpy(use.info + 0x18, &block, 8);
    alignas(16) static uint8_t zero[kInfoSize] = {};
    // SetPairState reads Jin's own current weapon (comp+0x570, +0xB1F0C8) unchecked; Jin runs
    // no move, so it holds the katana for this call only.
    uintptr_t jinComp = 0, jinWeapon = 0;
    if (!ReadValue(jin + kHolder, &jinComp) || jinComp < 0x10000 ||
        !ReadValue(jinComp + 0x570, &jinWeapon)) {
        return false;
    }
    g_replaying.store(true);
    CallPair(comp, -1, zero);
    if (!jinWeapon) {
        WriteTarget(jinComp + 0x570, katana);
    }
    CallPair(comp, 0, use.info);
    if (!jinWeapon) {
        WriteTarget(jinComp + 0x570, 0);
    }
    g_replaying.store(false);
    uintptr_t animation = 0;
    ReadValue(comp + 0x1560, &animation);
    if (!animation) {
        CallPair(comp, -1, zero);  // the pair tick would read a null animation
    }
    static int logged = 0;
    if (logged++ < 60) {
        Log("guard: pair: %llX (class %d) %s", static_cast<unsigned long long>(foe), archetype,
            animation ? "plays his captured reaction to Jin"
                      : "did NOT start it (no animation), undone");
    }
    return animation != 0;
}

// react_solo.txt (static, bout 51): an enemy's melee AI fires its reactions to an incoming
// attack with +0xA7B0D0(node, his gadget, ability key, target spec), which goes on to
// +0x873320(gadget, {keys, count}*, 1, 0x75, target spec, -1) -> +0xB12630. Logged and kept
// per class (+0x3E84) with the type of the gadget; replayed on VR swings.
// `mustHold` is 64 bits (forwarded as a qword to +0xB0EDD0, which compares it with -1).
using SoloFn = void (*)(uintptr_t gadget, const void* keys, bool now, int reason, uintptr_t spec,
                        int64_t mustHold);
constexpr Code kSoloFire{0xA7B0D0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89}};
constexpr Code kSolo{0x873320, {0x48, 0x83, 0xEC, 0x48, 0x4C, 0x8B, 0x91, 0xA8, 0x05, 0x00, 0x00, 0x45}};
struct SoloKey {
    int archetype = -1;
    int gadgetType = -1;
    uint64_t key = 0;
    uint64_t tick = 0;
};
constexpr int kSoloKeys = 32;
SoloKey g_soloKeys[kSoloKeys];
std::mutex g_soloMutex;
std::atomic<bool> g_soloOn{false};
std::atomic<bool> g_soloReady{false};
safetyhook::MidHook g_soloHook;
constexpr int kReacting = 8;
std::atomic<uintptr_t> g_reactingFoe[kReacting];
std::atomic<uint64_t> g_reactingTick[kReacting];
std::atomic<uint32_t> g_reactingNext{0};

void OnSoloFire(SafetyHookContext& ctx) {
    uintptr_t person = 0, vt = 0;
    int archetype = -1, type = -1;
    if (!ReadValue(ctx.rcx + 0x38, &person) || !ReadValue(person, &vt) ||
        vt != g_base + kPersonVtable || !ReadValue(person + 0x3E84, &archetype) ||
        !TypeOf(ctx.rdx, &type)) {
        return;
    }
    const uint64_t key = ctx.r8;
    {
        std::lock_guard lock(g_soloMutex);
        SoloKey* slot = &g_soloKeys[0];
        for (SoloKey& k : g_soloKeys) {
            if (k.archetype == archetype && k.key == key) {
                slot = &k;
                break;
            }
            if (k.tick < slot->tick) {
                slot = &k;
            }
        }
        *slot = {archetype, type, key, GetTickCount64()};
    }
    static int logged = 0;
    if (logged++ < 200) {
        Log("guard: solo: class %d (%llX) fires reaction %016llX on his gadget type %d, spec %llX",
            archetype, static_cast<unsigned long long>(person), static_cast<unsigned long long>(key),
            type, static_cast<unsigned long long>(ctx.r9));
    }
}

uintptr_t GadgetOfType(uintptr_t person, int wanted) {
    uintptr_t holder = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems) {
        return 0;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, vt = 0;
        int32_t type = -1;
        if (ReadValue(items + i * sizeof(item), &item) && ReadValue(item, &vt) &&
            vt == g_base + kWeaponVtable && TypeOf(item, &type) && type == wanted) {
            return item;
        }
    }
    return 0;
}

// The weapon object of Jin's that lends the game's hit (docs/NO-KATANA.md, JinArms.h
// ChooseLender): the katana's (in his things even when he owns no katana: the build-around),
// else the tanto's (type 6), else the last weapon of his that attacked. 0 if none. Logs a change.
uintptr_t FindLender(uintptr_t jin) {
    const uintptr_t katana = FindKatana(jin);
    const uintptr_t tanto = katana ? 0 : GadgetOfType(jin, 6);
    uintptr_t seen = katana || tanto ? 0 : g_seen.load(std::memory_order_relaxed);
    if (seen && OwnerOfWeapon(seen) != jin) seen = 0;
    const arms::Lender lender = arms::ChooseLender(katana, tanto, seen);
    static std::atomic<int> said{-1};
    if (said.exchange(static_cast<int>(lender)) != static_cast<int>(lender)) {
        Log("real hit: the hit's lender is %s (%llX)%s", arms::LenderName(lender),
            static_cast<unsigned long long>(arms::LenderObject(lender, katana, tanto, seen)),
            lender == arms::Lender::Tanto ? ": the katana's object is not in his things" : "");
    }
    return arms::LenderObject(lender, katana, tanto, seen);
}

// Jin owns a katana (JinArms.h Kit; no_katana.txt says not): the game's katana moves may show it.
bool KatanaOwned() { return arms::Global().Get().kit.katana; }

void CallSolo(uintptr_t gadget, uint64_t key) {
    struct {
        const uint64_t* keys;
        int64_t count;
    } list{&key, 1};
    __try {
        Function<SoloFn>(kSolo)(gadget, &list, true, 0x75, 0, int64_t{-1});
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_failed.store(true);
    }
}

// --- Mushin's dive (docs/MUSHIN.md "The dive strike") ---------------------------------------
// [static, build v1053.9.1110.1020] +0x873320(gadget, {keys, int32 n}*, u8 1, reason, spec,
// int64 mustHold) asks one of the gadget's abilities for its holder ([gadget+0x5A8]) through
// +0xB12630 (the plan and its start, SetMoveState, in the same call). The game asks the perfect
// dodge's dash strike so, with reason 117 and a target spec (vtable +0x12099F0, kind 0 at +0x30,
// the person at +0x38) at the enemy (bouts 71 and 108). The spec is the kind-0 person spec of
// +0x87E490 (as FakeAttack.cpp's): built once, its count pinned (never freed by the game),
// pointed at each target through the person's weak list (+0x8427A0 adds, +0x842890 drops the
// entry (spec+0x28)|1). Its +0x150 (the impact's tick, -14400 none) is "now" during the ask, so
// the game describes the move and plans the enemy's half, as FakeAttack's evaluation does.
constexpr Code kDiveSpecCtor{0x87E490, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x74, 0x24, 0x10, 0x57, 0x48}};
constexpr Code kDiveWeakAdd{0x8427A0, {0x48, 0x89, 0x5C, 0x24, 0x08, 0x57, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x83}};
constexpr Code kDiveWeakDrop{0x842890, {0x4C, 0x8B, 0xCA, 0x48, 0x3B, 0x11, 0x75, 0x08, 0x48, 0xC7, 0x01, 0x00}};
constexpr size_t kDiveSpecSize = 0x160;
using DiveAskFn = uint8_t (*)(uintptr_t gadget, const void* keys, uint8_t now, int reason,
                              uintptr_t spec, int64_t mustHold);
using DiveCtorFn = void (*)(void* spec, uintptr_t person);
using DiveWeakFn = void (*)(uintptr_t list, uintptr_t entry);
alignas(16) uint8_t g_diveSpec[kDiveSpecSize];
bool g_diveSpecBuilt = false;  // the camera update's own
uintptr_t g_diveSpecTarget = 0;
int g_diveCode = -1;           // -1 not checked, 0 other bytes, 1 ready

bool DiveCode() {
    if (g_diveCode < 0) {
        bool same = true;
        for (const Code* code : {&kSolo, &kDiveSpecCtor, &kDiveWeakAdd, &kDiveWeakDrop}) {
            same = same && std::memcmp(reinterpret_cast<const void*>(g_base + code->offset),
                                       code->bytes, sizeof(code->bytes)) == 0;
        }
        g_diveCode = same ? 1 : 0;
        Log(same ? "%s: the dive: the game's ability ask (+0x%X) and target spec (+0x%X) found"
                 : "%s: the dive: NOT this game's ability ask (+0x%X) or target spec (+0x%X): "
                   "the strike is X",
            mushin::kName, static_cast<unsigned>(kSolo.offset),
            static_cast<unsigned>(kDiveSpecCtor.offset));
    }
    return g_diveCode == 1;
}

// No C++ objects here (__try). Points the dive's spec at `foe` (building it the first time).
bool PointDiveSpec(uintptr_t foe) {
    __try {
        const uintptr_t entry = (reinterpret_cast<uintptr_t>(g_diveSpec) + 0x28) | 1;
        if (!g_diveSpecBuilt) {
            Function<DiveCtorFn>(kDiveSpecCtor)(g_diveSpec, foe);
            *reinterpret_cast<uint32_t*>(g_diveSpec + 8) = 0x10000000;  // never released
            g_diveSpecBuilt = true;
            g_diveSpecTarget = foe;
        } else if (g_diveSpecTarget != foe ||
                   *reinterpret_cast<uintptr_t*>(g_diveSpec + 0x38) != foe) {
            uintptr_t* object = reinterpret_cast<uintptr_t*>(g_diveSpec + 0x38);
            if (*object) {
                Function<DiveWeakFn>(kDiveWeakDrop)(*object + 0x10, entry);
            }
            *reinterpret_cast<int32_t*>(g_diveSpec + 0x30) = 0;  // kind: a person
            *object = foe;
            Function<DiveWeakFn>(kDiveWeakAdd)(foe + 0x10, entry);
            g_diveSpecTarget = foe;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// No C++ objects here (__try). The ask itself, with `reason` (Mushin.h kDiveReason: 123, by
// its key; kDiveReasonDodge: 117, the perfect dodge's); -1 if it threw, else its answer (0, 1).
int CallDiveAsk(uintptr_t katana, uint64_t key, int reason) {
    const uint64_t keys[1] = {key};
    struct {
        const uint64_t* keys;
        int32_t count;
        int32_t pad;
    } list{keys, 1, 0};
    int32_t* due = reinterpret_cast<int32_t*>(g_diveSpec + 0x150);
    int answer = -1;
    __try {
        int32_t now = 0;
        std::memcpy(&now, reinterpret_cast<const void*>(g_base + kGameClock), sizeof(now));
        *due = now + 1;  // so the game describes the move (FakeAttack.cpp Plan)
        answer = Function<DiveAskFn>(kSolo)(katana, &list, 1, reason,
                                            reinterpret_cast<uintptr_t>(g_diveSpec),
                                            int64_t{-1}) != 0;
        *due = -14400;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        answer = -1;
    }
    if (answer > 0) inputpath::NoteDirect();  // the 10 s line's count (xr/InputPath.h)
    return answer;
}

// No C++ objects here (__try). The ask with no target spec, as the game's own D-pad presses
// make it (the horse call: spec 0, DirectAsk.h); -1 if it threw, else its answer (0, 1).
int CallPlainAsk(uintptr_t thing, uint64_t key, int reason, uint8_t now = 1) {
    const uint64_t keys[1] = {key};
    struct {
        const uint64_t* keys;
        int32_t count;
        int32_t pad;
    } list{keys, 1, 0};
    int answer = -1;
    __try {
        answer = Function<DiveAskFn>(kSolo)(thing, &list, now, reason, 0, int64_t{-1}) != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        answer = -1;
    }
    if (answer > 0) inputpath::NoteDirect();  // the 10 s line's count (xr/InputPath.h)
    return answer;
}

// The key of the katana's current move ([katana+0x5E8], the evaluator's "current"), or 0: what
// the reason-117 ask leads on from (Mushin.h kDiveReason).
uint64_t KatanaMoveKey(uintptr_t katana) {
    uintptr_t node = 0;
    uint64_t key = 0;
    if (!katana || !ReadValue(katana + 0x5E8, &node) || !ReadValue(node, &key)) {
        return 0;
    }
    return key;
}

// The camera update: asks Jin's katana for the dive at `target`, with reason 123 (by its key)
// and, if the game says no, 117 (the perfect dodge's). False if it could not be asked.
// `yesReason`: the reason the game said yes to (0: no to both); `current`: the katana's
// current move as it was asked (KatanaMoveKey).
bool AskDive(uintptr_t jin, uintptr_t target, uint64_t key, const char** why, bool* yes,
             int* yesReason = nullptr, uint64_t* current = nullptr) {
    *why = nullptr;
    *yes = false;
    if (yesReason) *yesReason = 0;
    if (!DiveCode()) {
        *why = "the game's code is not as expected";
        return false;
    }
    const uintptr_t katana = FindKatana(jin);
    if (!katana) {
        *why = "Jin's katana is not known";
        return false;
    }
    if (!PointDiveSpec(target)) {
        *why = "the target spec could not be made";
        g_diveCode = 0;
        return false;
    }
    if (current) *current = KatanaMoveKey(katana);
    for (const int reason : {mushin::kDiveReason, mushin::kDiveReasonDodge}) {
        const int answer = CallDiveAsk(katana, key, reason);
        if (answer < 0) {
            *why = "the ask threw (the dive is off until the game restarts)";
            g_diveCode = 0;
            return false;
        }
        if (answer != 0) {
            *yes = true;
            if (yesReason) *yesReason = reason;
            break;
        }
    }
    return true;
}

bool SoloReactingNow(uintptr_t foe) {
    const uint64_t now = GetTickCount64();
    for (int i = 0; i < kReacting; ++i) {
        if (g_reactingFoe[i].load(std::memory_order_relaxed) == foe &&
            now - g_reactingTick[i].load(std::memory_order_relaxed) < 1200) {
            return true;
        }
    }
    return false;
}

void PlaySolo(uintptr_t foe) {
    if (!g_soloOn.load(std::memory_order_relaxed) || !g_soloReady.load(std::memory_order_relaxed)) {
        return;
    }
    int archetype = -1, dead = 1;
    if (!ReadValue(foe + 0x3E84, &archetype) || !ReadValue(foe + 0x3DFC, &dead) || dead != 0) {
        return;
    }
    SoloKey use;
    {
        std::lock_guard lock(g_soloMutex);
        for (const SoloKey& k : g_soloKeys) {
            if (k.tick && k.archetype == archetype && k.tick > use.tick) {
                use = k;
            }
        }
    }
    static int logged = 0;
    if (!use.tick) {
        if (logged++ < 60) {
            Log("guard: solo: no reaction of class %d seen yet (fight one with X first)", archetype);
        }
        return;
    }
    const uintptr_t gadget = GadgetOfType(foe, use.gadgetType);
    if (!gadget) {
        if (logged++ < 60) {
            Log("guard: solo: %llX (class %d) has no gadget of type %d",
                static_cast<unsigned long long>(foe), archetype, use.gadgetType);
        }
        return;
    }
    CallSolo(gadget, use.key);
    const uint32_t i = g_reactingNext.fetch_add(1) % kReacting;
    g_reactingFoe[i].store(foe, std::memory_order_relaxed);
    g_reactingTick[i].store(GetTickCount64(), std::memory_order_relaxed);
    if (logged++ < 60) {
        Log("guard: solo: %llX (class %d) told to play reaction %016llX",
            static_cast<unsigned long long>(foe), archetype, static_cast<unsigned long long>(use.key));
    }
}

std::atomic<bool> g_browseOn{false};

// A melee weapon of `person` with ability rows: the first gadget with any.
uintptr_t MeleeGadget(uintptr_t person, uintptr_t* def, int* rows) {
    uintptr_t holder = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems) {
        return 0;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0, vt = 0, d = 0, table = 0;
        int32_t n = 0;
        if (ReadValue(items + i * sizeof(item), &item) && ReadValue(item, &vt) &&
            vt == g_base + kWeaponVtable && ReadValue(item + 0x28, &d) &&
            ReadValue(d + 0x350, &table) && ReadValue(d + 0x358, &n) && table && n > 0 &&
            n < 4096) {
            *def = d;
            *rows = n;
            return item;
        }
    }
    return 0;
}

void Browse(uintptr_t foe) {
    int archetype = -1, dead = 1;
    if (!ReadValue(foe + 0x3E84, &archetype) || !ReadValue(foe + 0x3DFC, &dead) || dead != 0 ||
        archetype < 0 || archetype >= 256) {
        return;
    }
    uintptr_t def = 0, table = 0;
    int rows = 0;
    const uintptr_t gadget = MeleeGadget(foe, &def, &rows);
    if (!gadget || !ReadValue(def + 0x350, &table)) {
        Log("guard: browse: %llX (class %d) has no melee weapon with abilities",
            static_cast<unsigned long long>(foe), archetype);
        return;
    }
    static int next[256] = {};
    const int row = next[archetype] % rows;
    next[archetype] = row + 1;
    uint64_t key = 0;
    if (!ReadValue(table + static_cast<uintptr_t>(row) * 0xE0, &key)) {
        return;
    }
    int type = -1;
    TypeOf(gadget, &type);
    CallSolo(gadget, key);
    const uint32_t i = g_reactingNext.fetch_add(1) % kReacting;
    g_reactingFoe[i].store(foe, std::memory_order_relaxed);
    g_reactingTick[i].store(GetTickCount64(), std::memory_order_relaxed);
    Log("guard: browse: class %d (%llX, gadget type %d) plays ability %d of %d, key %016llX",
        archetype, static_cast<unsigned long long>(foe), type, row, rows,
        static_cast<unsigned long long>(key));
}

// Tell one enemy that Jin's swing is coming at him.
void Warn(uintptr_t foe, uintptr_t jin, int kind) {
    uintptr_t holder = 0;
    int reaction = -1, state = -1, now = 0;
    if (!ReadValue(foe + kHolder, &holder) || holder < 0x10000 ||
        !ReadValue(holder + 0x56C, &reaction) || reaction != -1) {
        return;  // already reacting
    }
    reaction = TestDodge(holder, jin, kind);
    ReadValue(holder + 0x500, &state);
    ReadValue(g_base + kGameClock, &now);
    static int logged = 0;
    if (logged++ < 60) {
        Log("guard: warn %llX (state %d): reaction %d", static_cast<unsigned long long>(foe), state,
            reaction);
    }
    if (reaction < 0) {
        return;
    }
    __try {
        *reinterpret_cast<volatile int*>(holder + 0x564) = now;
        *reinterpret_cast<volatile int*>(holder + 0x56C) = reaction;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return;
    }
    if (state == 2) {
        React(holder, reaction);
    }
}

// The tip of the drawn blade in the world and its velocity (cm/s), from distinct images (a
// stereo pair's second image is the first's again): how fast it comes toward a foe.
struct TipTrack {
    bool known = false;
    float at[3] = {};
    float velocity[3] = {};
    LARGE_INTEGER time{};
};
TipTrack g_tip;

void TrackTip(const float tip[3]) {
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const double since =
        g_tip.known && frequency.QuadPart != 0
            ? static_cast<double>(time.QuadPart - g_tip.time.QuadPart) / static_cast<double>(frequency.QuadPart)
            : 1.0;
    const float d[3] = {tip[0] - g_tip.at[0], tip[1] - g_tip.at[1], tip[2] - g_tip.at[2]};
    const float moved = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (!g_tip.known || !(since > 0.0) || since > swing::kGap || !std::isfinite(moved)) {
        g_tip.known = std::isfinite(tip[0] + tip[1] + tip[2]);
        std::memcpy(g_tip.at, tip, sizeof(g_tip.at));
        std::memset(g_tip.velocity, 0, sizeof(g_tip.velocity));
        g_tip.time = time;
        return;
    }
    if (moved < 0.01f) {
        return;  // the same image again: the velocity stays
    }
    const float seconds = static_cast<float>(since);
    const bool jump = moved > swing::kFarthest || moved / seconds > swing::kFastest;
    for (int k = 0; k < 3; ++k) {
        g_tip.velocity[k] = jump ? 0.0f : d[k] / seconds;
    }
    std::memcpy(g_tip.at, tip, sizeof(g_tip.at));
    g_tip.time = time;
}

// The swing's target sources (g_foes) also take the world's list (debugtools::AllFoesNear,
// AllFoes.h): every living hostile person near Jin, aware of him or not. Before, they came
// only from the damage function and the attack windows, and in the intro's beach fight
// (bout 160) the scripted Mongols that had not hit Jin or been hit were in none of them: the
// aim and the fake attack's tell did not know them. Every kFeedMs, the nearest kFeedMost
// within kFeedReach, the nearest noted last so it stays longest in the ring.
constexpr uint64_t kFeedMs = 300;
constexpr int kFeedMost = 8;
constexpr float kFeedReach = 900.0f;  // cm: twice the aim's reach
void FeedFoes(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kFeedMs) {
        return;
    }
    last = now;
    static debugtools::NearFoe listed[32];
    const int n = debugtools::AllFoesNear(listed, 32, kFeedReach, nullptr);
    int order[32];
    float cm[32];
    for (int i = 0; i < n; ++i) {
        order[i] = i;
        cm[i] = std::hypot(listed[i].dx, listed[i].dy);
    }
    // The farthest first, so the nearest are noted last.
    for (int i = 1; i < n; ++i) {
        for (int k = i; k > 0 && cm[order[k - 1]] < cm[order[k]]; --k) {
            const int t = order[k];
            order[k] = order[k - 1];
            order[k - 1] = t;
        }
    }
    for (int i = n > kFeedMost ? n - kFeedMost : 0; i < n; ++i) {
        NoteFoe(listed[order[i]].who);
    }
}

// Telling enemies of a VR swing (the combat arbiter, CombatArbiter.h, bout 93): once in each
// swing, at the first moment its tip comes toward a living foe in reach and in the cone where
// the player looks (arbiter::kApproachSpeed toward his chest), and not within
// arbiter::kAnnounceGapMs of the last swing told unless that one met somebody. Then, for the
// foes it comes toward: the captured and solo reactions, the evade or the warning, the aim (the
// nearest becomes Jin's attack target, as X does, bout 45), the browse, and the fake attack
// (its ring entries, meeting them when the approach says; no pair: that waits for the contact,
// fakeattack::DeflectAtContact). Before, all of it went out at the swing's start, with the
// wind-up. `tip` is the blade's tip in the world.
void Aim(uintptr_t jin, uint64_t now, bool twoHands, const float tip[3]) {
    uintptr_t holder = 0;
    if (!ReadValue(jin + kHolder, &holder) || holder < 0x10000) {
        return;
    }
    const uintptr_t slot = holder + kAttackTarget;
    uintptr_t current = 0;
    ReadValue(slot, &current);
    if (g_aimed && (now - g_aimedTick > kAimMs || !g_aimOn.load(std::memory_order_relaxed))) {
        if (current == g_aimed) {
            WriteTarget(slot, 0);
            current = 0;
        }
        g_aimed = 0;
    }
    const bool active = g_swing.active();
    const bool started = active && !g_wasActive;
    if (!active && g_wasActive) {
        arbiter::OnSwingEnd();
    }
    g_wasActive = active;
    // What is in the hands, and who has his body, decide whether this swing makes enemies
    // react at all (the combat arbiter). Real hits keep their own rules (Meet).
    if (started) {
        g_fightThisSwing = arbiter::OnSwingStart(g_swing.number());
        g_toldThisSwing = false;
        g_toldHeavy = false;
        g_toldCount = 0;
    }
    const bool fight = active && g_fightThisSwing;
    TrackTip(tip);
    // The swing's word, light or heavy (HeavySwing.h), kept for the whole of it: its line, the
    // fake attack's key, and what it does where it meets somebody.
    if (g_heavy.Update(g_swing.number(), active, g_swing.peak(), g_swing.swept(), g_swing.hand(),
                       twoHands, g_swing.thrust()) &&
        g_heavyOn.load(std::memory_order_relaxed)) {
        const heavy::Verdict& v = g_heavy.verdict();
        if (fight) {
            arbiter::NoteHeavy(v.peak, v.swept, v.twoHands);
        }
        static int logged = 0;
        if (logged++ < 200) {
            char words[96];
            HeavyWords(words, sizeof(words));
            Log("combat: swing %u is heavy (%s): Jin's heavy attack%s", g_swing.number(), words,
                fight ? "" : ", but it does not fight (the combat arbiter)");
        }
    }
    // fake_attack.txt: Jin's light opener, or his heavy attack for a heavy swing (HeavySwing.h),
    // at the foes the tip comes toward. A swing told as the light one that has become heavy,
    // before its blade met anybody, is told again as the heavy one.
    fakeattack::Update(active);
    if (fight && fakeattack::On() && g_toldCount > 0 &&
        heavy::Retell(g_toldThisSwing, g_toldHeavy, HeavyNow(), g_metSwing == g_swing.number())) {
        g_toldHeavy = true;  // once, whatever comes of it
        const uint64_t left = g_toldImpactMs > now ? g_toldImpactMs - now : 0;
        const float seconds = std::fmin(arbiter::kImpactLatest,
                                        std::fmax(arbiter::kImpactSoonest,
                                                  static_cast<float>(left) / 1000.0f));
        char words[96];
        HeavyWords(words, sizeof(words));
        const bool retold = fakeattack::Begin(jin, FindKatana(jin), g_toldFoes, g_toldCount,
                                              heavy::kHeavyKey, seconds, words);
        static int logged = 0;
        if (logged++ < 80) {
            Log("fake attack: swing %u became heavy after it was told: %s", g_swing.number(),
                retold ? "told again as Jin's heavy attack" : "telling it again FAILED");
        }
    }
    if ((!g_aimOn.load(std::memory_order_relaxed) && !g_pairOn.load(std::memory_order_relaxed) &&
         !g_soloOn.load(std::memory_order_relaxed) && !g_browseOn.load(std::memory_order_relaxed) &&
         !fakeattack::On()) ||
        !fight || g_toldThisSwing) {
        return;
    }
    float at[3] = {};
    if (!Read(jin + 0x180, at, sizeof(at))) {
        return;
    }
    const bool gazeKnown = now - g_gazeTick.load(std::memory_order_relaxed) < 500;
    const float gaze = g_gaze.load(std::memory_order_relaxed);
    const float look[2] = {std::cos(gaze), std::sin(gaze)};
    // The foes in reach and in the cone that the tip comes toward, the nearest first.
    struct Toward {
        uintptr_t foe;
        float cm;        // from Jin
        float chest;     // from the tip to his chest
        float approach;  // cm/s
    };
    Toward toward[kFoes];
    int count = 0;
    const guardstagger::Config stagger = StaggerNow();
    for (auto& f : g_foes) {
        const uintptr_t foe = f.load(std::memory_order_relaxed);
        uintptr_t vt = 0;
        float there[3] = {}, health[2] = {};
        if (!foe || !ReadValue(foe, &vt) || vt != g_base + kPersonVtable ||
            !Read(foe + 0x180, there, sizeof(there)) || !Read(foe + 0x1970, health, sizeof(health)) ||
            !(health[1] > 0.0f) || IsAlly(foe)) {
            continue;
        }
        const float d[3] = {there[0] - at[0], there[1] - at[1], there[2] - at[2]};
        const float cm = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        const float flat = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        const bool inCone = !gazeKnown || flat < 1.0f ||
                            (d[0] * look[0] + d[1] * look[1]) / flat >= kConeCos;
        if (!(cm < kAimReach) || !inCone) {
            continue;
        }
        const float chest[3] = {there[0], there[1], there[2] + arbiter::kChestHeight};
        const float approach = arbiter::ApproachSpeed(tip, g_tip.velocity, chest);
        if (!(approach >= arbiter::kApproachSpeed)) {
            continue;
        }
        // guard_stagger.txt: a shield bearer reads only some swings, and nobody reads one while
        // his guard is knocked down. Not told, he raises no guard for it.
        if (stagger.on && !ReadsSwing(stagger, foe, now)) {
            continue;
        }
        const float c[3] = {chest[0] - tip[0], chest[1] - tip[1], chest[2] - tip[2]};
        Toward t{foe, cm, std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2]), approach};
        int i = count++;
        for (; i > 0 && toward[i - 1].cm > t.cm; --i) {
            toward[i] = toward[i - 1];
        }
        toward[i] = t;
    }
    // None yet: keep looking while the swing lasts. Too soon after the last swing told: the
    // same (a wind-up and its cut were two swings, bout 93).
    if (count == 0 || !arbiter::MayAnnounce()) {
        return;
    }
    g_toldThisSwing = true;
    const int told = count < fakeattack::kMostFoes ? count : fakeattack::kMostFoes;
    arbiter::NoteAnnounced(told);
    // enemy_react.txt (EnemyAIReact.h): the foes whose answer is the mod's sidestep are not told the
    // swing, so the game's AI starts no guard of its own beside the dodge (the owner, 2026-12-18:
    // "I hit enemies and hear them guard but reaction is dodge").
    bool sidestepped[kFoes] = {};
    for (int i = 0; i < count; ++i) {
        const uintptr_t foe = toward[i].foe;
        // pair_react.txt's captured block is a pair with Jin: none in Mushin (after bout 220).
        if (!mushin::Active()) {
            PlayReaction(foe, jin);
        }
        PlaySolo(foe);
        // Once per swing, as X announces its attack once (bout 74: a warning every 350 ms of a
        // swing, every answer "no reaction", and their state machine "grinding").
        // enemy_dodge.txt: the evade class asks the game and, when it says no, may evade anyway
        // (EnemyDodge.h); then the warning is not needed.
        uintptr_t holder = 0;
        // Nor does the one the air dash flies at (bout 371: the dash's own 16 m/s told him, and he
        // stepped out of the strike).
        const bool dashedAt = airdash::Live().target.load(std::memory_order_relaxed) == foe;
        // Nor anybody in a perfect's slow motion: the counter is the player's.
        bool evaded = false;
        if (enemyai::react::On()) {
            // EnemyAI's React part: his one answer for this swing (guard, dodge, soft parry, none);
            // EnemyDodge plays the dodge it chose, with no roll of its own.
            const enemyai::react::Answer answer =
                enemyai::react::AtSwing(foe, jin, g_swing.number(), tip, g_tip.velocity, dashedAt || PerfectSlowed());
            evaded = answer == enemyai::react::Answer::Dodge && enemydodge::On() &&
                     ReadValue(foe + kHolder, &holder) &&
                     enemydodge::OnSwing(foe, holder, jin, twoHands ? 3 : 0, tip, g_tip.velocity, true);
            sidestepped[i] = evaded;
        } else {
            evaded = !dashedAt && !PerfectSlowed() && enemydodge::On() && ReadValue(foe + kHolder, &holder) &&
                     enemydodge::OnSwing(foe, holder, jin, twoHands ? 3 : 0, tip, g_tip.velocity);
        }
        if (!evaded && g_dodgeReady.load(std::memory_order_relaxed) &&
            g_aimOn.load(std::memory_order_relaxed)) {
            Warn(foe, jin, twoHands ? 3 : 0);
        }
    }
    if (fakeattack::On()) {
        uintptr_t coned[fakeattack::kMostFoes] = {};
        int conedCount = 0;
        for (int i = 0; i < count && conedCount < fakeattack::kMostFoes; ++i) {
            if (!sidestepped[i]) {
                coned[conedCount++] = toward[i].foe;
            }
        }
        const bool heavyNow = HeavyNow();
        char words[96] = "";
        if (heavyNow) {
            HeavyWords(words, sizeof(words));
        }
        const float seconds = arbiter::ImpactSeconds(toward[0].chest, toward[0].approach);
        if (conedCount > 0 &&
            fakeattack::Begin(jin, FindKatana(jin), coned, conedCount, heavy::KeyFor(heavyNow), seconds,
                              heavyNow ? words : nullptr)) {
            std::memcpy(g_toldFoes, coned, sizeof(g_toldFoes));
            g_toldCount = conedCount;
            g_toldHeavy = heavyNow;
            g_toldImpactMs = now + static_cast<uint64_t>(seconds * 1000.0f);
        }
    }
    const uintptr_t best = toward[0].foe;
    if (g_browseOn.load(std::memory_order_relaxed)) {
        Browse(best);
    }
    if (g_aimOn.load(std::memory_order_relaxed) && (!current || current == g_aimed) &&
        WriteTarget(slot, best)) {
        static int logged = 0;
        if (logged++ < 40) {
            Log("guard: aim: swing at %llX (%.0f cm) is Jin's attack target now",
                static_cast<unsigned long long>(best), toward[0].cm);
        }
        g_aimed = best;
        g_aimedTick = now;
    }
    static int toldLogged = 0;
    if (toldLogged++ < 80) {
        Log("combat: swing %u told: its tip comes toward %llX at %.0f cm/s (%.0f cm from his chest, "
            "%.0f cm from Jin), %d foe(s), %s",
            g_swing.number(), static_cast<unsigned long long>(best), toward[0].approach,
            toward[0].chest, toward[0].cm, told, HeavyNow() ? "heavy" : "light");
    }
}
// The attack lunge (lunge.txt, Lunge.h): each melee swing of the player's (the held blade's main
// track, each fist's punch, the held scabbard's blow) asks RoomMove for a soft push of Jin
// toward the enemy he is engaged with: his attack target (the census's TARGET, which Aim also
// sets), else the nearest foe in the gaze cone, else along the gaze. Never with the bow in the
// hand, nor within lunge::kAfterGuardMs of a guard press. One ray ahead for a wall (CastSolid
// here, or a deferred one an image later as the launch's). The camera update only.
lunge::Trigger g_lungeTrigger;
uint32_t g_lungeRayPosted = 0;
uint32_t g_lungeRayNext = 0;
ULONGLONG g_lungeRayTick = 0;
lunge::Source g_lungeRaySource = lunge::Source::Blade;
uint32_t g_lungeRayNumber = 0;
uint64_t g_lungeRayTarget = 0;
float g_lungeRayTargetAt[2] = {};

// A living enemy (not an ally) and his place, or false.
bool LungeFoe(uintptr_t foe, float at[3]) {
    uintptr_t vt = 0;
    float health[2] = {};
    return foe && ReadValue(foe, &vt) && vt == g_base + kPersonVtable && Read(foe + 0x180, at, 12) &&
           Read(foe + 0x1970, health, sizeof(health)) && health[1] > 0.0f && !IsAlly(foe);
}

// The deferred wall ray's answer, when it has come: a hit on the target himself is no wall.
void LungeTakeRay() {
    static raybatch::Answer<groundray::BladeHit> answer;
    if (!g_lungeRayPosted) {
        return;
    }
    if (!groundray::TakeBlade(g_lungeRayPosted, &answer)) {
        if (GetTickCount64() - g_lungeRayTick > 500) {
            g_lungeRayPosted = 0;  // never answered (RayBatch.h drops the oldest)
        }
        return;
    }
    g_lungeRayPosted = 0;
    if (answer.count > 0 && answer.hit[0]) {
        const float* at = answer.blade[0].at;
        const float d[2] = {at[0] - g_lungeRayTargetAt[0], at[1] - g_lungeRayTargetAt[1]};
        if (!g_lungeRayTarget || std::hypot(d[0], d[1]) > 70.0f) {
            roommove::LungeWall(g_lungeRaySource, g_lungeRayNumber, at);
        }
    }
}

void LungeSwing(uintptr_t jin, uintptr_t ignore, lunge::Source source, uint32_t number, bool active,
                float peak) {
    LungeTakeRay();
    if (!jin) {
        return;
    }
    const lunge::Config c = attacklunge::Settings();
    if (!c.on || xr::BowGripHeld()) {
        return;
    }
    const ULONGLONG nowTick = GetTickCount64();
    const unsigned long long guarded = input::LastGuardPress();
    if (active && guarded && nowTick - guarded < lunge::kAfterGuardMs && !PerfectOpen()) {
        return;  // the blade or the arm on its way to a block
    }
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const double now = static_cast<double>(time.QuadPart) / static_cast<double>(frequency.QuadPart);
    const lunge::Ask ask = g_lungeTrigger.Update(source, number, active, peak, now, c);
    if (ask.act == lunge::Act::Raise) {
        roommove::LungeRaise(source, number, ask.distance, ask.seconds, ask.speed);
        return;
    }
    if (ask.act != lunge::Act::Begin) {
        return;
    }
    float at[3] = {};
    if (!Read(jin + 0x180, at, sizeof(at))) {
        return;
    }
    // His attack target, and the foes near (FeedFoes).
    uintptr_t holder = 0, engaged = 0;
    float engagedAt[3] = {};
    if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
        ReadValue(holder + kAttackTarget, &engaged);
    }
    if (engaged && !LungeFoe(engaged, engagedAt)) {
        engaged = 0;
    }
    lunge::Foe foes[kFoes];
    int n = 0;
    for (auto& f : g_foes) {
        const uintptr_t foe = f.load(std::memory_order_relaxed);
        float there[3];
        bool twice = false;
        for (int i = 0; i < n; ++i) twice = twice || foes[i].who == foe;
        if (twice || foe == engaged || !LungeFoe(foe, there)) {
            continue;
        }
        foes[n].who = foe;
        foes[n].at[0] = there[0];
        foes[n].at[1] = there[1];
        ++n;
    }
    float gaze = 0.0f;
    const bool gazeKnown = Gaze(&gaze);
    const lunge::Aim aim = lunge::Choose(at, gazeKnown, gaze, engaged, engaged ? engagedAt : nullptr,
                                         foes, n, c, lunge::IsFist(source));
    static int logged = 0;
    if (aim.toward == lunge::Toward::None) {
        // A fist with no enemy in reach is just a hand moving: not said (it would fill the log).
        if (!lunge::IsFist(source) && logged++ < 200) {
            Log("lunge: %s %u (%.0f cm/s) -> none: no target and no gaze",
                lunge::SourceName(source), number, peak);
        }
        return;
    }
    const float stopShort = lunge::StopShort(c, source);
    if (aim.who && aim.gap <= stopShort) {
        if (logged++ < 200) {
            Log("lunge: %s %u (%.0f cm/s) -> none: %llX is already %.2f m away (stop_short %.2f m)",
                lunge::SourceName(source), number, peak, static_cast<unsigned long long>(aim.who),
                aim.gap / 100.0f, stopShort / 100.0f);
        }
        return;
    }
    lunge::Request r;
    r.aim = aim;
    r.source = source;
    r.number = number;
    r.speed = peak;
    r.distance = ask.distance;
    r.seconds = ask.seconds;
    r.stopShort = stopShort;
    roommove::Lunge(r);
    // The wall ahead: the whole push's length (c.most) at once, so that a raise is covered too.
    float from[3], to[3];
    lunge::WallRay(at, aim.way, c.most, from, to);
    if (groundray::CanCast()) {
        float hit[3], normal[3];
        int surface = -1;
        if (groundray::CastSolid(from, to, ignore, groundray::kSolidFlag, hit, normal, &surface)) {
            roommove::LungeWall(source, number, hit);
        }
    } else if (!g_lungeRayPosted && groundray::CanDefer() && ignore) {
        constexpr float kSkin = 45.0f;  // cm: a deferred ray starts out of his own body
        raybatch::Ask ray;
        ray.id = g_lungeRayPosted = 0x10000000u | (++g_lungeRayNext & 0x0FFFFFFFu);
        ray.count = 1;
        ray.ignore = ignore;
        for (int k = 0; k < 3; ++k) {
            ray.from[0][k] = from[k];
            ray.to[0][k] = to[k];
        }
        ray.from[0][0] += aim.way[0] * kSkin;
        ray.from[0][1] += aim.way[1] * kSkin;
        ray.use[0] = true;
        g_lungeRaySource = source;
        g_lungeRayNumber = number;
        g_lungeRayTarget = aim.who;
        g_lungeRayTargetAt[0] = aim.who ? (aim.who == engaged ? engagedAt[0] : 0.0f) : 0.0f;
        g_lungeRayTargetAt[1] = aim.who ? (aim.who == engaged ? engagedAt[1] : 0.0f) : 0.0f;
        for (int i = 0; i < n; ++i) {
            if (foes[i].who == aim.who) {
                g_lungeRayTargetAt[0] = foes[i].at[0];
                g_lungeRayTargetAt[1] = foes[i].at[1];
            }
        }
        g_lungeRayTick = GetTickCount64();
        groundray::PostBlade(ray);
    }
}

float g_last[swing::kPoints][3] = {};  // in the world
bool g_lastKnown = false;
float g_since = 0.0f;  // s since g_last
uint32_t g_swingNumber = 0;
uint32_t g_attackId = 0;
bool g_twoHands = false;
std::atomic<bool> g_finishers{false};
std::atomic<bool> g_movesFree{true};  // finisher_old_feel.txt turns it off
// How fast each point of the blade goes through the world, with Jin's own run (cm/s): a
// cut while sprinting meets the enemy that much harder, but the swing alone measures it
// against Jin (2026-12-02: cuts while sprinting were not hits). The camera update only.
float g_worldSpeed[swing::kPoints] = {};
float g_worldWas[swing::kPoints][3] = {};
bool g_worldKnown = false;
// The main blade's tip motion in its last image (cm/s, world; NAN until known), under g_lock: the
// Iai Flash's dash-kill reads it for its cut (CutNow).
float g_tipMove[3] = {NAN, NAN, NAN};
float g_run = 0.0f;  // cm/s Jin goes, eased
float g_jinWas[3] = {};
bool g_jinKnown = false;
float Meets(int point) {
    const float own = g_swing.speed(point);
    const float world = point >= 0 && point < swing::kPoints ? g_worldSpeed[point] : 0.0f;
    return std::isfinite(world) ? std::fmax(own, world) : own;
}
// The swing's power where it meets him (DamagePower.h Power: x1 a firm cut at 2500 cm/s, the
// hands and the heavy swing in it), for the guard cut (enemy_guards.txt `cut`).
float GuardPower(int point, bool thrust) {
    damagepower::Swing s;
    s.speed = g_swing.speed(point);
    s.thrust = thrust;
    s.heavy = HeavyNow() && !thrust;
    s.twoHands = g_heavy.number() == g_swing.number() && g_heavy.verdict().twoHands;
    return damagepower::Power(damagepower::Current(), s);
}
// A finisher's X on an enemy who guards is blocked, and so is the hit made after it
// (2026-12-02, bout 16: a shield bearer at 1.5 health took three X presses, two were
// blocked with sparks, and Jin swung at him each time). So no X for a kill on an enemy
// whose guard stopped a swing just now, or after X missed him.
constexpr ULONGLONG kGuardedMs = 1500;
constexpr ULONGLONG kMissedMs = 4000;
// A weapon held near the blade that did not stop the swing no longer keeps X away. It came
// from bout 17, swing 245 (a katana 37 cm away, X "blocked with sparks"), but there the
// mod's LB for a block was down as X went in, so X did nothing (GameMove.h GuardStopsX),
// and the sparks were his next attack meeting Jin's guard. In bout 17 it would also have
// kept X from swing 45 (a katana 26 cm away), which the game finished.
std::atomic<uintptr_t> g_guardedTarget{0};
std::atomic<ULONGLONG> g_guardedAt{0};
std::atomic<uintptr_t> g_missedTarget{0};
std::atomic<ULONGLONG> g_missedAt{0};
bool Lately(const std::atomic<uintptr_t>& who, const std::atomic<ULONGLONG>& when,
            uintptr_t target, ULONGLONG ms) {
    return who.load(std::memory_order_relaxed) == target &&
           GetTickCount64() - when.load(std::memory_order_relaxed) < ms;
}
Hit g_pendingHit;  // under g_moveLock
bool g_pendingKnown = false;
std::atomic<bool> g_damageByHit{false};
std::mutex g_landedLock;
damage::Landed g_landed[16];
unsigned g_landedNext = 0;

void Remember(const damage::Landed& landed) {
    std::lock_guard guard(g_landedLock);
    g_landed[g_landedNext++ % 16] = landed;
}

// Tighter aim for X (bout 68, 08:32:33: X aimed at the swing's enemy, but the game's move
// started at another, and missed): a finisher only when no other living foe Jin fought lately
// is nearer than the swing's enemy in the swing's direction (from Jin to where it hit, within
// kConeCos). Returns that nearer foe, or 0.
uintptr_t NearerInSwing(uintptr_t jin, uintptr_t target, const float hitAt[3], float* apart) {
    float at[3] = {}, there[3] = {};
    if (!jin || !Read(jin + 0x180, at, sizeof(at)) || !Read(target + 0x180, there, sizeof(there))) {
        return 0;
    }
    const float way[2] = {hitAt[0] - at[0], hitAt[1] - at[1]};
    const float wayCm = std::sqrt(way[0] * way[0] + way[1] * way[1]);
    const float targetCm = std::hypot(there[0] - at[0], there[1] - at[1]);
    if (!(wayCm > 1.0f) || !std::isfinite(targetCm)) {
        return 0;
    }
    for (auto& f : g_foes) {
        const uintptr_t foe = f.load(std::memory_order_relaxed);
        uintptr_t vt = 0;
        float place[3] = {}, health[2] = {};
        if (!foe || foe == target || !ReadValue(foe, &vt) || vt != g_base + kPersonVtable ||
            !Read(foe + 0x180, place, sizeof(place)) ||
            !Read(foe + 0x1970, health, sizeof(health)) || !(health[1] > 0.0f)) {
            continue;
        }
        const float d[2] = {place[0] - at[0], place[1] - at[1]};
        const float cm = std::sqrt(d[0] * d[0] + d[1] * d[1]);
        if (cm < targetCm && cm < kAimReach &&
            (cm < 1.0f || (d[0] * way[0] + d[1] * way[1]) / (cm * wayCm) >= kConeCos)) {
            *apart = targetCm - cm;
            return foe;
        }
    }
    return 0;
}

std::atomic<uint64_t> g_moveXAt{0};  // when the move's X goes in (the pull waits)
std::atomic<uintptr_t> g_finishTarget{0};
constexpr unsigned kFinisherPressMs = 150;
// The tanto (SetTanto, Tanto.h): the pose's last feed, and when it came.
std::mutex g_tantoLock;
TantoFeed g_tanto;
uint64_t g_tantoTick = 0;
// The same, lock-free, for the game's evaluate hook (RightHandNow): when the pose last fed the
// tanto, when the tanto was last in the hand, and when a blade (the katana or the tanto) was.
std::atomic<uint64_t> g_tantoFedAt{0};
std::atomic<uint64_t> g_tantoHeldAt{0};
std::atomic<uint64_t> g_bladeHeldAt{0};
// A held scabbard (SetScabbard, Scabbard.h): the pose's last feed, and when it came.
std::mutex g_scabbardLock;
ScabbardFeed g_scabbard;
uint64_t g_scabbardTick = 0;
// A held shield (SetShield, ShieldGuard.h): the pose's last feed, and when it came.
// By its side (2026-12-17): one in each hand, each guards its own.
std::mutex g_shieldLock;
ShieldFeed g_shield[2];
uint64_t g_shieldTick[2] = {};
// And the one in a HAND alone (`held`), for the shield bash (ShieldBash.h): when it came, its own
// time (QPC seconds) and number, so each feed is followed once. With one in each hand the
// right one bashes (both guard).
ShieldFeed g_heldShield[2];
uint64_t g_heldShieldTick[2] = {};
double g_heldShieldTime[2] = {};
uint32_t g_heldShieldNumber = 0;
uint32_t g_heldShieldOf[2] = {};  // each one's last number
// The bare hands (SetFists, Unarmed.h, hand_to_hand.txt): the pose's last feed, when it came
// (GetTickCount64), its own time (QPC seconds) and number, so each feed is followed once.
std::mutex g_fistLock;
FistFeed g_fists;
uint64_t g_fistTick = 0;
double g_fistTime = 0.0;
uint32_t g_fistNumber = 0;
// The parry kick (ParryKick.h, parry_kick.txt, SetParryKick): its settings, and the man it just
// kicked, whom the swing's own punch then leaves alone (once: the kick is the swing's hit).
std::mutex g_parryKickLock;
parrykick::Settings g_parryKick;
std::atomic<uintptr_t> g_kickedFoe{0};
std::atomic<uint64_t> g_kickedTick{0};
constexpr uint64_t kKickedNoPunchMs = 400;
float TantoDamage() {
    std::lock_guard guard(g_tantoLock);
    return g_tanto.config.damage;
}
float TantoStab() {
    std::lock_guard guard(g_tantoLock);
    return g_tanto.config.stab;
}
tanto::Button TantoButton() {
    std::lock_guard guard(g_tantoLock);
    return g_tanto.config.button;
}
// The game's move that Jin is handed to (GameMove.h). Updated by Update; read anywhere.
std::mutex g_moveLock;
gamemove::GameMove g_move;
std::atomic<bool> g_moving{false};
// An end-suffering's X takes Jin's body only once the game starts it (bout 79: three X
// presses with no prompt were whiffs that took his body).
std::atomic<bool> g_moveActed{false};
std::atomic<bool> g_moveIsEndSuffering{false};
std::atomic<bool> g_moveIsMushin{false};  // the move is Mushin's strike (the dive or X)
// The move is the tanto impale's (TantoImpale.h: its dive, or the X after it): the tanto stays in
// the hand through it (TantoImpaleRunning).
std::atomic<bool> g_moveTanto{false};
std::atomic<bool> g_movePulls{false};
std::atomic<bool> g_moveLanded{false};  // the pull ends there (MovesFree)
// The kind of the move g_moving says runs (the lock break's damage step reads it lock-free).
std::atomic<int> g_moveKindNow{0};
// The kill move really started (KillMoveConfirmed): it landed, or its enemy is in a pair now. Until
// then a hit on Jin means it did not start (his hit reaction, not the move: 2026-12-16 14:48:25).
std::atomic<bool> g_moveConfirmed{false};
std::atomic<float> g_moveJinHealth{0.0f};  // Jin's health as the move's X went in
// `byKeyOnly`: no button if the game does not take the move by its key (the air dash: X in the
// air is the game's jump attack); false then, and nothing is started.
bool StartMove(gamemove::Kind kind, uintptr_t target, const Hit* fallback,
               bool letGoOfLb = false, bool byKeyOnly = false);
bool StartDive(uintptr_t target, const Hit* fallback, const char** why, uint64_t key = 0,
               gamemove::Kind kind = gamemove::Kind::MushinDive, const char* who = nullptr,
               bool window = false);
std::atomic<bool> g_crouched{false};
tantoimpale::Config TantoImpaleConfig();  // tanto_impale.txt (below)
void MushinStrike(uintptr_t target, const Hit* fallback, float plain, const char* how);
// Mushin's strike that missed after Jin's move had started: the player's hit is made this
// late (once his move is over), so that the strike always lands (Mushin.h).
std::atomic<uint64_t> g_lateHitAt{0};
bool g_pendingKills = false;  // under g_moveLock: the strike meant to kill
const char* g_lateHitWho = nullptr;  // under g_moveLock: the move whose missed hit g_lateHitAt makes
// Mushin's dive (Mushin.h StrikeMove::Dive, docs/MUSHIN.md "The dive strike"): the camera
// update's own, under g_moveLock. The ability asked, how often and since when; X goes instead
// (g_diveFallback, after the lock) when the game refused it.
struct DiveAsk {
    bool on = false;          // a dive is the move that runs (Kind::MushinDive)
    uintptr_t target = 0;
    uint64_t key = 0;
    uint64_t firstAt = 0;     // GetTickCount64 of the first ask
    int asks = 0;
    bool started = false;     // Jin's move began after the ask (NoteJinMoveStart)
    uint64_t startedKey = 0;
    uintptr_t startedAt = 0;  // the move's target, as the game started it
    bool askedOk = false;     // the last ask's answer (+0x873320's al)
    int yesReason = 0;        // the reason the game said yes to (Mushin.h kDiveReason), 0 none
    uint64_t katanaMove = 0;  // the katana's current move at the first ask (KatanaMoveKey)
    uint64_t moveTick = 0;    // g_jinMoves before the first ask: any change is a start
    const char* who = nullptr;  // the asker, for the log (Mushin, the dodge counter, ...)
    // Asked in the game's counter window (a perfect dodge's or parry's slow motion): asked on
    // every image until it starts (Mushin.h AskDiveInWindow), X only after (GiveUpStart).
    bool window = false;
    uint64_t slowEndedAt = 0;  // when the slow motion was first seen over, 0 while it lasts
    bool gaveUp = false;       // the window's asks are over
    int64_t actionFirst = -1;  // Jin's action at the first ask
    uint64_t yesAt = 0;        // the first yes (GetTickCount64), 0 none
    float yesScale = NAN;      // the game's time scale then
};
DiveAsk g_dive;
std::atomic<uintptr_t> g_diveFallback{0};  // X on this target now: the dive did not start
// The kind of that X: Mushin's (Kind::Mushin), or the parry's counter for the tanto impale.
std::atomic<int> g_diveFallbackKind{static_cast<int>(gamemove::Kind::Mushin)};
// The tanto's fallback (TantoImpale.h AfterRefusal, DefenseEvents.h): that X is the tanto
// impale's (the tanto kept in the hand), with the mod's own strike behind it when `own`; or the
// mod's own counter strike at once on this target (no X).
std::atomic<bool> g_diveFallbackTanto{false};
std::atomic<bool> g_diveFallbackOwn{false};
std::atomic<uintptr_t> g_tantoOwnStrike{0};
bool g_tantoAskDodge = false;  // the camera update's own: the tanto's ask was in a dodge's window
// Every move Jin starts (the game's thread, HitLog.cpp OnMoveState), and the game's own hits by
// him (OnDamage): what the dive and the landing of a game's move are judged by.
std::atomic<uint64_t> g_jinMoves{0};  // how many moves Jin started (a count)
std::atomic<uint64_t> g_jinMoveKey{0};
std::atomic<uintptr_t> g_jinMoveTarget{0};
std::atomic<uint64_t> g_jinMoveTick{0};  // GetTickCount64 of the last (NoteJinMoveStart)
std::atomic<uint64_t> g_gameHitTick{0};
std::atomic<uintptr_t> g_gameHitTarget{0};
uintptr_t g_followed = 0;  // its health is logged a little later
const char* g_followedKind = nullptr;  // an animal's kind, or null for a person
float g_before = 0.0f;
ULONGLONG g_followTick = 0;
double g_slowest = 0.0;  // microseconds
ULONGLONG g_slowTick = 0;

// The last flick or poke that Meet refused in a swing, said when the swing ends with no hit or
// guard. Meet says only the first in each half second, and for a thrust that is when the long
// reach first finds him: in bouts 80 to 104, 7 of the 9 pokes that were not the ends of cuts
// were 45 to 95 cm short of him then, and how near they got before they ended was not known.
struct Refused {
    uint32_t swing = 0;  // 0: none
    bool poke = false;
    float swept = 0.0f;
    float hand = 0.0f;
    float travel = 0.0f;
    float thrustHand = 0.0f;
    float deep = 0.0f;
    float deepest = 0.0f;
    float needed = 0.0f;
};
Refused g_refused;  // g_metSwing (above): the last swing that hit someone, or that a guard stopped

void NoteRefused(float deep, float run) {
    if (g_refused.swing != g_swing.number()) {
        g_refused = {};
        g_refused.swing = g_swing.number();
        g_refused.deepest = deep;
    }
    g_refused.poke = g_swing.thrust();
    g_refused.swept = g_swing.swept();
    g_refused.hand = g_swing.hand();
    g_refused.travel = g_swing.travel();
    g_refused.thrustHand = g_swing.thrustHand();
    g_refused.deep = deep;
    g_refused.deepest = std::fmax(g_refused.deepest, deep);
    g_refused.needed = swing::CutNeeded(run);
}

// Once the swing is over. Only what went forward, or ended as a poke: those are the thrusts.
void SayRefused() {
    if (!g_refused.swing || (g_swing.active() && g_swing.number() == g_refused.swing)) {
        return;
    }
    const Refused& r = g_refused;
    if (g_metSwing != r.swing && (r.poke || r.travel > 0.0f)) {
        Log("real hit: swing %u ended with no hit, last only a %s (%.0f cm swept, %.0f by the "
            "hand, %.0f forward with %.0f by the hand, %.0f deep, %.0f at most; %.0f needed; a "
            "thrust needs %.0f forward with %.0f by the hand, and its tip within %.0f cm of him)",
            r.swing, r.poke ? "poke" : "flick", r.swept, r.hand, r.travel, r.thrustHand, r.deep,
            r.deepest, r.needed, swing::kThrust, swing::kThrustHand, swing::kThrustReach);
    }
    g_refused.swing = 0;
}

// Said in a thrust's hit line when only the rules of 2026-12-03 let it land (Swing.h Judge):
// before, it had to be kDeep in him, in an image along the blade, with the hand kThrustHand
// from where its stroke began.
void ThrustNote(const swing::Judged& stroke, float deep, char* out, size_t size) {
    out[0] = 0;
    if (stroke.stroke != swing::Stroke::Thrust ||
        !(stroke.reach || stroke.sideways || stroke.lateStroke)) {
        return;
    }
    char reach[80] = "";
    if (stroke.reach) {
        std::snprintf(reach, sizeof(reach),
                      deep < 0.0f ? ", its tip %.0f cm short of him (a thrust reaches %.0f)"
                                  : ", its tip only %.0f cm in him (a thrust reaches %.0f)",
                      std::fabs(deep), swing::kThrustReach);
    }
    char late[64] = "";
    if (stroke.lateStroke) {
        std::snprintf(late, sizeof(late), ", %.0f of it after its stroke began", g_swing.hand());
    }
    std::snprintf(out, size, "; a thrust: %.0f cm forward with %.0f by the hand%s%s%s",
                  g_swing.travel(), g_swing.thrustHand(), late, reach,
                  stroke.sideways ? ", the tip going sideways in him" : "");
}

void Stop() {
    g_swing.Stop();
    g_lastKnown = false;
    g_since = 0.0f;
    g_tip.known = false;
    SayRefused();
}

void Follow(ULONGLONG now) {
    if (g_followed && now - g_followTick >= 300) {
        uintptr_t vtable = 0;
        if (ReadValue(g_followed, &vtable) && vtable >= g_base &&
            animal::IsCharacter(animal::ClassOf(vtable - g_base))) {
            if (g_followedKind) {
                Log("hit: animal %s %llX went from %.2f to %.2f health", g_followedKind,
                    static_cast<unsigned long long>(g_followed), g_before, Health(g_followed));
            } else {
                // Handed to the game's move, it lands later (bout 133: 7 of the 18 'no change'
                // lines were finishers that landed just after).
                Log("real hit: %llX went from %.2f to %.2f health%s",
                    static_cast<unsigned long long>(g_followed), g_before, Health(g_followed),
                    g_moving.load(std::memory_order_relaxed) ? " (the game's move is still on)"
                                                             : "");
            }
        }
        g_followed = 0;
    }
}

// A guard worn by a stopped swing (guard_break.txt): what the game made of it, a moment
// later.
uintptr_t g_worn = 0;
uint32_t g_wornSwing = 0;
float g_wornFrom = 0.0f;
float g_wornExpected = 0.0f;
ULONGLONG g_wornTick = 0;

void FollowWear(ULONGLONG now) {
    if (!g_worn || now - g_wornTick < 150) {
        return;
    }
    uintptr_t vtable = 0;
    if (ReadValue(g_worn, &vtable) && vtable == g_base + kPersonVtable) {
        const broken::Guard after = GuardOf(g_worn);
        if (after.left == g_wornFrom) {
            Log("guard: swing %u did not wear the guard of %llX: still %.2f of %.2f (%.2f "
                "expected)",
                g_wornSwing, static_cast<unsigned long long>(g_worn), after.left, after.most,
                g_wornExpected);
        } else {
            Log("guard: swing %u wore his guard from %.2f to %.2f of %.2f (%.2f expected), "
                "%.2f health%s",
                g_wornSwing, g_wornFrom, after.left, after.most, g_wornExpected, after.health,
                broken::IsBroken(after) ? ": his guard is BROKEN" : "");
        }
    }
    g_worn = 0;
}

// The character that a ray met (a person, an animal or a horse, AnimalKind.h), or 0: for a
// wall or a tree, for example. Never Jin.
uintptr_t CharacterIn(uintptr_t jin, const groundray::BladeHit& ray, uintptr_t* parts,
                      animal::Class* cls = nullptr) {
    uintptr_t target = 0, vtable = 0;
    if (!ray.part || !ReadValue(ray.part + 0x10, parts) || !ReadValue(*parts + 0x10, &target) ||
        target == jin || !ReadValue(target, &vtable) || vtable < g_base) {
        return 0;
    }
    const animal::Class c = animal::ClassOf(vtable - g_base);
    if (cls) {
        *cls = c;
    }
    return animal::IsCharacter(c) ? target : 0;
}

// Jin's horses (AnimalKind.h): the camera update's own.
animal::Mounts g_mounts;

// What the blade met, and whether it may hit it.
animal::Target Judge(uintptr_t target, animal::Class cls, animal::Seen* seen) {
    seen->target = target;
    seen->cls = cls;
    seen->mount = g_mounts.mount();
    seen->lastMount = g_mounts.last();
    int32_t archetype = -1;
    seen->archetype = ReadValue(target + animal::kArchetype, &archetype) ? archetype : -1;
    uint8_t hero = 0;
    seen->heroHorse = cls == animal::Class::Horse &&
                      ReadValue(target + animal::kHeroHorse, &hero) && hero != 0;
    if (!g_animalsReady.load(std::memory_order_relaxed)) {
        // The archetypes are not known: people as before, and no horse.
        return cls == animal::Class::Step ? animal::Target::Person : animal::Target::None;
    }
    return animal::Judge(*seen, g_animals.load(std::memory_order_relaxed));
}

struct Guard {
    int32_t type = 0;
    float at[3] = {};
    uintptr_t owner = 0;  // whose shield or weapon it is
    float shield[3] = {};  // a shield's own place (kMatrix), or where the blade met it
};

// The thing that a ray met, if somebody who is alive carries it, and its type. Or 0.
uintptr_t CarriedIn(const groundray::BladeHit& ray, int32_t* type) {
    uintptr_t parts = 0, thing = 0, vtable = 0;
    if (!ray.part || !ReadValue(ray.part + 0x10, &parts) || !ReadValue(parts + 0x10, &thing)) {
        return 0;
    }
    const uintptr_t owner = OwnerOfWeapon(thing);
    return owner && ReadValue(owner, &vtable) && vtable == g_base + kPersonVtable &&
                   Health(owner) > 0.0f && TypeOf(thing, type)
               ? thing
               : 0;
}

// Whoever carries it: a shield that covers somebody else stops the blade too.
bool ShieldBetween(uintptr_t jin, uintptr_t ignore, const float hilt[3], const float at[3],
                   Guard* guard) {
    float from[3] = {hilt[0], hilt[1], hilt[2]};
    for (int i = 0; i < enemyguard::kMostThings; ++i) {
        groundray::BladeHit ray;
        if (!groundray::CastCarried(from, at, ignore, jin, &ray) ||
            !CarriedIn(ray, &guard->type)) {
            return false;  // nothing, or the target itself
        }
        if (enemyguard::IsShield(guard->type)) {
            std::memcpy(guard->at, ray.at, sizeof(guard->at));
            uintptr_t parts = 0, thing = 0;
            guard->owner = ReadValue(ray.part + 0x10, &parts) && ReadValue(parts + 0x10, &thing)
                               ? OwnerOfWeapon(thing)
                               : 0;
            if (!thing || !Read(thing + kMatrix + 0x30, guard->shield, sizeof(guard->shield))) {
                std::memcpy(guard->shield, guard->at, sizeof(guard->shield));
            }
            return true;
        }
        float next[3];
        if (!enemyguard::Next(from, at, ray.at, next)) {
            return false;
        }
        std::memcpy(from, next, sizeof(from));
    }
    return false;
}

// Where a weapon is in its owner's holder, if it is not drawn. For the log.
void LogPlaces(uintptr_t holder, uintptr_t weapon, int32_t type) {
    char places[96] = "";
    size_t used = 0;
    for (uintptr_t place = kFirstPlace; place < kLastPlace && used + 8 < sizeof(places);
         place += 8) {
        uintptr_t there = 0;
        if (ReadValue(holder + place, &there) && there == weapon) {
            used += std::snprintf(places + used, sizeof(places) - used, " +0x%X",
                                  static_cast<unsigned>(place));
        }
    }
    Log("guard: its weapon of type %d is not drawn, it is at%s", type,
        used ? places : " none of the places");
}

// Whether `person` faces `from` (EnemyGuard.h). Unreadable: yes, as before.
bool FacesFrom(uintptr_t person, const float from[3]) {
    float forward[3] = {}, place[3] = {};
    return !Read(person + 0x150, forward, sizeof(forward)) ||
           !Read(person + 0x180, place, sizeof(place)) ||
           enemyguard::FromFront(forward, place, from);
}

// The target's own weapon, if that is in the way and it is not attacking with it.
bool WeaponBetween(uintptr_t target, const float hilt[3], const float at[3],
                   const float move[3], Guard* guard) {
    uintptr_t holder = 0, owner = 0, items = 0, drawn = 0;
    int32_t count = 0;
    if (!ReadValue(target + kHolder, &holder) || !ReadValue(holder + 0x28, &owner) ||
        owner != target || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems ||
        !ReadValue(holder + kDrawn, &drawn)) {
        return false;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t weapon = 0, data = 0;
        int32_t type = 0;
        if (!ReadValue(items + i * sizeof(weapon), &weapon) ||
            OwnerOfWeapon(weapon) != target || !TypeOf(weapon, &type) ||
            !enemyguard::IsWeapon(type)) {
            continue;
        }
        if (weapon != drawn) {
            LogPlaces(holder, weapon, type);
            continue;
        }
        uint8_t attack = 1;
        float matrix[16], box[8], a[3], b[3];
        if (!ReadValue(weapon + kAttack, &attack) ||
            !Read(weapon + kMatrix, matrix, sizeof(matrix)) ||
            !ReadValue(weapon + 0x28, &data) || !Read(data + kBox, box, sizeof(box)) ||
            !enemyguard::Ends(matrix, box[2], box[6], a, b)) {
            Log("guard: its weapon of type %d cannot be read", type);
            continue;
        }
        blade::Crossing crossing;
        const bool guards = enemyguard::Guards(a, b, hilt, at, move, &crossing);
        Log("guard: its weapon of type %d (%.0f cm long): %.1f cm away, %.1f deg from a right "
            "angle to the swing%s",
            type, box[6] - box[2], crossing.distance, crossing.off,
            attack != 0 ? ", but it attacks" : "");
        if (guards && attack == 0) {
            guard->type = type;
            guard->owner = target;
            std::memcpy(guard->at, crossing.at, sizeof(guard->at));
            return true;
        }
    }
    return false;
}

// Whether `owner` faces the blade that comes from `hilt` (EnemyGuard.h): a guard stops only
// what comes from in front of him. The log says when one does not.
bool Facing(uintptr_t owner, const float hilt[3], int32_t type) {
    if (FacesFrom(owner, hilt)) {
        return true;
    }
    static ULONGLONG logged = 0;
    if (GetTickCount64() - logged >= 500) {
        logged = GetTickCount64();
        Log("guard: the %s of %llX does not stop swing %u: it comes from behind him",
            enemyguard::IsShield(type) ? "shield" : "weapon",
            static_cast<unsigned long long>(owner), g_swing.number());
    }
    return false;
}

// How long ago LB or B went down (ms, or a big number), and whom that guard was for, when the
// blade meets `target` (Swing.h Meant): the parry's own motion swings the blade into the one
// it is for, and not into another enemy (bout 96). And Jin's own guard just before, which
// keeps the blade off the one it was against (Swing.h MayHitWhileGuarding).
struct AfterGuard {
    ULONGLONG since = ~0ULL;
    swing::GuardFor guardFor = swing::GuardFor::Unknown;
    uintptr_t foe = 0;  // the attacker it was for, or 0 if not known
    swing::Guarding guarding;
};
AfterGuard SinceGuard(uintptr_t target) {
    AfterGuard after;
    after.guarding = blockhit::GuardingFor(target);
    const ULONGLONG pressed = input::LastGuardPress();
    if (!pressed) {
        return after;
    }
    // The mod's own LB for a plain block is no guard of the player's (Swing.h OnlyBlocks): the
    // player who guards with the blade pressed nothing.
    if (!input::LastGuardWasDodge() && blockhit::PressWasOnlyBlocks(pressed)) {
        return after;
    }
    after.since = GetTickCount64() - pressed;
    // B is the player's own dodge, whoever it was from.
    if (!input::LastGuardWasDodge()) {
        after.guardFor = blockhit::GuardWasFor(target, pressed, &after.foe);
    }
    return after;
}

// The blade that meets someone now (Meet): Swing.h BladeScale of its length, so that the tanto's
// cuts and counters are judged for a short blade (bout 237).
float g_bladeScale = 1.0f;

// Whether the blade meeting him this fast is a hit the player meant, after both.
bool MeantAfter(const AfterGuard& after, float speed, bool thrust, bool counter) {
    return swing::Meant(speed, thrust, after.since, counter, after.guardFor, g_bladeScale) &&
           swing::MayHitWhileGuarding(speed, thrust, after.guarding, g_bladeScale);
}

// guard_break.txt: a swing that `owner`'s guard stopped wears his block points down by how
// hard it was (Broken.h), through the game's own setter and with no hit, so that he does not
// play a hit reaction. The swing that leaves less than kBreakBelow is a hit with no health
// damage and enough block damage for the game's own guard break; then his guard stops
// nothing, and a stab is the game's execution. `thrust`: what Meet judged it (Swing.h Judge).
// `heavyHit`: Jin's heavy attack (HeavySwing.h), which wears it as the game's Y does (with or
// without guard_break.txt) and breaks a shield's guard at once; `shield`: a shield stopped it.
// `paired`: his paired deflect plays the contact, so a heavy makes no staggering hit into it.
// True if it made a hit the game reacts to (a break or a stagger: his reaction is the game's).
bool WearGuard(const Hit& hit, uintptr_t owner, int point, bool thrust, bool heavyHit = false,
               bool shield = false, bool paired = false) {
    if (owner != hit.target) {
        Log("guard: swing %u is stopped by the shield of %llX, who covers %llX: no wear",
            g_swing.number(), static_cast<unsigned long long>(owner),
            static_cast<unsigned long long>(hit.target));
        return false;
    }
    const AfterGuard after = SinceGuard(hit.target);
    const float speed = Meets(point);
    const broken::Guard was = GuardOf(hit.target);
    const bool meant = MeantAfter(after, speed, thrust, false);
    const float light = broken::Wear(was.most, speed, thrust, g_twoHands, meant);
    const bool heavyWear = heavyHit && meant;
    const float wear = heavyWear ? heavy::BlockedWear(was.most, light) : light;
    if (!(was.most > 0.0f) || !(wear > 0.0f)) {
        Log("guard: swing %u wears nothing (%s at %.0f cm/s%s, %.2f of %.2f block points)",
            g_swing.number(), thrust ? "a thrust" : "a cut", speed,
            after.since < swing::kAfterGuardMs ? " just after a guard" : "", was.left, was.most);
        return false;
    }
    const bool breaks = heavyWear ? heavy::BreaksGuard(shield, was, wear) : broken::Breaks(was, wear);
    const bool strong = g_twoHands && speed >= kStaggerSpeed;
    const bool staggers = !breaks && (heavyHit ? !paired : strong) &&
                          g_guardReact.load(std::memory_order_relaxed) &&
                          g_addTagReady.load(std::memory_order_relaxed);
    if (breaks) {
        Hit worn = hit;
        worn.id = Function<NewIdFn>(kNewId)();
        worn.amount = 0.0f;
        worn.block = broken::BreakingBlock(was, wear);
        if (!MakeHit(worn)) {
            return false;
        }
    } else if (!SetBlock(hit.target, broken::Left(was, wear))) {
        Log("guard: swing %u could not set the block points of %llX", g_swing.number(),
            static_cast<unsigned long long>(hit.target));
        return false;
    } else if (staggers) {
        // A strong two-hand swing into his guard staggers him (the owner, bout 34), and so does
        // Jin's heavy attack: a hit with no damage and the blocked tag (the wear is set above).
        Hit blocked = hit;
        blocked.id = Function<NewIdFn>(kNewId)();
        blocked.amount = 0.0f;
        blocked.block = 0.0f;
        blocked.extraTag = kBlockedTag;
        if (!MakeHit(blocked)) {
            return false;
        }
    }
    g_worn = hit.target;
    g_wornSwing = g_swing.number();
    g_wornFrom = was.left;
    g_wornExpected = broken::Left(was, breaks ? broken::BreakingBlock(was, wear) : wear);
    g_wornTick = GetTickCount64();
    char heavyWords[112] = "";
    if (heavyWear) {
        char words[96];
        HeavyWords(words, sizeof(words));
        std::snprintf(heavyWords, sizeof(heavyWords), "; Jin's heavy attack (%s)%s", words,
                      shield ? " into a shield" : "");
    }
    Log("guard: swing %u at %llX: %.1f block damage (%s at %.0f cm/s%s), %.2f of %.2f left: %s%s",
        g_swing.number(), static_cast<unsigned long long>(hit.target), wear,
        thrust ? "a thrust" : "a cut", speed, g_twoHands ? ", both hands" : "", was.left,
        was.most,
        breaks && heavyWear && shield ? "BREAKS it (a heavy swing breaks a shield's guard), a hit "
                                        "with the rest as block damage"
        : breaks                      ? "BREAKS it, a hit with the rest as block damage"
        : staggers && heavyHit        ? "worn, and a heavy swing: a blocked hit, he staggers"
        : staggers                    ? "worn, and a strong two-hand swing: a blocked hit, he staggers"
        : heavyHit && paired          ? "worn, no hit (his paired deflect is his reaction)"
                                      : "worn, no hit",
        heavyWords);
    return breaks || staggers;
}

// --- Guard stagger: the hits and the reactions (GuardStagger.h) --------------------------------
const char* RayHitOn(uintptr_t jin, uintptr_t ignore, uintptr_t target, Hit* hit, float* plain,
                     const float* origin, groundray::BladeHit* met, float aimUp);

// An ask of the game for his reaction that waits: to be made (the break's comes a moment after
// its hit), or to be seen (a stumble that starts nothing is a no, and the next ask goes).
struct StaggerAsk {
    uintptr_t who = 0;
    guardstagger::Foe foe = guardstagger::Foe::Normal;
    guardstagger::Grade grade = guardstagger::Grade::None;
    guardstagger::Ask made = guardstagger::Ask::None;  // waits to be seen
    int next = 0;                                      // the next rung of the ladder
    uint64_t dueMs = 0;
    uint64_t askedMs = 0;
    uint32_t action = 0;  // his action's number as it was asked (GameMove.h kJinAction)
    float at[3] = {};     // where the blade met him
};
StaggerAsk g_staggerAsks[8];
constexpr uint64_t kBreakAskMs = 60;  // the breaking hit is delivered first
constexpr uint64_t kSeeAskMs = 150;   // a stun node starts in a frame or two
constexpr int kBreakReaction = 1;     // his own reaction to a guard break (ParryKick.h EffectFor)

// Keeps `a`, in place of his older one, or of the one due soonest.
void KeepAsk(const StaggerAsk& a) {
    StaggerAsk* slot = &g_staggerAsks[0];
    for (StaggerAsk& o : g_staggerAsks) {
        if (o.who == a.who) {
            o = a;
            return;
        }
        if (slot->who && (!o.who || o.dueMs < slot->dueMs)) {
            slot = &o;
        }
    }
    *slot = a;
}

// A move of the game's has him (a finisher of the samurai's, any pair): nothing is asked of him and
// his guard is left alone, or the move would be cut short.
bool InGameMove(uintptr_t who) {
    if (g_moving.load(std::memory_order_relaxed) &&
        g_finishTarget.load(std::memory_order_relaxed) == who) {
        return true;
    }
    uintptr_t comp = 0;
    int32_t pair = -1;
    return ReadValue(who + enemyreaction::kComp, &comp) && comp >= 0x10000 &&
           ReadValue(comp + enemyreaction::kPairState, &pair) && pair != -1;
}

// One ask. True if the game took it; `answer` says what it said.
bool MakeAsk(guardstagger::Ask ask, const StaggerAsk& a, uintptr_t jin, uintptr_t ignore, char* answer,
             size_t size) {
    using guardstagger::Ask;
    float feet[3] = {}, mine[3] = {}, way[2] = {};
    const bool placed = Read(a.who + 0x180, feet, sizeof(feet)) && jin &&
                        Read(jin + 0x180, mine, sizeof(mine));
    const float fromJin[2] = {feet[0] - mine[0], feet[1] - mine[1]};
    const bool wayKnown = placed && knockdown::WayOf(nullptr, fromJin, way);
    const char* refused = nullptr;
    if (InGameMove(a.who)) {
        std::snprintf(answer, size, "nothing asked: a move of the game's has him");
        return false;
    }
    switch (ask) {
        case Ask::Blocked:
        case Ask::BreakAnim: {
            const int code = ask == Ask::Blocked ? enemyreaction::kBlocked : kBreakReaction;
            char what[64];
            std::snprintf(what, sizeof(what), "guard stagger, %s", guardstagger::Name(a.grade));
            if (!enemyreaction::OnAsked(a.who, jin, code, what)) {
                refused = "it did not start (the reaction: line says why)";
            }
            break;
        }
        case Ask::Flinch:
        case Ask::Stumble: {
            if (!wayKnown) {
                refused = "no way to push him";
                break;
            }
            float w[4];
            knockdown::StumbleWay(way, w);
            const float at[4] = {a.at[0], a.at[1], a.at[2], 1.0f};
            refused = ask == Ask::Stumble ? knockdown::RequestStumble(a.who, w)
                                          : knockdown::RequestFlinch(a.who, at, w);
            break;
        }
        case Ask::Tag: {
            if (!g_guardReact.load(std::memory_order_relaxed) ||
                !g_addTagReady.load(std::memory_order_relaxed)) {
                refused = "guard_react.txt 0, or the tag hook is not in";
                break;
            }
            Hit blocked;
            float plain = 0.0f;
            refused = jin && ignore
                          ? RayHitOn(jin, ignore, a.who, &blocked, &plain, nullptr, nullptr, 110.0f)
                          : "Jin is not known";
            if (refused) {
                break;
            }
            blocked.id = Function<NewIdFn>(kNewId)();
            blocked.amount = 0.0f;
            blocked.block = 0.0f;
            blocked.extraTag = kBlockedTag;
            if (!MakeHit(blocked)) {
                refused = "the hit FAILED";
            }
            break;
        }
        case Ask::None: refused = "nothing to ask"; break;
    }
    std::snprintf(answer, size, "%s %s%s", guardstagger::Name(ask), refused ? "REFUSED: " : "TAKEN",
                  refused ? refused : "");
    return refused == nullptr;
}

// Goes down his ladder from `a.next` until the game takes an ask, and keeps that one to be seen.
// What was asked and answered goes into `text`. False if the game took none.
bool ClimbLadder(StaggerAsk a, const guardstagger::Config& c, uintptr_t jin, uintptr_t ignore,
                 uint64_t now, char* text, size_t size) {
    const guardstagger::Ladder& ladder = guardstagger::LadderFor(c, a.grade);
    size_t used = 0;
    text[0] = '\0';
    for (; a.next < guardstagger::kRungs; ++a.next) {
        const guardstagger::Ask ask = ladder.asks[a.next];
        if (ask == guardstagger::Ask::None) {
            break;
        }
        if (!guardstagger::AllowedFor(a.foe, ask)) {
            continue;
        }
        uint32_t action = 0;
        ReadValue(a.who + gamemove::kJinAction, &action);
        char answer[160];
        const bool took = MakeAsk(ask, a, jin, ignore, answer, sizeof(answer));
        if (used < size) {
            const int n = std::snprintf(text + used, size - used, "%s%s", used ? "; then " : "", answer);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
        if (took) {
            ++a.next;
            a.made = ask;
            a.askedMs = now;
            a.dueMs = now + kSeeAskMs;
            a.action = action;
            KeepAsk(a);
            return true;
        }
    }
    if (used == 0) {
        std::snprintf(text, size, "nothing left to ask of him");
    }
    return false;
}

// What a meant blade hit does to him (GuardStagger.h Judge).
struct StaggerBlow {
    bool on = false;
    FoeNow who;
    broken::Guard was;
    guardstagger::Blow blow;
    guardstagger::Met met = guardstagger::Met::Guard;
    float power = 0.0f;
};
StaggerBlow JudgeStagger(const guardstagger::Config& c, uintptr_t target, float power, bool heavyHit,
                         guardstagger::Met met) {
    StaggerBlow b;
    b.on = c.on;
    if (!c.on) {
        return b;
    }
    b.who = FoeOf(target);
    b.was = GuardOf(target);
    b.met = met;
    b.power = power;
    b.blow = guardstagger::Judge(c, b.who.foe, b.was, power, heavyHit, met);
    return b;
}

// His reaction, and the hit's line. The wear is already on its way (or set).
void ReactStagger(const guardstagger::Config& c, const StaggerBlow& b, uintptr_t target, uintptr_t jin,
                  uintptr_t ignore, const float at[3], bool heavyHit, const char* also) {
    using guardstagger::Grade;
    const uint64_t now = GetTickCount64();
    guardstagger::State* s = g_guardBook.Of(target, now);
    const Grade grade = b.blow.grade;
    char asked[420] = "no reaction asked (a soft touch, or the hit is its own)";
    if (grade == Grade::None) {
        ++g_staggerTally.quiet;
    } else if (!guardstagger::MayReact(c, *s, grade, now)) {
        ++g_staggerTally.quiet;
        std::snprintf(asked, sizeof(asked), "no reaction asked: one %llu ms ago (`gap` %u)",
                      static_cast<unsigned long long>(now - s->reactMs), c.gapMs);
    } else {
        guardstagger::NoteReact(c, *s, grade, now);
        ++(grade == Grade::Break   ? g_staggerTally.broke
           : grade == Grade::Heavy ? g_staggerTally.heavy
                                   : g_staggerTally.light);
        StaggerAsk a;
        a.who = target;
        a.foe = b.who.foe;
        a.grade = grade;
        for (int k = 0; k < 3; ++k) {
            a.at[k] = at[k];
        }
        if (grade == Grade::Break) {
            // The breaking hit first (the game's guard break and its status), then the reaction.
            a.dueMs = now + kBreakAskMs;
            KeepAsk(a);
            std::snprintf(asked, sizeof(asked), "his reaction is asked in %llu ms, after the hit",
                          static_cast<unsigned long long>(kBreakAskMs));
        } else {
            ClimbLadder(a, c, jin, ignore, now, asked, sizeof(asked));
        }
    }
    Log("guard stagger: swing %u at %llX (%s %s, %s): power x%.2f%s; guard %.1f -> %.1f of %.1f%s; "
        "%s: %s%s",
        g_swing.number(), static_cast<unsigned long long>(target), guardstagger::Name(b.who.foe),
        animal::Name(b.who.archetype),
        b.met == guardstagger::Met::Guard     ? "his raised guard stopped it"
        : b.met == guardstagger::Met::Through ? "through his raised guard"
                                              : "landed past his guard",
        b.power, heavyHit ? " (Jin's heavy attack)" : "", b.was.left, b.blow.after, b.was.most,
        b.blow.breaks ? ", BROKEN" : "", guardstagger::Name(grade), asked, also);
}

// His raised guard stopped a swing: the wear (the game's own setter, or the breaking hit), and the
// reaction. Not for a touch that was not meant. The grade judged (GuardStagger.h Grade: 0 none, 1
// light, 2 heavy, 3 break), for enemy_react.txt's outcome.
int StaggerGuarded(const guardstagger::Config& c, const Hit& hit, uintptr_t owner, uintptr_t jin,
                    uintptr_t ignore, int point, bool thrust, bool heavyHit, float power) {
    const uintptr_t target = hit.target;
    if (owner && owner != target) {
        Log("guard stagger: swing %u is stopped by the shield of %llX, who covers %llX: no wear",
            g_swing.number(), static_cast<unsigned long long>(owner),
            static_cast<unsigned long long>(target));
        return 0;
    }
    if (!MeantAfter(SinceGuard(target), Meets(point), thrust, false)) {
        Log("guard stagger: swing %u at %llX: not meant (%.0f cm/s): no wear, no reaction",
            g_swing.number(), static_cast<unsigned long long>(target), Meets(point));
        return 0;
    }
    const StaggerBlow b = JudgeStagger(c, target, power, heavyHit, guardstagger::Met::Guard);
    const char* also = "";
    if (b.blow.breaks) {
        Hit worn = hit;
        worn.id = Function<NewIdFn>(kNewId)();
        worn.amount = 0.0f;
        worn.block = b.blow.wear;
        if (!MakeHit(worn)) {
            return 0;
        }
    } else if (b.blow.wear > 0.0f && !SetBlock(target, b.blow.after)) {
        also = " (his guard points could NOT be set)";
    }
    ReactStagger(c, b, target, jin, ignore, hit.at, heavyHit, also);
    return static_cast<int>(b.blow.grade);
}

// Alive and on his feet, a person.
bool StandsNow(uintptr_t who) {
    uintptr_t vtable = 0;
    return ReadValue(who, &vtable) && vtable == g_base + kPersonVtable && Health(who) > 0.0f &&
           LifeOf(who) == 0;
}

// Each image: the asks that wait, and every fought enemy's guard (broken, whole again, recovering).
void StaggerStep(uintptr_t jin, uintptr_t ignore) {
    const guardstagger::Config c = StaggerNow();
    static uintptr_t was = 0;
    if (!c.on || !jin || jin != was || g_failed.load(std::memory_order_relaxed)) {
        was = jin;
        g_guardBook.Clear();
        for (StaggerAsk& a : g_staggerAsks) {
            a = StaggerAsk{};
        }
        return;
    }
    const uint64_t now = GetTickCount64();
    for (StaggerAsk& a : g_staggerAsks) {
        if (!a.who || now < a.dueMs) {
            continue;
        }
        StaggerAsk had = a;
        a = StaggerAsk{};
        if (!StandsNow(had.who)) {
            continue;
        }
        if (had.made != guardstagger::Ask::None) {
            uint32_t action = had.action;
            ReadValue(had.who + gamemove::kJinAction, &action);
            // The stun skill's start is seen there (+0xAA1100); an action the mod launched itself
            // need not be, and is not asked twice.
            const bool stun = had.made == guardstagger::Ask::Stumble ||
                              had.made == guardstagger::Ask::Flinch;
            const bool reacts = action != had.action;
            Log("guard stagger: %llX: %s for the %s: his action %u -> %u after %llu ms: %s",
                static_cast<unsigned long long>(had.who), guardstagger::Name(had.made),
                guardstagger::Name(had.grade), had.action, action,
                static_cast<unsigned long long>(now - had.askedMs),
                reacts ? "he REACTS"
                : stun ? "nothing started"
                       : "no new number (it was started, and need not show here)");
            if (reacts || !stun) {
                continue;
            }
            had.made = guardstagger::Ask::None;
        }
        char asked[420];
        const bool took = ClimbLadder(had, c, jin, ignore, now, asked, sizeof(asked));
        Log("guard stagger: %llX: the %s: %s%s", static_cast<unsigned long long>(had.who),
            guardstagger::Name(had.grade), asked, took ? "" : " (no reaction)");
    }
    static uint64_t lookedMs = 0;
    if (now - lookedMs >= 50) {
        lookedMs = now;
        for (auto& f : g_foes) {  // a fist, a bash or a kick may have worn him
            const uintptr_t foe = f.load(std::memory_order_relaxed);
            if (foe && !g_guardBook.Find(foe) && StandsNow(foe)) {
                g_guardBook.Of(foe, now);
            }
        }
        for (guardstagger::State& s : g_guardBook) {
            if (!s.who) {
                continue;
            }
            if (!StandsNow(s.who)) {
                s = guardstagger::State{};
                continue;
            }
            if (InGameMove(s.who)) {
                continue;
            }
            const guardstagger::Step step = guardstagger::Tick(c, s, GuardOf(s.who), now);
            if (step.justBroke) {
                Log("guard stagger: %llX: his guard is BROKEN: open for %u ms (cuts land, and a solid "
                    "one finishes him from %.0f%% health down)",
                    static_cast<unsigned long long>(s.who), c.openMs, c.finish * 100.0f);
            }
            if (step.set && SetBlock(s.who, step.to) && step.closes) {
                Log("guard stagger: %llX: his guard is whole again (%.1f)",
                    static_cast<unsigned long long>(s.who), step.to);
            }
            if (now - s.seenMs < 10000 && HeavyGuard(s.who)) {
                const bool up = fakeattack::GuardWindow(s.who) == 1;
                guardstagger::NoteWindow(s, up, now);
                ++g_staggerTally.samples;
                g_staggerTally.up += up ? 1 : 0;
            }
        }
    }
    StaggerTally& t = g_staggerTally;
    if (t.since == 0) {
        t.since = now;
    } else if (now - t.since >= 10000) {
        if (t.samples + t.told + t.unread + t.light + t.heavy + t.broke + t.quiet > 0) {
            Log("guard stagger: the last %.0f s: shield bearers' and brutes' guards up %d%% of %d looks; "
                "they read %d swing(s), and not %d; hits: %d light, %d heavy, %d BREAK(s), %d with no "
                "reaction asked",
                static_cast<double>(now - t.since) / 1000.0, t.samples ? 100 * t.up / t.samples : 0,
                t.samples, t.told, t.unread, t.light, t.heavy, t.broke, t.quiet);
        }
        t = StaggerTally{};
        t.since = now;
    }
}

// Whether `person` carries a shield (EnemyGuard.h IsShield) among his things, and its type: a
// heavy swing that his guard stops then breaks it (HeavySwing.h).
bool CarriesShield(uintptr_t person, int32_t* type) {
    uintptr_t holder = 0, owner = 0, items = 0;
    int32_t count = 0;
    if (!ReadValue(person + kHolder, &holder) || !ReadValue(holder + 0x28, &owner) ||
        owner != person || !ReadValue(holder + kItems, &items) ||
        !ReadValue(holder + kItemCount, &count) || count <= 0 || count > kMostItems) {
        return false;
    }
    for (int32_t i = 0; i < count; ++i) {
        uintptr_t item = 0;
        int32_t t = 0;
        if (ReadValue(items + i * sizeof(item), &item) && OwnerOfWeapon(item) == person &&
            TypeOf(item, &t) && enemyguard::IsShield(t)) {
            if (type) {
                *type = t;
            }
            return true;
        }
    }
    return false;
}

// sparks.txt: the blade met a part of `target` on its way from `from` to `to`. Armour sparks,
// flesh does not; what surface it was is counted for the log either way. At most once in
// contactsparks::kPersonGap s for the same person.
void PersonSparks(uintptr_t target, const groundray::BladeHit& ray, const float from[3],
                  const float to[3]) {
    static uintptr_t last = 0;
    static ULONGLONG lastTick = 0;
    static uint32_t count = 0;
    const ULONGLONG now = GetTickCount64();
    if (target == last &&
        now - lastTick < static_cast<ULONGLONG>(contactsparks::kPersonGap * 1000.0f)) {
        return;
    }
    last = target;
    lastTick = now;
    // Bout 23: blade-on-surface sparks are for tree, wall and rock only; armour is counted
    // for the log but sparks no more (parries and clashes still do, elsewhere).
    if (true) {
        blockhit::Contact(nullptr, ray.surface, true);
        return;
    }
    float way[3], size = 0.0f;
    for (int k = 0; k < 3; ++k) {
        way[k] = to[k] - from[k];
        size += way[k] * way[k];
    }
    size = std::sqrt(size);
    sparks::Burst burst;
    for (int k = 0; k < 3; ++k) {
        burst.at[k] = ray.at[k];
        // Off the armour, up, and on with the blade.
        burst.away[k] = ray.normal[k] + (k == 2 ? 0.5f : 0.0f) +
                        (size > 0.1f ? 0.6f * way[k] / size : 0.0f);
    }
    burst.power = 0.8f;
    burst.seed = 0x85EBCA6Bu * ++count;
    blockhit::Contact(&burst, ray.surface, true);
    xr::TickPulse(0.5f, haptics::Category::Contact);
}

// prop_hits.txt: a breakable prop (PropKind.h) in the blade's way at `point`. It gets the
// game's own hit from Jin's katana, as an enemy does, once a swing, if the swing is a cut or
// a thrust. True if it was sent. Whether the game then breaks it is told by the player.
bool MeetProp(uintptr_t jin, uintptr_t prop, int type, const groundray::BladeHit& ray,
              int point, const float from[3], const float to[3], const float hilt[3],
              const float tip[3]) {
    static propkind::SwingHits hits;
    static ULONGLONG logged = 0;
    uintptr_t vtable = 0;
    ReadValue(prop, &vtable);
    const auto why = [&](const char* text) {
        if (GetTickCount64() - logged >= 300) {
            logged = GetTickCount64();
            Log("prophit: %s %llX (type %d %s, vt +0x%llX, %s) not hit: %s", "prop",
                static_cast<unsigned long long>(prop), type, propkind::Name(type),
                static_cast<unsigned long long>(vtable >= g_base ? vtable - g_base : 0),
                nativedrop::SurfaceName(ray.surface), text);
        }
    };
    float deep = 0.0f, length = 0.0f;
    for (int k = 0; k < 3; ++k) {
        deep += (tip[k] - ray.at[k]) * (tip[k] - hilt[k]);
        length += (tip[k] - hilt[k]) * (tip[k] - hilt[k]);
    }
    deep /= std::fmax(1.0f, std::sqrt(length));
    const swing::Judged stroke = g_swing.Judge(deep, g_run);
    if (type == propkind::kBreakable && ray.surface == 5) {  // Bamboo: a stand's stalk (Walkup.h)
        walkup::BladeMeet met;
        met.swing = g_swing.number();
        met.whole = stroke.stroke != swing::Stroke::None;
        met.thrust = stroke.stroke == swing::Stroke::Thrust;
        met.speed = g_swing.speed(point);
        met.prop = prop;
        for (int k = 0; k < 3; ++k) {
            met.at[k] = ray.at[k];
            met.move[k] = to[k] - from[k];
            met.blade[k] = tip[k] - hilt[k];
        }
        walkup::MetBamboo(met);
    }
    if (stroke.stroke == swing::Stroke::None) {
        why("only a flick or a poke");
        return false;
    }
    if (!hits.First(g_swing.number(), prop)) {
        return false;  // this swing has hit it already
    }
    const uintptr_t weapon = FindLender(jin);
    if (!weapon) {
        why("no weapon object of Jin's to lend the hit: attack once with a button");
        return false;
    }
    Hit hit;
    if (const char* text = ReadWeapon(weapon, &hit)) {
        why(text);
        return false;
    }
    bool may = true;
    if (!MayHit(weapon, prop, &may)) {
        why("asking whether it may hit FAILED (sent anyway)");
        may = true;
    }
    if (!may) {
        // The game's sides are for people; a prop may have none. Logged, and sent anyway:
        // the game's own swings break props.
        why("the game's side check says no (sent anyway)");
    }
    float normal = 0.0f;
    for (int k = 0; k < 3; ++k) {
        hit.at[k] = ray.at[k];
        hit.speed[k] = (to[k] - from[k]) / std::fmax(0.002f, g_since);
        normal += ray.normal[k] * ray.normal[k];
    }
    normal = std::sqrt(normal);
    if (!(normal > 0.9f && normal < 1.1f) ||
        !std::isfinite(hit.speed[0] + hit.speed[1] + hit.speed[2])) {
        why("no direction");
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        hit.out[k] = ray.normal[k] / normal;
    }
    const float speed = std::sqrt(hit.speed[0] * hit.speed[0] + hit.speed[1] * hit.speed[1] +
                                  hit.speed[2] * hit.speed[2]);
    if (speed > kFastest) {
        for (int k = 0; k < 3; ++k) {
            hit.speed[k] *= kFastest / speed;
        }
    }
    hit.at[3] = 1.0f;
    hit.speed[3] = 3.0f;
    hit.target = prop;
    hit.targetPart = ray.part;
    if (g_swingNumber != g_swing.number()) {
        g_swingNumber = g_swing.number();
        g_attackId = Function<NewIdFn>(kNewId)();
    }
    hit.id = g_attackId;
    uintptr_t parts = 0;
    ReadValue(ray.part + 0x10, &parts);
    Log("prophit: swing %u id %u prop %llX (type %d %s, vt +0x%llX, %s, part %s) point %d at "
        "%.0f cm/s, amount %.0f, %s%s",
        g_swing.number(), hit.id, static_cast<unsigned long long>(prop), type,
        propkind::Name(type),
        static_cast<unsigned long long>(vtable >= g_base ? vtable - g_base : 0),
        nativedrop::SurfaceName(ray.surface),
        parts == prop + kPartsOf ? "at +0x300 as people's" : "NOT at +0x300", point,
        g_swing.speed(point), hit.amount,
        stroke.stroke == swing::Stroke::Thrust ? "thrust" : "cut", may ? "" : ", side: no");
    if (!MakeHit(hit)) {
        return false;
    }
    xr::HitPulse(0.6f);
    return true;
}

// dismember.txt (DismemberGame.h): a real hit that landed, for the probe and the cut. Below,
// after Kage-Kubi's state. The gash spots it placed (gash.txt).
int ToDismember(const Hit& hit, bool thrust, float speed, bool killed, float before,
                const float* hilt, const float* tip, const char* via, bool animal, bool horse);
// The same hit as the dismemberment sees it (ToDismember, and before the finisher: bout 227).
dismember::Blow BlowOf(const Hit& hit, bool thrust, float speed, bool killed, float before,
                       const float* hilt, const float* tip, const char* via, bool animal,
                       bool horse);
// A boss or duelist (EliteBoss.h): never decapitated. Below.
bool BossForCut(uintptr_t target);
// The mod's own dash hit to those effects, below (Mushin.h PlanKillEffects).
void OwnDashEffects(uintptr_t jin, uintptr_t target, const Hit& made, bool sent, float health,
                    const char* via, const char* who);
// The dash-kill's cut (ParryCounter.h): the player's swing, taken as it began the counter, put on
// him for the dismemberment and decapitation tests (CounterEffects, below).
struct CounterCut {
    bool known = false;      // the swing's image was read (else the dash's own direction)
    parrycounter::Cut cut;   // its height and side, on Jin's body
    float blade[3] = {};     // hilt to tip, world
    float move[3] = {};      // the tip's motion, cm/s (NAN: not known)
    float speed = 0.0f;      // its peak, cm/s
    bool thrust = false;
    bool tanto = false, foreign = false;  // the main hand's blade then (its dash ends between the tracks)
};
void CounterEffects(uintptr_t jin, uintptr_t target, const Hit& made, bool sent, float health,
                    const CounterCut& cc);
int ReactRank(uintptr_t target);
int KillRank(uintptr_t target);
dodgecounter::Config DodgeCounterConfig();  // dodge_counter.txt, below
bool CounterFinisher(uintptr_t jin, uintptr_t ignore, uintptr_t target, const CounterCut& cc);
std::atomic<uintptr_t> g_counterKill{0};  // the victim of a perfect counter's kill (CounterKillOn)
bool AskFromAbove(uintptr_t jin, uintptr_t target, const airassassin::Settings& s, const Hit& own,
                  bool canHit, uint64_t now, uint64_t* yesKey, const char** why);
bool PerfectCounter(uintptr_t target, float plain, float health, Hit* hit, const char* what);
uint32_t g_perfectSwing = 0;  // the swing the last perfect parry was made with (FreshFeed)
const char* IaiCut(uintptr_t jin, uintptr_t ignore, uintptr_t target, Hit* hit, float* plain,
                   const char** how);

// --- The tanto's backstab (tanto.txt `backstab`, Backstab.h) ------------------------------------
void ChargeClass(uintptr_t target, int32_t* archetype, uint32_t* flags, float* most);
bool FoughtLately(uintptr_t person);
// The stealth kills of Jin's hidden tanto (the carried thing of type 5) seen in bouts 213 to 219
// (Tanto.h): asked in this order, by key, reason 123 (its own conditions only).
constexpr uint64_t kBackstabKeys[] = {0x0F2E52D49C0F3A98ull, 0x0F2E52D4830016D5ull};
// The stealth check skips its awareness test for him this long after a no (the ask is over), and
// through the move after a yes (the game may check again as it plays).
constexpr uint64_t kBackstabAskMs = 300;
constexpr uint64_t kBackstabMoveMs = 2500;
backstab::HeavyQuiet g_backstabQuiet;  // the camera update's own

// The camera update: the game's assassination asked at `target` (the dive's ask, AskDive's, on
// the type-5 thing), with the stealth check's awareness test skipped for him. True if it could
// be asked; `yesKey` the key the game said yes to, or 0.
// `keys` (count `keyCount`): the keys to ask, in order (StabAnim.h KeysFor); null: kBackstabKeys.
bool AskBackstab(uintptr_t jin, uintptr_t target, const char** why, uint64_t* yesKey,
                 const uint64_t* keys = nullptr, int keyCount = 0) {
    *why = nullptr;
    *yesKey = 0;
    if (!DiveCode()) {
        *why = "the game's ability ask is not as expected";
        return false;
    }
    const uintptr_t thing = GadgetOfType(jin, tanto::kAssassinationThing);
    if (!thing) {
        *why = "Jin's hidden tanto (the carried thing of type 5) is not found";
        return false;
    }
    if (!PointDiveSpec(target)) {
        *why = "the target spec could not be made";
        g_diveCode = 0;
        return false;
    }
    const uint64_t now = GetTickCount64();
    fakeattack::AllowAssassination(now + kBackstabMoveMs);
    fakeattack::AllowStealthKill(target, now + kBackstabMoveMs);
    if (!keys || keyCount <= 0) {
        keys = kBackstabKeys;
        keyCount = static_cast<int>(sizeof(kBackstabKeys) / sizeof(kBackstabKeys[0]));
    }
    for (int k = 0; k < keyCount; ++k) {
        const uint64_t key = keys[k];
        const int answer = CallDiveAsk(thing, key, mushin::kDiveReason);
        if (answer < 0) {
            *why = "the ask threw (the game's asks are off until it restarts)";
            g_diveCode = 0;
            break;
        }
        if (answer > 0) {
            *yesKey = key;
            break;
        }
    }
    if (!*yesKey) {
        fakeattack::AllowStealthKill(target, now + kBackstabAskMs);
        fakeattack::AllowAssassination(0);
    }
    return *why == nullptr;
}

// --- Direct asks (DirectAsk.h): the horse call, the heal and the mount, asked by key ----------
// The camera update: answers the XR thread's waiting asks (HeadTracking.cpp PlayHorseCall,
// PlayGadgets, PlayAutoInteract). Each key of the action on its thing, reason 123 then 117 (the
// mount: 117 then 123), until a yes.
void ServeDirectAsks(uintptr_t jin) {
    namespace da = directask;
    for (const da::Action action : {da::Action::HorseCall, da::Action::Heal, da::Action::Mount}) {
        if (!da::Box().Waiting(action)) {
            continue;
        }
        const da::Spec& spec = da::SpecOf(action);
        const char* why = nullptr;
        uintptr_t thing = 0;
        da::Answer answer = da::Answer::No;
        uint64_t yesKey = 0;
        int yesReason = 0;
        if (!jin) {
            why = "Jin is not known";
        } else if (!DiveCode()) {
            why = "the game's ability ask is not as expected";
        } else if (!(thing = GadgetOfType(jin, spec.thing))) {
            why = "Jin's thing for it is not found";
        }
        if (why) {
            answer = da::Answer::Unavailable;
        }
        // A drink paid with Ki (GadgetKi.h): paid before the ask, given back if the game says no.
        // Too little after all (another art was faster): refused there, and no button either.
        auto heal = gadgetki::Heal::Games;
        if (action == da::Action::Heal && !why) {
            heal = gadgetki::BeginHeal(jin);
            if (heal == gadgetki::Heal::Refused) {
                da::Box().Reply(action, da::Answer::Yes);  // the press is over
                continue;
            }
        }
        for (const uint64_t key : spec.keys) {
            if (why || !key || answer == da::Answer::Yes) {
                break;
            }
            for (int at = 0; at < 2; ++at) {
                const int reason = da::ReasonAt(spec, at);
                const int got = CallPlainAsk(thing, key, reason, spec.now);
                if (got < 0) {
                    answer = da::Answer::Threw;
                    why = "the ask threw (the game's asks are off until it restarts)";
                    g_diveCode = 0;
                    break;
                }
                if (got > 0) {
                    answer = da::Answer::Yes;
                    yesKey = key;
                    yesReason = reason;
                    break;
                }
            }
        }
        if (heal == gadgetki::Heal::Paid) {
            gadgetki::EndHeal(jin, answer == da::Answer::Yes);
        }
        da::Box().Reply(action, answer);
        if (answer == da::Answer::Yes) {
            Log("direct: %s asked by key %016llX on Jin's type-%d thing %llX, reason %d, now %d: the game "
                "TOOK it (no %s)",
                spec.name, static_cast<unsigned long long>(yesKey), spec.thing,
                static_cast<unsigned long long>(thing), yesReason, spec.now, spec.button);
        } else {
            Log("direct: %s NOT taken (%s%s%s; asked with now %d): %s instead", spec.name, da::AnswerName(answer),
                why ? ": " : "", why ? why : "", spec.now, spec.button);
        }
    }
}

// --- Direct asks, step 4 (DirectAsk.h XMove): the mod's X and Y asked at the target ---------
// The camera update (StartMove): `move` asked of Jin's thing by key at `target` (the dive's spec,
// AskDive's), each key with reason 123 then 117, until a yes. True if the game took it: no button.
// `started`: a move of Jin's began in the same call.
bool AskXMove(uintptr_t target, directask::XMove move, bool* started) {
    namespace da = directask;
    *started = false;
    const da::XSpec& spec = da::SpecOf(move);
    const bool on = da::On(move);
    int learnedThing = 0;
    const uint64_t learned = da::LearnedKey(move, &learnedThing);
    uint64_t keys[4] = {};
    const int n = da::KeysToAsk(move, learned, keys);
    if (!da::AsksFirst(on, n)) {
        if (on) {
            static int logged = 0;
            if (logged++ < 20) {
                Log("direct: %s at %llX: no key known yet (it is learned from the game's own plan "
                    "for this %s): %s",
                    spec.name, static_cast<unsigned long long>(target), spec.button, spec.button);
            }
        }
        return false;
    }
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    const char* why = nullptr;
    if (!jin) {
        why = "Jin is not known";
    } else if (!DiveCode()) {
        why = "the game's ability ask is not as expected";
    } else if (!PointDiveSpec(target)) {
        why = "the target spec could not be made";
        g_diveCode = 0;
    }
    const uint64_t movesBefore = g_jinMoves.load(std::memory_order_relaxed);
    uint64_t yesKey = 0;
    int yesReason = 0, yesType = 0;
    uintptr_t yesThing = 0;
    bool asked = false;
    for (int i = 0; i < n && !why && !yesKey; ++i) {
        // A learned key on the thing it was learned from; the rest on the table's.
        const int type = keys[i] == learned && learnedThing > 0 ? learnedThing : spec.thing;
        // The katana as everywhere else (FindKatana: his own; none without one, feat/no-katana).
        const uintptr_t thing = type == da::kKatana ? FindKatana(jin) : GadgetOfType(jin, type);
        if (!thing) {
            continue;
        }
        for (const int reason : da::kReasons) {
            da::g_ownAsk.store(true, std::memory_order_relaxed);
            const int got = CallDiveAsk(thing, keys[i], reason);
            da::g_ownAsk.store(false, std::memory_order_relaxed);
            asked = true;
            if (got < 0) {
                why = "the ask threw (the game's asks are off until it restarts)";
                g_diveCode = 0;
                break;
            }
            if (got > 0) {
                yesKey = keys[i];
                yesReason = reason;
                yesThing = thing;
                yesType = type;
                break;
            }
        }
    }
    if (!why && !asked) {
        why = spec.thing == da::kKatana ? "Jin's katana is not found"
                                        : "Jin's thing for it is not found";
    }
    *started = g_jinMoves.load(std::memory_order_relaxed) != movesBefore;
    if (yesKey) {
        Log("direct: %s asked by key %016llX%s on Jin's type-%d thing %llX at %llX, reason %d: the "
            "game TOOK it (no %s)%s",
            spec.name, static_cast<unsigned long long>(yesKey),
            yesKey == learned ? " (learned)" : "", yesType,
            static_cast<unsigned long long>(yesThing), static_cast<unsigned long long>(target),
            yesReason, spec.button, *started ? "; it started at once" : "");
        return true;
    }
    Log("direct: %s at %llX NOT taken (%s%s%s): %s instead", spec.name,
        static_cast<unsigned long long>(target),
        why ? da::AnswerName(da::Answer::Unavailable) : da::AnswerName(da::Answer::No),
        why ? ": " : "", why ? why : "", spec.button);
    return false;
}

// --- Direct asks, step 5 (DirectBlock.h): the game's guard asked by key ----------------------
// The camera update (BlockHit.cpp, ArrowDeflect.cpp, through realhit::AskGuard): the learned
// guard keys asked of Jin's katana (FindKatana: his own, none without one), reason 123 then 117,
// no spec (the dispatcher's LB plan has none). True if the game took one: `out` says which.
bool AskGuardByKey(GuardAsk* out) {
    namespace db = directblock;
    *out = GuardAsk{};
    uint64_t keys[2] = {};
    const int n = db::KeysToAsk(db::LearnedKey(db::Slot::Press), db::LearnedKey(db::Slot::Down), keys);
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    uintptr_t katana = 0;
    if (n == 0) {
        out->why = "no key learned yet";
    } else if (!jin) {
        out->why = "Jin is not known";
    } else if (!DiveCode()) {
        out->why = "the game's ability ask is not as expected";
    } else if (!(katana = FindKatana(jin))) {
        out->why = "Jin's katana is not found";
    }
    out->thing = katana;
    out->current = KatanaMoveKey(katana);
    for (int i = 0; i < n && !out->why && !out->key; ++i) {
        for (const int reason : db::kReasons) {
            directask::g_ownAsk.store(true, std::memory_order_relaxed);
            const int got = CallPlainAsk(katana, keys[i], reason);
            directask::g_ownAsk.store(false, std::memory_order_relaxed);
            out->asked = true;
            if (got < 0) {
                out->why = "the ask threw (the game's asks are off until it restarts)";
                g_diveCode = 0;
                break;
            }
            if (got > 0) {
                out->key = keys[i];
                out->reason = reason;
                break;
            }
        }
    }
    return out->key != 0;
}

enum class BackstabResult { None, GameMove, OwnHit };

// The lethal tanto (Backstab.h, 2026-12-10): which hands hold the blades (CameraProbe's tanto
// update, SetTantoHold), and the game's assassination asked by the trigger: the hold before it,
// put back after it (TakeTantoAssassinationEnd).
std::mutex g_tantoHoldLock;
backstab::Hold g_tantoHold;            // g_tantoHoldLock
uint64_t g_tantoHoldTick = 0;          // g_tantoHoldLock
backstab::Hold g_assassinBefore;       // g_tantoHoldLock
std::atomic<bool> g_moveAssassin{false};  // the game's move is the tanto's assassination

// Kage-Kubi's run (below, g_kage): whether `target` is its target in the stab's window, and the
// stab handed to the game's move (StabAnim.h: its own animation) so the run waits for it.
bool KageStabWindow(uintptr_t target);
void KageStabIsGameMove(uintptr_t target, uint64_t now);
// The hidden tanto's rows, logged once a session (`stab anim: probe`): its stealth-kill keys.
void ProbeHiddenTanto(uintptr_t jin);
// The tanto's flight (AirAssassin.h, AirAssassinStep): the camera update's own.
airassassin::Flight g_airFlight;
// The air dash (AirDash.h, AirDashStep), the camera update's own: while it lives, the blade that
// meets anybody is its strike. AirDashStrike: true, the strike was made (nothing more of this hit).
airdash::Dash g_airDash;
bool AirDashStrike(uintptr_t jin, uintptr_t target, const Hit& hit, const damage::Landed& landed, bool thrust,
                   bool suffering, const float hilt[3], const float tip[3]);

// The hit path, a real hit of the tanto in the hand (either hand, dual wielding too): a lethal
// stab (Backstab.h PartOf, Choose)? None: not one, the swing goes on as before. GameMove: the
// trigger asked the game's assassination and it took it (Jin's body is the game's, the move
// watched as any other, with `hit` made killing behind it). OwnHit: `hit` was made the mod's
// killing or heavy hit (`landed` with it); `stagger` set for a heavy one.
// `guardBroken`: his guard is broken now (the stab's animation's Staggered).
BackstabResult Backstab(uintptr_t jin, uintptr_t target, Hit* hit, damage::Landed* landed,
                        bool thrust, float before, bool* stagger, bool guardBroken) {
    *stagger = false;
    tanto::Config config;
    {
        std::lock_guard guard(g_tantoLock);
        config = g_tanto.config;
    }
    backstab::Config c = config.backstab;
    c.on = c.on && config.on;
    if (!c.on || !g_trackTanto) {
        return BackstabResult::None;
    }
    backstab::Place place;
    place.stab = backstab::Stab(thrust, landed->speed, g_swing.swept(), c.cut);
    float forward[3] = {}, him[3] = {}, me[3] = {};
    const bool placed = Read(target + 0x150, forward, sizeof(forward)) &&
                        Read(target + 0x180, him, sizeof(him)) && Read(jin + 0x180, me, sizeof(me));
    if (placed) {
        place.backAngle = backstab::BackAngle(forward, him, me);
        place.height = landed->at[2] - him[2];
    }
    float neck[3] = {NAN, NAN, NAN};
    int joint = -1;
    const bool byJoint = dismember::NeckPoint(jin, target, neck, &joint);
    if (!byJoint && placed) {
        backstab::NeckByHeight(him, neck);
    }
    place.neck = backstab::Distance(landed->at, neck);
    place.neckJoint = byJoint;
    for (int k = 0; k < 3; ++k) {
        place.at[k] = landed->at[k];
        place.neckAt[k] = neck[k];
    }
    const backstab::Part part = backstab::PartOf(c, place);
    // The trigger (Backstab.h TriggerHand): the tanto's hand's, or pinched the other hand's.
    backstab::Hold hold;
    bool holdFresh = false;
    {
        std::lock_guard guard(g_tantoHoldLock);
        hold = g_tantoHold;
        holdFresh = g_tantoHoldTick != 0 && GetTickCount64() - g_tantoHoldTick <= 200;
    }
    const int triggerHand = holdFresh ? backstab::TriggerHand(hold.tantoHand, hold.pinch) : -1;
    const bool triggerHeld = triggerHand >= 0 && xr::TriggerHeld(triggerHand);
    const bool wants = backstab::WantsAssassination(c.trigger, triggerHeld);
    char holdText[96];
    backstab::HoldText(hold, holdText, sizeof(holdText));
    char trig[96];
    std::snprintf(trig, sizeof(trig), "the %s trigger %s (assassinate %s; %s)",
                  triggerHand == 0 ? "left" : triggerHand == 1 ? "right" : "tanto's",
                  triggerHeld ? "HELD" : "not held", backstab::TriggerName(c.trigger), holdText);
    // His front and the way to Jin on the flat (Backstab.h FlatUnit), for the log.
    float front[2] = {}, toJin[2] = {};
    backstab::FlatUnit(forward[0], forward[1], front);
    backstab::FlatUnit(me[0] - him[0], me[1] - him[1], toJin);
    if (part == backstab::Part::None) {
        // Near misses, for the headset test: a tanto stab that was close to one.
        static uint32_t told = 0;
        if (place.stab && told != g_swing.number() && place.neck <= c.reach + 25.0f) {
            told = g_swing.number();
            Log("lethal tanto: swing %u at %llX: no (Jin %.0f deg from the middle of his back: his "
                "front %.2f %.2f, to Jin %.2f %.2f, %.0f cm; the blade %.0f cm from his neck%s, "
                "within %.0f, %.0f cm up; a %s at %.0f cm/s; lethal %s): %s, %s",
                g_swing.number(), static_cast<unsigned long long>(target), place.backAngle,
                front[0], front[1], toJin[0], toJin[1],
                std::sqrt((me[0] - him[0]) * (me[0] - him[0]) + (me[1] - him[1]) * (me[1] - him[1])),
                place.neck, byJoint ? " joint" : " by height", c.reach, place.height,
                thrust ? "thrust" : "cut", landed->speed, backstab::LethalName(c.lethal),
                backstab::PartName(part), trig);
        }
        return BackstabResult::None;
    }
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const eliteboss::Rank er = eliteboss::RankOf(flags, archetype);
    const backstab::Rank rank = er == eliteboss::Rank::Boss    ? backstab::Rank::Boss
                                : er == eliteboss::Rank::Elite ? backstab::Rank::Elite
                                                               : backstab::Rank::Normal;
    const uint64_t now = GetTickCount64();
    const bool quiet = g_backstabQuiet.Allows(target, now);
    const backstab::Act base = backstab::Choose(c, part, wants, rank, quiet, thrust);
    const bool aware = FoughtLately(target) || debugtools::InFight(target);
    // The stab's own animation (StabAnim.h): its kind, whether it is a kill the game's move may
    // play, and the move: a kill-eligible stab asks the game's assassination whatever the trigger.
    stabanim::Stab sa;
    sa.part = part;
    sa.backAngle = place.backAngle;
    sa.underNeck = std::isfinite(neck[2]) ? neck[2] - landed->at[2] : NAN;
    for (int k = 0; k < 3; ++k) sa.move[k] = landed->move[k];
    const stabanim::Kind kind = stabanim::Classify(sa);
    stabanim::Target st;
    st.kageCut = KageStabWindow(target);
    st.unaware = !aware;
    st.staggered = guardBroken;
    st.kills = base == backstab::Act::Kill || landed->killed;
    const stabanim::Reason reason = stabanim::ReasonOf(st);
    const stabanim::Request request = stabanim::RequestOf(config.anim, kind, reason, true);
    // From the air (AirAssassin.h): any lethal stab that meets him is the kill from above, no
    // trigger held; a boss keeps his own rule.
    const bool fromAir = rank != backstab::Rank::Boss && placed &&
                         g_airFlight.StabCounts(config.air, me[2] - him[2]);
    const backstab::Act act = fromAir ? backstab::Act::AskGame : stabanim::Upgrade(base, request);
    ProbeHiddenTanto(jin);
    if (fromAir) {
        Log("%s: a stab in the air meets %llX, the feet %.0f cm over his, the fall %.0f cm/s",
            airassassin::kName, static_cast<unsigned long long>(target), me[2] - him[2],
            g_airFlight.velocity()[2]);
        g_airFlight.Spend();
        airassassin::Live().killAt.store(now, std::memory_order_relaxed);
    }
    Log("stab anim: %llX: swing %u, a %s %s; %s (way down %.2f, %.0f cm under his neck, Jin %.0f "
        "deg from the middle of his back): %s -> %s%s",
        static_cast<unsigned long long>(target), g_swing.number(), thrust ? "thrust" : "short cut",
        landed->killed ? "that kills by its own damage" : "", stabanim::KindName(kind),
        stabanim::DownOf(sa.move), sa.underNeck, place.backAngle, stabanim::ReasonName(reason),
        stabanim::RequestName(request),
        act != base ? " (instead of the lethal tanto's own rule)" : "");
    char where[200];
    std::snprintf(where, sizeof(where),
                  "swing %u, a %s at %.0f cm/s into %s; Jin %.0f deg from the middle of his back; "
                  "the blade %.0f cm from his neck (%s%d), %.0f cm up",
                  g_swing.number(), thrust ? "thrust" : "short cut", landed->speed,
                  backstab::PartName(part), place.backAngle, place.neck,
                  byJoint ? "his joint " : "by height", byJoint ? joint : 0, place.height);
    Log("lethal tanto: %llX (%s %s, %s): %s; %s: %s",
        static_cast<unsigned long long>(target), backstab::RankName(rank), animal::Name(archetype),
        aware ? "AWARE of Jin" : "unaware", where, trig, backstab::ActText(act));
    if (act == backstab::Act::None || act == backstab::Act::Plain) {
        return BackstabResult::None;
    }
    // The mod's own hit: the killing hit (a refused ask too, any rank), or the heavy one.
    Hit own = *hit;
    own.throughGuard = true;
    if (act == backstab::Act::Heavy) {
        own.amount = backstab::HeavyAmount(hit->amount, most, c.lethalDamage);
    } else {
        own.amount = backstab::KillAmount(hit->amount, before);
    }
    // The game's assassination, asked (the trigger held), only if its pair can hold him: an enemy
    // in an attack of his own is not locked by it (Backstab.h PairRefusal, 12:16:29).
    bool asked = false;
    uint64_t yesKey = 0;
    const char* askWhy = nullptr;
    int victimMove = backstab::kStateUnread, victimPair = backstab::kStateUnread;
    {
        uintptr_t comp = 0;
        if (ReadValue(target + kHolder, &comp) && comp >= 0x10000) {
            int32_t value = 0;
            if (ReadValue(comp + gamemove::kMoveStateOffset, &value)) victimMove = value;
            if (ReadValue(comp + 0x10B0, &value)) victimPair = value;
        }
    }
    const char* holdWhy = act == backstab::Act::AskGame
                              ? backstab::PairRefusal(victimMove, victimPair)
                              : nullptr;
    if (holdWhy) {
        Log("lethal tanto: %llX: the game's assassination NOT asked: %s (his move state %d, pair "
            "state %d): its pair would not hold him (he fights on through Jin's half, and dies "
            "away from it); the mod's killing hit instead",
            static_cast<unsigned long long>(target), holdWhy, victimMove, victimPair);
    }
    if (act == backstab::Act::AskGame && !holdWhy && !g_moving.load(std::memory_order_relaxed)) {
        uintptr_t holder = 0;
        int32_t moveBefore = gamemove::kMoveStateUnknown;
        if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
            uintptr_t was = 0;
            ReadValue(holder + kAttackTarget, &was);
            if (was != target) {
                WriteTarget(holder + kAttackTarget, target);  // as X's: the game's target is him
            }
            if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) {
                moveBefore = gamemove::kMoveStateUnknown;
            }
        }
        const int64_t action = JinAction(jin);
        const uint64_t moveTick = g_jinMoves.load(std::memory_order_relaxed);
        {
            std::lock_guard guard(g_tantoHoldLock);
            g_assassinBefore = hold;
        }
        {
            std::lock_guard guard(g_moveLock);
            g_dive = DiveAsk{};
            g_pendingHit = own;
            g_pendingKnown = true;
            g_pendingKills = true;
            g_finishTarget.store(target, std::memory_order_relaxed);
            g_moveXAt.store(now, std::memory_order_relaxed);
            g_move.Start(gamemove::Kind::Backstab, now, MoveValue(gamemove::Kind::Backstab, target),
                         action, false, 1.0f, moveBefore);
            g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
            g_moveLanded.store(false, std::memory_order_relaxed);
            g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
            g_moveActed.store(false, std::memory_order_relaxed);
            g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
            g_moveIsMushin.store(false, std::memory_order_relaxed);
            g_moveTanto.store(false, std::memory_order_relaxed);
            g_moveAssassin.store(true, std::memory_order_relaxed);
            g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
            g_moveConfirmed.store(false, std::memory_order_relaxed);
            g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
            g_moving.store(true, std::memory_order_relaxed);
        }
        // Kage-Kubi's slowdown would play his half of the pair at a tenth of the speed: it ends
        // first (the game's moves are never started in it, StartMove).
        if (kagekubi::Slowed()) {
            kagekubi::EndSlow("the stab's game animation (StabAnim.h)");
        }
        // Outside the lock: the ask runs the game's plan and start, and its hooks.
        uint64_t keys[stabanim::kMostKeys] = {};
        static_assert(airassassin::kMostKeys == stabanim::kMostKeys, "one list for both");
        const int keyCount = fromAir ? airassassin::KeysFor(config.air, keys)
                                     : stabanim::KeysFor(config.anim, kind, keys);
        asked = AskBackstab(jin, target, &askWhy, &yesKey, keys, keyCount);
        const fakeattack::StealthChecks checks = fakeattack::StealthCheckCounts();
        if (yesKey) {
            const bool started = g_jinMoves.load(std::memory_order_relaxed) != moveTick;
            if (started) {
                std::lock_guard guard(g_moveLock);
                g_move.NoteStarted(now);
            }
            if (st.kageCut) {
                KageStabIsGameMove(target, now);
            }
            Log("stab anim: %llX: the game PLAYS its move for the %s stab (%s): %016llX",
                static_cast<unsigned long long>(target), stabanim::KindWord(kind),
                stabanim::ReasonName(reason), static_cast<unsigned long long>(yesKey));
            Log("lethal tanto: %llX: the game said YES to its assassination %016llX (the stealth "
                "check ran %u time(s) for him, %u yes%s); %s; the weapons before: %s (kept in the "
                "hands through it); if it never lands, the mod's killing hit; his move state %d, "
                "pair state %d at the ask",
                static_cast<unsigned long long>(target), static_cast<unsigned long long>(yesKey),
                checks.asked, checks.yes, checks.hooked ? "" : ", its hook NOT in",
                started ? "Jin's move STARTED in the ask" : "nothing started in the ask yet (300 ms)",
                holdText, victimMove, victimPair);
            *hit = own;
            return BackstabResult::GameMove;
        }
        {
            std::lock_guard guard(g_moveLock);
            g_move.Cancel();
            g_moveAssassin.store(false, std::memory_order_relaxed);
            g_moving.store(false, std::memory_order_relaxed);
            g_pendingKnown = false;
            g_pendingKills = false;
        }
        Log("stab anim: %llX: the game REFUSED its move for the %s stab (%s): the mod's killing "
            "hit instead",
            static_cast<unsigned long long>(target), stabanim::KindWord(kind),
            stabanim::ReasonName(reason));
        Log("lethal tanto: %llX: the game REFUSED its assassination (%s; the stealth check ran %u "
            "time(s) for him, %u yes%s): the mod's killing hit instead",
            static_cast<unsigned long long>(target),
            asked ? "no to every key by reason 123" : (askWhy ? askWhy : "not asked"),
            checks.asked, checks.yes, checks.hooked ? "" : ", its hook NOT in");
    }
    if (act == backstab::Act::Heavy) {
        g_backstabQuiet.Take(target, now);
        *stagger = true;
    }
    Log("lethal tanto: %llX (%s, most health %.0f): %.1f into %.2f health through his guard (the "
        "stab alone %.1f)%s",
        static_cast<unsigned long long>(target), backstab::RankName(rank), most, own.amount,
        before, hit->amount, act == backstab::Act::Heavy ? ", and a stagger" : "");
    *hit = own;
    landed->amount = own.amount;
    landed->killed = !(before > own.amount);
    return BackstabResult::OwnHit;
}

// The stab's own animation (StabAnim.h) for the katana: its kind and the move its finisher path
// asks (the end of suffering, the execution, the finisher), for the log; `chosen` that path took
// it, `kind` the game's move it chose.
void LogKatanaStab(uintptr_t jin, uintptr_t target, const damage::Landed& landed, bool thrust,
                   bool kills, bool broken, bool suffering, bool chosen, gamemove::Kind move) {
    if (!thrust || !(kills || broken || suffering)) {
        return;
    }
    float forward[3] = {}, him[3] = {}, me[3] = {};
    stabanim::Stab sa;
    if (Read(target + 0x150, forward, sizeof(forward)) && Read(target + 0x180, him, sizeof(him)) &&
        Read(jin + 0x180, me, sizeof(me))) {
        sa.backAngle = backstab::BackAngle(forward, him, me);
    }
    float neck[3] = {NAN, NAN, NAN};
    int joint = -1;
    if (!dismember::NeckPoint(jin, target, neck, &joint)) {
        backstab::NeckByHeight(him, neck);
    }
    sa.underNeck = neck[2] - landed.at[2];
    const float distance = backstab::Distance(landed.at, neck);
    for (int k = 0; k < 3; ++k) sa.move[k] = landed.move[k];
    sa.part = distance <= backstab::kReachDefault ? backstab::Part::Neck
              : sa.underNeck < 0.0f              ? backstab::Part::Head
              : stabanim::FromFront(sa.backAngle) ? backstab::Part::Body
                                                  : backstab::Part::Back;
    const stabanim::Kind kind = stabanim::Classify(sa);
    stabanim::Target st;
    st.downed = suffering;
    st.staggered = broken;
    st.kills = kills;
    const stabanim::Reason reason = stabanim::ReasonOf(st);
    stabanim::Config c;
    const stabanim::Request request = stabanim::RequestOf(c, kind, reason, false);
    Log("stab anim: %llX: the katana's thrust into the %s (%s, %.0f cm from his neck, way down "
        "%.2f): %s; the finisher path %s",
        static_cast<unsigned long long>(target), stabanim::KindWord(kind),
        stabanim::ReasonName(reason), distance, stabanim::DownOf(sa.move),
        stabanim::RequestName(request),
        chosen ? gamemove::ProfileOf(move).name : "makes no game move (the player's own hit)");
}

// Kage-Kubi's smoke (KageKubi.h JudgeSmoke): an enemy in its live smoke is blinded, and a stab
// of the tanto (or the katana) at his neck, or into his back from behind, is an assassination:
// `hit` made the mod's killing hit through his guard (no game move: Jin's body and the blade stay
// the player's). True if it was one. Near misses in the smoke are logged once a swing.
bool SmokeAssassinate(uintptr_t jin, uintptr_t target, bool blinded, Hit* hit,
                      damage::Landed* landed, bool thrust, float before, bool suffering) {
    const kagekubi::Settings s = kagekubi::Current();
    if (!blinded || !s.on || s.smokeKill == kagekubi::SmokeKill::Off) {
        return false;
    }
    kagekubi::SmokeHit in;
    in.inSmoke = blinded;
    in.blade = g_trackForeign > 0.0f ? kagekubi::Blade::Other
               : g_trackTanto        ? kagekubi::Blade::Tanto
                                     : kagekubi::Blade::Katana;
    in.stab = backstab::Stab(thrust, landed->speed, g_swing.swept(), backstab::kCutDefault);
    in.downed = suffering;
    float forward[3] = {}, him[3] = {}, me[3] = {};
    const bool placed = Read(target + 0x150, forward, sizeof(forward)) &&
                        Read(target + 0x180, him, sizeof(him)) && Read(jin + 0x180, me, sizeof(me));
    if (placed) {
        in.backAngle = backstab::BackAngle(forward, him, me);
        in.height = landed->at[2] - him[2];
    }
    float neck[3] = {NAN, NAN, NAN};
    int joint = -1;
    const bool byJoint = dismember::NeckPoint(jin, target, neck, &joint);
    if (!byJoint && placed) {
        backstab::NeckByHeight(him, neck);
    }
    in.neck = backstab::Distance(landed->at, neck);
    kagekubi::SmokePart part = kagekubi::SmokePart::None;
    const kagekubi::SmokeWhy why = kagekubi::JudgeSmoke(s, in, &part);
    const char* bladeName = in.blade == kagekubi::Blade::Tanto    ? "tanto"
                            : in.blade == kagekubi::Blade::Katana ? "katana"
                                                                  : "other blade";
    if (why != kagekubi::SmokeWhy::Yes) {
        static uint32_t told = 0;
        if (told != g_swing.number()) {
            told = g_swing.number();
            Log("%s: smoke: swing %u (%s, a %s at %.0f cm/s) at %llX in the smoke: no "
                "assassination, %s (the blade %.0f cm from his neck%s, within %.0f; Jin %.0f deg "
                "from the middle of his back, within %.0f; %.0f cm up)",
                kagekubi::kName, g_swing.number(), bladeName, thrust ? "thrust" : "cut",
                landed->speed, static_cast<unsigned long long>(target), kagekubi::SmokeWhyText(why),
                in.neck, byJoint ? " joint" : " by height", static_cast<double>(s.smokeNeck),
                in.backAngle, static_cast<double>(s.smokeCone), in.height);
        }
        return false;
    }
    Hit own = *hit;
    own.throughGuard = true;
    own.amount = backstab::KillAmount(hit->amount, before);
    const int nth = kagekubi::NoteSmokeKill();
    Log("%s: smoke: ASSASSINATION %d of this smoke: swing %u (%s, a %s at %.0f cm/s) at %llX's "
        "%s (the blade %.0f cm from his neck%s; Jin %.0f deg from the middle of his back; %.0f cm "
        "up): the mod's killing hit, %.1f into %.2f health through his guard, no game move",
        kagekubi::kName, nth, g_swing.number(), bladeName, thrust ? "thrust" : "short cut",
        landed->speed, static_cast<unsigned long long>(target), kagekubi::SmokePartName(part),
        in.neck, byJoint ? " joint" : " by height", in.backAngle, in.height, own.amount, before);
    *hit = own;
    landed->amount = own.amount;
    landed->killed = true;
    return true;
}

// --- The two-hand finishers (KatanaFinish.h, finishers.txt `two_hand ...`, docs/KATANA-FINISHERS.md) ----

std::mutex g_twoHandLock;
katanafinish::Settings g_twoHandSettings;  // g_twoHandLock (the control thread writes)
katanafinish::Settings TwoHandSettings() {
    std::lock_guard guard(g_twoHandLock);
    return g_twoHandSettings;
}

// The camera update's own: the varied choice (the perfect counters' too), the kill that plays, and the
// head that is due.
katanafinish::Picker g_killPicker;
struct KillRun {
    uintptr_t target = 0;
    uintptr_t thing = 0;      // the thing it was asked on: its moves are logged
    uint64_t key = 0, at = 0;
    uint64_t move = 0;        // that thing's current move, last seen
    bool seen = false;        // it was the kill's own
    bool landed = false;
    bool full = false;        // the long beheading: fear_finish is asked after fear_turn
    uint64_t finishAt = 0;    // when it was asked last
    int finishAsks = 0;
    bool finishTaken = false;
} g_killRun;
struct HeadDue {
    uintptr_t target = 0;
    uint64_t at = 0, deadAt = 0;
    bool byGame = false;      // the beheading: wait for the game's own call for his head
    uint64_t calledAt = 0;
    uint64_t busyAt = 0;      // the last image a game move had the body: the late hit comes after it
} g_headDue;
struct FearWatch {            // who was near at a beheading, to log whether they ran
    static constexpr int kMost = 16;
    uint64_t at = 0;
    float where[3] = {};
    uintptr_t who[kMost] = {};
    float away[kMost] = {};
    int count = 0;
} g_fearWatch;

// One of the game's kills asked at `target` by its key, reason 123, on the thing it belongs to. True:
// the game took it: the move is watched as a finisher (the katana's) or a backstab (the hidden tanto's),
// with `own` behind it when `canHit`. `*why`: why not. `stretch`: its clocks that much longer.
bool AskKill(uintptr_t jin, uintptr_t target, const katanafinish::Kill& k, const Hit& own, bool canHit,
             uint64_t now, const char** why, float stretch = 1.0f) {
    *why = nullptr;
    const bool katana = k.thing == katanafinish::kKatana;
    const uintptr_t thing = !jin ? 0 : katana ? FindKatana(jin) : GadgetOfType(jin, k.thing);
    uintptr_t holder = 0;
    if (!thing) {
        *why = katana ? "the katana is not found" : "the hidden tanto is not found";
    } else if (g_moving.load(std::memory_order_relaxed)) {
        *why = "a game move has the body";
    } else if (!DiveCode()) {
        *why = "the game's ability ask is not as expected";
    } else if (!ReadValue(jin + kHolder, &holder) || holder < 0x10000) {
        *why = "the samurai's fight component is not found";
    } else if (!PointDiveSpec(target)) {
        *why = "the target spec could not be made";
        g_diveCode = 0;
    }
    if (*why) return false;
    int32_t moveBefore = gamemove::kMoveStateUnknown;
    uintptr_t was = 0;
    ReadValue(holder + kAttackTarget, &was);
    if (was != target) WriteTarget(holder + kAttackTarget, target);
    if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) moveBefore = gamemove::kMoveStateUnknown;
    const int64_t action = JinAction(jin);
    const uint64_t moveTick = g_jinMoves.load(std::memory_order_relaxed);
    const gamemove::Kind kind = katana ? gamemove::Kind::Finisher : gamemove::Kind::Backstab;
    if (!katana) {
        std::lock_guard guard(g_tantoHoldLock);
        g_assassinBefore = g_tantoHold;
    }
    {
        std::lock_guard guard(g_moveLock);
        g_dive = DiveAsk{};
        g_pendingHit = own;
        g_pendingKnown = canHit;
        g_pendingKills = canHit;
        g_finishTarget.store(target, std::memory_order_relaxed);
        g_moveXAt.store(now, std::memory_order_relaxed);
        g_move.Start(kind, now, MoveValue(kind, target), action, false, stretch, moveBefore);
        g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
        g_moveLanded.store(false, std::memory_order_relaxed);
        g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
        g_moveActed.store(false, std::memory_order_relaxed);
        g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
        g_moveIsMushin.store(false, std::memory_order_relaxed);
        g_moveTanto.store(false, std::memory_order_relaxed);
        g_moveAssassin.store(!katana, std::memory_order_relaxed);
        g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
        g_moveConfirmed.store(false, std::memory_order_relaxed);
        g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_moving.store(true, std::memory_order_relaxed);
    }
    // Outside the lock: the ask runs the game's plan and start, and its hooks.
    bool yes = false;
    if (katana) {
        directask::g_ownAsk.store(true, std::memory_order_relaxed);
        const int got = CallDiveAsk(thing, k.key, mushin::kDiveReason);
        directask::g_ownAsk.store(false, std::memory_order_relaxed);
        yes = got > 0;
        if (got < 0) {
            *why = "the ask threw (the game's asks are off until it restarts)";
            g_diveCode = 0;
        }
    } else {
        uint64_t yesKey = 0;
        AskBackstab(jin, target, why, &yesKey, &k.key, 1);
        yes = yesKey != 0;
    }
    const bool started = g_jinMoves.load(std::memory_order_relaxed) != moveTick;
    std::lock_guard guard(g_moveLock);
    if (yes) {
        if (started) g_move.NoteStarted(now);
        return true;
    }
    g_move.Cancel();
    g_moveAssassin.store(false, std::memory_order_relaxed);
    g_moving.store(false, std::memory_order_relaxed);
    g_pendingKnown = false;
    g_pendingKills = false;
    if (!*why) *why = "the game said no";
    return false;
}

// The living enemies near a beheading, for the line that says whether they ran.
void WatchFear(uintptr_t jin, uintptr_t target, uint64_t now) {
    FearWatch w;
    if (!jin || !Read(target + 0x180, w.where, sizeof(w.where))) return;
    static debugtools::NearFoe near_[FearWatch::kMost];
    const int n = debugtools::AllFoesNear(near_, FearWatch::kMost, 1500.0f, nullptr);
    for (int i = 0; i < n; ++i) {
        float at[3] = {};
        if (near_[i].who == target || !StrikableNow(near_[i].who) ||
            !Read(near_[i].who + 0x180, at, sizeof(at))) {
            continue;
        }
        const float dx = at[0] - w.where[0], dy = at[1] - w.where[1];
        w.who[w.count] = near_[i].who;
        w.away[w.count++] = std::sqrt(dx * dx + dy * dy);
    }
    w.at = now;
    g_fearWatch = w;
}

// One of the game's kills at `target`, the varied choice for `blade` (KatanaFinish.h Picker): asked in its
// order in this frame until the game takes one, which is then followed (TwoHandStep). The one that plays,
// or null: none was taken (`*asked` of them). `who`: the asker, for the log.
const katanafinish::Kill* PlayKill(const char* who, uintptr_t jin, uintptr_t target, const Hit& own,
                                   const katanafinish::Context& context, katanafinish::Blade blade, float before,
                                   float plain, bool longBehead, uint64_t now, int* asked) {
    namespace kf = katanafinish;
    // An enemy in an attack of their own is not held by the hidden tanto's pairs (Backstab.h PairRefusal).
    int32_t victimMove = backstab::kStateUnread;
    uintptr_t comp = 0;
    if (!ReadValue(target + kHolder, &comp) || comp < 0x10000 ||
        !ReadValue(comp + gamemove::kMoveStateOffset, &victimMove)) {
        victimMove = backstab::kStateUnread;
    }
    const char* held = backstab::PairRefusal(victimMove, backstab::kStateUnread);
    const bool lbDown = input::LeftShoulderDown();
    const ULONGLONG lbUp = input::LastLeftShoulderUp();
    const bool letGo =
        gamemove::GuardStopsX(gamemove::Kind::Finisher, lbDown, lbDown ? 0 : lbUp ? now - lbUp : ~0ULL);
    static bool seeded = false;
    if (!seeded) {
        seeded = true;
        g_killPicker.Seed(now * 0x9E3779B97F4A7C15ull | 1);
    }
    enemydodge::LetGo(target, "a kill of the game's starts on him");
    const kf::Order order = g_killPicker.Next(context, blade);
    *asked = order.count;
    bool lowered = false;
    for (int i = 0; i < order.count; ++i) {
        const kf::Kill* k = order.kill[i];
        const bool katana = k->thing == kf::kKatana;
        const bool full = k->key == kf::kBehead && longBehead;
        if (full) k = kf::Find(kf::kBeheadIntro);
        if (held && !katana) {
            Log("%s: %d of %d: %s (%016llX) not asked: %s", who, i + 1, order.count, k->name,
                static_cast<unsigned long long>(k->key), held);
            continue;
        }
        if (katana && !lowered && before > plain * 0.5f) {
            lowered = true;  // so that the game's own attack kills, with its finisher (as Meet's X)
            LowerHealth(target, plain * 0.5f);
        }
        const char* no = nullptr;
        const bool yes = AskKill(jin, target, *k, own, true, now, &no, full ? 3.5f : 1.0f);
        g_killPicker.Answered(k->key, yes);
        char tally[96];
        g_killPicker.Tell(k->key, tally, sizeof(tally));
        Log("%s: %d of %d: %s (%016llX, type %d, %s; %s): %s%s", who, i + 1, order.count, k->name,
            static_cast<unsigned long long>(k->key), k->thing, k->proven ? "proven" : "a guess", tally,
            yes ? "the game TOOK it" : "no: ", yes ? "" : no ? no : "?");
        if (!yes) continue;
        if (katana && letGo) {
            input::LetGoOfLbThenPressAttack(0, 0, gamemove::kLetGoHoldMs, input::PressWho::RealHit);
        }
        g_killRun = KillRun{};
        g_killRun.target = target;
        g_killRun.thing = katana ? FindKatana(jin) : GadgetOfType(jin, k->thing);
        g_killRun.key = k->key;
        g_killRun.at = now;
        g_killRun.full = full;
        if (k->head) WatchFear(jin, target, now);
        return k;
    }
    return nullptr;
}

// What a real strike that met him becomes with both hands on the blade and the right trigger held
// (KatanaFinish.h Judge). GameMove: one of the game's kills plays. OwnKill: `hit` was made the mod's
// killing hit (the game took none, or the blade is an enemy's sword: the game's moves would show the
// katana), and the head is due if the strike met it. None: the strike as any other.
// `guardUp`: the blade met his guard and went through it.
enum class TwoHandResult { None, GameMove, OwnKill };
TwoHandResult TwoHandFinish(uintptr_t jin, uintptr_t target, Hit* hit, damage::Landed* landed, bool thrust,
                            float before, float plain, bool guardUp, bool guardBroken, bool suffering) {
    namespace kf = katanafinish;
    const uint64_t now = GetTickCount64();
    const kf::Settings s = TwoHandSettings();
    kf::Input in;
    in.finishers = g_finishers.load(std::memory_order_relaxed);
    in.second = g_secondTrack;
    in.tanto = g_trackTanto;
    in.foreign = g_trackForeign > 0.0f;
    in.foreignSword = in.foreign && !g_trackShares.on;
    in.twoHands = g_twoHands;
    in.trigger = xr::TriggerHeld(1);
    {
        std::lock_guard guard(g_tantoHoldLock);
        in.pinched = g_tantoHoldTick != 0 && now - g_tantoHoldTick <= 200 && g_tantoHold.pinch;
    }
    kf::Why why = kf::Why::Yes;
    if (kf::Judge(s, in, &why) == kf::Act::None) return TwoHandResult::None;  // not asked for: no line
    in.down = suffering;
    in.boss = BossForCut(target);
    in.riding = g_mounts.riding();
    {
        std::lock_guard guard(g_tantoLock);
        in.air = g_tantoTick != 0 && PoseFresh(g_tantoTick, now) && g_tanto.airborne;
    }
    in.airDash = g_airDash.live();
    in.mushin = mushin::Active();
    in.slowBeat = challenge::Slowed() || kagekubi::Slowed() || PerfectSlowed() || blockhit::CounterWindow();
    in.moving = g_moving.load(std::memory_order_relaxed) || Finishing();
    in.guardUp = guardUp;
    in.guardBroken = guardBroken;
    in.unaware = !FoughtLately(target) && !debugtools::InFight(target);
    in.katanaOwned = KatanaOwned();
    const FoeNow who = FoeOf(target);
    const bool brute = who.foe == guardstagger::Foe::Brute;
    in.tough = brute || ReactRank(target) > 0;
    in.kills = !(before > landed->amount);
    const kf::Act act = kf::Judge(s, in, &why);

    kf::Met met;
    for (int i = 0; i < 3; ++i) {
        met.at[i] = landed->at[i];
        met.move[i] = landed->move[i];
    }
    met.thrust = thrust;
    if (!Read(target + 0x180, met.feet, sizeof(met.feet)) || !Read(jin + 0x180, met.jin, sizeof(met.jin)) ||
        !Read(target + 0x150, met.forward, sizeof(met.forward))) {
        Log("%s: %llX cannot be placed: the strike as any other", kf::kName, static_cast<unsigned long long>(target));
        return TwoHandResult::None;
    }
    int joint = -1;
    met.neckKnown = dismember::NeckPoint(jin, target, met.neck, &joint);
    const kf::Strike strike = kf::Read(s, met);
    Log("%s: swing %u, both hands and the right trigger held: %s into %s of %llX (%s %s, %s; %.0f cm up, %.0f cm to "
        "the right, %.0f cm from the neck%s; from %s; %.1f health%s): %s%s",
        kf::kName, g_swing.number(), kf::StrokeName(strike.stroke), kf::HeightName(strike),
        static_cast<unsigned long long>(target), guardstagger::Name(who.foe), animal::Name(who.archetype),
        in.unaware ? "unaware" : "aware", strike.height, strike.side, strike.neckAway,
        met.neckKnown ? " joint" : " (by height)", strike.behind ? "behind" : "the front", before,
        guardBroken ? ", the guard broken" : "",
        act == kf::Act::AskGame   ? "the game's kills asked"
        : act == kf::Act::OwnKill ? "the mod's own kill (an enemy's sword: the game's moves show the katana)"
                                  : "NO finisher: ",
        act == kf::Act::None ? kf::WhyText(why) : "");
    if (act == kf::Act::None) return TwoHandResult::None;

    Hit own = *hit;
    own.throughGuard = true;
    own.amount = backstab::KillAmount(hit->amount, before);
    const kf::Context context = kf::ContextOf(s, strike, brute);
    const auto headDue = [&](bool byGame) {
        if (!context.head) return;
        g_headDue = HeadDue{};
        g_headDue.target = target;
        g_headDue.at = now;
        g_headDue.byGame = byGame;
    };
    if (act == kf::Act::AskGame) {
        int asked = 0;
        if (const kf::Kill* k = PlayKill(kf::kName, jin, target, own, context, kf::Blade::Katana, before, plain, s.full, now,
                                         &asked)) {
            headDue(k->head);
            *hit = own;
            return TwoHandResult::GameMove;
        }
        Log("%s: the game took none of %d on %llX: the mod's killing hit%s", kf::kName, asked,
            static_cast<unsigned long long>(target), context.head ? ", and the head comes off" : "");
    }
    headDue(false);
    *hit = own;
    landed->amount = own.amount;
    landed->killed = true;
    return TwoHandResult::OwnKill;
}

// The camera update, after the game's move was watched: keeps the right trigger, follows the kill that
// plays, asks the long beheading's last part, takes the head off and says whether anybody ran.
void TwoHandStep(uintptr_t jin, uint64_t now, bool dead, bool twoHands) {
    namespace kf = katanafinish;
    const kf::Settings s = TwoHandSettings();
    {
        kf::Input in;
        in.finishers = g_finishers.load(std::memory_order_relaxed);
        in.twoHands = twoHands;
        in.riding = g_mounts.riding();
        bool blade = false;
        {
            std::lock_guard guard(g_lock);
            blade = swinggate::Fresh(g_tick, now, 100);
            in.tanto = g_mainTanto;
            in.foreign = g_mainForeign > 0.0f;
            in.foreignSword = in.foreign && !g_mainShares.on;
        }
        {
            std::lock_guard guard(g_tantoHoldLock);
            in.pinched = g_tantoHoldTick != 0 && now - g_tantoHoldTick <= 200 && g_tantoHold.pinch;
        }
        static bool spent = false;
        const bool held = xr::TriggerHeld(1);
        if (jin && !dead && blade && kf::KeepsTrigger(s, in)) {
            kf::Live().readyAt.store(now, std::memory_order_relaxed);
            if (held && !spent) {
                spent = true;
                chihomura::TriggerSpent("the two-hand finisher's");
            }
        }
        if (!held) spent = false;
    }
    KillRun& run = g_killRun;
    if (run.target) {
        const uint64_t move = KatanaMoveKey(run.thing);
        if (move != run.move) {
            run.move = move;
            run.seen = run.seen || move == run.key;
            Log("%s: %s: %llu ms: the thing's move is %016llX (%s)", kf::kName, kf::NameOf(run.key),
                static_cast<unsigned long long>(now - run.at), static_cast<unsigned long long>(move),
                move == kf::kBeheadTurn ? "fear_turn" : kf::NameOf(move));
        }
        if (g_moveLanded.load(std::memory_order_relaxed) && !run.landed) {
            run.landed = true;
            Log("%s: %s LANDED on %llX %llu ms after the ask (life state %d)", kf::kName, kf::NameOf(run.key),
                static_cast<unsigned long long>(run.target), static_cast<unsigned long long>(now - run.at),
                LifeOf(run.target));
        }
        // The long beheading: he is held and turned; its last part is asked as the game's script asks it.
        if (run.full && !run.finishTaken && move == kf::kBeheadTurn && run.finishAsks < 15 &&
            now - run.finishAt >= 150 && StrikableNow(run.target) && PointDiveSpec(run.target)) {
            run.finishAt = now;
            ++run.finishAsks;
            int got = 0;
            for (const int reason : directask::kReasons) {
                got = CallDiveAsk(run.thing, kf::kBeheadFinish, reason);
                if (got != 0) break;
            }
            if (got < 0) g_diveCode = 0;
            run.finishTaken = got != 0;
            Log("%s: fear_finish asked (%d): %s", kf::kName, run.finishAsks,
                got > 0 ? "the game TOOK it" : got < 0 ? "the ask THREW" : "no");
        }
        if (!g_moving.load(std::memory_order_relaxed)) {
            g_killPicker.Ended(run.key, run.landed);
            Log("%s: %s is over %llu ms after the ask: %s (life state %d)", kf::kName, kf::NameOf(run.key),
                static_cast<unsigned long long>(now - run.at), run.landed ? "landed" : "it NEVER landed",
                LifeOf(run.target));
            run = KillRun{};
        }
    }
    HeadDue& due = g_headDue;
    if (due.target) {
        if (due.byGame && !due.calledAt) {
            int slot = -1;
            bool his = false;  // the row is one of this enemy's own
            if (const uint64_t at = dismember::GameAskedHead(due.target, due.at, &slot, &his)) {
                due.calledAt = now;
                Log("%s: the game's beheading calls for the head of %llX %llu ms after the ask (slot %d): %s", kf::kName,
                    static_cast<unsigned long long>(due.target), static_cast<unsigned long long>(at - due.at), slot,
                    his ? "it has the leader's head row, the game takes it" : "no head row: the mod takes it");
                if (his) due = HeadDue{};
            }
        }
        const int32_t life = due.target ? LifeOf(due.target) : 0;
        const bool gone = due.target && (life == gamemove::kDead || (life != gamemove::kDowned && !(Health(due.target) > 0.0f)));
        if (gone && !due.deadAt) due.deadAt = now;
        // Not into a living pair: only once dead. The beheading waits for the game's own moment, a while.
        const bool moving = g_moving.load(std::memory_order_relaxed);
        if (moving || due.busyAt < due.at) due.busyAt = now;
        if (gone && (!due.byGame || due.calledAt || !moving || now - due.deadAt >= 700)) {
            dismember::Blow b;
            b.target = due.target;
            b.jin = jin;
            b.swing = g_swingNumber;
            b.via = "the two-hand finisher";
            int32_t archetype = -1;
            b.archetype = ReadValue(due.target + animal::kArchetype, &archetype) ? animal::Name(archetype) : "unknown";
            b.ally = IsAlly(due.target);
            b.boss = BossForCut(due.target);
            Log("%s: the HEAD of %llX comes off %llu ms after the strike, %llu ms after death (%s); dismember.txt's own "
                "gates follow",
                kf::kName, static_cast<unsigned long long>(due.target), static_cast<unsigned long long>(now - due.at),
                static_cast<unsigned long long>(now - due.deadAt),
                due.calledAt ? "as the game's clip called for it" : due.byGame ? "the game's clip never called for it" : "the mod's");
            dismember::KageKubiCut(b);
            due = HeadDue{};
        } else if (due.target && !gone && now - due.busyAt >= 2500) {
            Log("%s: no head: %llX still lives %llu ms after the strike", kf::kName,
                static_cast<unsigned long long>(due.target), static_cast<unsigned long long>(now - due.at));
            due = HeadDue{};
        }
    }
    FearWatch& w = g_fearWatch;
    if (w.at && now - w.at >= 4000) {
        int ran = 0, left = 0;
        for (int i = 0; i < w.count; ++i) {
            float at[3] = {};
            if (!StrikableNow(w.who[i]) || !Read(w.who[i] + 0x180, at, sizeof(at))) continue;
            ++left;
            const float dx = at[0] - w.where[0], dy = at[1] - w.where[1];
            if (std::sqrt(dx * dx + dy * dy) - w.away[i] >= 200.0f) ++ran;
        }
        Log("%s: 4 s after the beheading: of %d living enemies within 15 m, %d moved 2 m or more away from the body "
            "(the game's terrify, if they run)",
            kf::kName, left, ran);
        w = FearWatch{};
    }
}

// enemy_react.txt (EnemyAIReact.h): his soft parry. The owner, 2026-12-18: "We also need to add the
// ability for enemies to soft parry you, we had it before but it needed some work". Before, his
// "parry" was the paired deflect (fake_guard.txt), a pair that took Jin's body for up to 800 ms;
// the guard rework (enemy_guards.txt ai) left it out. Now he plays his own half of the game's
// Reversed outcome (10: the defender's parry of an attack) alone, on his own body, and the blade is
// turned aside the way the mod shows a guard (sparks, the push on the hand and blade, the clash in
// the controller); the swing ends there. His AI is told Jin's move ended Reversed (fake_events.txt),
// so his own response to a parried attack (his counter) is the game's. His Blocked (9) when his
// Reversed does not start. True: the contact is his.
bool SoftParry(uintptr_t jin, uintptr_t target, const Hit& hit, int point, int type, const char* why) {
    if (!g_swing.Guarded(target, point)) {
        return false;
    }
    g_metSwing = g_swing.number();
    bladebody::NoteGuarded(bladebody::SlotOf(g_trackTanto, g_trackForeign > 0.0f, g_secondTrack), target);
    NoteBladeMet(g_swing.number(), target);
    g_guardedTarget.store(target, std::memory_order_relaxed);
    g_guardedAt.store(GetTickCount64(), std::memory_order_relaxed);
    constexpr int kReversed = 10;
    const char* animation = nullptr;
    if (enemyreaction::OnAsked(target, jin, kReversed, "soft parry")) {
        animation = "his parry, his half of the game's Reversed outcome (10): STARTED";
    } else if (enemyreaction::OnAsked(target, jin, enemyreaction::kBlocked, "soft parry (his block instead)")) {
        animation = "his Blocked reaction (9): his Reversed (10) did not start";
    } else {
        animation = "NOTHING of his: neither his Reversed (10) nor his Blocked (9) started (the reaction: lines say why)";
    }
    blockhit::Met met;
    met.guard = blade::Guard::Block;
    met.twoHands = g_twoHands;
    met.type = type;
    met.source = blockhit::Source::Guarded;
    met.owner = target;
    for (int k = 0; k < 3; ++k) {
        met.at[k] = hit.at[k];
        met.move[k] = -hit.speed[k];  // back the way it came: the blade turned aside
    }
    blockhit::Show(met);
    fakeattack::NoteContact(target, kReversed);  // fake_events.txt: his response to a parried attack
    arbiter::NoteContact(kReversed);
    Log("guard: swing %u at %llX (%.2f health): his SOFT PARRY turns the blade aside (%s); the swing ends",
        g_swing.number(), static_cast<unsigned long long>(target), Health(target), why ? why : "");
    enemyai::react::Keep(target, g_swing.number(), enemyai::react::Outcome::Parried, why, animation);
    return true;
}

// Something is in the blade's way at `point`. True if it was a hit. `hilt` is where the
// drawn blade starts: it reaches further than that blade, but not through walls.
bool Meet(uintptr_t jin, uintptr_t ignore, const groundray::BladeHit& ray, int point,
          const float from[3], const float to[3], const float hilt[3], const float tip[3]) {
    uintptr_t parts = 0, vtable = 0;
    animal::Class cls = animal::Class::Other;
    const uintptr_t target = CharacterIn(jin, ray, &parts, &cls);
    if (!target) {
        return false;
    }
    PersonSparks(target, ray, from, to);
    ReadValue(target, &vtable);
    g_bladeScale = swing::BladeScale(backstab::Distance(hilt, tip));
    animal::Seen seen;
    const animal::Target judged = Judge(target, cls, &seen);
    if (judged == animal::Target::None) {
        return false;
    }
    // One of Jin's own (Sides.h): the blade passes him by, and the next ray goes on.
    if (judged == animal::Target::Person && IsAlly(target)) {
        Why("an ally (his side is Jin's)", target, vtable);
        return false;
    }
    if (judged == animal::Target::OwnHorse) {
        Why(seen.target == seen.mount ? "the horse Jin rides" : "Jin's own horse", target, vtable);
        return false;
    }
    if (judged == animal::Target::Off) {
        Why("an animal, and animal_hits.txt is off", target, vtable);
        return false;
    }
    const bool isAnimal = judged == animal::Target::Animal;
    const bool riding = g_mounts.riding();
    if (parts != target + kPartsOf) {
        Why("the part is not the target's", target, vtable);
        return false;
    }
    // A downed enemy with no health is not dead yet: a stab ends his suffering (finishers.txt).
    // Where that move cannot play, the player's own blow ends it (Suffering.h, below).
    const bool suffering = !isAnimal && Suffering(target);
    if (!(Health(target) > 0.0f) && !suffering) {
        Why("no health", target, vtable);
        return false;
    }
    // The attack cooldown after a block (BlockCooldown.h, real_hits.txt block_cooldown, the owner
    // 2026-12-16): just after a guard of the player's stopped an attack, the stroke that touches
    // anyone is held (no damage, no stagger, no kill) and hits nobody for the rest of it. In the
    // game's slow motion after a perfect parry its counter (the game's move) may still start:
    // `heldButCounter` holds only the player's own hit, below.
    const HeldNow held = BlockHeld();
    const bool heldButCounter = held.holds && blockhit::CounterWindow();
    const char* heldWeapon = TrackWeapon();
    if (held.holds && !heldButCounter) {
        if (g_swing.MayMeet(target, point)) {
            HoldHit(held, heldWeapon, target, Meets(point),
                    isAnimal ? " (an animal)" : "");
            g_swing.Spend();
        }
        return false;
    }
    // Not the one Jin guarded against just now, or anyone if that is not known; another
    // enemy only by a clearly meant cut (MeantAfter, below). After a guard with the blade
    // (not a parry), a clearly meant counter-cut lands past swing::kPhysicalNoHitMs (bout 160).
    // In a perfect's slow motion a new swing is his answer (PerfectSlow.h): not held off.
    const bool perfectOpen =
        PerfectOpen() && (g_secondTrack || g_swing.number() != g_perfectSwing);
    if (const swing::Guarding guarding = blockhit::GuardingFor(target);
        !perfectOpen && swing::GuardKeepsOff(guarding, Meets(point), g_bladeScale)) {
        static ULONGLONG told = 0;
        if (GetTickCount64() - told >= 500) {
            told = GetTickCount64();
            Log("real hit: swing %u at %llX: Jin guarded %llu ms ago (%s), %s; %.0f cm/s, %.0f "
                "needed after %llu ms",
                g_swing.number(), static_cast<unsigned long long>(target), guarding.since,
                swing::Name(guarding.why),
                guarding.guardFor == swing::GuardFor::This ? "against him" : "against nobody known",
                Meets(point), swing::GuardedTouch(g_bladeScale),
                guarding.why == swing::GuardingWhy::Parry ? swing::kParryNoHitMs
                                                           : swing::kPhysicalNoHitMs);
        }
        Why(guarding.guardFor == swing::GuardFor::This ? "Jin guarded just now, against him"
                                                       : "Jin guarded just now",
            target, vtable);
        return false;
    }
    float deep = 0.0f, length = 0.0f;
    for (int k = 0; k < 3; ++k) {
        deep += (tip[k] - ray.at[k]) * (tip[k] - hilt[k]);
        length += (tip[k] - hilt[k]) * (tip[k] - hilt[k]);
    }
    deep /= std::fmax(1.0f, std::sqrt(length));
    const float run = isAnimal ? animal::RunCredit(riding, g_run) : g_run;
    const swing::Judged stroke = g_swing.Judge(deep, run, g_bladeScale);
    if (stroke.stroke == swing::Stroke::None) {
        NoteRefused(deep, run);
        static ULONGLONG logged = 0;
        if (GetTickCount64() - logged >= 500) {
            logged = GetTickCount64();
            Log("real hit: none, only a %s (%.0f cm swept, %.0f by the hand, %.0f forward with "
                "%.0f by the hand, %.0f deep; %.0f needed with %.0f by the hand, running %.0f "
                "cm/s)",
                g_swing.thrust() ? "poke" : "flick", g_swing.swept(), g_swing.hand(),
                g_swing.travel(), g_swing.thrustHand(), deep, swing::CutNeeded(run) * g_bladeScale,
                swing::HandNeeded(run, g_swing.swept(), g_bladeScale), run);
        }
        Tally(g_swing.thrust() ? "only a poke" : "only a flick");
        debugtools::SwingRefused(g_swing.thrust() ? "only a poke" : "only a flick", target);
        return false;
    }
    // A cut or a thrust from here on: the image alone says less, as a thrust's tip may go
    // sideways in him (Swing.h Judge).
    const bool thrust = stroke.stroke == swing::Stroke::Thrust;
    if (!perfectOpen && blockhit::Clashes(target)) {  // his attack's window stays open as long as the world is slow
        Why("the blades clash", target, vtable);
        return false;
    }
    groundray::BladeHit between;
    uintptr_t other = 0;
    if (groundray::CastBlade(hilt, ray.at, ignore, &between) &&
        !CharacterIn(jin, between, &other)) {
        Why("something is in between", target, vtable);
        return false;
    }
    const uintptr_t weapon = FindLender(jin);  // the katana's, the tanto's, or the last seen
    if (!weapon) {
        Why("no weapon object of Jin's to lend the hit: attack once with a button", target, vtable);
        return false;
    }
    static uintptr_t used = 0;
    if (used != weapon) {
        used = weapon;
        Log("real hit: uses Jin's weapon %llX", static_cast<unsigned long long>(weapon));
    }
    Hit hit;
    if (const char* why = ReadWeapon(weapon, &hit)) {
        Why(why, target, vtable);
        return false;
    }
    bool may = false;
    if (!MayHit(weapon, target, &may)) {
        g_failed.store(true);
        Log("real hit: asking whether it may hit FAILED: OFF until the game restarts");
        return false;
    }
    if (!may) {
        Why("the game does not allow it", target, vtable);
        return false;
    }
    float normal = 0.0f;
    for (int k = 0; k < 3; ++k) {
        hit.at[k] = ray.at[k];
        hit.speed[k] = (to[k] - from[k]) / std::fmax(0.002f, g_since);
        normal += ray.normal[k] * ray.normal[k];
    }
    normal = std::sqrt(normal);
    if (!(normal > 0.9f && normal < 1.1f) ||
        !std::isfinite(hit.speed[0] + hit.speed[1] + hit.speed[2])) {
        return false;
    }
    for (int k = 0; k < 3; ++k) {
        hit.out[k] = ray.normal[k] / normal;
    }
    const float raw[3] = {hit.speed[0], hit.speed[1], hit.speed[2]};  // death_anims.txt
    const float speed = std::sqrt(hit.speed[0] * hit.speed[0] + hit.speed[1] * hit.speed[1] +
                                  hit.speed[2] * hit.speed[2]);
    if (speed > kFastest) {
        for (int k = 0; k < 3; ++k) {
            hit.speed[k] *= kFastest / speed;
        }
    }
    hit.at[3] = 1.0f;
    hit.speed[3] = 3.0f;  // as in every hit that was recorded
    hit.target = target;
    hit.targetPart = ray.part;
    Guard guard;
    // In the game's slow motion the enemy is open: no guard of his stops the swing. Nor
    // when the game has broken his guard (Broken.h).
    const bool guardBroken = Broken(target);
    // In Kage-Kubi's live smoke he is blinded (KageKubi.h InSmoke): no guard of his either.
    bool smokeBlind = false;
    if (!isAnimal) {
        float feet[3] = {};
        smokeBlind = Read(target + 0x180, feet, sizeof(feet)) && kagekubi::InSmoke(feet);
    }
    // The air dash's strike goes through his guard (a boss's holds).
    const bool fromDash = !isAnimal && g_airDash.live() && !BossForCut(target);
    const bool mayGuard = !isAnimal && !suffering && !blockhit::SlowMotion() && !guardBroken &&
                          !smokeBlind && !fromDash;
    // The owner, 2026-12-04: "you can cut through the enemy's guard. This is a buff for Jin."
    // On by default (no_guard_cut.txt turns it off), and always in Mushin (Mushin.h).
    // enemy_guards.txt `cut` (EnemyGuard.h, 2026-12-15): only a firm swing cuts through.
    const float guardPower = GuardPower(point, thrust);
    const float cutPower = g_guardCutPower.load(std::memory_order_relaxed);
    const guardstagger::Config stagger = StaggerNow();
    mushin::GuardCut guardCut =
        isAnimal ? mushin::GuardCut::Kept
                 : mushin::DecideGuard(mushin::GuardCutOn(), mushin::Active(), guardPower,
                                       cutPower);
    const bool guardAi = g_guardAi.load(std::memory_order_relaxed) &&
                         g_guards.load(std::memory_order_relaxed);
    bool guarded = mayGuard && g_guards.load(std::memory_order_relaxed) &&
                   (ShieldBetween(jin, ignore, hilt, ray.at, &guard) ||
                    WeaponBetween(target, hilt, ray.at, hit.speed, &guard)) &&
                   Facing(guard.owner ? guard.owner : target, hilt, guard.type);
    // guard_stagger.txt (GuardStagger.h): a shield covers only the side it is held on, and while
    // it is raised no swing cuts through it (it wears, and he reacts); Mushin's still does.
    bool shieldHolds = false;
    if (stagger.on && guarded && enemyguard::IsShield(guard.type)) {
        const uintptr_t owner = guard.owner ? guard.owner : target;
        float place[3] = {}, forward[3] = {};
        if (Read(owner + 0x180, place, sizeof(place)) && Read(owner + 0x150, forward, sizeof(forward)) &&
            !guardstagger::Covers(place, forward, guard.shield, hilt, stagger.arc)) {
            guarded = false;
            static ULONGLONG said = 0;
            if (GetTickCount64() - said >= 500) {
                said = GetTickCount64();
                Log("guard stagger: swing %u at %llX comes to his open side, not the shield's (`arc` "
                    "%.0f): it lands",
                    g_swing.number(), static_cast<unsigned long long>(target), stagger.arc);
            }
        } else if (guardCut == mushin::GuardCut::Cut && guardstagger::ShieldHolds(stagger, guardPower)) {
            guardCut = mushin::GuardCut::Kept;
            shieldHolds = true;
        }
    }
    // The guard rework (enemy_guards.txt `ai`): the blade met his weapon or shield; it stops only
    // while his guard window (the game's guard animation) is up, held kAiHoldMs so a frame of a
    // closed tag does not flip it. No paired deflect and no forced pose below: his guard is his.
    // enemy_react.txt (EnemyAIReact.h): this swing's outcome on him, if one was kept already (a hit
    // that landed is not followed by "his raised guard stops it" from a later image of it).
    const uint32_t swingNo = g_swing.number();
    const bool reactOn = !isAnimal && enemyai::react::On();
    const enemyai::react::Outcome keptBefore =
        reactOn ? enemyai::react::Kept(target, swingNo) : enemyai::react::Outcome::None;
    const bool metThing = guarded;  // the blade met his weapon or shield from in front (the rays)
    bool aiUp = false;
    if (reactOn && enemyai::react::Landed(keptBefore)) {
        guarded = false;
    }
    if (guardAi) {
        enemydefend::NoteThreat(target);
        if (guarded) {
            const uintptr_t owner = guard.owner ? guard.owner : target;
            uint64_t ago = ~0ull;
            const int w = fakeattack::GuardWindow(owner, &ago);
            // After a heavy reaction he cannot raise it again at once (GuardStagger.h Down).
            const bool knocked =
                stagger.on && guardstagger::Down(g_guardBook.Find(owner), GetTickCount64());
            const bool up = enemyguard::AiUp(w, ago) && !knocked;
            aiUp = up;
            enemyguard::AiVerdict verdict = enemyguard::DecideAi(
                mayGuard, true, up, guardCut != mushin::GuardCut::Kept);
            static ULONGLONG logged = 0;
            if (GetTickCount64() - logged >= 200) {
                logged = GetTickCount64();
                Log("guard: swing %u at %llX: ai: the blade met his thing of type %d; his guard "
                    "window %d (seen open %lld ms ago): %s (power x%.2f, the cut's x%.2f)",
                    g_swing.number(), static_cast<unsigned long long>(target), guard.type, w,
                    ago == ~0ull ? -1LL : static_cast<long long>(ago), enemyguard::AiName(verdict),
                    guardPower, cutPower);
            }
            guarded = verdict == enemyguard::AiVerdict::Stopped ||
                      verdict == enemyguard::AiVerdict::CutThrough;
        }
    }
    // shield_stop.txt (ShieldStop.h): a board is wood whatever his guard. A blow whose way goes through one
    // before it meets him is his shield's, and never cuts through; one that goes round it lands.
    bool boardMet = false;
    if (!isAnimal && !smokeBlind && !fromDash) {
        shieldstop::Board board;
        if (shieldstop::Meets(bladebody::SlotOf(g_trackTanto, g_trackForeign > 0.0f, g_secondTrack), hilt, from, ray.at,
                              g_swing.number(), target, &board)) {
            guarded = shieldHolds = boardMet = true;
            guardCut = mushin::GuardCut::Kept;
            guard.type = board.type;
            guard.owner = board.bearer;
            std::memcpy(guard.at, board.at, sizeof(guard.at));
            std::memcpy(guard.shield, board.shield, sizeof(guard.shield));
        }
    }
    // fake_guard.txt: a foe whose guard window is open (the game's own test for blocking a
    // real X, +0x86F0F0) blocks a VR hit that comes from in front of him: no damage, sparks
    // and recoil as for a guard of his weapon.
    bool byWindow = false;
    uint64_t openAgo = ~0ull;
    const int window = guarded || !mayGuard ? -1 : fakeattack::GuardWindow(target, &openAgo);
    const bool facing = window >= 1 && FacesFrom(target, hilt);
    if (window >= 0 || (!mayGuard && fakeattack::GuardWindow(target) >= 0)) {
        static ULONGLONG logged = 0;
        if (!(window >= 1 && facing) && GetTickCount64() - logged >= 200) {
            logged = GetTickCount64();
            Log("guard: swing %u at %llX not blocked by his guard window: %s%s (last seen open %lld ms ago)",
                g_swing.number(), static_cast<unsigned long long>(target),
                !mayGuard ? (isAnimal ? "an animal" : suffering ? "a finisher" : guardBroken ? "his guard is broken" : "slow motion")
                : window == 0 ? "it is closed" : "he does not face the blade",
                window == 2 ? " (open moments ago)" : "",
                openAgo == ~0ull ? -1LL : static_cast<long long>(openAgo));
        }
    }
    // Owner, 2026-12-03: our guard mod's no-damage block is OFF (the clash sparks stay);
    // guard_window_block.txt brings it back.
    static ULONGLONG checked = 0;
    static bool windowBlock = false;
    if (GetTickCount64() - checked > 2000) {
        checked = GetTickCount64();
        char dir[MAX_PATH] = {};
        GetModuleFileNameA(nullptr, dir, MAX_PATH);
        if (char* slash = std::strrchr(dir, 0x5C)) {  // the last backslash
            slash[1] = 0;
        }
        std::strncat(dir, "guard_window_block.txt", MAX_PATH - std::strlen(dir) - 1);
        const bool on = GetFileAttributesA(dir) != INVALID_FILE_ATTRIBUTES;
        if (on != windowBlock) {
            Log("guard: guard_window_block.txt: an open guard window blocks VR hits: %s", on ? "ON" : "off");
        }
        windowBlock = on;
    }
    // enemy_react.txt (EnemyAIReact.h, docs/ENEMY-REACTIONS.md): the swing's ONE outcome on him, with
    // his answer at its start: dodged (his sidestep runs: the blade misses), parried (his soft parry),
    // guarded (the blade met his raised guard, his shield's wood, or his guard pose covers his front),
    // cut through, or hurt; and kept for the rest of the swing.
    enemyai::react::ContactOut react;
    if (reactOn) {
        enemyai::react::ContactIn rin;
        rin.swing = swingNo;
        rin.now = GetTickCount64();
        rin.mayGuard = mayGuard && !kanashibari::IsBound(target);
        rin.met = metThing;
        rin.guardUp = aiUp;
        rin.windowNow = mayGuard && fakeattack::GuardWindow(target) == 1;
        rin.front = FacesFrom(target, hilt);
        rin.cutsThrough = guardCut != mushin::GuardCut::Kept;
        rin.board = boardMet;
        react = enemyai::react::AtContact(target, rin);
        using enemyai::react::Outcome;
        if (react.caught) {
            enemydodge::LetGo(target, "caught in his dodge (enemy_react.txt): his reaction to the blade plays");
        }
        if (react.outcome == Outcome::Dodged) {
            if (!react.kept) {
                fakeattack::Drop(target);
                enemyai::react::Keep(target, swingNo, Outcome::Dodged, react.why,
                                     "his sidestep, running already (no damage, no sparks)");
            }
            Why("he dodges it (enemy_react.txt)", target, vtable);
            return false;
        }
        if (react.outcome == Outcome::Parried) {
            if (react.kept) {
                return false;  // turned aside already: this swing hits him no more
            }
            const int type = metThing && !boardMet ? guard.type : 7;  // what he parries with
            return SoftParry(jin, target, hit, point, type, react.why);
        }
        if (react.outcome == Outcome::Guarded && !guarded) {
            // His raised guard pose covers his front (no ray met his weapon): his guard takes it,
            // so the guard the player sees and hears is what the blade gets.
            guarded = true;
            guard = {};
            guard.type = 7;  // his katana
            guard.owner = target;
            for (int k = 0; k < 3; ++k) {
                guard.at[k] = ray.at[k];
            }
        } else if (react.outcome == Outcome::CutThrough && !guarded) {
            guarded = true;  // through the guard: the cut-through path below lands it
            guard = {};
            guard.type = 7;
            guard.owner = target;
            for (int k = 0; k < 3; ++k) {
                guard.at[k] = ray.at[k];
            }
            if (guardCut == mushin::GuardCut::Kept) {
                guardCut = mushin::GuardCut::Cut;
            }
        } else if (enemyai::react::Landed(react.outcome) && react.outcome != Outcome::CutThrough) {
            guarded = false;
        }
    }
    // The paired deflect (the combat arbiter, bout 93): it starts here, when the blade meets
    // him with his guard window open, from in front, in a swing that counts (it would hit him);
    // and then the contact is his block (no damage, sparks and recoil as for his weapon), so the
    // deflect the game plays and the result agree. Without one, an open window blocks only
    // with guard_window_block.txt, as before.
    // His own weapon or shield stopping the blade with his window open is a deflect too.
    bool deflect = false;
    const bool ownGuard = guarded && (guard.owner == target || !guard.owner);
    if (!guardAi && mayGuard && guardCut == mushin::GuardCut::Kept && g_swing.MayMeet(target, point) &&
        ((!windowBlock && !guarded && window >= 1 && facing) ||
         (ownGuard && fakeattack::GuardWindow(target) >= 1))) {
        const AfterGuard after = SinceGuard(target);
        if (MeantAfter(after, Meets(point), thrust, blockhit::CounterWindow())) {
            deflect = fakeattack::DeflectAtContact(target);
        }
    }
    if (!guardAi && (windowBlock || deflect) && !guarded && mayGuard && window >= 1 && facing) {
        guarded = byWindow = true;
        guard = {};
        guard.type = 7;  // his katana
        guard.owner = target;
        for (int k = 0; k < 3; ++k) {
            guard.at[k] = ray.at[k];
        }
    }
    if (guarded && guardCut == mushin::GuardCut::Kept && mushin::GuardCutOn() && !shieldHolds &&
        cutPower > 0.0f) {
        static ULONGLONG logged = 0;
        if (GetTickCount64() - logged >= 200) {
            logged = GetTickCount64();
            Log("guard: swing %u at %llX: power x%.2f is under the cut's x%.2f "
                "(enemy_guards.txt): his guard (a thing of type %d%s) holds",
                g_swing.number(), static_cast<unsigned long long>(target), guardPower, cutPower,
                guard.type, byWindow ? ", his guard window" : "");
        }
    }
    // A guard that would stop it: cut through it instead (no sparks, no recoil, no block), and
    // the hit below is made as damage.
    const bool wentThrough = guarded && guardCut != mushin::GuardCut::Kept;
    if (wentThrough) {
        static ULONGLONG logged = 0;
        if (GetTickCount64() - logged >= 200) {
            logged = GetTickCount64();
            Log("guard: swing %u at %llX (%.2f health): a thing of type %d%s would stop it, but %s "
                "(power x%.2f, the cut's x%.2f)",
                g_swing.number(), static_cast<unsigned long long>(target), Health(target),
                guard.type, byWindow ? " (his guard window)" : "",
                mushin::GuardCutName(guardCut), guardPower, cutPower);
        }
        guarded = false;
    }
    hit.throughGuard = guardCut != mushin::GuardCut::Kept;
    // Shuradō: Kanashibari (2026-12-16 12:20, the owner: "don't let enemies block it ... just make it
    // a one-hit kill"): a bound enemy never guards (his guard window, enemy_guards.txt's ai, his
    // weapon in the way: all refused) and the strike lands (KanashibariGame.cpp OnDamage kills).
    // `parry yes` in kanashibari.txt brings back the old frontal parry (Parries).
    if (guarded && !isAnimal && kanashibari::IsBound(target)) {
        static ULONGLONG saidBound = 0;
        if (GetTickCount64() - saidBound >= 500) {
            saidBound = GetTickCount64();
            Log("guard: swing %u at %llX: a thing of type %d would stop it, but he is bound in Kanashibari's "
                "realm: no guard",
                g_swing.number(), static_cast<unsigned long long>(target), guard.type);
        }
        guarded = false;
        hit.throughGuard = true;
    }
    bool realmParry = false;
    if (!guarded && !isAnimal && !suffering && kanashibari::Parries(target, hilt)) {
        guarded = realmParry = true;
        guard = {};
        guard.type = 7;  // his katana
        guard.owner = target;
        for (int k = 0; k < 3; ++k) {
            guard.at[k] = ray.at[k];
        }
        hit.throughGuard = false;
    }
    if (guarded) {
        if (!g_swing.Guarded(target, point)) {
            return false;
        }
        g_metSwing = g_swing.number();
        bladebody::NoteGuarded(bladebody::SlotOf(g_trackTanto, g_trackForeign > 0.0f, g_secondTrack), target);
        if (enemyguard::IsShield(guard.type)) {
            shieldsound::Struck(guard.type, guard.owner ? guard.owner : target, ray.at, speed);
        }
        NoteBladeMet(g_swing.number(), target);
        g_guardedTarget.store(target, std::memory_order_relaxed);
        g_guardedAt.store(GetTickCount64(), std::memory_order_relaxed);
        Log("guard: swing %u at %llX (%.2f health) is stopped by a thing of type %d%s%s%s",
            g_swing.number(), static_cast<unsigned long long>(target), Health(target),
            guard.type,
            !byWindow     ? ""
            : window == 2 ? " (his guard window was open moments ago: the game's block)"
                          : " (his guard window is open: the game's block)",
            deflect ? "; his paired deflect plays (the combat arbiter)" : "",
            realmParry ? " (kanashibari: bound, he parries from the front)" : "");
        blockhit::Met met;
        met.guard = blade::Guard::Block;
        met.twoHands = g_twoHands;
        met.type = guard.type;
        met.source = blockhit::Source::Guarded;
        for (int k = 0; k < 3; ++k) {
            met.at[k] = guard.at[k];
            met.move[k] = -hit.speed[k];  // back the way it came
        }
        blockhit::Show(met);
        // hit_react.txt: the arm that holds what stopped it is knocked aside (BoneGive.h).
        if (const uintptr_t bearer = guard.owner ? guard.owner : target; !realmParry) {
            int32_t kind = -1;
            ReadValue(bearer + animal::kArchetype, &kind);
            hitreact::body::NoteGuarded(jin, bearer, guard.at, raw, guardPower, animal::Name(kind),
                                        ReactRank(bearer), enemyguard::IsShield(guard.type));
        }
        g_followed = target;
        g_followedKind = nullptr;
        g_before = Health(target);
        g_followTick = GetTickCount64();
        // Jin's heavy attack wears it as the game's Y does, with or without guard_break.txt,
        // and breaks a shield's guard (HeavySwing.h); his own guard window counts as his shield
        // when he carries one.
        const bool heavyHit = HeavyNow() && !thrust;
        bool gameReaction = false;  // WearGuard made a stagger or a break
        int staggerGrade = 0;       // the guard stagger's (enemy_react.txt's outcome)
        bool blockPlayed = false;
        if (stagger.on) {
            // guard_stagger.txt: his guard worn and broken, and his reaction (BRUTE-STAGGER.md).
            if (!realmParry) {
                staggerGrade =
                    StaggerGuarded(stagger, hit, guard.owner, jin, ignore, point, thrust, heavyHit, guardPower);
            }
        } else if (!realmParry && (g_guardBreak.load(std::memory_order_relaxed) || heavyHit)) {
            const bool shield = enemyguard::IsShield(guard.type) ||
                                (byWindow && CarriesShield(target, nullptr));
            gameReaction = WearGuard(hit, guard.owner, point, thrust, heavyHit, shield, deflect);
        }
        // He plays his own Blocked reaction, driven by the game, when nothing else of the game's
        // plays for this stop and Mushin is off: his action alone, never a pair that takes Jin's
        // body (EnemyReactionGame.h; enemy_block_anim.txt).
        if (!stagger.on || realmParry) {
            blockPlayed = enemyreaction::OnGuarded(guard.owner ? guard.owner : target, jin, g_swing.number(),
                                     realmParry ? "kanashibari: bound"
                                     : guardAi ? "his own guard is up (enemy_guards.txt ai: no forced pose)"
                                               : enemyreaction::GuardSkip(deflect, gameReaction,
                                                                          mushin::Active()));
        }
        fakeattack::NoteContact(target, 9);  // fake_events.txt: he blocked it
        arbiter::NoteContact(9);
        if (reactOn) {
            const enemyai::react::Outcome outcome =
                enemyai::react::Refine(enemyai::react::Outcome::Guarded, staggerGrade);
            const char* animation =
                realmParry               ? "his frontal parry in Kanashibari's realm"
                : staggerGrade == 3      ? "his guard break (the guard stagger's: its lines say what he plays)"
                : staggerGrade == 2      ? "his stagger (the guard stagger's: its lines say what he plays)"
                : staggerGrade == 1      ? "his Blocked reaction (the guard stagger's: its line says whether it STARTED)"
                : blockPlayed            ? "his Blocked reaction (9): STARTED"
                : guard.owner && guard.owner != target ? "the shield bearer's guard (he covers him)"
                                         : "his own guard pose (the game's; no forced reaction)";
            enemyai::react::Keep(target, swingNo, outcome,
                                 react.why[0] ? react.why : "the blade met his guard", animation);
        }
        return true;
    }
    // Said in the hit's line when it counts only because the guard just before (LB, or Jin's
    // own guard) was for another enemy's attack (Swing.h Meant, MayHitWhileGuarding).
    char forAnother[112] = "";
    char guardedAnother[160] = "";
    {
        const AfterGuard after = SinceGuard(target);
        const bool counter = blockhit::CounterWindow();
        const float speed =
            isAnimal ? animal::MeetSpeed(riding, g_swing.speed(point),
                                         point >= 0 && point < swing::kPoints
                                             ? g_worldSpeed[point]
                                             : 0.0f)
                     : Meets(point);
        const bool afterPress =
            swing::Meant(speed, thrust, after.since, counter, after.guardFor, g_bladeScale);
        if (!afterPress ||
            !swing::MayHitWhileGuarding(speed, thrust, after.guarding, g_bladeScale)) {
            static ULONGLONG logged = 0;
            if (GetTickCount64() - logged >= 250) {
                logged = GetTickCount64();
                char guardText[128] = "";
                if (afterPress) {  // Jin's own guard just before: not a clear cut
                    std::snprintf(guardText, sizeof(guardText),
                                  " %llu ms after Jin guarded (%s) against %llX%s",
                                  static_cast<unsigned long long>(after.guarding.since),
                                  swing::Name(after.guarding.why),
                                  static_cast<unsigned long long>(after.guarding.foe),
                                  after.guarding.guardFor == swing::GuardFor::Another
                                      ? ", another enemy"
                                      : "");
                } else if (after.since < swing::kAfterGuardMs &&
                           after.guardFor == swing::GuardFor::This) {
                    std::snprintf(guardText, sizeof(guardText), " %llu ms after a guard for his own attack",
                                  static_cast<unsigned long long>(after.since));
                } else if (after.since < swing::kAfterGuardMs &&
                           after.guardFor == swing::GuardFor::Another) {
                    std::snprintf(guardText, sizeof(guardText),
                                  " %llu ms after a guard for an attack by %llX",
                                  static_cast<unsigned long long>(after.since),
                                  static_cast<unsigned long long>(after.foe));
                } else if (after.since < swing::kAfterGuardMs) {
                    std::snprintf(guardText, sizeof(guardText), " %llu ms after a guard",
                                  static_cast<unsigned long long>(after.since));
                }
                Log("real hit: swing %u at %llX not meant: %s at %.0f cm/s%s",
                    g_swing.number(), static_cast<unsigned long long>(target),
                    thrust ? "a thrust" : "a cut", speed, guardText);
            }
            Tally(after.guarding.on() ? "not meant (Jin's guard just before)"
                  : after.since < swing::kAfterGuardMs ? "not meant (just after LB or B)"
                                                       : "not meant (too slow)");
            return false;
        }
        if (!counter && after.since < swing::kNoHitAfterGuardMs &&
            after.guardFor == swing::GuardFor::Another) {
            std::snprintf(forAnother, sizeof(forAnother),
                          "; %llu ms after a guard, but that was for an attack by %llX, another "
                          "enemy: it counts at %.0f cm/s",
                          static_cast<unsigned long long>(after.since),
                          static_cast<unsigned long long>(after.foe), speed);
        }
        if (after.guarding.on()) {  // so it was against another enemy (MayHitWhileGuarding)
            std::snprintf(guardedAnother, sizeof(guardedAnother),
                          "; Jin guarded just now (%s, %llu ms ago) against %llX, which would "
                          "have kept it off, but this is another enemy: it counts at %.0f cm/s",
                          swing::Name(after.guarding.why),
                          static_cast<unsigned long long>(after.guarding.since),
                          static_cast<unsigned long long>(after.guarding.foe), speed);
        }
    }
    // One stab, one body (SecondTarget.h): the reach past the tip helps the first hit land, but
    // never takes a second person behind him in the same swing; a thrust takes nobody else.
    static uint32_t peopleSwing = 0;
    static int people = 0;
    if (peopleSwing != g_swing.number()) {
        peopleSwing = g_swing.number();
        people = 0;
    }
    if (!isAnimal && people > 0 && g_swing.MayMeet(target, point)) {
        const float pastTip = PastTip(hilt, tip, ray.at);
        if (!MayHitAnother(people, thrust, pastTip)) {
            static ULONGLONG told = 0;
            if (GetTickCount64() - told >= 250) {
                told = GetTickCount64();
                Log("real hit: swing %u at %llX not taken: it already hit %d this swing, and %s "
                    "(%.0f cm past the drawn tip)",
                    g_swing.number(), static_cast<unsigned long long>(target), people,
                    thrust ? "a stab stays in the first body" : "only the blade itself cuts on",
                    pastTip);
            }
            return false;
        }
    }
    if (!g_swing.Hit(target, point)) {  // last, so that nothing above uses it up
        return false;
    }
    if (!isAnimal) {
        ++people;
    }
    // enemy_react.txt: the swing lands on him; his ring entry for it is closed, so the game's AI starts
    // no guard of its own after the hit (his hurt is what he plays). A stagger or a break refines it.
    if (reactOn) {
        fakeattack::Drop(target);
        enemyai::react::Keep(target, swingNo,
                             wentThrough ? enemyai::react::Outcome::CutThrough : enemyai::react::Outcome::Hurt,
                             react.why[0] ? react.why : "the blade got past his guard",
                             "his hurt (the game's own reaction to the hit)");
    }
    g_metSwing = g_swing.number();
    NoteBladeMet(g_swing.number(), target);
    char thrustNote[200];
    ThrustNote(stroke, deep, thrustNote, sizeof(thrustNote));
    if (g_swingNumber != g_swing.number()) {
        g_swingNumber = g_swing.number();
        g_attackId = Function<NewIdFn>(kNewId)();
    }
    hit.id = g_attackId;
    roommove::NoteFoe(target);
    g_followed = target;
    g_followedKind = isAnimal ? animal::KindOf(seen) : nullptr;
    g_before = Health(target);
    g_followTick = GetTickCount64();
    if (isAnimal) {
        // The player's own hit, by how hard it lands (AnimalKind.h Amount): no guard,
        // finisher or execution, and not kept for LastHits (a person's body parts).
        const float plain = hit.amount;
        const float speed = g_swing.speed(point);
        if (heldButCounter) {  // the attack cooldown: no game move for an animal
            HoldHit(held, heldWeapon, target, speed, " (an animal, in the game's slow motion)");
            g_swing.Spend();
            return false;
        }
        hit.amount = animal::Amount(plain, speed);
        Log("hit: animal %s (%s) swing %u id %u target %llX (%.2f health) point %d at %.0f "
            "cm/s%s: %s, %.1f of the weapon's %.0f (%.0f cm swept, %.0f by the hand, %.0f "
            "forward, %.0f deep)%s%s%s",
            animal::KindOf(seen), animal::Temper(seen.archetype), g_swingNumber, hit.id,
            static_cast<unsigned long long>(target), g_before, point, speed,
            riding ? ", riding" : "", thrust ? "thrust" : "cut", hit.amount, plain,
            g_swing.swept(), g_swing.hand(), g_swing.travel(), deep, thrustNote, forAnother,
            guardedAnother);
        if (!MakeHit(hit)) {
            return false;
        }
        arbiter::NoteHit();
        FeelHit(hit.amount, g_before, hit.target);
        ToDismember(hit, thrust, speed, !(g_before > hit.amount), g_before, hilt, tip,
                    "a real hit on an animal", true, animal::IsHorse(seen));
        return true;
    }
    Log("real hit: swing %u id %u target %llX (%.2f health) point %d at %.0f cm/s, amount %.0f, "
        "%s (%.0f cm swept, %.0f by the hand, %.0f forward, %.0f deep)%s%s%s",
        g_swingNumber, hit.id, static_cast<unsigned long long>(target), g_before, point,
        g_swing.speed(point), hit.amount, thrust ? "thrust" : "cut", g_swing.swept(),
        g_swing.hand(), g_swing.travel(), deep, thrustNote, forAnother, guardedAnother);
    training::Note(training::Skill::Hit, practiceyard::IsDummy(target));
    fakeattack::NoteContact(target, 0);  // fake_events.txt: the hit landed (0 Damage)
    arbiter::NoteContact(0);
    // damage_by_hit.txt: by how hard, and where (Damage.h).
    damage::Landed landed;
    const float plain = hit.amount;  // the game's own attack does this much
    {
        float feet[3] = {};
        const float height = ReadValue(target + 0x180, &feet) ? ray.at[2] - feet[2] : NAN;
        landed.tick = GetTickCount64();
        landed.target = target;
        landed.part = damage::PartAt(height);
        landed.height = height;
        landed.speed = g_swing.speed(point);
        landed.thrust = thrust;
        for (int k = 0; k < 3; ++k) {
            landed.at[k] = ray.at[k];
            landed.move[k] = hit.speed[k];
        }
        // damage_power.txt: the game's MeleeDamage by power and part, heavy swings in it.
        bool byPower = false;
        if (g_damageByHit.load(std::memory_order_relaxed)) {
            byPower = DamageByPower(plain, landed, thrust, &hit.amount);
            if (!byPower) {
                hit.amount = damage::Amount(plain, landed.speed, height);
                Log("damage: %s at %.0f cm, %.0f cm/s: %.1f of the weapon's %.0f",
                    damage::Name(landed.part), height, landed.speed, hit.amount, plain);
            }
        }
        // Jin's heavy attack lands at least 1.25 of a firm cut there (HeavySwing.h).
        if (HeavyNow() && !thrust && !byPower) {
            const float was = hit.amount;
            hit.amount = heavy::HealthAmount(hit.amount, damage::Amount(plain, damage::kFirm, height));
            char words[96];
            HeavyWords(words, sizeof(words));
            Log("damage: %s: %.1f (was %.1f)", words, hit.amount, was);
        }
        // The tanto (tanto.txt `damage`): less than the katana (the owner, 2026-12-04). The blade
        // followed now (dual_wield.txt: either hand's).
        if (g_trackForeign > 0.0f) {
            // An enemy's weapon in the hand (enemy_weapons.txt take, ForeignWeapon.h): its own
            // share of the katana's hit, through the katana's weapon object.
            const float was = hit.amount;
            if (g_trackShares.on && point >= 0 && point < swing::kPoints) {
                // A pole (docs/MORE-WEAPONS.md P1): the head's cut, the point's thrust or the
                // haft's shove, by the swing point it landed with.
                const float share = thrust ? g_trackShares.thrust[point] : g_trackShares.cut[point];
                hit.amount *= share;
                const bool haft = g_trackShares.blunt[point];
                const bool blow = g_trackShares.blow;  // the mace: no edge anywhere
                Log("foreign: %s does %.1f (the katana's %.1f, times %.2f: %s, point %d)%s",
                    blow ? "a blunt blow" : haft ? "the haft meets: a shove" : thrust ? "a thrust" : "a cut",
                    hit.amount, was, share,
                    haft && !blow ? "the haft" : thrust ? "the point" : "the head", point,
                    haft ? " (no edge)" : "");
            } else {
                hit.amount *= g_trackForeign;
                Log("foreign: a real hit does %.1f (the katana's %.1f, times %.2f)", hit.amount, was,
                    g_trackForeign);
            }
        } else if (g_trackTanto) {
            const float was = hit.amount;
            const float share = thrust ? TantoStab() : TantoDamage();
            hit.amount = tanto::HitAmount(hit.amount, TantoDamage(), TantoStab(), thrust);
            Log("tanto: a real hit does %.1f (the katana's %.1f, times %.2f: tanto.txt's %s)",
                hit.amount, was, share, thrust ? "stab" : "damage");
            if (!(hit.amount > 0.0f)) {
                Why("the tanto's damage is 0 (tanto.txt)", target, vtable);
                return false;
            }
        }
        // A story big battle (intro_horde.txt): its Mongols are tougher (MoreEnemies.h), but
        // not a swapped Oni: his legends_enemies.txt `hits` already do that (bout 237: both, so
        // an OniBrute took 1/7.5 of every hit).
        if (enemies::HordeBigBattle() && !mushin::Active()) {
            const bool swapped = legends::Swapped(target);
            hit.amount /= legends::StoryBattleDivisor(true, swapped, enemies::kHordeTough);
            static ULONGLONG told = 0;
            if (swapped && GetTickCount64() - told >= 10000) {
                told = GetTickCount64();
                Log("damage: %llX is a swapped Oni: not the story battle's 1/%.0f as well (his "
                    "legends_enemies.txt hits instead)",
                    static_cast<unsigned long long>(target), enemies::kHordeTough);
            }
        }
        // Mushin: every real hit in the focus does `damage` times (Mushin.h FocusAmount), and
        // since bout 220 at least the strike's `damage` times the weapon's, a kill when it
        // suffices (MushinHitAmount): each swing that connects is the strike's own hit.
        // Raiken's focus (Raiken.h): no one-hit kill (and no blade in it: a weapon ends it).
        if (mushin::Active() && !mushin::RaikenOn()) {
            const float was = hit.amount;
            hit.amount = mushin::MushinHitAmount(hit.amount, plain, g_before, mushin::Damage());
            Log("damage: %s's focus: %.1f (was %.1f; at least %.1f times the weapon's %.0f)",
                mushin::kName, hit.amount, was, mushin::Damage(), plain);
        }
        // damage.txt (HitsToKill.h): every divisor above, never under his floor.
        StrikeFloor(target, hit.id, &hit.amount);
        landed.amount = hit.amount;
        landed.killed = !(g_before > hit.amount);
    }
    // finishers.txt: in the slow motion after a perfect parry (the game's counter, its dash
    // strike), or when the swing would kill (its finisher), the swing is the game's own
    // attack instead; the game takes Jin's body for it (NativeFinisher.h). If it has not
    // landed in a moment, this hit is made after all, so the enemy does not walk away.
    // In the game's own slow motion after a perfect parry or dodge its attack is a counter
    // or a dash strike. A swing that the game's own attack would kill is also its attack,
    // for its finisher: it plays one only on an enemy it has staggered, so X may only be
    // an attack that misses, and then the swing's own hit is made soon (kFinisherLandMs).
    // A stab into an enemy whose guard the game has broken is its execution, whatever his
    // health: X, and the same blend as its finisher. Neither is X while LB is down (below).
    // While the game plays its move it has Jin's body: no X again into it, and no hit of
    // the player's (bout 26, 14:33:58: a second killing swing 400 ms into a finisher pressed
    // X again).
    if (g_moving.load(std::memory_order_relaxed)) {
        Why("the game's move is playing: no hit and no X of the player's", target, vtable);
        return false;
    }
    if (g_airDash.live() && AirDashStrike(jin, target, hit, landed, thrust, suffering, hilt, tip)) {
        return true;
    }
    // The counter of a perfect parry or dodge: the first clean hit in its slow motion.
    if (perfectOpen && !suffering && PerfectCounter(target, plain, g_before, &hit, thrust ? "thrust" : "cut")) {
        landed.amount = hit.amount;
        landed.killed = !(g_before > hit.amount);
        // A kill by the blade itself is a finisher too: real time now, and the swing goes on below as
        // any killing swing does (its own cut when it takes a part off, else the game's finisher).
        if (landed.killed && ReactRank(target) < 2 && DodgeCounterConfig().finisher) {
            blockhit::EndPerfect("the blade's own killing counter");
        }
    }
    // Mushin: the first hit in the focus is its strike (when the draw-cut found no enemy in
    // front for the dash, or the blade got there first): the mod's own hit since bout 220 (the
    // game's move with `strike dive|x`), always landing.
    if (mushin::StrikeArmed() && !suffering) {
        hit.extraTag = mushin::StrikeTag() ? mushin::StrikeTag() : hit.extraTag;
        MushinStrike(target, &hit, plain, "the blade's own hit");
        return true;
    }
    // Kage-Kubi's smoke (KageKubi.h JudgeSmoke): a stab at the neck or into the back of a blinded
    // enemy kills him at once, the mod's own hit (never a game move: `smokeKill` below).
    const bool smokeKill = !mushin::Active() && !challenge::Slowed() &&
                           SmokeAssassinate(jin, target, smokeBlind, &hit, &landed, thrust,
                                            g_before, suffering);
    // tanto.txt `backstab` (Backstab.h): the lethal tanto, its neck, head or back stab, aware or
    // not, the trigger asking the game's assassination. In either hand, dual wielding too (the
    // tanto is the second track beside a held katana). Not in a counter window (the tanto
    // impale's), Mushin's focus, a challenge's slow beat, or on a downed enemy.
    // The stab's own animation (StabAnim.h), a downed enemy: the tanto's stab ends his suffering,
    // the game's move on the hidden tanto (the tanto has no other finisher: below).
    if (!smokeKill && g_trackTanto && suffering && !g_secondTrack && !mushin::Active() &&
        !challenge::Slowed() && !kagekubi::Slowed() && !g_moving.load(std::memory_order_relaxed)) {
        tanto::Config tc;
        {
            std::lock_guard guard(g_tantoLock);
            tc = g_tanto.config;
        }
        const bool stab = backstab::Stab(thrust, landed.speed, g_swing.swept(), tc.backstab.cut);
        stabanim::Target st;
        st.downed = true;
        const stabanim::Request request = stabanim::RequestOf(
            tc.anim, stab ? stabanim::Kind::Above : stabanim::Kind::None, stabanim::ReasonOf(st),
            true);
        Log("stab anim: %llX: swing %u, the tanto's %s into a DOWNED enemy (life state %d, way "
            "down %.2f): %s",
            static_cast<unsigned long long>(target), g_swing.number(),
            stab ? (thrust ? "thrust" : "short cut") : "long or slow cut", LifeOf(target),
            stabanim::DownOf(landed.move), stabanim::RequestName(request));
        if (tc.on && request == stabanim::Request::EndSuffering) {
            {
                std::lock_guard guard(g_tantoHoldLock);
                g_assassinBefore = g_tantoHold;
            }
            if (StartMove(gamemove::Kind::EndSuffering, target, nullptr, false)) {
                g_moveAssassin.store(true, std::memory_order_relaxed);  // the blades kept
                arbiter::NoteHit();
                xr::HitLanded(1.0f, true);
                KiKill(target, "the tanto's end of suffering");
                return true;
            }
            Log("stab anim: %llX: the end of suffering could not start: the tanto's own hit",
                static_cast<unsigned long long>(target));
        }
    }
    bool backstabStagger = false;
    if (!smokeKill && g_trackTanto && !suffering && !mushin::Active() &&
        !challenge::Slowed() && !blockhit::CounterWindow() && !PerfectSlowed()) {
        const BackstabResult stab =
            Backstab(jin, target, &hit, &landed, thrust, g_before, &backstabStagger, guardBroken);
        if (stab == BackstabResult::GameMove) {
            arbiter::NoteHit();  // handed to the game's assassination
            xr::HitLanded(1.0f, true);
            KiKill(target, "the tanto's assassination");
            return true;
        }
    }
    // Both hands on the blade and the right trigger held (KatanaFinish.h): the beheading on the head, one
    // of the game's kills anywhere else, and a kill whatever the game says.
    bool twoHandOwn = false;
    if (!smokeKill) {
        const TwoHandResult two = TwoHandFinish(jin, target, &hit, &landed, thrust, g_before, plain, wentThrough,
                                                guardBroken, suffering);
        if (two == TwoHandResult::GameMove) {
            arbiter::NoteHit();
            xr::HitLanded(1.0f, true);
            KiKill(target, "a two-hand finisher");
            return true;
        }
        twoHandOwn = two == TwoHandResult::OwnKill;
    }
    const bool counter = blockhit::CounterWindow();
    // With damage_by_hit.txt a hard swing kills although the game's own attack would not
    // (bout 64, 2026-12-03: two kills, no finisher). It still counts as a killing swing; his
    // health is lowered to what the game's attack takes, just before X, so its X kills
    // him with its finisher (below). If X is handed back, the player's own hit kills him.
    // guard_stagger.txt `finish`: his guard broken and his health low, a solid swing finishes him
    // (the game's finisher wants a staggered enemy): it kills by itself, and so is a finisher.
    if (stagger.on && guardBroken && !suffering && g_before > hit.amount && !g_trackTanto &&
        !(g_trackForeign > 0.0f) && !g_secondTrack && g_finishers.load(std::memory_order_relaxed)) {
        const FoeNow who = FoeOf(target);
        if (guardstagger::Finishes(stagger, who.foe, true, g_before, who.most, guardPower)) {
            Log("guard stagger: swing %u into the broken guard of %llX (%s, %.2f of %.0f health, `finish` "
                "%.2f): it finishes him (%.1f raised to kill)",
                g_swing.number(), static_cast<unsigned long long>(target), guardstagger::Name(who.foe),
                g_before, who.most, stagger.finish, hit.amount);
            hit.amount = g_before + 1.0f;
            landed.amount = hit.amount;
            landed.killed = true;
        }
    }
    const bool swingKills = !(g_before > hit.amount);
    // The game's own attack (`plain`, the weapon's 25) counts only when hits to kill set no floor
    // for this hit (HitsToKill.h FinisherKills, 2026-12-15): else an Oni of 75 died at 22.
    const bool floored = g_leastTarget == target && g_leastId == hit.id;
    const bool kills = hitskill::FinisherKills(g_before, hit.amount, plain, floored);
    const bool lowerForX = swingKills && g_before > plain;
    // Not against a guard that is broken now: the swing that broke it was one it stopped.
    const bool guarding = Lately(g_guardedTarget, g_guardedAt, target, kGuardedMs) &&
                          !(stagger.on && guardBroken);
    const bool missed = Lately(g_missedTarget, g_missedAt, target, kMissedMs);
    float nearerBy = 0.0f;
    const uintptr_t nearer =
        kills && !guarding && !missed && g_finishers.load(std::memory_order_relaxed)
            ? NearerInSwing(g_jin.load(std::memory_order_relaxed), target, ray.at, &nearerBy)
            : 0;
    const bool gameKills = kills && !guarding && !missed && !nearer;
    if (kills && !counter && !gameKills && !suffering &&
        g_finishers.load(std::memory_order_relaxed)) {
        if (nearer) {
            Log("finisher: swing %u would kill %llX, but %llX is %.0f cm nearer in the swing's "
                "direction (the game's X could go to him): the player's own hit",
                g_swingNumber, static_cast<unsigned long long>(target),
                static_cast<unsigned long long>(nearer), nearerBy);
        } else {
            Log("finisher: swing %u would kill %llX, but %s: the player's own hit", g_swingNumber,
                static_cast<unsigned long long>(target),
                guarding ? "his guard stopped a swing just now" : "the game's X missed him lately");
        }
    }
    gamemove::Kind kind = gamemove::Kind::Finisher;
    // The tanto has no finishers, counters or executions (the owner): its own hit.
    // In Mushin's focus after its strike, the game's moves would time out in the slowed time
    // (GameMove.h counts real ms): the player's own hit, at the focus's damage, instead. The same
    // in a challenge's slow beat after a flash (ChallengeGame.h Slowed).
    const bool inSlowBeat = challenge::Slowed() || kagekubi::Slowed() || PerfectSlowed();
    const bool inFocus = (mushin::Active() || inSlowBeat) && !suffering;
    // An enemy who is not fighting Jin (unaware): the game turns X on him into its assassination,
    // which is the tanto's alone (the owner, bout 156: a heavy katana hit assassinated). The
    // player's own hit instead.
    // Bout 171: the beach's Mongols are in no roster the mod lists, so "not in a fight" took
    // every finisher away. The game assassinates when Jin sneaks: only while crouched.
    const bool unaware = !g_trackTanto && g_crouched.load(std::memory_order_relaxed) &&
                         !debugtools::InFight(target);
    // Mushin (the owner after bout 220: "keep slicing through the enemy without getting locked
    // into an animation or a finisher"): no game move at all in the focus, the end of a downed
    // enemy's suffering included (inFocus above leaves it out); `strike dive|x` as before.
    const bool mushinOwn =
        mushin::Active() && mushin::StrikeMoveNow() == mushin::StrikeMove::Own;
    if (unaware && g_finishers.load(std::memory_order_relaxed)) {
        Log("finisher: %llX is not in a fight (unaware): no game move, so no assassination "
            "with the katana; the player's own hit", static_cast<unsigned long long>(target));
    }
    // The second hand's blade (dual_wield.txt) never starts one of the game's moves: the game
    // would take Jin's body and the other blade with it. Its own cut instead.
    if (g_secondTrack && kills && g_finishers.load(std::memory_order_relaxed)) {
        Log("finisher: swing %u of the second hand's blade would kill %llX: its own hit (no game "
            "move from the second hand)",
            g_swingNumber, static_cast<unsigned long long>(target));
    }
    // An enemy's weapon in the hand never starts one either: the game's move would show the katana.
    // With no katana owned (no_katana.txt, JinArms.h), none at all: they show the katana.
    const bool katanaOwned = KatanaOwned();
    if (!katanaOwned && kills && g_finishers.load(std::memory_order_relaxed)) {
        Log("finisher: swing %u would kill %llX, but Jin owns no katana: the player's own hit",
            g_swingNumber, static_cast<unsigned long long>(target));
    }
    bool chosen = !smokeKill && !twoHandOwn && !inFocus && !(suffering && inSlowBeat) && !mushinOwn && !unaware && !g_secondTrack && katanaOwned &&
                  !(g_trackForeign > 0.0f) && g_finishers.load(std::memory_order_relaxed) &&
                  tanto::AllowsGameMove(g_trackTanto) &&
                  gamemove::Choose(counter, counter && blockhit::CounterIsDodge(),
                                   thrust, guardBroken, gameKills, &kind, suffering);
    if (!g_trackTanto && g_trackForeign <= 0.0f && jin) {
        LogKatanaStab(jin, target, landed, thrust, kills, guardBroken, suffering, chosen, kind);
    }
    // Bout 227: every killing swing became the game's finisher, so the cut never had the kill
    // and nobody lost a head. A killing cut that takes a part off (DismemberGame.h Qualifies:
    // not a thrust, power and angle as dismember.txt sets them, the neck or a limb, a row for
    // it, his state) kills by the player's own hit instead, at once, and the cut follows his
    // death (ToDismember below). Every other kill stays the game's finisher.
    if (chosen && kind == gamemove::Kind::Finisher && !counter && !suffering && kills) {
        Hit cut = hit;
        cut.amount = std::fmax(hit.amount, g_before + 1.0f);  // the cut itself kills him
        char why[640];
        const bool cutOff =
            dismember::Qualifies(BlowOf(cut, thrust, landed.speed, true, g_before, hilt, tip,
                                        "a real hit", false, false),
                                 why, sizeof(why));
        Log("finisher: swing %u would kill %llX: %s: %s", g_swingNumber,
            static_cast<unsigned long long>(target), why,
            cutOff ? "the player's own killing cut, NO finisher" : "X for the game's finisher");
        if (cutOff) {
            chosen = false;
            if (cut.amount > hit.amount) {
                Log("damage: swing %u's cut kills by itself: %.1f raised to %.1f (%.2f health)",
                    g_swingNumber, hit.amount, cut.amount, g_before);
            }
            hit.amount = cut.amount;
            landed.amount = cut.amount;
            landed.killed = true;
        }
    }
    // X while LB is down does nothing: the game keeps Jin in his guard (GameMove.h; 14 of
    // the 15 finishers that missed in bouts 13 to 22). Then the player's own hit, at once.
    const bool lbDown = input::LeftShoulderDown();
    const ULONGLONG lbUp = input::LastLeftShoulderUp();
    const ULONGLONG nowTick = GetTickCount64();
    const uint64_t sinceLbUp = lbDown ? 0 : (lbUp ? nowTick - lbUp : ~0ULL);
    char lbState[64];
    if (lbDown) {
        const ULONGLONG pressed = input::LastGuardPress();
        std::snprintf(lbState, sizeof(lbState), "LB is down (pressed %llu ms ago)",
                      pressed ? static_cast<unsigned long long>(nowTick - pressed) : 0ULL);
    } else if (lbUp) {
        std::snprintf(lbState, sizeof(lbState), "LB up for %llu ms",
                      static_cast<unsigned long long>(sinceLbUp));
    } else {
        std::snprintf(lbState, sizeof(lbState), "LB never down");
    }
    // X does nothing while LB is down (GuardStopsX): the mod lets go of LB first, and X
    // goes in kLetGoForXMs later (bout 24: four kills after guard breaks were plain hits).
    bool letGo = false;
    if (chosen && gamemove::GuardStopsX(kind, lbDown, sinceLbUp)) {
        letGo = true;
        Log("finisher: swing %u %s %llX with %s: LB let go for %u ms, X in %u ms",
            g_swingNumber,
            kind == gamemove::Kind::Execution ? "a stab into the broken guard of" : "would kill",
            static_cast<unsigned long long>(target), lbState, gamemove::kLetGoHoldMs,
            gamemove::kLetGoForXMs);
    }
    // Suffering.h (bout 368: "an enemy making noise but not being visible to end their suffering"):
    // a downed enemy is never out of reach. Where the game's End Suffering cannot play (Mushin,
    // another slow beat, the second hand, an enemy's weapon, finishers.txt off), or it did not
    // offer it just now, the player's own blow ends it: any damage kills a downed man [static].
    if (suffering && chosen && missed) {
        chosen = false;
        Log("suffering: %llX: the game did not offer its End Suffering just now: the player's own "
            "blow instead",
            static_cast<unsigned long long>(target));
    }
    if (suffering && !chosen) {
        hit.endsSuffering = true;
        Log("suffering: swing %u into the downed %llX: the player's own blow ends it (%.1f damage, life "
            "state %d; %s)",
            g_swingNumber, static_cast<unsigned long long>(target), hit.amount, LifeOf(target),
            mushinOwn || inSlowBeat ? "in a slow beat Jin keeps his body"
            : missed                ? "the game's move was not offered"
                                    : "no game move from this hand or weapon");
    }
    if (chosen) {
        if (heldButCounter) {
            Log("block cooldown: swing %u at %llX %llu ms after a block (%s), in the game's slow "
                "motion: its %s plays (the game's move, never held)",
                g_swingNumber, static_cast<unsigned long long>(target),
                static_cast<unsigned long long>(held.since), held.by.what,
                gamemove::ProfileOf(kind).name);
        }
        if (counter && !suffering) {
            blockhit::CounterUsed();
        }
        // A killing swing's finisher is one of the game's kills too, by how the blade met him (the owner,
        // bout 377: "finisher animations keep repeating we need to mix it up": five of five were the same
        // row). None taken: the one finisher, or X, as before.
        if (kind == gamemove::Kind::Finisher && gameKills && !counter && !suffering) {
            namespace kf = katanafinish;
            kf::Met met;
            for (int i = 0; i < 3; ++i) {
                met.at[i] = landed.at[i];
                met.move[i] = landed.move[i];
            }
            met.thrust = thrust;
            if (Read(target + 0x180, met.feet, sizeof(met.feet)) && Read(jin + 0x180, met.jin, sizeof(met.jin)) &&
                Read(target + 0x150, met.forward, sizeof(met.forward))) {
                int joint = -1;
                met.neckKnown = dismember::NeckPoint(jin, target, met.neck, &joint);
                const kf::Settings s = TwoHandSettings();
                kf::Context context =
                    kf::ContextOf(s, kf::Read(s, met), FoeOf(target).foe == guardstagger::Foe::Brute);
                context.head = context.mayBehead = false;  // the beheading is the two-hand finisher's and the counters'
                Hit own = hit;
                own.amount = std::fmax(hit.amount, g_before + 1.0f);
                own.throughGuard = true;
                int asked = 0;
                if (const kf::Kill* k = PlayKill("finisher", jin, target, own, context, kf::Blade::Katana, g_before, plain,
                                                 false, GetTickCount64(), &asked)) {
                    Log("finisher: swing %u would kill: %s on %llX (%.2f health)", g_swingNumber, k->name,
                        static_cast<unsigned long long>(target), g_before);
                    arbiter::NoteHit();
                    xr::HitLanded(1.0f, true);
                    KiKill(target, "the game's finisher");
                    return true;
                }
            }
        }
        if (lowerForX && kind == gamemove::Kind::Finisher && !suffering) {
            LowerHealth(target, plain * 0.5f);
            Log("finisher: swing %u kills by its own damage (%.1f into %.2f health): his health "
                "lowered to %.2f for the game's X",
                g_swingNumber, hit.amount, g_before, Health(target));
        }
        // Ending his suffering has no hit of the player's to fall back on: he has no health.
        StartMove(kind, target, suffering ? nullptr : &hit, letGo);
        {
            // A finisher that starts and misses: the player's hit made after it kills, as the
            // finisher would have (GameMove.h LateHitAfterMiss). Nothing else is meant to kill.
            std::lock_guard guard(g_moveLock);
            g_pendingKills = kind == gamemove::Kind::Finisher && kills && !suffering;
        }
        if (kind == gamemove::Kind::EndSuffering) {
            Log("finisher: swing %u into a suffering enemy: X held for the game's end-suffering "
                "on %llX (life state %d, %.2f health)",
                g_swingNumber, static_cast<unsigned long long>(target), LifeOf(target), g_before);
        } else if (kind == gamemove::Kind::Execution) {
            const broken::Guard was = GuardOf(target);
            Log("finisher: swing %u a stab into a broken enemy: X for the game's execution on "
                "%llX (block points %.2f of %.2f, %.2f health%s; %s)",
                g_swingNumber, static_cast<unsigned long long>(target), was.left, was.most,
                g_before, gameKills ? ", and would kill" : "", lbState);
        } else {
            Log("finisher: swing %u %s: X for the game's %s on %llX (%.2f health; %s)",
                g_swingNumber,
                counter ? (gameKills ? "in the game's slow motion, and would kill"
                                     : "in the game's slow motion")
                        : "would kill",
                gamemove::ProfileOf(kind).name, static_cast<unsigned long long>(target),
                g_before, lbState);
        }
        arbiter::NoteHit();  // handed to the game's X
        xr::HitLanded(1.0f, gameKills || !counter || suffering);
        if (gameKills) KiKill(target, "the game's finisher");
        return true;
    }
    // The attack cooldown, in the game's slow motion: only its own move went ahead (above).
    if (heldButCounter) {
        HoldHit(held, heldWeapon, target, landed.speed,
                " (in the game's slow motion: only its counter may start)");
        g_swing.Spend();
        return false;
    }
    // enemy_defend.txt: the hit counts toward his decision to defend as the game's own attack
    // does (EnemyDefend.h): its tag, and his responses to being hit raised when it arrives.
    const bool defend = enemydefend::On();
    if (defend) {
        hit.defendTag = enemydefend::HitTag(hit.weapon, heavy::KeyFor(HeavyNow()));
    }
    // death_anims.txt (DeathProbe.h): a killing hit carries the blade's real speed, out against
    // the swing and Jin's heavy attack's tag, so the game may pick a stronger death.
    if (landed.killed) {
        deathprobe::ShapeKill(target, hit.weapon, raw, hit.speed, hit.out, &hit.defendTag);
    }
    // guard_stagger.txt: the hit wears his guard too, as a stopped one when it went through it,
    // `landed` of that past it. A heavy one staggers a shield bearer or a brute (the rest play the
    // hit's own reaction).
    StaggerBlow blow;
    const bool heavyCut = HeavyNow() && !thrust;
    if (stagger.on && !landed.killed && !guardBroken) {
        blow = JudgeStagger(stagger, target, guardPower, heavyCut,
                            wentThrough ? guardstagger::Met::Through : guardstagger::Met::Landed);
        hit.block = blow.blow.wear;
        if (blow.blow.grade == guardstagger::Grade::Heavy && !HeavyGuard(target)) {
            blow.blow.grade = guardstagger::Grade::None;
        }
    }
    if (!MakeHit(hit)) {
        return false;
    }
    if (blow.on && blow.was.most > 0.0f) {
        ReactStagger(stagger, blow, target, jin, ignore, hit.at, heavyCut, "");
        if (reactOn && (blow.blow.grade == guardstagger::Grade::Heavy || blow.blow.grade == guardstagger::Grade::Break)) {
            enemyai::react::Keep(
                target, swingNo,
                enemyai::react::Refine(wentThrough ? enemyai::react::Outcome::CutThrough : enemyai::react::Outcome::Hurt,
                                       static_cast<int>(blow.blow.grade)),
                "the guard stagger: a heavy blow", "his stagger or break (the guard stagger's lines say what he plays)");
        }
    }
    if (defend) {
        enemydefend::NoteRealHit(target);
    }
    // The heavy backstab staggers him: a hit with no damage and the blocked tag, as a strong
    // swing into his guard does (WearGuard).
    if (backstabStagger && Health(target) > 0.0f) {
        const char* stagger = nullptr;
        if (!g_guardReact.load(std::memory_order_relaxed)) {
            stagger = "no stagger (guard_react.txt 0)";
        } else if (!g_addTagReady.load(std::memory_order_relaxed)) {
            stagger = "no stagger (the tag hook is not in)";
        } else {
            Hit blocked = hit;
            blocked.id = Function<NewIdFn>(kNewId)();
            blocked.amount = 0.0f;
            blocked.block = 0.0f;
            blocked.extraTag = kBlockedTag;
            stagger = MakeHit(blocked) ? "it STAGGERS him (a blocked-tag hit, no damage)"
                                       : "the stagger hit FAILED";
        }
        Log("backstab: %llX: %s (%.2f health left)", static_cast<unsigned long long>(target),
            stagger, Health(target));
    }
    arbiter::NoteHit();
    Remember(landed);
    FeelHit(hit.amount, g_before, hit.target);
    ToDismember(hit, thrust, landed.speed, landed.killed, g_before, hilt, tip, "a real hit",
                false, false);
    return true;
}

// Mushin's strike on `target` by the blade's own hit (`fallback`, Mushin.h RouteStrike): the
// mod's own hit, now, at Mushin's damage (MushinHitAmount: at least `damage` times the weapon's
// `plain`, a kill when it suffices), through his guard; Jin keeps his body (the owner after bout
// 220: "keep slicing through the enemy without getting locked into an animation or a
// finisher"). With `strike dive|x` (as until bout 220): his health lowered so that the game's X
// does `damage` times the weapon's, X aimed at him and Jin handed to the game's move (GameMove.h
// Kind::Mushin: the pull is the dash), and `fallback`, if known, made if X does not land.
void MushinStrike(uintptr_t target, const Hit* fallback, float plain, const char* how) {
    const float health = Health(target);
    const mushin::StrikePlan plan = mushin::PlanStrike(plain, health, mushin::Damage());
    // With no katana owned, never the game's dive or X (they show the katana): the mod's own hit.
    const mushin::StrikeRoute route = mushin::RouteStrike(
        KatanaOwned() ? mushin::StrikeMoveNow() : mushin::StrikeMove::Own, mushin::DashOn(), false);
    mushin::NoteStrike(target, route == mushin::StrikeRoute::GameMove);
    if (route != mushin::StrikeRoute::GameMove) {
        if (fallback) {
            Hit hit = *fallback;
            hit.amount = std::fmax(hit.amount,
                                   mushin::MushinHitAmount(plain, plain, health, mushin::Damage()));
            if (urami::SpecialReady(target)) GrudgeCut(target, &hit.amount, true, "Mushin's strike");
            hit.throughGuard = true;
            const bool made = MakeHit(hit);
            const bool kills = made && !(health > hit.amount);
            mushin::NoteStruck(target, kills);
            Log("%s: STRIKE (%s) on %llX: the mod's own hit, Jin keeps his body (no game move, "
                "finisher or pair): %.1f damage (at least %.1f times the weapon's %.1f) into "
                "%.2f health through his guard: %s%s",
                mushin::kName, how, static_cast<unsigned long long>(target), hit.amount,
                mushin::Damage(), plain, health, kills ? "a kill" : "not a kill",
                made ? "" : ": the hit FAILED");
            if (made) {
                mushin::NoteDashStrike(target, "Mushin's strike");  // the effects' hook
                arbiter::NoteHit();
                FeelHit(hit.amount, health, hit.target);
                ToDismember(hit, false, std::sqrt(hit.speed[0] * hit.speed[0] +
                                                  hit.speed[1] * hit.speed[1] +
                                                  hit.speed[2] * hit.speed[2]),
                            kills, health, nullptr, nullptr, "Mushin's strike", false, false);
            }
        }
        return;
    }
    LowerHealth(target, plan.lowerTo);
    const bool lbDown = input::LeftShoulderDown();
    const ULONGLONG lbUp = input::LastLeftShoulderUp();
    const uint64_t sinceLbUp = lbDown ? 0 : (lbUp ? GetTickCount64() - lbUp : ~0ULL);
    const bool letGo = gamemove::GuardStopsX(gamemove::Kind::Mushin, lbDown, sinceLbUp);
    Hit fb;
    if (fallback) {
        fb = *fallback;
        fb.amount = plan.fallback;
        fb.throughGuard = true;
        if (mushin::StrikeTag()) {
            fb.extraTag = mushin::StrikeTag();
        }
    }
    // The game's dive (mushin.txt "strike dive", the default): its ability asked at him, no X.
    // X when LB keeps Jin in his guard (it would be let go for X first), or when it cannot be
    // asked; and later, if the game does not start it (Update, g_diveFallback).
    const char* diveWhy = nullptr;
    bool dive = false;
    if (mushin::DiveOn()) {
        if (letGo) {
            diveWhy = "LB keeps Jin in his guard";
        } else {
            dive = StartDive(target, fallback ? &fb : nullptr, &diveWhy);
        }
    }
    if (!dive) {
        StartMove(gamemove::Kind::Mushin, target, fallback ? &fb : nullptr, letGo);
    }
    {
        std::lock_guard guard(g_moveLock);
        g_pendingKills = plan.kills;
    }
    mushin::NoteStruck(target, plan.kills);
    if (dive) {
        Log("%s: STRIKE (%s) on %llX: the game's DIVE (its dash strike %016llX asked at him, "
            "reasons 123 then 117, the katana's move %016llX: %s; the dash pulls Jin to him), "
            "%.1f damage (%.1f times the weapon's %.1f) into %.2f health: %s; his health lowered "
            "to %.2f for it%s",
            mushin::kName, how, static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(mushin::DiveKey()),
            static_cast<unsigned long long>(g_dive.katanaMove),
            g_dive.yesReason == mushin::kDiveReason        ? "the game said yes to reason 123"
            : g_dive.yesReason == mushin::kDiveReasonDodge ? "the game said yes to reason 117"
                                                           : "the game said no to both (asked "
                                                             "again; X if it does not start)",
            plan.amount, mushin::Damage(), plain, health, plan.kills ? "a kill" : "not a kill",
            Health(target),
            fallback ? "; the player's hit if it misses" : "; NO fallback hit (no ray reached him)");
    } else {
        Log("%s: STRIKE (%s) on %llX: the game's dash strike (X aimed at him, the two pulled "
            "together), %.1f damage (%.1f times the weapon's %.1f) into %.2f health: %s; his "
            "health lowered to %.2f for X%s%s%s%s",
            mushin::kName, how, static_cast<unsigned long long>(target), plan.amount,
            mushin::Damage(), plain, health, plan.kills ? "a kill" : "not a kill", Health(target),
            fallback ? "; the player's hit if X misses" : "; NO fallback hit (no ray reached him)",
            letGo ? "; LB let go first" : "", diveWhy ? "; not the dive: " : "",
            diveWhy ? diveWhy : "");
    }
    mushin::NoteDashStrike(target, "Mushin's strike");  // it always lands: the effects' hook
    arbiter::NoteHit();
    xr::HitLanded(1.0f, plan.kills);
    if (plan.kills) KiKill(target, "Mushin's dash strike");
}

// A hit on `target` from a ray from Jin's chest to his (not touched by the blade): Mushin's dash
// and the standoff's dash chain. `plain`: the weapon's damage (a katana's 25 if it is not read).
// `origin`: the ray from there instead of Jin's chest (Ghost Host's ghost, GhostHost.h); `met`:
// where the ray met him. Null when `hit` is ready, else why not.
// `aimUp`: how high over his feet the ray aims (cm; the punch dash aims where the fist was).
const char* RayHitOn(uintptr_t jin, uintptr_t ignore, uintptr_t target, Hit* hit, float* plain,
                     const float* origin = nullptr, groundray::BladeHit* met = nullptr,
                     float aimUp = 110.0f) {
    *plain = 25.0f;  // a katana's, as logged (RE-NOTES "Real hits"), if the weapon's is not read
    float from[3] = {}, there[3] = {};
    if (!Read(jin + 0x180, from, sizeof(from)) || !Read(target + 0x180, there, sizeof(there))) {
        return "the two cannot be read";
    }
    from[2] += 130.0f;  // the chest
    if (origin) {
        for (int k = 0; k < 3; ++k) from[k] = origin[k];
    }
    there[2] += std::isfinite(aimUp) ? aimUp : 110.0f;
    float dir[3] = {there[0] - from[0], there[1] - from[1], there[2] - from[2]};
    const float length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    if (!(length > 1.0f) || !std::isfinite(length)) {
        return "the two are at one place";
    }
    float to[3];
    for (int k = 0; k < 3; ++k) {
        dir[k] /= length;
        to[k] = there[k] + dir[k] * 40.0f;
    }
    const uintptr_t weapon = FindLender(jin);
    const char* why = weapon ? ReadWeapon(weapon, hit) : "no weapon object of Jin's to lend the hit";
    if (why) {
        return why;
    }
    *plain = hit->amount;
    groundray::BladeHit ray;
    uintptr_t parts = 0;
    bool may = false;
    if (!groundray::CastBlade(from, to, ignore, &ray)) {
        return "no ray reached him";
    }
    if (CharacterIn(jin, ray, &parts) != target || parts != target + kPartsOf) {
        return "something else is in between";
    }
    if (!MayHit(weapon, target, &may) || !may) {
        return "the game does not allow the hit";
    }
    if (met) *met = ray;
    float normal = 0.0f;
    for (int k = 0; k < 3; ++k) {
        hit->at[k] = ray.at[k];
        hit->speed[k] = dir[k] * 800.0f;  // a fast cut, along the dash
        normal += ray.normal[k] * ray.normal[k];
    }
    normal = std::sqrt(normal);
    for (int k = 0; k < 3; ++k) {
        hit->out[k] = normal > 0.5f ? ray.normal[k] / normal : -dir[k];
    }
    hit->at[3] = 1.0f;
    hit->speed[3] = 3.0f;
    hit->target = target;
    hit->targetPart = ray.part;
    hit->id = Function<NewIdFn>(kNewId)();
    return nullptr;
}

// A person who may be struck: a person on foot, alive, not an ally.
bool Strikable(uintptr_t target) {
    uintptr_t vt = 0;
    return ReadValue(target, &vt) && vt == g_base + kPersonVtable && Health(target) > 0.0f &&
           !IsAlly(target);
}

// Mushin's dash on `target`, an enemy in front that the draw-cut chose (not touched by the
// blade): the fallback hit from a ray from Jin's chest to his.
// Mushin's dash pulls Jin to the target's centre (the owner, bout 167), as the standoff
// chain's strikes do (roommove::SetDash, fast), and lets go after kMushinDashMs.
constexpr ULONGLONG kMushinDashMs = 700;
ULONGLONG g_mushinDashAt = 0;

// Mushin's own dash (Mushin.h StrikeRoute::OwnDash, after bout 220): the camera update's own.
// Jin alone is pulled to him (roommove::SetDash, as the standoff's dash chain), and the mod's own
// hit is made as he arrives (StepOwnDash); no game move, so Jin's body stays the player's.
struct OwnDash {
    uintptr_t target = 0;
    ULONGLONG at = 0;
    bool live = false;
    const char* why = nullptr;  // why no hit could be made yet
    // The first dash of a focus (Mushin.h PlanDash): its pull's time past 8 m (OwnDash.h
    // SlackMs), and, beyond reach in a group, where it stops short with no hit (cm; 0: a strike).
    uint64_t slackMs = 0;
    float stopAt = 0.0f;
    const char* by = nullptr;  // whose dash, for the log (null: Mushin's; Hachiman's Fury)
    bool chain = false;        // the challenge's chain-slash link (answered by challenge::CutOver)
    bool sure = true;          // ... its cut kills (challenge.txt, not `nokill`)
    bool iai = false;          // the Iai Flash's dash (2026-12-10; answered by iai::StrikeOver)
    bool counter = false;      // the perfect parry's or dodge's dash-kill (ParryCounter.h)
    float counterTimes = 4.0f; // ... on an elite or a boss: times the weapon's hit
    CounterCut cut;            // ... the player's swing, for the cut's effects
    bool finisherAsked = false;  // ... the game's finisher asked once as he arrived
};
OwnDash g_ownDash;
iai::Strike g_iaiDash;  // the Iai Flash whose dash runs (with g_ownDash.iai), camera update only
std::atomic<bool> g_ownDashBusy{false};  // MushinStrikeBusy, for the pose job

float ApartOnGround(uintptr_t jin, uintptr_t target);

void DashStrike(uintptr_t jin, uintptr_t ignore, uintptr_t target) {
    if (!mushin::StrikeArmed() || !Strikable(target) || LifeOf(target) != 0) {
        Log("%s: the dash's target %llX is gone, not a person, dead, dying or an ally: no strike",
            mushin::kName, static_cast<unsigned long long>(target));
        return;
    }
    Hit hit;
    float plain = 25.0f;
    const char* why = RayHitOn(jin, ignore, target, &hit, &plain);
    const bool known = why == nullptr;
    const mushin::StrikeRoute route =
        mushin::RouteStrike(mushin::StrikeMoveNow(), mushin::DashOn(), true);
    if (route == mushin::StrikeRoute::OwnDash && mushin::DashStopShort() > 0.0f) {
        // The first dash into a group beyond reach: it closes the distance and stops short.
        const float apart = ApartOnGround(jin, target);
        mushin::NoteStrike(target, false);  // the draw-cut is spent; the chain re-arms
        roommove::NoteFoe(target);
        roommove::SetDash(target);
        g_ownDash = OwnDash{};
        g_ownDash.target = target;
        g_ownDash.at = GetTickCount64();
        g_ownDash.live = true;
        g_ownDash.stopAt = mushin::DashStopShort();
        g_ownDash.slackMs = owndash::SlackMs(apart);
        g_ownDashBusy.store(true, std::memory_order_relaxed);
        Log("%s: DASH (the first, to close the distance) toward %llX, %.1f m away: it stops %.1f m "
            "short of him, outside his group, no hit",
            mushin::kName, static_cast<unsigned long long>(target), apart / 100.0f,
            g_ownDash.stopAt / 100.0f);
        return;
    }
    if (route == mushin::StrikeRoute::OwnDash) {
        const float health = Health(target);
        const float amount = mushin::MushinHitAmount(plain, plain, health, mushin::Damage());
        mushin::NoteStrike(target, false);
        mushin::NoteStruck(target, !(health > amount));
        roommove::NoteFoe(target);
        roommove::SetDash(target);  // to his centre, fast; let go as the hit is made
        g_ownDash = OwnDash{};
        g_ownDash.target = target;
        g_ownDash.at = GetTickCount64();
        g_ownDash.live = true;
        g_ownDash.slackMs = owndash::SlackMs(ApartOnGround(jin, target));
        g_ownDashBusy.store(true, std::memory_order_relaxed);
        Log("%s: STRIKE (the draw-cut's dash) on %llX, %.1f m away: the mod's own dash (Jin pulled "
            "to him, no game move) and the mod's own hit as he arrives, Jin keeps his body: %.1f "
            "damage (%.1f times the weapon's %.1f) into %.2f health: %s",
            mushin::kName, static_cast<unsigned long long>(target),
            ApartOnGround(jin, target) / 100.0f, amount, mushin::Damage(), plain, health,
            !(health > amount) ? "a kill" : "not a kill");
        return;
    }
    if (route != mushin::StrikeRoute::GameMove) {
        return;  // a draw-cut with no dash (nodash): the blade's own hit is the strike
    }
    if (!known) {
        Log("%s: the dash's fallback hit on %llX: %s (X still goes)", mushin::kName,
            static_cast<unsigned long long>(target), why);
    }
    roommove::NoteFoe(target);
    roommove::SetDash(target);  // to his centre, fast
    g_mushinDashAt = GetTickCount64();
    MushinStrike(target, known ? &hit : nullptr, plain, "the draw-cut's dash");
}

void EndMushinDash(ULONGLONG now) {
    if (g_mushinDashAt && now - g_mushinDashAt >= kMushinDashMs) {
        g_mushinDashAt = 0;
        roommove::SetDash(0);
    }
}


float ApartOnGround(uintptr_t jin, uintptr_t target) {
    float a[3] = {}, b[3] = {};
    if (!Read(jin + 0x180, a, sizeof(a)) || !Read(target + 0x180, b, sizeof(b))) {
        return -1.0f;
    }
    return std::sqrt((b[0] - a[0]) * (b[0] - a[0]) + (b[1] - a[1]) * (b[1] - a[1]));
}

// The mod's own dash (OwnDash.h), Mushin's draw-cut's runner (the standoff's dash chain, its
// other user, was retired with the scripted standoff on 2026-12-08: docs/CHALLENGE.md). Jin
// alone is pulled to him (roommove::SetDash, the caller's), and the mod's own hit is made as he
// arrives (owndash::StepAt: within 1.6 m, or at 0.45 s; missed at 0.65 s), from a ray from Jin's
// chest to his (RayHitOn), through his guard; no game move, so Jin keeps his body. Never into a
// game's move (bout 23): the hit waits, and misses at the end.
enum class DashDamage : uint8_t {
    Mushin,          // MushinHitAmount, and the strike's tag
    Challenge,       // the challenge's chain-slash: its cut's (challenge::CutTimes, a kill)
    ChallengeNoKill, // ... with `nokill`: Iai's damage
    Counter,         // the perfect parry's or dodge's dash-kill: a sure kill (ParryCounter.h Amount)
};

struct DashTry {
    owndash::Step step = owndash::Step::Pull;
    bool gone = false;          // he is dead, gone or an ally: no hit
    bool due = false;           // the hit's time (or forced)
    bool sent = false;          // the hit was made (its answer in `made`)
    bool made = false;
    const char* why = nullptr;  // due, but no hit yet: why
    float apart = -1.0f;        // cm on the ground
    float plain = 25.0f;        // the weapon's damage
    float health = 0.0f;        // his, before the hit
    float amount = 0.0f;
    Hit hit;                    // the hit made (with `sent`)
};

// One image of a dash on `target`, `sinceMs` after it began. `force`: the hit now if it can be
// made (the chain's next strike began), whatever the step.
DashTry TryOwnDash(uintptr_t jin, uintptr_t ignore, uintptr_t target, uint64_t sinceMs,
                   DashDamage damage, bool force, float counterTimes = 4.0f) {
    DashTry t;
    if (!Strikable(target)) {
        t.gone = true;
        return t;
    }
    t.apart = jin ? ApartOnGround(jin, target) : -1.0f;
    t.step = owndash::StepAt(t.apart, sinceMs);
    t.due = force || owndash::HitDue(t.step);
    if (!t.due) {
        return t;
    }
    if (g_moving.load(std::memory_order_relaxed)) {
        t.why = "a game's move is playing (no hit into it)";
        return t;
    }
    if (!jin || !ignore) {
        t.why = "Jin is not known";
        return t;
    }
    Hit hit;
    t.why = RayHitOn(jin, ignore, target, &hit, &t.plain);
    if (t.why && damage == DashDamage::Counter) {
        // The dash-kill always connects: the Iai Flash's own cut finds him (his own collision
        // part if no ray reaches).
        const char* how = nullptr;
        t.why = IaiCut(jin, ignore, target, &hit, &t.plain, &how);
    }
    if (t.why) {
        return t;  // again on the next update, until the dash's time is over
    }
    t.health = Health(target);
    if (damage == DashDamage::Counter) {
        hit.amount = SureCap(target,
                             parrycounter::Amount(t.plain, t.health, KillRank(target), counterTimes),
                             "the perfect counter");
    } else if (damage == DashDamage::Mushin) {
        hit.amount = mushin::MushinHitAmount(t.plain, t.plain, t.health, mushin::Damage());
        if (mushin::StrikeTag()) {
            hit.extraTag = mushin::StrikeTag();
        }
    } else {
        hit.amount = t.plain * challenge::CutTimes(damage == DashDamage::Challenge, t.plain,
                                                   t.health, iai::Current().damage);
        if (damage == DashDamage::Challenge) {
            hit.amount = SureCap(target, hit.amount, "the challenge's chain-slash");
        }
    }
    GrudgeCut(target, &hit.amount, damage == DashDamage::Mushin,
              damage == DashDamage::Mushin ? "Mushin's dash strike" : "a dash cut");
    hit.throughGuard = true;
    t.amount = hit.amount;
    t.sent = true;
    t.hit = hit;
    t.made = MakeHit(hit);
    if (t.made) {
        arbiter::NoteHit();
        FeelHit(hit.amount, t.health, hit.target);
    }
    return t;
}


void EndOwnDash() {
    g_ownDash.live = false;
    g_ownDashBusy.store(false, std::memory_order_relaxed);
    roommove::SetDash(0);
}

void OwnDashStep(uintptr_t jin, uintptr_t ignore, bool dead, ULONGLONG now) {
    OwnDash& d = g_ownDash;
    if (!d.live) {
        return;
    }
    const uintptr_t target = d.target;
    const char* by = d.by ? d.by : mushin::kName;
    const uint64_t since = owndash::SinceLessSlack(now - d.at, d.slackMs);
    // The challenge's chain-slash link is told how its dash ended (challenge::CutOver).
    const bool chain = d.chain;
    const bool iaiDash = d.iai;
    const auto answer = [&](bool landed, bool killed) {
        if (chain) challenge::CutOver(target, landed, killed);
        // The Iai Flash's dash: its tally, and the cooldown given back if no hit was made.
        if (iaiDash) {
            iai::StrikeOver(g_iaiDash, landed ? iai::Route::Dash : iai::Route::Nothing, landed,
                            killed);
        }
    };
    if (dead) {
        Log("%s: STRIKE on %llX: MISSED, Jin died", mushin::kName,
            static_cast<unsigned long long>(target));
        EndOwnDash();
        answer(false, false);
        return;
    }
    if (d.stopAt > 0.0f) {
        // The short dash: the pull lets go at the standoff distance (or its time), no hit.
        const float apart = jin && Strikable(target) ? ApartOnGround(jin, target) : -1.0f;
        if (apart < 0.0f || apart <= d.stopAt || since >= owndash::kMissMs) {
            Log("%s: DASH toward %llX: stopped %.1f m from him after %llu ms (%s): the next "
                "draw-cut strikes",
                by, static_cast<unsigned long long>(target), apart / 100.0f,
                static_cast<unsigned long long>(now - d.at),
                apart < 0.0f ? "he is gone" : apart <= d.stopAt ? "outside his group" : "its time");
            EndOwnDash();
        }
        return;
    }
    // The Iai Flash's dash: iai.txt's `damage` times the weapon's (the challenge's `nokill` way).
    const DashDamage damage = d.counter ? DashDamage::Counter
                              : iaiDash ? DashDamage::ChallengeNoKill
                              : !chain  ? DashDamage::Mushin
                              : d.sure  ? DashDamage::Challenge
                                        : DashDamage::ChallengeNoKill;
    // The dash-kill: its hit at the dash's time whatever the step, so it never misses.
    const bool force = d.counter && since + 100 >= owndash::kMissMs;
    // The perfect counter's finisher, as he arrives (dodge_counter.txt `counter_finisher`).
    // Not the Iai Flash's dash, which borrows only the counter's cut (bout 375: a flash finished a brute).
    if (d.counter && !d.iai && !d.finisherAsked && jin && Strikable(target) &&
        (force || owndash::HitDue(owndash::StepAt(ApartOnGround(jin, target), since)))) {
        d.finisherAsked = true;
        const CounterCut cut = d.cut;
        if (CounterFinisher(jin, ignore, target, cut)) {
            EndOwnDash();
            return;
        }
    }
    const DashTry t = TryOwnDash(jin, ignore, target, since, damage, force, d.counterTimes);
    if (t.gone) {
        Log("%s: STRIKE on %llX: he is already dead, gone or an ally %llu ms after the draw-cut "
            "(the blade got there first): no hit, the pull lets go",
            by, static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(since));
        EndOwnDash();
        answer(true, true);  // the chain-slash: he is down all the same, the chain goes on
        return;
    }
    if (t.step == owndash::Step::Missed && !(d.counter && t.sent)) {
        Log("%s: STRIKE on %llX: MISSED after %llu ms (%s), %.1f m apart: the pull lets go",
            by, static_cast<unsigned long long>(target),
            static_cast<unsigned long long>(since), d.why ? d.why : "?", t.apart / 100.0f);
        EndOwnDash();
        answer(false, false);
        return;
    }
    if (!t.sent) {
        if (t.due) {
            d.why = t.why;  // again on the next update, until kOwnDashMs
        }
        return;
    }
    const bool kills = t.made && !(t.health > t.amount);
    Log("%s: STRIKE on %llX %s %llu ms after the draw-cut (%.1f m apart): the mod's own hit, Jin "
        "keeps his body: %.1f damage (%.1f times the weapon's %.1f) into %.2f health through his "
        "guard: %s (%.2f left)%s",
        by, static_cast<unsigned long long>(target),
        t.step == owndash::Step::HitArrived ? "as he arrived" : "at the dash's time",
        static_cast<unsigned long long>(since), t.apart / 100.0f, t.amount, mushin::Damage(),
        t.plain, t.health, kills ? "a kill" : "not a kill", Health(target),
        t.made ? "" : ": the hit FAILED");
    const char* what = chain       ? "the challenge's chain-slash"
                       : iaiDash   ? "the Iai Flash's dash-kill"
                       : d.counter ? "the perfect counter"
                       : d.by      ? "Hachiman's Fury"
                                   : "Mushin's strike";
    if (t.made) {
        mushin::NoteDashStrike(target, what);  // effects
        // The Iai Flash's own cut: its shing, the slash and the glint, a pulse in the drawing hand.
        if (iaiDash) {
            float feet[3] = {};
            const bool feetKnown = jin && Read(jin + 0x180, feet, sizeof(feet));
            iaifx::Struck(t.hit.at, d.cut.known ? d.cut.move : nullptr, feetKnown ? feet : nullptr,
                          g_iaiDash.side, kills, what);
        }
    }
    if (d.counter) {
        CounterEffects(jin, target, t.hit, t.made, t.health, d.cut);
    } else {
        OwnDashEffects(jin, target, t.hit, t.made, t.health, what, by);
    }
    EndOwnDash();
    answer(t.made, kills);
}

// The challenge's chain-slash (Challenge.h, docs/CHALLENGE.md): a slash in the window after a cut
// asks a link on the next enemy (AskChainDash, the pose job); here, on the camera update, Mushin's
// own dash runs it (OwnDash: Jin pulled to him in real time, the mod's hit as he arrives, through
// his guard), and its end answers the challenge (OwnDashStep). Busy (a dash, a game's move): no
// link, answered at once as missed.
std::atomic<uintptr_t> g_chainAsk{0};
std::atomic<bool> g_chainSure{true};

void ChainDashStep(uintptr_t jin, uintptr_t ignore, bool dead, bool ready) {
    const uintptr_t target = g_chainAsk.exchange(0, std::memory_order_relaxed);
    if (!target) return;
    const char* why = !ready                                         ? "the hits are not ready"
                      : dead || !jin || !ignore                      ? "Jin is down or not known"
                      : g_ownDash.live                               ? "a dash is already out"
                      : g_moving.load(std::memory_order_relaxed)     ? "a game's move is playing"
                      : !Strikable(target) || LifeOf(target) != 0    ? "he is gone, dead or dying"
                                                                     : nullptr;
    if (why) {
        Log("%s: chain-slash: the link's dash on %llX NOT made (%s): the chain ends",
            challenge::kName, static_cast<unsigned long long>(target), why);
        challenge::CutOver(target, false, false);
        return;
    }
    const float apart = ApartOnGround(jin, target);
    roommove::NoteFoe(target);
    roommove::SetDash(target);  // to his centre, fast; let go as the hit is made
    g_ownDash = OwnDash{};
    g_ownDash.target = target;
    g_ownDash.at = GetTickCount64();
    g_ownDash.live = true;
    g_ownDash.slackMs = owndash::SlackMs(apart);
    g_ownDash.by = challenge::kName;
    g_ownDash.chain = true;
    g_ownDash.sure = g_chainSure.load(std::memory_order_relaxed);
    g_ownDashBusy.store(true, std::memory_order_relaxed);
    Log("%s: chain-slash: the dash to %llX, %.1f m away (Mushin's own dash and hit, real time)",
        challenge::kName, static_cast<unsigned long long>(target), apart / 100.0f);
}


// Hachiman's Fury (Hachiman.h, docs/JUTSU.md 2.2 spell 5), the camera update only: a hand sign
// asks (CastHachiman, any thread); here the chain is planned (the living enemies in reach on the
// flat, nearest first, then each next nearest to the last), paid (3 Resolve, once), and run:
// the game's flurry by its key if jutsu.txt names one Jin's katana has and the game takes it,
// else Mushin's own dash-cut (OwnDash: the pull and the mod's hit, through his guard) on each in
// turn. The cuts are never handed to Mushin (no mushin::NoteStrike), so a running focus charges
// no draw-cut Resolve for them.
std::atomic<uint64_t> g_furyAsk{0};    // when (ms), 0 none
std::atomic<bool> g_furySpend{false};
std::atomic<float> g_furyResolve{0.0f};
std::atomic<float> g_furyPower{1.0f};  // Jutsu.h PowerOf: an empowered cast plans more cuts
struct Fury {
    jutsu::hachiman::Chain chain;
    uintptr_t targets[jutsu::hachiman::kMostCutsEmpowered] = {};
    uintptr_t cutTarget = 0;
    uint64_t at = 0;
};
Fury g_fury;
bool g_furyProbed = false;  // the katana's rows logged once a session

// Read only: whether `key` is one of the ability rows of Jin's katana; once a session (and while
// no key is given) every row key is logged, so the flurry's key can be found.
bool KatanaHasKey(uintptr_t jin, uint64_t key, int* rowsOut) {
    *rowsOut = -1;
    const uintptr_t katana = FindKatana(jin);
    uintptr_t data = 0, table = 0;
    int32_t rows = 0;
    if (!katana || !ReadValue(katana + 0x28, &data) || !ReadValue(data + 0x350, &table) ||
        !ReadValue(data + 0x358, &rows) || !table || rows <= 0 || rows > 4096) {
        if (!g_furyProbed) {
            g_furyProbed = true;
            Log("%s: probe: Jin's katana (%llX) has no ability rows to read", jutsu::hachiman::kName,
                static_cast<unsigned long long>(katana));
        }
        return false;
    }
    *rowsOut = rows;
    bool has = false;
    const bool log = !g_furyProbed;
    g_furyProbed = true;
    char line[8 * 18 + 8] = "";
    int inLine = 0;
    for (int32_t i = 0; i < rows; ++i) {
        uint64_t k = 0;
        if (!ReadValue(table + static_cast<uintptr_t>(i) * 0xE0, &k)) break;
        if (key && k == key) has = true;
        if (!log) continue;
        char one[20];
        std::snprintf(one, sizeof(one), "%s%016llX", inLine ? " " : "",
                      static_cast<unsigned long long>(k));
        std::strncat(line, one, sizeof(line) - std::strlen(line) - 1);
        if (++inLine == 8 || i + 1 == rows) {
            Log("%s: probe: Jin's katana %llX rows %d-%d of %d: %s", jutsu::hachiman::kName,
                static_cast<unsigned long long>(katana), i + 1 - inLine, i, rows, line);
            line[0] = '\0';
            inLine = 0;
        }
    }
    return has;
}

void StartFuryCut(uintptr_t jin, uintptr_t target, int cut) {
    roommove::NoteFoe(target);
    roommove::SetDash(target);  // to his centre, fast; let go as the hit is made
    g_ownDash = OwnDash{};
    g_ownDash.target = target;
    g_ownDash.at = GetTickCount64();
    g_ownDash.live = true;
    g_ownDash.slackMs = owndash::SlackMs(ApartOnGround(jin, target));
    g_ownDash.by = jutsu::hachiman::kName;
    g_ownDashBusy.store(true, std::memory_order_relaxed);
    g_fury.cutTarget = target;
    xr::CuePulse(jutsu::hachiman::CutPulse(cut), 90);  // a hard pulse per cut, rising
    Log("%s: cut %d of %d: the dash to %llX, %.1f m away (the mod's own dash and hit)",
        jutsu::hachiman::kName, cut + 1, g_fury.chain.cuts(), static_cast<unsigned long long>(target),
        ApartOnGround(jin, target) / 100.0f);
}

void BeginFury(uintptr_t jin, uintptr_t ignore, uint64_t now, uint64_t askedAt) {
    namespace hm = jutsu::hachiman;
    const bool spend = g_furySpend.load(std::memory_order_relaxed);
    const float resolve = g_furyResolve.load(std::memory_order_relaxed);
    const float power = g_furyPower.load(std::memory_order_relaxed);
    const int most = jutsu::Empowered(hm::kMostCuts, power, hm::kMostCutsEmpowered);
    auto refuse = [&](const char* why) {
        jutsu::Refund(jutsu::Spell::Hachiman, why);
        xr::CuePulse(0.2f, 40);
    };
    if (now > askedAt && now - askedAt > hm::kAskFreshMs) {
        refuse("its ask went stale (the camera update did not run)");
        return;
    }
    if (!jin || !ignore || JinIsDead() || JinIsDowned()) {
        refuse(!jin ? "Jin is not found" : "Jin is down");
        return;
    }
    if (g_ownDash.live || g_moving.load(std::memory_order_relaxed) || Finishing() ||
        g_fury.chain.live()) {
        refuse("Jin is busy (a dash, a game's move or a finisher)");
        return;
    }
    // The plan: the living enemies in reach.
    static debugtools::NearFoe listed[32];
    static hm::Foe foes[32];
    const int n = debugtools::AllFoesNear(listed, 32, hm::kReachCm * most, nullptr);
    for (int i = 0; i < n; ++i) {
        foes[i].dx = listed[i].dx;
        foes[i].dy = listed[i].dy;
        foes[i].ok = allfoes::Dashable(listed[i].dz) && StrikableNow(listed[i].who);
    }
    int order[hm::kMostCutsEmpowered] = {};
    const int cuts = hm::Plan(foes, n, order, most);
    if (cuts == 0) {
        char why[96];
        std::snprintf(why, sizeof(why), "no enemy within %.0f m (%d near)", hm::kReachCm / 100.0f, n);
        refuse(why);
        return;
    }
    // The cost, once (the cuts are not Mushin's: no draw-cut Resolve on top).
    char paid[96] = "free";
    if (spend) {
        float before = 0.0f;
        const bool known = ki::Read(g_base, &before);
        const bool spent = ki::Pay(g_base, ki::Ability::Hachiman, resolve);
        std::snprintf(paid, sizeof(paid), "%.1f %s%s (%.2f before)", resolve, ki::Unit(),
                      spent ? " spent" : " NOT spent (the spend failed)", known ? before : -1.0f);
    }
    xr::CuePulse(1.0f, 250);  // strong, both hands
    // The game's flurry first, if its key is given, on the katana, and taken.
    const uint64_t key = jutsu::FlurryKey();
    int rows = -1;
    const bool inRows = KatanaHasKey(jin, key, &rows);
    const char* askWhy = nullptr;
    bool yes = false;
    int yesReason = 0;
    if (hm::TryFlurry(key, inRows, DiveCode())) {
        if (AskDive(jin, listed[order[0]].who, key, &askWhy, &yes, &yesReason) && yes) {
            Log("%s: CAST by %s: key %016llX at %llX, the game said yes to reason %d; the cost: %s",
                hm::kName, hm::PathName(hm::Path::Flurry), static_cast<unsigned long long>(key),
                static_cast<unsigned long long>(listed[order[0]].who), yesReason, paid);
            return;
        }
    }
    for (int i = 0; i < cuts; ++i) g_fury.targets[i] = listed[order[i]].who;
    g_fury.chain.Start(cuts, now);
    g_fury.at = now;
    char flurry[128];
    if (!key) {
        std::snprintf(flurry, sizeof(flurry), "no flurry key in jutsu.txt (the katana has %d rows)", rows);
    } else if (!inRows) {
        std::snprintf(flurry, sizeof(flurry), "the flurry key %016llX is not among the katana's %d rows",
                      static_cast<unsigned long long>(key), rows);
    } else {
        std::snprintf(flurry, sizeof(flurry), "the flurry's ask: %s",
                      askWhy ? askWhy : yes ? "?" : "the game said no to reasons 123 and 117");
    }
    Log("%s: CAST by %s (%s): %d cut(s) planned (at most %d, power x%.2f), %d enemies near; the "
        "cost: %s",
        hm::kName, hm::PathName(hm::Path::Dashes), flurry, cuts, most, power, n, paid);
}

void HachimanStep(uintptr_t jin, uintptr_t ignore, bool dead, ULONGLONG now) {
    namespace hm = jutsu::hachiman;
    if (const uint64_t ask = g_furyAsk.exchange(0, std::memory_order_relaxed)) {
        BeginFury(jin, ignore, now, ask);
    }
    if (!g_fury.chain.live()) return;
    if (dead) {
        g_fury.chain.Stop();
        Log("%s: the chain ends: Jin is down (%d cut(s) made)", hm::kName, g_fury.chain.made());
        return;
    }
    hm::StepIn in;
    in.now = now;
    in.dashLive = g_ownDash.live;
    in.dashOurs = g_ownDash.target == g_fury.cutTarget && g_ownDash.by == hm::kName;
    for (int i = 0; i < g_fury.chain.cuts(); ++i) in.strikable[i] = StrikableNow(g_fury.targets[i]);
    const hm::StepOut out = g_fury.chain.Step(in);
    if (out.letGo && g_ownDash.live && g_ownDash.by == hm::kName) {
        EndOwnDash();
    }
    switch (out.act) {
        case hm::Act::Cut:
            StartFuryCut(jin, g_fury.targets[out.cut], out.cut);
            break;
        case hm::Act::Skip:
            Log("%s: cut %d of %d skipped: %llX is down or gone", hm::kName, out.cut + 1,
                g_fury.chain.cuts(), static_cast<unsigned long long>(g_fury.targets[out.cut]));
            break;
        case hm::Act::Done:
        case hm::Act::TimedOut:
        case hm::Act::Taken:
            Log("%s: the chain ends (%s): %d cut(s) made, %d skipped, %.1f s", hm::kName,
                out.act == hm::Act::Done       ? "every cut went"
                : out.act == hm::Act::TimedOut ? "its time is over"
                                               : "Mushin's own dash took over",
                g_fury.chain.made(), g_fury.chain.skipped(), (now - g_fury.at) / 1000.0);
            break;
        default:
            break;
    }
}

// The Iai Flash (Iai.h, docs/IAI-FLASH.md; reworked 2026-12-07), the camera update only: the
// pose job saw a draw that left the scabbard fast and across, and chose the enemy in reach
// (IaiGame.cpp). Here the game's own perfect-parry counter is asked of Jin's katana at him by its
// key (AskDive: reason 123, then 117), as Mushin's dive is, and Jin is handed to that move
// (Kind::IaiCounter: no X, no pull, the world's own speed). It is asked again while nothing has
// started (Iai.h AskAgain). If the game starts nothing, the mod's own hit, only if he is within
// the blade's reach (Iai.h RouteAfter); else nothing, and the cooldown is given back. No dash, no
// pull, no hitch. Its own state: the Update block above runs the move as any of the game's.
// Iai Flash, rework 2 (Iai.h, bout 230): the mod's own cut on `target`, found for sure. Bout 230's
// one fallback FAILED at 0.8 m, "no ray reached him", with RayHitOn's one ray from Jin's chest.
// Here, in order: a fan of rays at him (from Jin's chest, his hips, his chest 80 cm behind him,
// above him down at the enemy's waist, and from 1.2 m beyond the enemy back at him: the first
// ray that meets HIS collision part counts), and if none does, his own first collision part
// with no ray at all (the list at +0x318, stride 0x28, each part's +0x10 his +0x300, RE-NOTES
// "Collision parts": checked before it is used) at his chest. The cut goes along Jin to him at
// 800 cm/s, as RayHitOn's. `how` says which; null when `hit` is ready, else why not.
constexpr uintptr_t kPartList = 0x318;  // in an object: its collision parts (stride 0x28)
constexpr uintptr_t kPartStride = 0x28;
constexpr int kMostParts = 32;

uintptr_t FirstPartOf(uintptr_t target) {
    uintptr_t list = 0;
    if (!ReadValue(target + kPartList, &list) || list < 0x10000) {
        return 0;
    }
    for (int i = 0; i < kMostParts; ++i) {
        const uintptr_t part = list + static_cast<uintptr_t>(i) * kPartStride;
        uintptr_t parts = 0, owner = 0;
        if (!ReadValue(part + 0x10, &parts)) {
            return 0;
        }
        if (parts == target + kPartsOf && ReadValue(parts + 0x10, &owner) && owner == target) {
            return part;
        }
    }
    return 0;
}

const char* IaiCut(uintptr_t jin, uintptr_t ignore, uintptr_t target, Hit* hit, float* plain,
                   const char** how) {
    *plain = 25.0f;
    *how = "none";
    float me[3] = {}, him[3] = {};
    if (!Read(jin + 0x180, me, sizeof(me)) || !Read(target + 0x180, him, sizeof(him))) {
        return "the two cannot be read";
    }
    float way[3] = {him[0] - me[0], him[1] - me[1], 0.0f};
    float flat = std::sqrt(way[0] * way[0] + way[1] * way[1]);
    if (!(flat > 1.0f) || !std::isfinite(flat)) {
        way[0] = 1.0f;  // on one spot: any way along the ground
        way[1] = 0.0f;
        flat = 1.0f;
    } else {
        way[0] /= flat;
        way[1] /= flat;
    }
    const uintptr_t weapon = FindLender(jin);
    if (!weapon) {
        return "no weapon object of Jin's to lend the hit";
    }
    if (const char* why = ReadWeapon(weapon, hit)) {
        return why;
    }
    *plain = hit->amount;
    bool may = false;
    if (!MayHit(weapon, target, &may) || !may) {
        return "the game does not allow the hit";
    }
    struct Ray {
        const char* name;
        float from[3];
        float to[3];
    };
    const auto at = [&](const float base[3], float back, float up, float out[3]) {
        out[0] = base[0] + way[0] * back;
        out[1] = base[1] + way[1] * back;
        out[2] = base[2] + up;
    };
    Ray rays[5];
    rays[0].name = "a ray from his chest";
    at(me, 0.0f, 130.0f, rays[0].from);
    at(him, 40.0f, 110.0f, rays[0].to);
    rays[1].name = "a ray from his hips";
    at(me, 0.0f, 90.0f, rays[1].from);
    at(him, 40.0f, 90.0f, rays[1].to);
    rays[2].name = "a ray from behind him";
    at(me, -80.0f, 130.0f, rays[2].from);
    at(him, 40.0f, 120.0f, rays[2].to);
    rays[3].name = "a ray from above him";
    at(me, 0.0f, 190.0f, rays[3].from);
    at(him, 30.0f, 80.0f, rays[3].to);
    rays[4].name = "a ray from beyond the enemy, back at him";
    at(him, 120.0f, 110.0f, rays[4].from);
    at(him, -40.0f, 110.0f, rays[4].to);
    groundray::BladeHit met;
    bool found = false;
    for (const Ray& r : rays) {
        groundray::BladeHit ray;
        uintptr_t parts = 0;
        if (groundray::CastBlade(r.from, r.to, ignore, &ray) &&
            CharacterIn(jin, ray, &parts) == target && parts == target + kPartsOf) {
            met = ray;
            *how = r.name;
            found = true;
            break;
        }
    }
    float normal = 0.0f;
    if (found) {
        for (int k = 0; k < 3; ++k) normal += met.normal[k] * met.normal[k];
        normal = std::sqrt(normal);
    } else {
        met = groundray::BladeHit{};
        met.part = FirstPartOf(target);
        if (!met.part) {
            return "no ray reached him, and his collision parts could not be read";
        }
        at(him, 0.0f, 120.0f, met.at);
        *how = "no ray reached him: his own collision part, at his chest";
    }
    for (int k = 0; k < 3; ++k) {
        hit->at[k] = met.at[k];
        hit->speed[k] = (k < 2 ? way[k] : 0.0f) * 800.0f;  // a fast cut, from Jin to him
        hit->out[k] = normal > 0.5f ? met.normal[k] / normal : (k < 2 ? -way[k] : 0.0f);
    }
    hit->at[3] = 1.0f;
    hit->speed[3] = 3.0f;
    hit->target = target;
    hit->targetPart = met.part;
    hit->id = Function<NewIdFn>(kNewId)();
    return nullptr;
}

// The own cut made (`hit` from IaiCut): `damage` times the weapon's through his guard, his
// reaction the game's own to the hit, the hit's pulse and his cut. True if it was made.
bool IaiMakeCut(Hit& hit, float plain, float damage, float exitSpeed, bool* killed,
                float* before) {
    const float health = Health(hit.target);
    *before = health;
    hit.amount = iai::HitAmount(plain, health, damage);
    GrudgeCut(hit.target, &hit.amount, true, "a flash cut (Iai)");
    hit.throughGuard = true;
    const bool made = MakeHit(hit);
    *killed = made && !(health > hit.amount);
    if (made) {
        arbiter::NoteHit();
        roommove::NoteFoe(hit.target);
        FeelHit(hit.amount, health, hit.target);
        const float tip = TipSpeed();
        ToDismember(hit, false, tip > 0.0f ? tip : 2.0f * exitSpeed, *killed, health, nullptr,
                    nullptr, "iai flash", false, false);
    }
    return made;
}

struct IaiRun {
    iai::Strike strike;
    bool live = false;
    bool asked = false;         // the ask was made: our Kind::IaiCounter move is g_move
    uint64_t firstAt = 0;       // the first ask (GetTickCount64)
    uint64_t moveStart = 0;     // g_move.startedAt() of ours
    uint64_t moveTick = 0;      // g_jinMoves before the first ask: any change is a start
    int asks = 0;
    int yesReason = 0;          // the reason the game first said yes to, 0 none
    bool started = false;       // a move of Jin's began after the ask (NoteJinMoveStart)
    uint64_t startedKey = 0;
    uintptr_t startedAt = 0;
    uint64_t katanaMove = 0;    // the katana's current move at the first ask (KatanaMoveKey)
    const char* why = nullptr;  // why the ask could not be made
    float before = 0.0f;        // his health just before the ask (after `kill`)
    iai::ScaleWatch scale;      // the game's time scale while it runs
    bool probed = false;
    uint64_t probeAt = 0;       // ms after the first ask, of the last `probe` line
};
IaiRun g_iai;

// The counter began (a move of Jin's after the ask): the move's start check is met.
void IaiNoteStart(IaiRun& r, uint64_t now) {
    r.started = true;
    r.startedKey = g_jinMoveKey.load(std::memory_order_relaxed);
    r.startedAt = g_jinMoveTarget.load(std::memory_order_relaxed);
    {
        std::lock_guard guard(g_moveLock);
        if (g_move.running() && g_move.kind() == gamemove::Kind::IaiCounter &&
            g_move.startedAt() == r.moveStart) {
            g_move.NoteStarted(now);
        }
    }
    Log("%s: the counter STARTED %llu ms after its first ask (%d ask(s), the game said yes to "
        "reason %d): Jin's move %016llX at %llX%s",
        iai::kName, static_cast<unsigned long long>(now - r.firstAt), r.asks, r.yesReason,
        static_cast<unsigned long long>(r.startedKey),
        static_cast<unsigned long long>(r.startedAt),
        iai::CounterMove(r.startedKey)            ? " (the parry counter's own)"
        : r.startedAt == r.strike.target          ? " (another move, at him)"
                                                  : " (another move)");
}

// Jin's body to the game's move with no X, and the counter asked of his katana at the target
// (AskDive), as StartDive does for Mushin's dive. False if it could not be asked at all (`r.why`).
bool StartIaiCounter(uintptr_t jin, IaiRun& r, uint64_t now) {
    const uintptr_t target = r.strike.target;
    uintptr_t holder = 0;
    int32_t moveBefore = gamemove::kMoveStateUnknown;
    if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
        uintptr_t was = 0;
        ReadValue(holder + kAttackTarget, &was);
        if (was != target) {
            WriteTarget(holder + kAttackTarget, target);  // as X's: the game's target is him
        }
        if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) {
            moveBefore = gamemove::kMoveStateUnknown;
        }
    }
    const int64_t action = JinAction(jin);
    r.firstAt = now;
    r.moveTick = g_jinMoves.load(std::memory_order_relaxed);
    {
        std::lock_guard guard(g_moveLock);
        g_dive = DiveAsk{};  // no dive runs
        g_pendingHit = Hit{};
        g_pendingKnown = false;  // the fallback is IaiStep's own
        g_pendingKills = false;
        g_finishTarget.store(target, std::memory_order_relaxed);
        g_moveXAt.store(now, std::memory_order_relaxed);
        g_move.Start(gamemove::Kind::IaiCounter, now,
                     MoveValue(gamemove::Kind::IaiCounter, target), action, false, 1.0f,
                     moveBefore);
        r.moveStart = g_move.startedAt();
        g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
        g_moveLanded.store(false, std::memory_order_relaxed);
        g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
        g_moveActed.store(false, std::memory_order_relaxed);
        g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
        g_moveIsMushin.store(false, std::memory_order_relaxed);
        g_moveTanto.store(false, std::memory_order_relaxed);
        g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
        g_moveConfirmed.store(false, std::memory_order_relaxed);
        g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_moving.store(true, std::memory_order_relaxed);
    }
    // Outside the lock: the ask runs the game's plan and start, and its hooks.
    bool yes = false;
    if (!AskDive(jin, target, iai::AskKey(r.strike.settings), &r.why, &yes, &r.yesReason,
                 &r.katanaMove)) {
        std::lock_guard guard(g_moveLock);
        g_move.Cancel();
        g_moving.store(false, std::memory_order_relaxed);
        return false;
    }
    r.asked = true;
    r.asks = 1;
    return true;
}

// The run is over (the move ended, or it could not be asked): the counter, the fallback hit or
// nothing (Iai.h RouteAfter), the time scale, and the tally. `landedAfter`, `actionAfter`: our
// move's (GameMove), 0 and -1 if it never ran.
void IaiFinish(uintptr_t jin, uintptr_t ignore, IaiRun& r, uint64_t now, uint64_t landedAfter,
               int64_t actionAfter, const char* note) {
    const iai::Strike& k = r.strike;
    const iai::Settings& s = k.settings;
    const uintptr_t target = k.target;
    const bool started = r.started || landedAfter > 0;
    const bool alive = StrikableNow(target);
    const float apart = jin && alive ? ApartOnGround(jin, target) : -1.0f;
    iai::Route route = iai::RouteAfter(started, s.fallback, apart, s.reach + iai::kReachSlack);
    bool landed = false, killed = false;
    char tail[96] = "";
    if (note) {
        std::snprintf(tail, sizeof(tail), " (%s)", note);
    }
    if (route == iai::Route::Counter) {
        landed = landedAfter > 0;
        killed = landed && (!(Health(target) > 0.0f) || LifeOf(target) == gamemove::kDead);
        Log("%s: the counter on %llX: %s %llu ms after the ask; %.2f health left (%.2f before), "
            "life state %d%s",
            iai::kName, static_cast<unsigned long long>(target),
            landed ? "LANDED" : "did not land (its move had started: no hit of the mod's), over",
            static_cast<unsigned long long>(landed ? landedAfter : now - r.firstAt),
            Health(target), r.before, LifeOf(target), tail);
    } else if (route == iai::Route::Fallback) {
        Hit hit;
        float plain = 25.0f;
        const char* how = "none";
        const char* why =
            ignore ? IaiCut(jin, ignore, target, &hit, &plain, &how) : "Jin is not known";
        if (why) {
            Log("%s: fallback hit on %llX %.1f m: FAILED (%s)%s", iai::kName,
                static_cast<unsigned long long>(target), apart / 100.0f, why, tail);
            route = iai::Route::Nothing;
        } else {
            float health = 0.0f;
            const bool made = IaiMakeCut(hit, plain, s.damage, k.speed, &killed, &health);
            landed = made;
            Log("%s: fallback hit on %llX %.1f m by %s (the game started nothing: %d ask(s) of "
                "%016llX, %s; Jin's action %s): %.1f damage (%.1fx the weapon's %.1f) into %.2f "
                "health through his guard: %s (%.2f left)%s%s",
                iai::kName, static_cast<unsigned long long>(target), apart / 100.0f, how, r.asks,
                static_cast<unsigned long long>(iai::AskKey(s)),
                !r.asked ? "it could not be asked"
                : r.yesReason ? "the game said yes but started nothing"
                              : "the game said no to reasons 123 and 117",
                actionAfter >= 0 ? "changed" : "did not change", hit.amount, s.damage, plain,
                health, killed ? "a kill" : "not a kill", Health(target),
                made ? "" : ": the hit FAILED", tail);
            if (!made) {
                route = iai::Route::Nothing;
            }
        }
    } else {
        char why[96];
        if (!alive) {
            std::snprintf(why, sizeof(why), "he is dead, down, gone or an ally now");
        } else if (s.fallback == iai::Fallback::None) {
            std::snprintf(why, sizeof(why), "`fallback none`");
        } else if (apart < 0.0f) {
            std::snprintf(why, sizeof(why), "how far he is is not known");
        } else {
            std::snprintf(why, sizeof(why), "%.1f m is beyond the own cut's %.1f m",
                          apart / 100.0f, (s.reach + iai::kReachSlack) / 100.0f);
        }
        Log("%s: no counter and no fallback hit on %llX: the game started nothing (%d ask(s), %s), "
            "and %s%s",
            iai::kName, static_cast<unsigned long long>(target), r.asks,
            !r.asked ? (r.why ? r.why : "it could not be asked")
            : r.yesReason ? "the game said yes but started nothing"
                          : "the game said no to reasons 123 and 117",
            why, tail);
    }
    if (r.asked) {
        Log("%s: time scale during the counter: %.2f (the least of %d read(s) over %llu ms)%s",
            iai::kName, r.scale.least(), r.scale.reads(),
            static_cast<unsigned long long>(now - r.firstAt),
            r.scale.reads() == 0 ? ": not read"
            : r.scale.slowed()   ? ": the game SLOWED time during it (phase 2 keeps it at 1)"
                                 : ": real time");
    }
    iai::StrikeOver(k, route, landed, killed);
    g_iai = IaiRun{};
}

// The ask, as the flash's strike arrives: `kill` first, then the counter (StartIaiCounter), and
// its log lines, one per reason as the game answered (AskDive asks 117 only after 123's no).
void IaiAsk(uintptr_t jin, uintptr_t ignore, IaiRun& r, uint64_t now) {
    const iai::Settings& s = r.strike.settings;
    const uintptr_t target = r.strike.target;
    char kill[128] = "";
    if (s.kill) {
        Hit hit;
        float plain = 25.0f;
        RayHitOn(jin, ignore, target, &hit, &plain);  // the weapon's damage, even with no ray
        const float health = Health(target);
        const float to = iai::KillLowerTo(plain, health, s.damage);
        if (to > 0.0f) {
            LowerHealth(target, to);
            std::snprintf(kill, sizeof(kill), "; `kill`: his health %.2f lowered to %.2f", health,
                          Health(target));
        } else {
            std::snprintf(kill, sizeof(kill),
                          "; `kill`: his %.2f health is more than %.1fx the weapon's %.1f: kept",
                          health, s.damage, plain);
        }
    }
    r.before = Health(target);
    const bool lb = input::LeftShoulderDown();
    const float apart = ApartOnGround(jin, target);
    const bool asked = StartIaiCounter(jin, r, now);
    char about[224];
    std::snprintf(about, sizeof(about), "%016llX at %llX %.1f m, the katana's move %016llX%s%s",
                  static_cast<unsigned long long>(iai::AskKey(s)), static_cast<unsigned long long>(target),
                  apart / 100.0f, static_cast<unsigned long long>(r.katanaMove),
                  lb ? ", LB down" : "", kill);
    const int first = iai::kReasons[0], second = iai::kReasons[1];
    if (!asked) {
        Log("%s: counter asked (reason %d): no (%s; %s)", iai::kName, first,
            r.why ? r.why : "it could not be asked", about);
        IaiFinish(jin, ignore, r, now, 0, -1, nullptr);
        return;
    }
    if (r.yesReason == first) {
        Log("%s: counter asked (reason %d): yes (%s; %s)", iai::kName, first,
            iai::ReasonName(first), about);
    } else {
        Log("%s: counter asked (reason %d): no (the game refused it %s; %s)", iai::kName, first,
            iai::ReasonName(first), about);
        Log("%s: counter asked (reason %d): %s (%s%s)", iai::kName, second,
            r.yesReason == second ? "yes" : "no", iai::ReasonName(second),
            r.yesReason == second ? ""
                                  : "; asked again for up to 200 ms or 8 asks, then the fallback");
    }
    if (g_jinMoves.load(std::memory_order_relaxed) != r.moveTick) {
        IaiNoteStart(r, now);  // in the same call, as the game's own
    }
}

// `strike own` (the default, rework 2): no game move asked; the own cut at once, Jin keeps his
// body. `kill` lowers nothing here: the cut's own damage decides.
void IaiOwnStrike(uintptr_t jin, uintptr_t ignore, const iai::Strike& k) {
    const iai::Settings& s = k.settings;
    const float apart = ApartOnGround(jin, k.target);
    Hit hit;
    float plain = 25.0f;
    const char* how = "none";
    const char* why = IaiCut(jin, ignore, k.target, &hit, &plain, &how);
    bool killed = false, made = false;
    float health = Health(k.target);
    // A challenge's cut (challenge.txt, the default): enough to kill him, up to 40x the weapon's.
    float times = k.challenge ? challenge::CutTimes(k.sure, plain, health, s.damage) : s.damage;
    if (k.challenge && k.sure && plain > 0.0f) {
        times = SureCap(k.target, plain * times, "the challenge's flash") / plain;
    }
    if (!why) {
        made = IaiMakeCut(hit, plain, times, k.speed, &killed, &health);
    }
    if (made) {
        // The game takes the hit's damage on its own step after MakeHit (bout 240: "184.00 left"
        // read at once, the census 84/184 0.25 s later): what is left is by the numbers.
        const float left = health > hit.amount ? health - hit.amount : 0.0f;
        Log("%s: the OWN CUT on %llX %.1f m by %s (no game move: Jin keeps his body)%s: %.1f "
            "damage (%.1fx the weapon's %.1f) into %.2f health through his guard: %s (%.2f "
            "left once the game takes it), his reaction the game's own to the hit",
            iai::kName, static_cast<unsigned long long>(k.target), apart / 100.0f, how,
            k.challenge ? (k.sure ? ", a challenge's, to kill" : ", a challenge's") : "",
            hit.amount, times, plain, health, killed ? "a kill" : "not a kill", left);
        float feet[3] = {};
        const bool feetKnown = jin && Read(jin + 0x180, feet, sizeof(feet));
        iaifx::Struck(hit.at, nullptr, feetKnown ? feet : nullptr, k.side, killed,
                      k.challenge ? "a challenge's flash cut" : "the own cut");
    } else {
        Log("%s: the own cut on %llX %.1f m: FAILED (%s)", iai::kName,
            static_cast<unsigned long long>(k.target), apart / 100.0f,
            why ? why : "the hit was not made");
    }
    iai::StrikeOver(k, made ? iai::Route::Own : iai::Route::Nothing, made, killed);
}

// The Iai Flash beyond its reach (2026-12-10, Iai.h Choose): Mushin's own dash on him, as the
// challenge's first flash and chain-slash (ChainDashStep): Jin pulled to him in real time, the
// mod's hit as he arrives (iai.txt's `damage`, through his guard); OwnDashStep answers
// iai::StrikeOver. Another dash out: nothing, the cooldown given back.
// The main blade as it is now (g_world, g_tipMove) as the dash-kill's cut on `target`.
CounterCut CutNow(uintptr_t jin, uintptr_t target) {
    CounterCut cut;
    float jf[3] = {}, hf[3] = {};
    if (!jin || !Read(jin + 0x180, jf, sizeof(jf)) || !Read(target + 0x180, hf, sizeof(hf))) {
        return cut;
    }
    const int last = swing::kPoints - 1;
    float point[3];
    {
        std::lock_guard guard(g_lock);
        for (int k = 0; k < 3; ++k) {
            cut.blade[k] = g_world[last][k] - g_world[0][k];
            point[k] = g_world[0][k] + 0.7f * cut.blade[k];
            cut.move[k] = g_tipMove[k];
        }
    }
    const float toward[2] = {hf[0] - jf[0], hf[1] - jf[1]};
    cut.cut = parrycounter::CutOf(point, jf, toward);
    cut.speed = std::sqrt(cut.move[0] * cut.move[0] + cut.move[1] * cut.move[1] +
                          cut.move[2] * cut.move[2]);
    cut.known = std::isfinite(cut.speed) && cut.speed > 1.0f;
    if (!cut.known) cut.speed = 0.0f;
    return cut;
}

void IaiDashStart(uintptr_t jin, const iai::Strike& next) {
    if (g_ownDash.live) {
        Log("%s: the dash on %llX: nothing (a dash is already out)", iai::kName,
            static_cast<unsigned long long>(next.target));
        iai::StrikeOver(next, iai::Route::Nothing, false, false);
        return;
    }
    const float apart = ApartOnGround(jin, next.target);
    g_iaiDash = next;
    roommove::NoteFoe(next.target);
    roommove::SetDash(next.target);  // to his centre, fast; let go as the hit is made
    g_ownDash = OwnDash{};
    g_ownDash.target = next.target;
    g_ownDash.at = GetTickCount64();
    g_ownDash.live = true;
    g_ownDash.slackMs = owndash::SlackMs(apart);
    g_ownDash.by = iai::kName;
    g_ownDash.iai = true;
    // 2026-12-11: the dash-kill's (ParryCounter.h): a sure kill (iai.txt's `damage` times the
    // weapon's on an elite or a boss), always connecting, the draw's own cut to the dismemberment.
    g_ownDash.counter = true;
    g_ownDash.counterTimes = next.settings.damage;
    g_ownDash.cut = CutNow(jin, next.target);
    g_ownDashBusy.store(true, std::memory_order_relaxed);
    Log("%s: the dash-kill on %llX, %.1f m away (%.1f m at the flash; Mushin's own dash and hit, "
        "real time); the draw's cut %.0f cm up, %.0f cm to the side%s",
        iai::kName, static_cast<unsigned long long>(next.target), apart / 100.0f,
        next.apart / 100.0f, g_ownDash.cut.cut.height, g_ownDash.cut.cut.side,
        g_ownDash.cut.known ? "" : " (the blade not read: the dash's own)");
    // The Iai Flash's look (IaiFxGame.h): the dash's line, only for a dash beyond the reach.
    if (next.dash) {
        float from[3] = {}, to[3] = {};
        if (Read(jin + 0x180, from, sizeof(from)) && Read(next.target + 0x180, to, sizeof(to))) {
            iaifx::DashLine(from, to);
        }
    }
}

void IaiStep(uintptr_t jin, uintptr_t ignore, bool dead, ULONGLONG now, bool ready) {
    iai::Strike next;
    if (iai::TakeStrike(&next)) {
        if (g_iai.live) {
            IaiFinish(jin, ignore, g_iai, now, 0, -1, "a new flash began");
        }
        const char* why = !ready                 ? "real hits are off or not ready"
                          : !jin || !ignore      ? "Jin is not known"
                          : dead                 ? "Jin is dead"
                          : !StrikableNow(next.target) ? "he is dead, down, gone or an ally now"
                          // The own cut takes nothing of Jin's body: a challenge's first flash
                          // is never refused for a game's move (bout 237: "ALWAYS").
                          : g_moving.load(std::memory_order_relaxed) &&
                                    !(next.challenge && next.first &&
                                      next.settings.strike == iai::StrikeKind::Own)
                              ? "a game's move took Jin's body first"
                              : nullptr;
        if (why) {
            Log("%s: the flash on %llX: nothing (%s)", iai::kName,
                static_cast<unsigned long long>(next.target), why);
            iai::StrikeOver(next, iai::Route::Nothing, false, false);
            return;
        }
        // 2026-12-11: `strike own` (the default) is the dash-kill near or far (the dash closes no
        // distance within the blade's reach: the hit comes at once).
        if (!next.challenge && (next.dash || next.settings.strike == iai::StrikeKind::Own)) {
            IaiDashStart(jin, next);
            return;
        }
        if (next.settings.strike == iai::StrikeKind::Own) {
            IaiOwnStrike(jin, ignore, next);
            return;
        }
        g_iai = IaiRun{};
        g_iai.strike = next;
        g_iai.live = true;
        roommove::NoteFoe(next.target);
        IaiAsk(jin, ignore, g_iai, now);
        return;
    }
    IaiRun& r = g_iai;
    if (!r.live) {
        return;
    }
    const iai::Strike& k = r.strike;
    const uint64_t since = now - r.firstAt;
    const float scale = blockhit::GameTimeScale();
    r.scale.Add(scale);
    if (!r.started && g_jinMoves.load(std::memory_order_relaxed) != r.moveTick) {
        IaiNoteStart(r, now);
    }
    bool ours = false, running = false;
    uint64_t landedAfter = 0;
    int64_t actionAfter = -1;
    {
        std::lock_guard guard(g_moveLock);
        ours = g_move.kind() == gamemove::Kind::IaiCounter && g_move.startedAt() == r.moveStart;
        running = ours && g_move.running();
        if (ours) {
            landedAfter = g_move.landedAfter();
            actionAfter = g_move.actionAfter();
        }
    }
    // Asked again while nothing started (as Mushin's dive, Mushin.h AskDiveAgain).
    if (running && jin && iai::AskAgain(since, r.asks, r.started) &&
        g_jinMoves.load(std::memory_order_relaxed) == r.moveTick) {
        const char* why = nullptr;
        bool yes = false;
        int yesReason = 0;
        if (AskDive(jin, k.target, iai::AskKey(k.settings), &why, &yes, &yesReason)) {
            ++r.asks;
            if (yes && !r.yesReason) {
                r.yesReason = yesReason;
                Log("%s: counter asked (reason %d): yes (%s; ask %d, %llu ms after the first)",
                    iai::kName, yesReason, iai::ReasonName(yesReason), r.asks,
                    static_cast<unsigned long long>(since));
            }
        } else {
            r.asks = mushin::kDiveMostAsks;  // no more: it ends as it is
            Log("%s: counter asked (reason %d): no (%s; not asked again)", iai::kName,
                iai::kReasons[0], why ? why : "?");
        }
    }
    if (k.settings.probe && iai::ProbeDue(since, !r.probed, r.probeAt)) {
        r.probed = true;
        r.probeAt = since;
        Log("%s: probe +%llu ms: time scale %.2f, the katana's move %016llX, his health %.2f, "
            "%.1f m apart%s",
            iai::kName, static_cast<unsigned long long>(since), scale,
            static_cast<unsigned long long>(jin ? KatanaMoveKey(FindKatana(jin)) : 0),
            Health(k.target), jin ? ApartOnGround(jin, k.target) / 100.0f : -0.01f,
            r.started ? ", the counter started" : "");
    }
    if (running && !dead && since < iai::kRunMostMs) {
        return;
    }
    IaiFinish(jin, ignore, r, now, landedAfter, actionAfter,
              dead                        ? "Jin died"
              : since >= iai::kRunMostMs  ? "its time ran out"
              : !ours                     ? "another of the game's moves took its place"
                                          : nullptr);
}

// Kage-Kubi (KageKubi.h, docs/KAGE-KUBI.md), the camera update only. The pose job chose the
// target and blacked the view out; here Jin is pulled to him (roommove::SetDash, the dash's
// mover), and once he is in reach the game's own move goes to him: X (or Y with `pair heavy`)
// aimed at him (+0x530, StartMove), his health lowered so that it kills (the finisher's pair
// with his death), and the player's killing hit if it misses (it always lands, as Mushin's).
// Once it is over and he is dead, the smoke goes on him (KageKubiGame.cpp Finished).
kagekubi::Run g_kage;
std::atomic<bool> g_kageY{false};  // StartMove: Y instead of X for Kind::KageKubi
bool g_kageHeadDone = false;       // this run's head: looked at once, at the kill

bool KageStabWindow(uintptr_t target) {
    return target && g_kage.step() == kagekubi::Step::Strike &&
           static_cast<uintptr_t>(g_kage.target()) == target;
}

void KageStabIsGameMove(uintptr_t target, uint64_t now) {
    if (KageStabWindow(target) && g_kage.StrikeToPair(now)) {
        Log("%s: the player's stab on %llX is the game's move (StabAnim.h): the run waits for it, "
            "then makes sure of his death",
            kagekubi::kName, static_cast<unsigned long long>(target));
    }
}

bool g_hiddenTantoProbed = false;  // the camera update's own

void ProbeHiddenTanto(uintptr_t jin) {
    if (g_hiddenTantoProbed || !jin) {
        return;
    }
    g_hiddenTantoProbed = true;
    const uintptr_t thing = GadgetOfType(jin, tanto::kAssassinationThing);
    uintptr_t data = 0, table = 0;
    int32_t rows = 0;
    if (!thing || !ReadValue(thing + 0x28, &data) || !ReadValue(data + 0x350, &table) ||
        !ReadValue(data + 0x358, &rows) || !table || rows <= 0 || rows > 4096) {
        Log("stab anim: probe: Jin's hidden tanto (type %d, %llX) has no ability rows to read",
            tanto::kAssassinationThing, static_cast<unsigned long long>(thing));
        return;
    }
    char line[8 * 18 + 8] = "";
    int inLine = 0, family = 0;
    for (int32_t i = 0; i < rows; ++i) {
        uint64_t k = 0;
        if (!ReadValue(table + static_cast<uintptr_t>(i) * 0xE0, &k)) break;
        if (stabanim::StealthFamily(k)) ++family;
        char one[20];
        std::snprintf(one, sizeof(one), "%s%016llX", inLine ? " " : "",
                      static_cast<unsigned long long>(k));
        std::strncat(line, one, sizeof(line) - std::strlen(line) - 1);
        if (++inLine == 8 || i + 1 == rows) {
            Log("stab anim: probe: Jin's hidden tanto %llX rows %d-%d of %d: %s",
                static_cast<unsigned long long>(thing), i + 1 - inLine, i, rows, line);
            line[0] = '\0';
            inLine = 0;
        }
    }
    Log("stab anim: probe: %d of the hidden tanto's %d rows are stealth kills (0F2E52D4...): "
        "`anim <kind> <hex>` in tanto.txt asks them per kind",
        family, rows);
}

// The game's dismemberment natives (docs/STANDOFF-STATUS.md "Dismemberment", static,
// re-checked 2026-12-06): SETUP_DISMEMBERMENT puts the fragment row `key` of his
// ([person+0x28]+0x398, 16 bytes {key, data}, count +0x3A0) in his slot (person+0x4028+slot*8);
// DISMEMBER hides its bones on him and spawns the piece, flung off with joint -1. Called only if
// their first 16 bytes are these, on the camera update (the game's thread, as every hit).
constexpr uintptr_t kSetupDismember = 0x6A1010;
constexpr uintptr_t kDismember = 0x68F3D0;
constexpr uint8_t kSetupDismemberBytes[] = {0x83, 0xFA, 0x02, 0x77, 0x49, 0x48, 0x63, 0xC2,
                                            0x4C, 0x8D, 0x0C, 0xC1, 0x49, 0xC7, 0x81, 0x28};
constexpr uint8_t kDismemberBytes[] = {0x4C, 0x8B, 0xDC, 0x41, 0x57, 0x48, 0x81, 0xEC,
                                       0x00, 0x02, 0x00, 0x00, 0x48, 0x8B, 0x05, 0x3D};
constexpr uintptr_t kFragmentRows = 0x398;
constexpr uintptr_t kFragmentCount = 0x3A0;
constexpr uintptr_t kDismemberSlots = 0x4028;
using SetupDismemberFn = void(__fastcall*)(uintptr_t person, int slot, uint64_t key);
using DismemberFn = void(__fastcall*)(uintptr_t person, int slot, uint64_t joint);

bool DismemberCode() {
    static int state = -1;  // the camera update's own
    if (state < 0) {
        uint8_t a[sizeof(kSetupDismemberBytes)] = {}, b[sizeof(kDismemberBytes)] = {};
        state = Read(g_base + kSetupDismember, a, sizeof(a)) &&
                        Read(g_base + kDismember, b, sizeof(b)) &&
                        std::memcmp(a, kSetupDismemberBytes, sizeof(a)) == 0 &&
                        std::memcmp(b, kDismemberBytes, sizeof(b)) == 0
                    ? 1
                    : 0;
        Log("%s: the game's dismemberment natives %s (+0x%X, +0x%X)", kagekubi::kName,
            state ? "found" : "NOT as expected (another build?): no head is ever cut",
            static_cast<unsigned>(kSetupDismember), static_cast<unsigned>(kDismember));
    }
    return state == 1;
}

bool CallDismember(uintptr_t person, int slot, uint64_t key) {
    __try {
        reinterpret_cast<SetupDismemberFn>(g_base + kSetupDismember)(person, slot, key);
        const uintptr_t set =
            *reinterpret_cast<const uintptr_t*>(person + kDismemberSlots + slot * 8);
        if (set < 0x10000) return false;
        reinterpret_cast<DismemberFn>(g_base + kDismember)(person, slot, ~0ULL);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// At the kill: his fragment rows logged (to learn which is the head, class by class), and the
// one kage_kubi.txt's `head` names cut off (KageKubi.h PickHeadRow).
void KageHead(uintptr_t target) {
    uintptr_t data = 0, rows = 0, vt = 0;
    int32_t count = 0;
    ReadValue(target, &vt);
    if (!ReadValue(target + 0x28, &data) || data < 0x10000 ||
        !ReadValue(data + kFragmentRows, &rows) || !ReadValue(data + kFragmentCount, &count) ||
        count < 0 || count > kagekubi::kMostRows || (count > 0 && rows < 0x10000)) {
        Log("%s: head: %llX's fragment rows cannot be read: no cut", kagekubi::kName,
            static_cast<unsigned long long>(target));
        return;
    }
    uint64_t keys[kagekubi::kMostRows] = {};
    char list[600] = "";
    size_t used = 0;
    for (int i = 0; i < count; ++i) {
        uintptr_t row = 0;
        int32_t size = 0;
        ReadValue(rows + i * 16, &keys[i]);
        if (ReadValue(rows + i * 16 + 8, &row) && row >= 0x10000) ReadValue(row + 0x28, &size);
        if (used < sizeof(list) - 48) {
            const int n = std::snprintf(list + used, sizeof(list) - used, "%s%d:%016llX(%d)",
                                        i ? " " : "", i, static_cast<unsigned long long>(keys[i]),
                                        size);
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
    }
    const kagekubi::Settings s = kagekubi::Current();
    const int pick = kagekubi::PickHeadRow(keys, count, s);
    Log("%s: head: %llX (vtable +0x%llX) has %d fragment row(s)%s%s", kagekubi::kName,
        static_cast<unsigned long long>(target),
        static_cast<unsigned long long>(vt > g_base ? vt - g_base : 0), count, count ? ": " : "",
        list);
    // Without kage_kubi.txt's `head key|row` (an override), the kill is a neck cut through
    // dismember.txt's own path (docs/DECAPITATION.md "Interactions"): the game's head row where
    // he has one, else the mod's own head; its line says taken or refused.
    if (s.head == kagekubi::Head::Off) {
        dismember::Blow b;
        b.target = target;
        b.jin = g_jin.load(std::memory_order_relaxed);
        b.swing = g_swingNumber;
        b.via = "Kage-Kubi's kill";
        int32_t archetype = -1;
        b.archetype = ReadValue(target + animal::kArchetype, &archetype) ? animal::Name(archetype)
                                                                         : "unknown";
        b.ally = IsAlly(target);
        b.boss = BossForCut(target);
        Log("%s: head: the kill goes to dismember.txt as a neck cut (`head key|row` in "
            "kage_kubi.txt overrides)",
            kagekubi::kName);
        dismember::KageKubiCut(b);
        return;
    }
    if (pick < 0) {
        Log("%s: head: no cut (he has no such row)", kagekubi::kName);
        return;
    }
    if (!DismemberCode()) {
        return;
    }
    int slot = -1;
    for (int k = 0; k < 3 && slot < 0; ++k) {
        uintptr_t inSlot = 1;
        if (ReadValue(target + kDismemberSlots + k * 8, &inSlot) && inSlot == 0) slot = k;
    }
    if (slot < 0) {
        Log("%s: head: his three dismemberment slots are taken: no cut", kagekubi::kName);
        return;
    }
    const bool cut = CallDismember(target, slot, keys[pick]);
    Log("%s: head: row %d (%016llX) in slot %d: %s", kagekubi::kName, pick,
        static_cast<unsigned long long>(keys[pick]), slot,
        cut ? "CUT OFF (the game's DISMEMBER, flung)" : "the game made nothing of it");
}

float g_kageHealthAtArrival = 0.0f;  // the stab's window: his health as Jin arrived

// A boss or duelist (EliteBoss.h Rank::Boss): his head stays (docs/DECAPITATION.md).
bool BossForCut(uintptr_t target) {
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    return eliteboss::RankOf(flags, archetype) == eliteboss::Rank::Boss;
}

// His rank for hit_react.txt's stiffness (HitReact.h SizeFor): 0 normal, 1 elite, 2 boss.
int ReactRank(uintptr_t target) {
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    return static_cast<int>(eliteboss::RankOf(flags, archetype));
}

// The rank for an instant kill (the perfect counter's, ParryCounter.h Amount): a brute counts as an
// elite (bout 375, the owner: "it shouldn't carve out easy kills for brutes"): the heavy hit, a kill
// only when that is enough.
int KillRank(uintptr_t target) {
    const int rank = ReactRank(target);
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    return rank <= 0 && brutepress::KindOf(archetype) == brutepress::Kind::Heavy ? 1 : rank;
}

// dismember.txt (Dismember.h, docs/DISMEMBER.md): every real hit that landed goes to the probe,
// and a killing cut waits there for his death to cut the part off. Not Kage-Kubi's target: its
// own head cut (KageHead) stays. `hilt` and `tip` null: the blade as last fed.
int BlowToDismember(const dismember::Blow& b, const Hit& hit, float speed, bool animal, bool horse);

int ToDismember(const Hit& hit, bool thrust, float speed, bool killed, float before,
                const float* hilt, const float* tip, const char* via, bool animal, bool horse) {
    const dismember::Blow b =
        BlowOf(hit, thrust, speed, killed, before, hilt, tip, via, animal, horse);
    return BlowToDismember(b, hit, speed, animal, horse);
}

// A blow made (BlowOf, perhaps changed: the dash-kill's) to the probe, the cut and the rest.
int BlowToDismember(const dismember::Blow& b, const Hit& hit, float speed, bool animal, bool horse) {
    dismember::NoteHit(b);
    // slice.txt `on`/`fixed` (docs/MESH-SLICING.md stage 1): the gate needs the stroke's grip,
    // peak and sweep, which the blow does not carry.
    sliceprobe::NoteBlow(b, g_heavy.number() == g_swing.number() && g_heavy.verdict().twoHands,
                         std::fmax(g_swing.peak(), speed), g_swing.swept());
    const int spots = gash::NoteHit(b);  // gash.txt: blood spots along the cut (Gash.h)
    deathprobe::NoteHit(b, speed);  // death_probe.txt: the hit, for a death that follows
    ragdoll::NoteHit(b);  // ragdoll.txt: the killing blow's push (RagdollGame.h)
    // hit_react.txt, the give (HitReactBodyGame.h): the bone it struck goes with the blade.
    if (!animal && !horse) hitreact::body::NoteBlow(b, ReactRank(hit.target));
    // blade_body.txt (BladeBody.h): how deep the drawn blade is in him; a kill lets it through.
    if (!animal && !horse) {
        bladebody::NoteHit(bladebody::SlotOf(g_trackTanto, g_trackForeign > 0.0f, g_secondTrack), b.target, b.power,
                           b.amount, b.killed);
    }
    return spots;
}

dismember::Blow BlowOf(const Hit& hit, bool thrust, float speed, bool killed, float before,
                       const float* hilt, const float* tip, const char* via, bool animal,
                       bool horse) {
    dismember::Blow b;
    b.target = hit.target;
    b.jin = g_jin.load(std::memory_order_relaxed);
    b.collider = hit.targetPart;
    b.swing = g_swingNumber;
    b.via = via;
    float h[3] = {}, t[3] = {};
    if (hilt && tip) {
        std::memcpy(h, hilt, sizeof(h));
        std::memcpy(t, tip, sizeof(t));
    } else {
        std::lock_guard guard(g_lock);
        std::memcpy(h, g_world[0], sizeof(h));
        std::memcpy(t, g_world[swing::kPoints - 1], sizeof(t));
    }
    float feet[3] = {};
    b.height = ReadValue(hit.target + 0x180, &feet) ? hit.at[2] - feet[2] : NAN;
    for (int k = 0; k < 3; ++k) {
        b.at[k] = hit.at[k];
        b.move[k] = hit.speed[k];
        b.blade[k] = t[k] - h[k];
        b.hilt[k] = h[k];
    }
    b.weapon = hit.weapon;
    b.bladeId = static_cast<uint8_t>(weapon::BladeOfHit(g_trackTanto, g_trackForeign > 0.0f));
    b.secondHand = g_secondTrack;
    damagepower::Swing swung;
    swung.speed = speed;
    swung.height = b.height;
    swung.thrust = thrust;
    swung.heavy = HeavyNow() && !thrust;
    swung.twoHands = g_heavy.number() == g_swing.number() && g_heavy.verdict().twoHands;
    b.power = damagepower::Power(damagepower::Current(), swung);
    b.health = before;
    b.amount = hit.amount;
    b.thrust = thrust;
    b.killed = killed;
    b.ally = !animal && IsAlly(hit.target);
    b.animal = animal;
    b.horse = horse;
    b.kageKubi = g_kage.target() == hit.target && g_kage.step() != kagekubi::Step::Off &&
                 g_kage.step() != kagekubi::Step::Done;
    int32_t archetype = -1;
    b.archetype = ReadValue(hit.target + animal::kArchetype, &archetype) ? animal::Name(archetype)
                                                                         : "unknown";
    b.boss = !animal && BossForCut(hit.target);
    b.mushin = mushin::Active();  // its strike, or any hit in its focus: a firm cut
    return b;
}

// The mod's own dash hit (Mushin's, the standoff's) to the real hit's effects (Mushin.h
// PlanKillEffects, the owner after bout 227): dismember.txt, gash.txt and the death's owner, as
// a firm cut along the dash. One line: what was asked.
void OwnDashEffects(uintptr_t jin, uintptr_t target, const Hit& made, bool sent, float health,
                    const char* via, const char* who) {
    float a[3] = {}, b[3] = {};
    float way[2] = {NAN, NAN};
    if (jin && Read(jin + 0x180, a, sizeof(a)) && Read(target + 0x180, b, sizeof(b))) {
        way[0] = b[0] - a[0];
        way[1] = b[1] - a[1];
    }
    const mushin::KillEffects k =
        mushin::PlanKillEffects(sent, health, made.amount, way, TipSpeed());
    if (!k.route) {
        Log("%s: kill effects: none (%s)", who, k.why);
        return;
    }
    Hit hit = made;
    for (int i = 0; i < 3; ++i) hit.speed[i] = k.move[i];
    const int spots = ToDismember(hit, false, k.speed, k.kill, health, nullptr, nullptr, via,
                                  false, false);
    char cut[160];
    const dismember::Config dc = dismember::Current();
    damagepower::Swing swung;
    swung.speed = k.speed;
    const float power = damagepower::Power(damagepower::Current(), swung);
    float feet[3] = {};
    const float height = ReadValue(target + 0x180, &feet) ? made.at[2] - feet[2] : NAN;
    if (!k.kill) {
        std::snprintf(cut, sizeof(cut), "none (%s)", k.why);
    } else if (!dc.cut) {
        std::snprintf(cut, sizeof(cut), "none (dismember.txt's cut is off)");
    } else if (!mushin::Active() &&
               !(power >= dismember::PowerFor(dc, dismember::PartAtHeight(height)))) {
        std::snprintf(cut, sizeof(cut), "none (power %.2f under %.2f)", power,
                      dismember::PowerFor(dc, dismember::PartAtHeight(height)));
    } else {
        std::snprintf(cut, sizeof(cut), "%s asked (power %.2f, %.0f cm up; cut as he dies)",
                      dismember::PartName(dismember::PartAtHeight(height)), power, height);
    }
    Log("%s: kill effects: dismember %s, gash %s (%d spot(s)), blood x%.2f; his death is the "
        "mod's hit's",
        who, cut, spots > 0 ? "yes" : "no", spots, blood::BodyAmount());
}

// The dash-kill's hit (ParryCounter.h) to the cut's effects: the player's swing put on him (its
// height and side on Jin's body, on his), its blade and motion for dismember.txt's `across` and
// `head_across`, as a full-power cut. Not known (no image of the swing): the dash's own effects.
// The blow of it: false when the swing or the two places are not known. `hit` (the dash's) is put
// where the swing was.
bool CounterBlow(uintptr_t jin, uintptr_t target, const CounterCut& cc, bool killed, float health, Hit* placed,
                 dismember::Blow* out) {
    float jf[3] = {}, hf[3] = {};
    if (!cc.known || !jin || !Read(jin + 0x180, jf, sizeof(jf)) || !Read(target + 0x180, hf, sizeof(hf))) {
        return false;
    }
    const float toward[2] = {hf[0] - jf[0], hf[1] - jf[1]};
    Hit& hit = *placed;
    parrycounter::PlaceOn(cc.cut, hf, toward, hit.at);
    for (int k = 0; k < 3; ++k) hit.speed[k] = cc.move[k];
    // The blade through that place, 70% of the way from the hilt (as the swing's point was).
    float hilt[3], tip[3];
    for (int k = 0; k < 3; ++k) {
        hilt[k] = hit.at[k] - 0.7f * cc.blade[k];
        tip[k] = hilt[k] + cc.blade[k];
    }
    dismember::Blow b = BlowOf(hit, cc.thrust, cc.speed, killed, health, hilt, tip,
                               "the perfect counter", false, false);
    const dismember::Config dc = dismember::Current();
    const float need = std::fmax(dismember::PowerFor(dc, dismember::Part::Head),
                                 dismember::PowerFor(dc, dismember::Part::Body));
    b.power = parrycounter::FullPower(b.power, need);
    b.mushin = false;  // the angles are the player's: `across` and `head_across` judge them
    *out = b;
    return true;
}

void CounterEffects(uintptr_t jin, uintptr_t target, const Hit& made, bool sent, float health,
                    const CounterCut& cc) {
    const bool killed = sent && !(health > made.amount);
    Hit hit = made;
    dismember::Blow b;
    if (!sent || !CounterBlow(jin, target, cc, killed, health, &hit, &b)) {
        OwnDashEffects(jin, target, made, sent, health, "the perfect counter", parrycounter::kName);
        return;
    }
    const int spots = BlowToDismember(b, hit, std::fmax(cc.speed, TipSpeed()), false, false);
    Log("%s: kill effects: the swing put on him %.0f cm up, %.0f cm to the side (%s), a %s, "
        "power %.2f (full), %s; gash %d spot(s)",
        parrycounter::kName, cc.cut.height, cc.cut.side,
        dismember::PartName(dismember::PartAtHeight(cc.cut.height)), cc.thrust ? "thrust" : "cut",
        b.power, killed ? "a kill: dismember.txt's angles decide the cut" : "not a kill: no cut",
        spots);
}

// His death after the cut: dead (life state 3), or out of health and not downed. Downed (life
// state 2 with no health) is down for good too: the game's own suffering, not a survivor.
bool KageDead(uintptr_t target, bool* downed) {
    const int32_t life = LifeOf(target);
    const bool noHealth = !(Health(target) > 0.0f);
    *downed = life == gamemove::kDowned && noHealth;
    return life == gamemove::kDead || noHealth;
}

// The mod's killing hit on him: the game's own hit request (RealHit's hit path, MakeHit), from a
// ray from Jin's chest to his, through his guard, for more than his health: his death reaction
// is the game's own hit-death. No game move: Jin's body and the tanto stay the player's.
bool KageKill(uintptr_t jin, uintptr_t ignore, uintptr_t target, const char* when) {
    Hit hit;
    float plain = 25.0f;
    const char* why = jin && ignore ? RayHitOn(jin, ignore, target, &hit, &plain)
                                    : "Jin is not known";
    const float health = Health(target);
    if (why) {
        Log("%s: the killing hit on %llX (%s): %s; again in %llu ms", kagekubi::kName,
            static_cast<unsigned long long>(target), when, why,
            static_cast<unsigned long long>(kagekubi::kRetryMs));
        return false;
    }
    hit.amount = health + 1.0f;
    hit.throughGuard = true;
    const bool made = MakeHit(hit);
    Log("%s: the killing hit on %llX (%s): %.1f into %.2f health through his guard%s",
        kagekubi::kName, static_cast<unsigned long long>(target), when, hit.amount, health,
        made ? "" : ": the hit FAILED");
    if (made) {
        arbiter::NoteHit();
        xr::HitLanded(1.0f, true);
        KiKill(target, "Kage-Kubi's cut");
    }
    return made;
}

// A jutsu's strike (Ikazuchi's bolt, Ikazuchi.h; RealHit.h SpellHit): the game's own hit request
// (MakeHit) on him, found as the Iai Flash's cut is (IaiCut: a fan of rays, else his own collision
// part), through his guard, for `strikes` of his hits-to-kill floor (HitsToKill.h: his most health /
// N by his class, the worn katana's perk too), else of the lent weapon's own amount when the floor
// is not known (damage.txt off, or his most health not read). The game's damage step lands at least
// that (NoteLeast, as StrikeFloor's). His reaction and his death are the game's own. Camera update.
bool SpellHitOn(uintptr_t jin, uintptr_t ignore, uintptr_t target, float strikes, const char* why,
                SpellStrike* out) {
    *out = SpellStrike();
    out->boss = BossForCut(target);
    if (!g_ready.load(std::memory_order_relaxed) || g_failed.load()) {
        out->why = !g_ready.load(std::memory_order_relaxed) ? "the game's hit code was not found"
                                                            : "a hit failed earlier: hits are off until a restart";
        return false;
    }
    if (!jin || !ignore) {
        out->why = "the onryo is not known";
        return false;
    }
    if (!Strikable(target) || LifeOf(target) != 0) {
        out->why = "he is gone, dead, dying or an ally";
        return false;
    }
    Hit hit;
    float plain = 25.0f;
    const char* how = nullptr;
    if (const char* no = IaiCut(jin, ignore, target, &hit, &plain, &how)) {
        out->why = no;
        return false;
    }
    out->how = how;
    const hitskill::Config c = hitskill::Current();
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    hitskill::Kind kind = hitskill::Kind::Normal;
    const int n = hitskill::HitsFor(c, flags, archetype, hitskill::GameDifficulty(), &kind);
    const float floor = c.on ? hitskill::Floor(most, n) * gear::FloorScale(kind) : 0.0f;
    out->floored = floor > 0.0f;
    out->amount = (out->floored ? floor : plain) * (strikes > 0.0f && std::isfinite(strikes) ? strikes : 1.0f);
    out->before = Health(target);
    hit.amount = out->amount;
    hit.throughGuard = true;
    if (out->floored) {
        // The game's damage step lands at least this (its own divisors on an Oni and armour made up).
        g_leastTarget = target;
        g_leastId = hit.id;
        g_least = out->amount;
    }
    out->made = MakeHit(hit);
    out->killed = out->made && !(out->before > out->amount);
    Log("%s: the spell's hit on %llX (%s, %s): %.2f strikes of %s %.1f = %.1f into %.2f health through his "
        "guard (%s)%s",
        why ? why : "a jutsu", static_cast<unsigned long long>(target), animal::Name(archetype), hitskill::Name(kind),
        strikes, out->floored ? "his floor" : "the weapon's", out->floored ? floor : plain, out->amount, out->before,
        how ? how : "?", !out->made ? ": the hit FAILED" : out->killed ? ": a kill" : "");
    if (out->made) {
        arbiter::NoteHit();
        roommove::NoteFoe(target);
        if (out->killed) KiKill(target, why ? why : "a jutsu's hit");
    }
    return out->made;
}

// A game move as the cut (kage_kubi.txt `pair assassinate|finisher|heavy`).
void KagePair(uintptr_t jin, uintptr_t ignore, uintptr_t target, ULONGLONG now,
              kagekubi::Pair pair) {
    Hit hit;
    float plain = 25.0f;
    const char* why = RayHitOn(jin, ignore, target, &hit, &plain);
    const float health = Health(target);
    const bool known = why == nullptr;
    if (known) {
        hit.amount = health + 1.0f;  // the fallback kills
        hit.throughGuard = true;
    }
    if (pair == kagekubi::Pair::Assassinate) {
        // The tanto's own: the game's assassination button aimed at him (TantoLook's path). On
        // an aware enemy the game may refuse it (it wants him unaware, or Jin in Vanish): his
        // death then is the mod's killing hit (the Death step).
        StartMove(gamemove::Kind::Assassination, target, known ? &hit : nullptr);
        Log("%s: the PAIR on %llX %.1f m away, %u ms after the click: the game's assassination "
            "(the tanto's button, aimed at him: +0x530), %s; the mod's killing hit if he lives",
            kagekubi::kName, static_cast<unsigned long long>(target),
            ApartOnGround(jin, target) / 100.0f, static_cast<unsigned>(now - g_kage.startedAt()),
            debugtools::InFight(target) ? "he is AWARE of Jin" : "he is unaware");
    } else {
        // The game's own hit must kill: as a finisher's (half the weapon's).
        LowerHealth(target, plain * 0.5f);
        g_kageY.store(pair == kagekubi::Pair::Heavy, std::memory_order_relaxed);
        const bool lbDown = input::LeftShoulderDown();
        const ULONGLONG lbUp = input::LastLeftShoulderUp();
        const uint64_t sinceLbUp = lbDown ? 0 : (lbUp ? now - lbUp : ~0ULL);
        const bool letGo = pair == kagekubi::Pair::Finisher &&
                           gamemove::GuardStopsX(gamemove::Kind::KageKubi, lbDown, sinceLbUp);
        StartMove(gamemove::Kind::KageKubi, target, known ? &hit : nullptr, letGo);
        {
            std::lock_guard guard(g_moveLock);
            g_pendingKills = true;
        }
        Log("%s: the PAIR on %llX %.1f m away, %u ms after the click: %s aimed at him (+0x530), "
            "his health %.2f lowered to %.2f so that the game's %s kills%s%s",
            kagekubi::kName, static_cast<unsigned long long>(target),
            ApartOnGround(jin, target) / 100.0f, static_cast<unsigned>(now - g_kage.startedAt()),
            pair == kagekubi::Pair::Heavy ? "Y" : "X", health, Health(target),
            kagekubi::PairName(pair),
            known ? "; the player's killing hit if it misses" : "; NO fallback hit: ",
            known ? "" : why);
    }
    arbiter::NoteHit();
    xr::TickPulse(0.7f);  // arrived
}

void KageEnd(uintptr_t target, ULONGLONG now, bool killed, const char* how) {
    float place[3] = {};
    const bool placeKnown = Read(target + 0x180, place, sizeof(place));
    const int32_t life = LifeOf(target);
    g_kage.Stop();
    char why[160];
    std::snprintf(why, sizeof(why), "%s, %llu ms after the click (life state %d, %.2f health)",
                  how, static_cast<unsigned long long>(now - g_kage.startedAt()), life,
                  Health(target));
    kagekubi::Finished(target, killed, placeKnown ? place : nullptr, why);
}

void KageStep(uintptr_t jin, uintptr_t ignore, bool dead, ULONGLONG now, bool ready) {
    if (const uintptr_t target = kagekubi::TakeTarget(); target) {
        const kagekubi::Step step = g_kage.step();
        const bool running = step == kagekubi::Step::Blink || step == kagekubi::Step::Strike ||
                             step == kagekubi::Step::Pair || step == kagekubi::Step::Death;
        if (!ready || !jin || !ignore || dead || g_moving.load(std::memory_order_relaxed) ||
            running) {
            kagekubi::Finished(target, false, nullptr,
                               !ready ? "real hits' game code is not as expected"
                               : dead ? "Jin is dead"
                               : g_moving.load(std::memory_order_relaxed)
                                   ? "a game move began first"
                               : running ? "one still runs"
                                         : "Jin is not known yet");
            return;
        }
        const kagekubi::Settings s = kagekubi::Current();
        g_kage.Start(now, target, kagekubi::GameMovePair(s.pair));
        g_kageHeadDone = false;
        roommove::NoteFoe(target);
        // The blink's mover (the pose job set it on the tap's image already): to him, at once.
        roommove::SetDash(target, s.blinkSpeed, kagekubi::kBlinkPullTime);
        kagekubi::BlinkBegan(jin);  // `smoke at start`: the smoke where Jin leaves
        Log("%s: BLINK to %llX, %.1f m: Jin pulled to him at the dash's speed; the cut: %s",
            kagekubi::kName, static_cast<unsigned long long>(target),
            ApartOnGround(jin, target) / 100.0f, kagekubi::PairName(s.pair));
    }
    const uintptr_t target = static_cast<uintptr_t>(g_kage.target());
    if (g_kage.step() == kagekubi::Step::Blink) {
        const bool alive = !dead && Strikable(target);
        const float apart = jin ? ApartOnGround(jin, target) : -1.0f;
        const kagekubi::Event event = g_kage.Blink(now, apart, alive);
        if (event == kagekubi::Event::Nothing) {
            return;
        }
        roommove::SetDash(0);
        if (event == kagekubi::Event::Arrived) {
            if (!g_kage.gameMove()) {
                g_kageHealthAtArrival = Health(target);
                xr::TickPulse(0.7f);  // arrived: stab now
                Log("%s: ARRIVED at %llX %.1f m away, %u ms after the click: the tanto stays in "
                    "the hand; a stab on him in %llu ms is the cut, else the mod's%s",
                    kagekubi::kName, static_cast<unsigned long long>(target), apart / 100.0f,
                    static_cast<unsigned>(now - g_kage.startedAt()),
                    static_cast<unsigned long long>(kagekubi::StabWindowMs(
                        kagekubi::Current(), now - g_kage.startedAt())),
                    kagekubi::Slowed() ? " (the world slowed: aim it)" : "");
                return;
            }
            if (!g_moving.load(std::memory_order_relaxed)) {
                KagePair(jin, ignore, target, now, kagekubi::Current().pair);
                return;
            }
        }
        g_kage.Stop();
        kagekubi::Finished(target, false, nullptr,
                           event == kagekubi::Event::Gone   ? "he died, or Jin did, before the cut"
                           : event == kagekubi::Event::TooFar ? "the blink did not reach him (a wall?)"
                                                              : "a game move began first");
        return;
    }
    if (g_kage.step() == kagekubi::Step::Strike) {
        // The player's own stab landed (his health fell), or he is already dead.
        bool downed = false;
        const bool gone = KageDead(target, &downed);
        const bool struck = gone || Health(target) < g_kageHealthAtArrival - 0.01f;
        const uint64_t window = kagekubi::StabWindowMs(kagekubi::Current(),
                                                       g_kage.pairAt() - g_kage.startedAt());
        if (g_kage.Strike(now, struck, window) != kagekubi::Event::Kill) {
            return;
        }
        if (gone) {
            Log("%s: the player's stab killed %llX", kagekubi::kName,
                static_cast<unsigned long long>(target));
        } else if (enemyreaction::OnKageCut(target, jin)) {
            // kage_kill_anim.txt: his own Kill reaction plays, the game's connecting kill; the
            // mod's killing hit stays the fallback, from the Death step (kagekubi::kRetryMs).
            Log("%s: the cut on %llX is his own Kill reaction (%s); the killing hit waits %llu ms",
                kagekubi::kName, static_cast<unsigned long long>(target),
                struck ? "the player's stab landed" : "no stab in time",
                static_cast<unsigned long long>(kagekubi::kRetryMs));
        } else {
            KageKill(jin, ignore, target, struck ? "the player's stab landed" : "no stab in time");
        }
    }
    if (g_kage.step() == kagekubi::Step::Pair) {
        const bool running = g_moving.load(std::memory_order_relaxed) ||
                             g_lateHitAt.load(std::memory_order_relaxed) != 0;
        if (!g_kage.PairOver(now, running)) {
            return;
        }
        Log("%s: the game's %s on %llX is over (%.2f health, life state %d)", kagekubi::kName,
            kagekubi::PairName(kagekubi::Current().pair), static_cast<unsigned long long>(target),
            Health(target), LifeOf(target));
    }
    if (g_kage.step() == kagekubi::Step::Death) {
        bool downed = false;
        const bool gone = KageDead(target, &downed);
        // The kill landed: his head, once (his fragment rows logged; `head` cuts one off).
        if (gone && !g_kageHeadDone) {
            g_kageHeadDone = true;
            KageHead(target);
        }
        switch (g_kage.Death(now, gone)) {
            case kagekubi::Event::Dead:
                KageEnd(target, now, true, downed ? "the cut: he is DOWN (suffering)" : "the cut");
                break;
            case kagekubi::Event::Retry:
                KageKill(jin, ignore, target, "he still lives after the cut");
                break;
            case kagekubi::Event::Survived:
                KageEnd(target, now, false, "he SURVIVED every killing hit");
                break;
            default:
                break;
        }
    }
}

bool StartMove(gamemove::Kind kind, uintptr_t target, const Hit* fallback, bool letGoOfLb, bool byKeyOnly) {
    if (!target) {
        return false;
    }
    enemydodge::LetGo(target, "a kill of the game's starts on him");
    // A challenge's slow beat (ChallengeGame.h Slowed): no game move, whose real-ms times would
    // run short in the slowed time; the fallback hit, if any, instead.
    if (challenge::Slowed() || kagekubi::Slowed() || PerfectSlowed()) {
        const bool made = fallback && MakeHit(*fallback);
        Log("finisher: no game %s on %llX in the slow beat (a challenge's, Kage-Kubi's or a perfect's; Jin keeps "
            "his body)%s",
            gamemove::ProfileOf(kind).name, static_cast<unsigned long long>(target),
            !fallback ? "" : made ? "; the mod's own hit instead" : "; the mod's own hit FAILED");
        if (made) {
            arbiter::NoteHit();
        }
        return false;
    }
    // X's attack target is the enemy the swing hit, not the one the game would pick (bout 67:
    // "the targeting doesn't match what I'm aiming at", a dropped finisher). Jin's +0x530 is
    // where X keeps its target (bout 45); set just before X, as aim_target.txt does.
    {
        uintptr_t holder = 0, was = 0;
        const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
        if (jin && ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
            ReadValue(holder + kAttackTarget, &was);
            const bool set = was == target || WriteTarget(holder + kAttackTarget, target);
            static int logged = 0;
            if (logged++ < 40) {
                Log("finisher: X aimed at %llX, the enemy the swing hit (the game's target was "
                    "%llX)%s",
                    static_cast<unsigned long long>(target), static_cast<unsigned long long>(was),
                    set ? "" : ": writing it FAILED");
            }
        }
    }
    // The end of suffering wants X held (GameMove.h); the rest a tap.
    const unsigned pressMs =
        kind == gamemove::Kind::EndSuffering ? gamemove::kEndSufferingPressMs : kFinisherPressMs;
    bool took = false;  // the move asked by key and taken: no button (DirectAsk.h XMove)
    if (kind == gamemove::Kind::Assassination) {
        // vr_input.txt `assassinate_direct` (on by default, DirectAsk.h): the game's stealth
        // kill asked straight at him by key (the backstab's ask, AskBackstab); its button only
        // if the game says no or it cannot be asked.
        bool asked = false;
        if (directask::On(directask::Action::Assassinate)) {
            const char* why = nullptr;
            uint64_t yesKey = 0;
            const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
            const bool could = jin && AskBackstab(jin, target, &why, &yesKey);
            asked = could && yesKey != 0;
            if (asked) {
                Log("direct: the assassination asked by key %016llX on Jin's hidden tanto at "
                    "%llX, reason %d: the game TOOK it (no %s)",
                    static_cast<unsigned long long>(yesKey), static_cast<unsigned long long>(target),
                    mushin::kDiveReason, tanto::ButtonName(TantoButton()));
            } else {
                Log("direct: the assassination at %llX NOT taken (%s): %s instead",
                    static_cast<unsigned long long>(target),
                    !jin ? "Jin is not known" : why ? why : "the game said no",
                    tanto::ButtonName(TantoButton()));
            }
        }
        if (!asked) {
            // The mod's own assassination (the tanto's neck touch, Kage-Kubi's `pair
            // assassinate`): the evaluate hook lets the game's assassination through for this
            // press (Tanto.h JudgeGameAssassination; every other one needs the tanto in the hand).
            fakeattack::AllowAssassination(GetTickCount64() + kFinisherPressMs + 600);
            // The game's own assassination button (tanto.txt `button`; Y, a GUESS: Tanto.h).
            switch (TantoButton()) {
                case tanto::Button::X: input::PressAttack(kFinisherPressMs, input::PressWho::RealHit); break;
                case tanto::Button::RightTrigger: input::PressRightTrigger(kFinisherPressMs, input::PressWho::RealHit); break;
                case tanto::Button::Y: input::HoldY(kFinisherPressMs, input::PressWho::RealHit); break;
            }
        }
    } else {
        // vr_input.txt `finisher_direct`, `counter_direct`, ... (on by default, DirectAsk.h XMove):
        // the move asked straight at him by key; the old X (or Y) only if the game says no, it
        // cannot be asked, or no key is known yet (the finisher's is learned).
        namespace da = directask;
        const bool heavy =
            kind == gamemove::Kind::KageKubi && g_kageY.load(std::memory_order_relaxed);
        da::XMove xmove = da::XMove::Finisher;
        const bool mapped = da::XMoveOf(kind, heavy, &xmove);
        const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
        uintptr_t holder = 0;
        int32_t stateBefore = gamemove::kMoveStateUnknown;
        if (jin && ReadValue(jin + kHolder, &holder) && holder >= 0x10000 &&
            !ReadValue(holder + gamemove::kMoveStateOffset, &stateBefore)) {
            stateBefore = gamemove::kMoveStateUnknown;
        }
        const int64_t actionBefore = JinAction(jin);
        bool startedNow = false;
        took = mapped && AskXMove(target, xmove, &startedNow);
        if (!took && byKeyOnly) return false;
        if (took) {
            if (letGoOfLb) {
                // No X; LB still let go for the move, as the X's way does (no X: 0 ms of it).
                input::LetGoOfLbThenPressAttack(0, 0, gamemove::kLetGoHoldMs, input::PressWho::RealHit);
            }
            std::lock_guard guard(g_moveLock);
            g_dive = DiveAsk{};
            g_pendingHit = fallback ? *fallback : Hit{};
            g_pendingKnown = fallback != nullptr;
            g_pendingKills = false;  // the caller says so after (a late hit after a miss)
            g_finishTarget.store(target, std::memory_order_relaxed);
            const uint64_t now = GetTickCount64();
            g_moveXAt.store(now, std::memory_order_relaxed);
            g_move.Start(kind, now, MoveValue(kind, target), actionBefore, false,
                         gamemove::IsMushin(kind) ? mushin::MoveStretchNow() : 1.0f, stateBefore);
            if (startedNow) {
                g_move.NoteStarted(now);  // in the same call, as the dive's
            }
        } else {
            if (heavy) {
                input::HoldY(kFinisherPressMs, input::PressWho::RealHit);  // kage_kubi.txt `pair heavy`: the heavy attack
            } else if (letGoOfLb) {
                input::LetGoOfLbThenPressAttack(gamemove::kLetGoForXMs, pressMs,
                                                gamemove::kLetGoHoldMs, input::PressWho::RealHit);
            } else {
                input::PressAttack(pressMs, input::PressWho::RealHit);
            }
            // The finisher's and the execution's keys are learned from the plan the game takes
            // for this X (FakeAttack.cpp's evaluate hook).
            if (mapped && !heavy && da::On(xmove)) {
                da::ExpectX(xmove, GetTickCount64() + (letGoOfLb ? gamemove::kLetGoForXMs : 0) +
                                       pressMs + 300);
            }
        }
    }
    std::lock_guard guard(g_moveLock);
    if (!took) {
        g_dive = DiveAsk{};  // X: no dive runs
        g_pendingHit = fallback ? *fallback : Hit{};
        g_pendingKnown = fallback != nullptr;
        g_pendingKills = false;  // the caller says so after (a late hit after a miss)
        g_finishTarget.store(target, std::memory_order_relaxed);
        g_moveXAt.store(GetTickCount64() + (letGoOfLb ? gamemove::kLetGoForXMs : 0),
                        std::memory_order_relaxed);
        g_move.Start(kind, GetTickCount64() + (letGoOfLb ? gamemove::kLetGoForXMs : 0),
                     MoveValue(kind, target), JinAction(g_jin.load(std::memory_order_relaxed)),
                     letGoOfLb, gamemove::IsMushin(kind) ? mushin::MoveStretchNow() : 1.0f);
    }
    g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
    g_moveLanded.store(false, std::memory_order_relaxed);
    g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
    g_moveActed.store(false, std::memory_order_relaxed);
    g_moveIsEndSuffering.store(kind == gamemove::Kind::EndSuffering, std::memory_order_relaxed);
    g_moveIsMushin.store(gamemove::IsMushin(kind), std::memory_order_relaxed);
    g_moveTanto.store(false, std::memory_order_relaxed);  // the tanto impale's X sets it after
    if (kind == gamemove::Kind::EndSuffering) {
        // Its X's gate; asked by key and taken, no X: the gate shut and its answer cleared.
        fakeattack::ExpectEndSuffering(
            took ? 0 : GetTickCount64() + (letGoOfLb ? gamemove::kLetGoForXMs : 0) + pressMs + 300);
    }
    g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
    g_moveConfirmed.store(false, std::memory_order_relaxed);
    g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_moving.store(true, std::memory_order_relaxed);
    return true;
}

// Mushin's dive (mushin.txt "strike dive"): Jin's body to the game's move with no X, and the
// perfect dodge's dash strike asked of his katana at `target` (AskDive). Update asks it again
// while nothing has started (Mushin.h AskDiveAgain) and goes to X (g_diveFallback) if the game
// never starts it. False if it could not be asked at all (`why`): X now. `key`: the ability
// asked, 0 for mushin.txt's `dive key` (the dodge counter's thrust may ask another). `kind`:
// MushinDive, or TantoImpale (TantoImpale.h: not Mushin's, the tanto kept in the hand).
// `who`: the asker, for the log (null: Mushin). `window`: asked in the game's counter window
// (a perfect dodge's or parry's slow motion): asked again on every image until it starts, while
// the slow motion lasts and a little after (Mushin.h AskDiveInWindow), X only then.
bool StartDive(uintptr_t target, const Hit* fallback, const char** why, uint64_t key,
               gamemove::Kind kind, const char* who, bool window) {
    const uintptr_t jin = g_jin.load(std::memory_order_relaxed);
    *why = nullptr;
    if (!jin || !target) {
        *why = "Jin or his enemy is not known";
        return false;
    }
    uintptr_t holder = 0;
    int32_t moveBefore = gamemove::kMoveStateUnknown;
    if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
        uintptr_t was = 0;
        ReadValue(holder + kAttackTarget, &was);
        if (was != target) {
            WriteTarget(holder + kAttackTarget, target);  // as X's: the game's target is him
        }
        if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) {
            moveBefore = gamemove::kMoveStateUnknown;
        }
    }
    const int64_t action = JinAction(jin);
    const uint64_t now = GetTickCount64();
    const uint64_t moveTick = g_jinMoves.load(std::memory_order_relaxed);
    g_dive = DiveAsk{};
    g_dive.on = true;
    g_dive.target = target;
    g_dive.key = key ? key : mushin::DiveKey();
    g_dive.firstAt = now;
    g_dive.moveTick = moveTick;
    g_dive.who = who ? who : mushin::kName;
    g_dive.window = window;
    g_dive.actionFirst = action;
    {
        std::lock_guard guard(g_moveLock);
        g_pendingHit = fallback ? *fallback : Hit{};
        g_pendingKnown = fallback != nullptr;
        g_finishTarget.store(target, std::memory_order_relaxed);
        g_moveXAt.store(now, std::memory_order_relaxed);
        g_move.Start(kind, now, MoveValue(kind, target), action, false,
                     gamemove::IsMushin(kind) ? mushin::MoveStretchNow() : 1.0f, moveBefore);
        g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
        g_moveLanded.store(false, std::memory_order_relaxed);
        g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
        if (window) {
            g_move.WaitForNoteStart();  // the dodge's own end is not the dive's start
        }
        g_moveActed.store(false, std::memory_order_relaxed);
        g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
        g_moveIsMushin.store(gamemove::IsMushin(kind), std::memory_order_relaxed);
        g_moveTanto.store(kind == gamemove::Kind::TantoImpale, std::memory_order_relaxed);
        g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
        g_moveConfirmed.store(false, std::memory_order_relaxed);
        g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_moving.store(true, std::memory_order_relaxed);
    }
    // Outside the lock: the ask runs the game's plan and start, and its hooks.
    bool yes = false;
    if (!AskDive(jin, target, g_dive.key, why, &yes, &g_dive.yesReason, &g_dive.katanaMove)) {
        std::lock_guard guard(g_moveLock);
        g_move.Cancel();
        g_moving.store(false, std::memory_order_relaxed);
        g_dive = DiveAsk{};
        return false;
    }
    g_dive.askedOk = yes;
    g_dive.asks = 1;
    if (yes) {
        g_dive.yesAt = now;
        g_dive.yesScale = blockhit::GameTimeScale();
    }
    if (g_jinMoves.load(std::memory_order_relaxed) != moveTick) {
        g_dive.started = true;  // in the same call, as the game's own (bout 108)
        g_dive.startedKey = g_jinMoveKey.load(std::memory_order_relaxed);
        g_dive.startedAt = g_jinMoveTarget.load(std::memory_order_relaxed);
        std::lock_guard guard(g_moveLock);
        g_move.NoteStarted(now);
    }
    return true;
}

// The first ask's answer of StartDive (g_dive), for the asker's log line: the reason the game
// said yes to, and how it goes on.
void DiveAnswer(bool asked, const char* why, char* out, size_t size) {
    if (!asked) {
        std::snprintf(out, size, "%s", why ? why : "?");
    } else if (g_dive.started) {
        std::snprintf(out, size, "it started at once: the game said yes to reason %d",
                      g_dive.yesReason);
    } else if (g_dive.askedOk) {
        std::snprintf(out, size, "the game said yes to reason %d; asked again until it starts, X "
                      "if it never does", g_dive.yesReason);
    } else {
        std::snprintf(out, size, "the game said no to reasons %d and %d; asked again %s, X if it "
                      "never starts", mushin::kDiveReason, mushin::kDiveReasonDodge,
                      g_dive.window ? "on every image through the counter window"
                                    : "for 200 ms");
    }
}

// dodge_counter.txt (DodgeCounter.h): after a perfect dodge, a swing at an enemy out of the
// blade's reach asks the dash strike (the dive) at once. Bout 227: the swing had to MEET him
// (gamemove::Choose's DodgeDash), and 2 to 4 m away after the dodge it never did.
std::mutex g_dodgeCounterLock;
dodgecounter::Config g_dodgeCounter;
uint32_t g_dodgeAskedSwing = 0;  // the camera update's own
void DodgeCounter(uintptr_t jin) {
    if (!g_swing.active() || !jin) {
        return;
    }
    const bool window = blockhit::CounterWindow();
    if (!window || (!blockhit::CounterIsDodge() && PerfectSlowed())) {
        return;  // the common case: quiet (a parry's slow motion: the player's own blade)
    }
    dodgecounter::Config c;
    {
        std::lock_guard lock(g_dodgeCounterLock);
        c = g_dodgeCounter;
    }
    const uint32_t number = g_swing.number();
    const float speed = g_swing.peak();
    // With the tanto in the hand, a perfect dodge's window is the tanto impale's (bout 237: the
    // katana's dash took the tanto from the hand), when tanto_impale.txt is on and takes dodges.
    const tantoimpale::Config tc = TantoImpaleConfig();
    const bool tantoTakes = g_trackTanto && tc.mode == tantoimpale::Mode::On && tc.dodge;
    if (c.dodgeDash == dodgecounter::ParryCounter::Own && !tantoTakes &&
        blockhit::CounterIsDodge()) {
        return;  // the dash-kill takes a perfect dodge's window (ParryCounter.h)
    }
    const dodgecounter::Why gate =
        dodgecounter::Gate(c, window, blockhit::CounterIsDodge(), g_dodgeAskedSwing == number,
                           g_moving.load(std::memory_order_relaxed) || JinIsDown(), speed,
                           tantoTakes);
    if (gate == dodgecounter::Why::Slow || gate == dodgecounter::Why::Asked) {
        return;  // not yet, or done
    }
    g_dodgeAskedSwing = number;
    const bool thrust = g_swing.thrust();
    if (gate != dodgecounter::Why::Ask) {
        Log("%s: dive not asked (%s): swing %u, a %s at %.0f cm/s", dodgecounter::kName,
            dodgecounter::WhyText(gate), number, thrust ? "thrust" : "cut", speed);
        return;
    }
    // The nearest living enemy on the flat within reach, in a wide cone of the view.
    static debugtools::NearFoe listed[16];
    static dodgecounter::Foe foes[16];
    static uintptr_t who[16];
    const int listedCount = debugtools::AllFoesNear(listed, 16, c.reach + 100.0f, nullptr);
    int n = 0;
    for (int i = 0; i < listedCount; ++i) {
        if (!allfoes::Dashable(listed[i].dz) || !StrikableNow(listed[i].who)) continue;
        foes[n].dx = listed[i].dx;
        foes[n].dy = listed[i].dy;
        who[n++] = listed[i].who;
    }
    float gaze = 0.0f;
    const bool gazeKnown = Gaze(&gaze);
    float apart = 0.0f, off = 0.0f;
    const int pick = dodgecounter::Pick(foes, n, gazeKnown, gaze, c.reach, c.cone, &apart, &off);
    if (pick < 0 || !who[pick]) {
        Log("%s: dive not asked (no enemy within %.1f m and %.0f deg of the view%s; %d near, %d "
            "alive on the flat): swing %u, a %s at %.0f cm/s",
            dodgecounter::kName, c.reach / 100.0f, c.cone,
            gazeKnown ? "" : ", the view not known: any way", listedCount, n, number,
            thrust ? "thrust" : "cut", speed);
        return;
    }
    const uint64_t key = thrust ? c.thrustKey : c.slashKey;
    const char* why = nullptr;
    // In the game's slow motion: asked on every image until it starts (the dodge must let go
    // first: DIVE-RESEARCH-2026-12-08.md), X only after.
    const bool slow = blockhit::SlowMotion();
    const float scale = blockhit::GameTimeScale();
    const bool asked = StartDive(who[pick], nullptr, &why, key, gamemove::Kind::MushinDive,
                                 dodgecounter::kName, slow);
    if (asked) {
        blockhit::CounterUsed();
    }
    char answer[160];
    DiveAnswer(asked, why, answer, sizeof(answer));
    Log("%s: dive %s (%s): swing %u, a %s at %.0f cm/s, at %llX %.1f m and %.0f deg off the "
        "view; key %016llX; the katana's move %016llX, Jin's action %lld, time scale %.2f",
        dodgecounter::kName, asked ? "asked" : "not asked", answer, number,
        thrust ? "thrust" : "cut", speed, static_cast<unsigned long long>(who[pick]),
        apart / 100.0f, off, static_cast<unsigned long long>(g_dive.key ? g_dive.key : key),
        static_cast<unsigned long long>(g_dive.katanaMove),
        static_cast<long long>(g_dive.actionFirst), scale);
}

// tanto_impale.txt (TantoImpale.h): after a TANTO perfect parry, a real swing at an enemy within
// reach asks the perfect dodge's dash strike (the dive) as Kind::TantoImpale. The tanto's hit path
// still makes no game moves (Tanto.h AllowsGameMove): this is the one move it has, asked here.
std::mutex g_tantoImpaleLock;
tantoimpale::Config g_tantoImpale;
tantoimpale::Window g_tantoWindow;  // the camera update's own
uint32_t g_tantoAskedSwing = 0;     // the camera update's own
defense::ModWindow g_tantoMod;      // the camera update's own: the mod's perfect parry's window
// The dash-kills' fresh swing (PerfectSlow.h FreshSwing; dodge_counter.txt counter_rest,
// counter_speed, counter_wait). The camera update's own.
perfectslow::FreshSwing g_fresh;

dodgecounter::Config DodgeCounterConfig() {
    std::lock_guard lock(g_dodgeCounterLock);
    return g_dodgeCounter;
}

// The main blade's share of the katana's speeds (DefenseEvents.h: a tanto's tip is slower).
float SwingShare() {
    return defense::RulesFor(g_trackTanto ? defense::Weapon::Tanto : defense::Weapon::Katana).swingScale;
}

// Each image of the main blade, before the dashes are judged.
void FreshFeed(uint64_t now) {
    static uint32_t seen = 0;
    const blockhit::PerfectNow p = blockhit::Perfect();
    if (p.number != seen || p.since < perfectslow::kFollowThroughMs) {
        seen = p.number;
        g_perfectSwing = g_swing.number();
    }
    // The tanto's own counter: the rest as it is (a share of it, 135 cm/s, is a hand held still).
    const dodgecounter::Config c = DodgeCounterConfig();
    const bool own = g_trackTanto && c.tantoCounter == dodgecounter::ParryCounter::Own;
    g_fresh.Feed(now, g_swing.speed(swing::kPoints - 1), c.counterRest * (own ? 1.0f : SwingShare()));
}
// The tip's speed the counter's fresh swing needs, for the blade in the main hand.
float CounterSpeed(const dodgecounter::Config& c) {
    return g_trackTanto && c.tantoCounter == dodgecounter::ParryCounter::Own ? c.tantoSpeed
                                                                             : c.counterSpeed * SwingShare();
}
bool FreshNow(uint64_t now, const dodgecounter::Config& c) {
    return g_fresh.Ready(now, g_swing.speed(swing::kPoints - 1), CounterSpeed(c), c.counterWait);
}
uint32_t g_tantoModSwing = 0;       // the camera update's own: the swing it judged last

tantoimpale::Config TantoImpaleConfig() {
    std::lock_guard lock(g_tantoImpaleLock);
    return g_tantoImpale;
}

// Each image (the camera update), with the file on (on or probe): the parry window's own life,
// and for the headset probe (Phase 0) what the game does in ANY counter window, the katana's or
// the tanto's, the dodge's or the parry's: the katana's current move ([katana+0x5E8]) as it
// opens and each time it changes, and every move Jin starts in it or within 1.5 s after.
void TantoImpaleWatch(uintptr_t jin, uint64_t now) {
    const tantoimpale::Config c = TantoImpaleConfig();
    if (c.mode == tantoimpale::Mode::Off || !jin) {
        return;
    }
    const bool game = blockhit::CounterWindow();
    const bool dodge = blockhit::CounterIsDodge();
    const bool slow = blockhit::SlowMotion();
    const bool tanto = g_trackTanto;
    // Only with the tanto in the hand does a dodge's window become the tanto's (DodgeCounter
    // yields it then); with the katana it stays the dodge counter's.
    switch (g_tantoWindow.Update(now, game, dodge, c.dodge && tanto)) {
        case tantoimpale::Window::Event::Opened:
            Log("%s: a perfect %s's counter window opened (window %u), the main blade the %s",
                tantoimpale::kName, g_tantoWindow.dodge() ? "dodge" : "parry",
                g_tantoWindow.count(), tanto ? "TANTO" : "katana");
            break;
        case tantoimpale::Window::Event::Closed:
            Log("%s: the counter window closed after %llu ms (%u swing(s) judged, %s)%s",
                tantoimpale::kName,
                static_cast<unsigned long long>(now - g_tantoWindow.openedAt()),
                g_tantoWindow.swings(), g_tantoWindow.used() ? "the impale asked" : "nothing asked",
                c.grace > 0.0f ? "; a swing may still ask in the grace" : "");
            break;
        default: break;
    }
    // The defense bus (DefenseEvents.h): the mod's own perfect parry with the tanto arms the
    // mod's counter window, in case the game does not honour it (bout 237, 16:39:50 and 16:39:56:
    // the mod called both perfect, the game slowed nothing, and nothing followed); the game's
    // own perfect parry or dodge supersedes it.
    {
        static defense::Cursor cursor = defense::Global().Subscribe(defense::kPerfects);
        const defense::Rules rules = tantoimpale::RulesOf(c);
        defense::Event e;
        while (defense::Global().Next(cursor, &e)) {
            if (e.source == defense::Source::Mod &&
                (e.weapon != defense::Weapon::Tanto || e.hand != 0)) {
                continue;  // another weapon's own parry: not the tanto's to answer
            }
            switch (g_tantoMod.Feed(e, rules, g_swing.number())) {
                case defense::ModWindow::Change::Armed:
                    if (DodgeCounterConfig().parryCounter != dodgecounter::ParryCounter::Own) {
                        g_tantoMod.Disarm();  // parry_counter: his slow motion, the tanto's own hits
                        break;
                    }
                    Log("%s: the mod's perfect parry (event #%u, against %llX, %.1f cm apart) "
                        "armed the tanto's own counter: if the game slows nothing, a swing of "
                        "%.0f cm/s from %u to %u ms after it strikes within %.1f m",
                        tantoimpale::kName, e.id, static_cast<unsigned long long>(e.attacker),
                        e.apart, c.speed, rules.modWaitMs, rules.modWaitMs + rules.modWindowMs,
                        rules.fallbackReach / 100.0f);
                    break;
                case defense::ModWindow::Change::Superseded:
                    Log("%s: the game's own %s (event #%u): its window, not the mod's",
                        tantoimpale::kName, defense::KindName(e.kind), e.id);
                    break;
                default: break;
            }
        }
        if (g_tantoMod.Expired(now, rules)) {
            g_tantoMod.Disarm();
            Log("%s: the mod's own counter window passed with no strike", tantoimpale::kName);
        }
    }
    // The probe of any counter window (Phase 0): the game's own window, slow or still counted.
    static bool wasOpen = false;
    static uint64_t lastKey = 0, openAt = 0, closedAt = 0, moves = 0;
    const bool open = game || slow;
    const uintptr_t katana = FindKatana(jin);
    const uint64_t key = katana ? KatanaMoveKey(katana) : 0;
    if (open && !wasOpen) {
        openAt = now;
        lastKey = key;
        moves = g_jinMoves.load(std::memory_order_relaxed);
        Log("%s: probe: counter window OPEN, a perfect %s's (slow %d, counted %d); the katana's "
            "move %016llX; the main blade the %s; time scale %.2f",
            tantoimpale::kName, dodge ? "dodge" : "parry", slow ? 1 : 0, game ? 1 : 0,
            static_cast<unsigned long long>(key), tanto ? "tanto" : "katana",
            blockhit::GameTimeScale());
    } else if (open && key != lastKey) {
        Log("%s: probe: +%llu ms the katana's move is now %016llX (was %016llX)",
            tantoimpale::kName, static_cast<unsigned long long>(now - openAt),
            static_cast<unsigned long long>(key), static_cast<unsigned long long>(lastKey));
        lastKey = key;
    } else if (!open && wasOpen) {
        closedAt = now;
        Log("%s: probe: counter window over after %llu ms; the katana's move %016llX",
            tantoimpale::kName, static_cast<unsigned long long>(now - openAt),
            static_cast<unsigned long long>(key));
    }
    wasOpen = open;
    const uint64_t movesNow = g_jinMoves.load(std::memory_order_relaxed);
    if (movesNow != moves) {
        moves = movesNow;
        if (open || (closedAt && now - closedAt <= 1500)) {
            const uint64_t started = g_jinMoveKey.load(std::memory_order_relaxed);
            const uintptr_t at = g_jinMoveTarget.load(std::memory_order_relaxed);
            Log("%s: probe: +%llu ms Jin STARTED move %016llX at %llX%s (the katana's move "
                "%016llX, time scale %.2f)",
                tantoimpale::kName, static_cast<unsigned long long>(now - openAt),
                static_cast<unsigned long long>(started), static_cast<unsigned long long>(at),
                started == mushin::kDiveMove ? " (the dash strike's own)" : "",
                static_cast<unsigned long long>(key), blockhit::GameTimeScale());
        }
    }
}

// The nearest living enemy on the flat within `reach` cm and `cone` degrees of the view (as the
// dodge counter's Pick), or 0. `apart`, `off`: of the one picked; `listed`, `alive`: for the log.
uintptr_t NearestFoe(float reach, float cone, float* apart, float* off, int* listed, int* alive,
                     bool* gazeKnown) {
    static debugtools::NearFoe nearby[16];
    static dodgecounter::Foe foes[16];
    static uintptr_t who[16];
    *listed = debugtools::AllFoesNear(nearby, 16, reach + 100.0f, nullptr);
    int n = 0;
    for (int i = 0; i < *listed; ++i) {
        if (!allfoes::Dashable(nearby[i].dz) || !StrikableNow(nearby[i].who)) continue;
        foes[n].dx = nearby[i].dx;
        foes[n].dy = nearby[i].dy;
        who[n++] = nearby[i].who;
    }
    *alive = n;
    float gaze = 0.0f;
    *gazeKnown = Gaze(&gaze);
    const int pick = dodgecounter::Pick(foes, n, *gazeKnown, gaze, reach, cone, apart, off);
    return pick >= 0 ? who[pick] : 0;
}

// cm on the flat from Jin to `target`, below 0 if not read.
float FlatApart(uintptr_t jin, uintptr_t target) {
    float me[3] = {}, him[3] = {};
    if (!jin || !target || !Read(jin + 0x180, me, sizeof(me)) ||
        !Read(target + 0x180, him, sizeof(him))) {
        return -1.0f;
    }
    const float d = std::sqrt((him[0] - me[0]) * (him[0] - me[0]) + (him[1] - me[1]) * (him[1] - me[1]));
    return std::isfinite(d) ? d : -1.0f;
}

// The mod's own counter strike (DefenseEvents.h Fallback::Own): the Iai Flash's own cut (IaiCut:
// rays from Jin to him, his own collision part if none reaches), `damage` times the weapon's hit,
// through his guard. Always lands when he can be read. The camera update only (it casts rays).
bool TantoOwnStrike(uintptr_t jin, uintptr_t ignore, uintptr_t target, float damage,
                    const char* why, const char* who = tantoimpale::kName) {
    Hit hit;
    float plain = 0.0f;
    const char* how = nullptr;
    if (const char* fail = ignore ? IaiCut(jin, ignore, target, &hit, &plain, &how)
                                  : "Jin's body is not known") {
        Log("%s: the own counter strike at %llX (%s) FAILED: %s", who,
            static_cast<unsigned long long>(target), why, fail);
        return false;
    }
    bool killed = false;
    float before = 0.0f;
    const float tip = TipSpeed();
    const bool made = IaiMakeCut(hit, plain, damage, tip > 0.0f ? tip : 800.0f, &killed, &before);
    if (made) {
        xr::TickPulse(0.5f);
    }
    Log("%s: the own counter strike (%s) at %llX %s: %.1f (%.1fx the weapon's %.1f) into %.1f "
        "health, through his guard, by %s%s",
        who, why, static_cast<unsigned long long>(target),
        made ? "MADE" : "FAILED", hit.amount, damage, plain, before, how ? how : "?",
        killed ? "; he dies" : "");
    return made;
}

// Each image of a main-hand swing outside the game's window: the mod's own counter window after
// the mod's perfect parry that the game did not honour (g_tantoMod, DefenseEvents.h ModWindow).
void TantoModStrike(uintptr_t jin, uintptr_t ignore, const tantoimpale::Config& c,
                    uint64_t now) {
    const defense::Rules rules = tantoimpale::RulesOf(c);
    const uint32_t number = g_swing.number();
    const bool gameWindow = blockhit::CounterWindow() || blockhit::SlowMotion();
    if (!g_tantoMod.Live(now, rules, gameWindow, number) || !g_trackTanto ||
        g_tantoModSwing == number) {
        return;  // the common case: quiet
    }
    const float speed = g_swing.peak();
    if (!(speed >= c.speed) || !FreshNow(now, DodgeCounterConfig())) {
        return;  // not yet
    }
    g_tantoModSwing = number;
    const bool thrust = g_swing.thrust();
    if (g_moving.load(std::memory_order_relaxed) || JinIsDown() || (c.thrustOnly && !thrust)) {
        Log("%s: the mod's own counter not struck (%s): swing %u, a %s at %.0f cm/s",
            tantoimpale::kName,
            c.thrustOnly && !thrust ? "a cut, and tanto_impale.txt says thrust_only"
                                    : "a game move has Jin's body, or he is dead",
            number, thrust ? "thrust" : "cut", speed);
        return;
    }
    float apart = 0.0f, off = 0.0f;
    int listed = 0, alive = 0;
    bool gazeKnown = false;
    const uintptr_t who =
        NearestFoe(rules.fallbackReach, c.cone, &apart, &off, &listed, &alive, &gazeKnown);
    if (!who) {
        Log("%s: the mod's own counter not struck (no enemy within %.1f m and %.0f deg of the "
            "view; %d near, %d alive on the flat): swing %u, a %s at %.0f cm/s",
            tantoimpale::kName, rules.fallbackReach / 100.0f, c.cone, listed, alive, number,
            thrust ? "thrust" : "cut", speed);
        return;
    }
    g_tantoMod.Use();
    if (c.mode == tantoimpale::Mode::Probe) {
        Log("%s: PROBE, the mod's own counter not struck (log only): swing %u, a %s at %.0f cm/s "
            "%llu ms after the mod's perfect parry, at %llX %.1f m and %.0f deg off the view",
            tantoimpale::kName, number, thrust ? "thrust" : "cut", speed,
            static_cast<unsigned long long>(now - g_tantoMod.at()),
            static_cast<unsigned long long>(who), apart / 100.0f, off);
        return;
    }
    char why[128];
    std::snprintf(why, sizeof(why), "the mod's perfect parry %llu ms ago, the game slowed nothing; "
                  "swing %u, a %s at %.0f cm/s",
                  static_cast<unsigned long long>(now - g_tantoMod.at()), number,
                  thrust ? "thrust" : "cut", speed);
    TantoOwnStrike(jin, ignore, who, c.damage, why);
}

// Each image of a main-hand swing (after DodgeCounter): the gate, the target, the ask.
void TantoImpale(uintptr_t jin, uintptr_t ignore) {
    if (!g_swing.active() || !jin) {
        return;
    }
    const tantoimpale::Config c = TantoImpaleConfig();
    const uint64_t now = GetTickCount64();
    const bool live = g_tantoWindow.Live(now, c.grace);
    if (c.mode == tantoimpale::Mode::Off) {
        return;
    }
    if (!live) {
        TantoModStrike(jin, ignore, c, now);  // the mod's own window, if any
        return;  // the common case: quiet
    }
    // The dash in at him is asked by a fresh swing only, and after a parry only with its word
    // (dodge_counter.txt parry_counter, dodge_dash; PerfectSlow.h).
    const dodgecounter::Config dc = DodgeCounterConfig();
    if (dc.tantoCounter == dodgecounter::ParryCounter::Own && g_trackTanto) {
        return;  // the dash-kill answers its windows (ParryOwnStrike)
    }
    if ((!g_tantoWindow.dodge() && dc.parryCounter != dodgecounter::ParryCounter::Own) ||
        !FreshNow(now, dc)) {
        return;
    }
    const uint32_t number = g_swing.number();
    const float speed = g_swing.peak();
    const bool thrust = g_swing.thrust();
    const tantoimpale::Why gate = tantoimpale::Gate(
        c, live, g_trackTanto, g_tantoAskedSwing == number, g_moving.load(std::memory_order_relaxed),
        JinIsDown(), speed, thrust);
    if (tantoimpale::Quiet(gate)) {
        return;  // not yet, or done
    }
    g_tantoAskedSwing = number;
    g_tantoWindow.NoteSwing();
    if (gate != tantoimpale::Why::Ask) {
        Log("%s: not asked (%s): swing %u, a %s at %.0f cm/s", tantoimpale::kName,
            tantoimpale::WhyText(gate), number, thrust ? "thrust" : "cut", speed);
        return;
    }
    // The nearest living enemy on the flat within reach and the cone of the view.
    static debugtools::NearFoe listed[16];
    static dodgecounter::Foe foes[16];
    static uintptr_t who[16];
    const int listedCount = debugtools::AllFoesNear(listed, 16, c.reach + 100.0f, nullptr);
    int n = 0;
    for (int i = 0; i < listedCount; ++i) {
        if (!allfoes::Dashable(listed[i].dz) || !StrikableNow(listed[i].who)) continue;
        foes[n].dx = listed[i].dx;
        foes[n].dy = listed[i].dy;
        who[n++] = listed[i].who;
    }
    float gaze = 0.0f;
    const bool gazeKnown = Gaze(&gaze);
    float apart = 0.0f, off = 0.0f;
    const int pick = dodgecounter::Pick(foes, n, gazeKnown, gaze, c.reach, c.cone, &apart, &off);
    const uintptr_t katana = FindKatana(jin);
    const uint64_t katanaMove = katana ? KatanaMoveKey(katana) : 0;
    if (pick < 0 || !who[pick]) {
        Log("%s: not asked (no enemy within %.1f m and %.0f deg of the view%s; %d near, %d alive "
            "on the flat): swing %u, a %s at %.0f cm/s",
            tantoimpale::kName, c.reach / 100.0f, c.cone,
            gazeKnown ? "" : ", the view not known: any way", listedCount, n, number,
            thrust ? "thrust" : "cut", speed);
        return;
    }
    if (c.mode == tantoimpale::Mode::Probe) {
        Log("%s: PROBE, not asked (log only): swing %u, a %s at %.0f cm/s, would ask the dive "
            "%016llX at %llX %.1f m and %.0f deg off the view; the katana's move %016llX, time "
            "scale %.2f",
            tantoimpale::kName, number, thrust ? "thrust" : "cut", speed,
            static_cast<unsigned long long>(c.key ? c.key : mushin::DiveKey()),
            static_cast<unsigned long long>(who[pick]), apart / 100.0f, off,
            static_cast<unsigned long long>(katanaMove), blockhit::GameTimeScale());
        return;
    }
    const char* why = nullptr;
    // A parry's: not asked through the window as the dodge counter's is: the parry's ask started
    // the dive at once (2026-12-08), and its fallback is X while the slow motion lasts. A
    // dodge's (bout 237): asked through the window as the dodge counter's (Jin must leave his
    // dodge first), the tanto kept in the hand; refused, AfterRefusal (TantoImpale.h).
    g_tantoAskDodge = g_tantoWindow.dodge();
    const bool asked = StartDive(who[pick], nullptr, &why, c.key, gamemove::Kind::TantoImpale,
                                 tantoimpale::kName,
                                 g_tantoAskDodge ? blockhit::SlowMotion() : false);
    if (asked) {
        g_tantoWindow.Use();
        blockhit::CounterUsed();
        xr::TickPulse(0.5f);
    }
    char answer[160];
    DiveAnswer(asked, why, answer, sizeof(answer));
    Log("%s: dive %s (%s): swing %u, a %s at %.0f cm/s, at %llX %.1f m and %.0f deg off the "
        "view; key %016llX; the katana's move %016llX, time scale %.2f",
        tantoimpale::kName, asked ? "ASKED" : "not asked", answer,
        number, thrust ? "thrust" : "cut", speed, static_cast<unsigned long long>(who[pick]),
        apart / 100.0f, off, static_cast<unsigned long long>(g_dive.key ? g_dive.key : c.key),
        static_cast<unsigned long long>(katanaMove), blockhit::GameTimeScale());
}

// The dash-kill (dodge_counter.txt `parry_counter`, `dodge_dash`, ParryCounter.h, 2026-12-11):
// after a perfect parry (the mod's or the game's) or the game's perfect dodge, the first swing of
// `counter_speed` cm/s dashes Jin to the attacker (else the nearest in reach) and kills him.
parrycounter::Window g_counterWin;  // the camera update's own
uint32_t g_counterSwing = 0;        // the camera update's own: the swing it judged last

// Each image (the camera update): the mod's perfect parries from the defense bus.
void ParryOwnWatch(uint64_t now) {
    static defense::Cursor cursor = defense::Global().Subscribe(defense::kPerfects);
    defense::Event e;
    while (defense::Global().Next(cursor, &e)) {
        g_fresh.Arm(e.time ? e.time : now);  // any perfect: the blade must rest, then swing anew
        if (!parrycounter::Reads(e)) continue;
        g_counterWin.Arm(e.time, e.attacker, g_swing.number());
        const dodgecounter::Config c = DodgeCounterConfig();
        if (c.parryCounter == dodgecounter::ParryCounter::Own) {
            Log("%s: the mod's perfect parry (event #%u, against %llX, %.1f cm apart): the blade "
                "under %.0f cm/s, then a fresh swing of %.0f cm/s from %u to %u ms after it (or in "
                "its slow motion) is the dash-kill within %.1f m",
                parrycounter::kName, e.id, static_cast<unsigned long long>(e.attacker), e.apart,
                c.counterRest, c.counterSpeed, c.counterWait, parrycounter::kWindowMs,
                c.parryCounterReach / 100.0f);
        }
    }
    if (g_counterWin.Expired(now)) {
        g_counterWin.Disarm();
        if (DodgeCounterConfig().parryCounter == dodgecounter::ParryCounter::Own) {
            Log("%s: the mod's perfect parry's window passed with no counter", parrycounter::kName);
        }
    }
}

// The dash-kill's start (as the Iai Flash's dash, IaiDashStart): Jin pulled to him in real time,
// the mod's hit as he arrives (OwnDashStep, DashDamage::Counter), then CounterEffects.
void CounterDashStart(uintptr_t jin, uintptr_t target, const CounterCut& cut, float times,
                      const char* why) {
    const float apart = ApartOnGround(jin, target);
    roommove::NoteFoe(target);
    roommove::SetDash(target);  // to his centre, fast; let go as the hit is made
    g_ownDash = OwnDash{};
    g_ownDash.target = target;
    g_ownDash.at = GetTickCount64();
    g_ownDash.live = true;
    g_ownDash.slackMs = owndash::SlackMs(apart);
    g_ownDash.by = parrycounter::kName;
    g_ownDash.counter = true;
    g_ownDash.counterTimes = times;
    g_ownDash.cut = cut;
    g_ownDashBusy.store(true, std::memory_order_relaxed);
    Log("%s: DASH-KILL on %llX, %.1f m away (%s): Mushin's own dash and the mod's hit as Jin "
        "arrives, real time; the cut %.0f cm up, %.0f cm to the side%s",
        parrycounter::kName, static_cast<unsigned long long>(target), apart / 100.0f, why,
        cut.cut.height, cut.cut.side, cut.known ? "" : " (the swing not read: the dash's own)");
}

// Each image of a main-hand swing: the dash-kill, in a counter window. `world`: the blade's
// points this image (g_worldWas the last image's), `dt` seconds between them.
void ParryOwnStrike(uintptr_t jin, uint64_t now, const float world[swing::kPoints][3], float dt) {
    if (!g_swing.active() || !jin) {
        return;
    }
    const uint32_t number = g_swing.number();
    if (g_counterSwing == number) {
        return;  // judged already
    }
    const bool tanto = g_trackTanto;
    const dodgecounter::Config c = parrycounter::ForBlade(DodgeCounterConfig(), tanto);
    const bool gameWindow = blockhit::CounterWindow();
    const parrycounter::Source source =
        g_counterWin.Live(now, c, gameWindow, blockhit::CounterIsDodge(), number);
    if (source == parrycounter::Source::None || (tanto && !gameWindow)) {
        return;  // the common case: quiet
    }
    if (!FreshNow(now, c)) {
        return;  // not a new swing, not fast enough, or too soon (PerfectSlow.h FreshSwing)
    }
    const float speed = g_swing.peak();
    const bool thrust = g_swing.thrust();
    const parrycounter::Why gate =
        parrycounter::Gate(speed, CounterSpeed(c),
                           tanto && c.tantoCounter != dodgecounter::ParryCounter::Own,
                           g_moving.load(std::memory_order_relaxed) || JinIsDown(),
                           g_ownDash.live);
    if (gate == parrycounter::Why::Slow) {
        return;  // not yet
    }
    g_counterSwing = number;
    if (gate != parrycounter::Why::Strike) {
        Log("%s: no dash-kill after %s (%s): swing %u, a %s at %.0f cm/s", parrycounter::kName,
            parrycounter::SourceName(source), parrycounter::WhyText(gate), number,
            thrust ? "thrust" : "cut", speed);
        return;
    }
    // The window's own attacker is a katana's parry's; the tanto's (and a forearm's, with the tanto
    // out) is the slow motion's.
    const uintptr_t attacker = source == parrycounter::Source::GameDodge ? 0
                               : tanto ? blockhit::Perfect().attacker
                                       : g_counterWin.AttackerFor(now);
    const float reach = c.parryCounterReach;
    const float attackerApart =
        attacker && StrikableNow(attacker) ? FlatApart(jin, attacker) : -1.0f;
    float apart = 0.0f, off = 0.0f;
    int listed = 0, alive = 0;
    bool gazeKnown = false;
    uintptr_t nearest = 0;
    if (!(attackerApart >= 0.0f && attackerApart <= reach)) {
        nearest = NearestFoe(reach, parrycounter::kCone, &apart, &off, &listed, &alive, &gazeKnown);
    }
    const parrycounter::Target pick = parrycounter::Choose(attackerApart, reach, nearest != 0);
    if (pick == parrycounter::Target::None) {
        Log("%s: no dash-kill after %s (the attacker %llX %s; no enemy within %.1f m and %.0f deg "
            "of the view; %d near, %d alive): swing %u, a %s at %.0f cm/s",
            parrycounter::kName, parrycounter::SourceName(source),
            static_cast<unsigned long long>(attacker),
            attacker == 0 ? "not known" : attackerApart >= 0.0f ? "out of reach" : "not strikable",
            reach / 100.0f, parrycounter::kCone, listed, alive, number,
            thrust ? "thrust" : "cut", speed);
        return;
    }
    const uintptr_t who = pick == parrycounter::Target::Attacker ? attacker : nearest;
    // The player's swing, as it began the counter: its point 70% along the blade on Jin's body,
    // the blade, and the tip's motion since the last image.
    CounterCut cut;
    cut.speed = speed;
    cut.thrust = thrust;
    cut.tanto = tanto;
    cut.foreign = g_trackForeign > 0.0f;
    float jf[3] = {}, hf[3] = {};
    if (Read(jin + 0x180, jf, sizeof(jf)) && Read(who + 0x180, hf, sizeof(hf))) {
        const int last = swing::kPoints - 1;
        float point[3];
        for (int k = 0; k < 3; ++k) {
            cut.blade[k] = world[last][k] - world[0][k];
            point[k] = world[0][k] + 0.7f * cut.blade[k];
            cut.move[k] = g_worldKnown && dt > 0.0f ? (world[last][k] - g_worldWas[last][k]) / dt
                                                    : NAN;
        }
        const float toward[2] = {hf[0] - jf[0], hf[1] - jf[1]};
        cut.cut = parrycounter::CutOf(point, jf, toward);
        cut.known = std::isfinite(cut.move[0]);
        const char* stays = nullptr;
        if (parrycounter::BladeLands(std::hypot(toward[0], toward[1]), tanto)) {
            stays = "the blade itself reaches him";
        } else if (cut.known && !perfectslow::NotAway(cut.move, toward)) {
            // The wind-up (bout 373: 15 counters of 16 were thrown away here, the whole swing judged by
            // its first fast image): waited out, at most kWindUpMs a perfect, then taken as it is.
            static uint32_t windUpOf = 0;
            static uint64_t windUpAt = 0;
            const uint32_t perfect = blockhit::Perfect().number;
            if (windUpOf != perfect || now - windUpAt > 1500) {
                windUpOf = perfect;
                windUpAt = now;
            }
            if (now - windUpAt < perfectslow::kWindUpMs) {
                g_counterSwing = 0;  // looked at again in the next image
                return;
            }
        }
        if (stays) {
            Log("%s: no dash-kill after %s (%s): swing %u, a %s at %.0f cm/s, %llX", parrycounter::kName,
                parrycounter::SourceName(source), stays, number, thrust ? "thrust" : "cut", speed,
                static_cast<unsigned long long>(who));
            return;
        }
    }
    g_counterWin.Use();
    if (gameWindow) {
        blockhit::CounterUsed();  // the game's window is spent: its X never doubles this
    }
    xr::TickPulse(0.5f);
    char why[160];
    std::snprintf(why, sizeof(why), "after %s, swing %u, a %s at %.0f cm/s, at %s",
                  parrycounter::SourceName(source), number, thrust ? "thrust" : "cut", speed,
                  pick == parrycounter::Target::Attacker ? "the attacker" : "the nearest");
    CounterDashStart(jin, who, cut, c.parryCounterDamage, why);
}

// One of the enemies Jin fought lately (aim_target.txt's list, NoteFoe).
bool FoughtLately(uintptr_t person) {
    for (const auto& f : g_foes) {
        if (f.load(std::memory_order_relaxed) == person) {
            return true;
        }
    }
    return false;
}

// The tanto's assassination (Tanto.h), the camera update only (it casts rays). Crouched, with
// the tanto in the hand: short rays out of its tip find the people right there; his neck is
// kNeckAbove over his feet (a GUESS: his skeleton is not read). He is aware of Jin if any of
// the mod's lists has him in a fight: the directors' waves, Jin's ring of incoming attacks,
// his target and partner (debugtools::InFight), or the enemies Jin fought (FoughtLately).
void TantoLook(uintptr_t jin, uintptr_t ignore, ULONGLONG now) {
    static tanto::AssassinGate gate;
    TantoFeed feed;
    uint64_t tick = 0;
    {
        std::lock_guard guard(g_tantoLock);
        feed = g_tanto;
        tick = g_tantoTick;
    }
    const bool held = feed.held && tick != 0 && PoseFresh(tick, now);
    // From cover (sneak.txt cover_assassinate, Sneak.h AssassinArmedBy): the player's own crouch
    // as before, or the game's crouch, or its hidden stance (tall grass).
    const bool gameCrouched = sneak::CrouchRead() == 1;
    // In Sumigakure's ink the onryō is hidden wherever it stands (SumigakureGame.h).
    const bool hidden = sneak::HiddenRead() || sumigakure::Cloaked();
    const bool down = sneak::AssassinArmedBy(feed.crouched, gameCrouched, hidden,
                                             sneak::CoverAssassinate());
    const bool armed = held && down && feed.config.on && feed.config.assassinate &&
                       !g_moving.load(std::memory_order_relaxed) && !JinIsDead() && !JinIsDowned();
    {
        static bool saidArmed = false;
        if (held && armed != saidArmed) {
            saidArmed = armed;
            Log("tanto: the assassination %s (the player's own crouch %s, the game's crouch %s, its "
                "hidden stance %s; cover_assassinate %d)",
                armed ? "ARMED" : "no longer armed", feed.crouched ? "yes" : "no",
                gameCrouched ? "yes" : "no", hidden ? "yes" : "no",
                sneak::CoverAssassinate() ? 1 : 0);
        } else if (!held) {
            saidArmed = false;
        }
    }
    const float behindReach = sneak::BehindReach();
    float jinAt[3] = {NAN, NAN, NAN};
    if (jin) Read(jin + 0x180, jinAt, sizeof(jinAt));
    tanto::Foe foes[4];
    uintptr_t who[4] = {};
    uint32_t flags[4] = {};
    int count = 0;
    if (armed && jin && ignore && groundray::CanCast()) {
        float dir[3] = {feed.tip[0] - feed.handle[0], feed.tip[1] - feed.handle[1],
                        feed.tip[2] - feed.handle[2]};
        const float length = std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        if (length > 1.0f) {
            for (float& v : dir) {
                v /= length;
            }
            // Two directions across the blade.
            float side[3] = {-dir[1], dir[0], 0.0f};
            float size = std::sqrt(side[0] * side[0] + side[1] * side[1]);
            if (size < 0.1f) {
                side[0] = 1.0f;
                side[1] = 0.0f;
                size = 1.0f;
            }
            side[0] /= size;
            side[1] /= size;
            const float up[3] = {dir[1] * side[2] - dir[2] * side[1],
                                 dir[2] * side[0] - dir[0] * side[2],
                                 dir[0] * side[1] - dir[1] * side[0]};
            const float reach = feed.config.neck + 10.0f;
            const float* ways[5] = {dir, side, side, up, up};
            const float sign[5] = {1.0f, 1.0f, -1.0f, 1.0f, -1.0f};
            for (int r = 0; r < 6 && count < 4; ++r) {
                float from[3], to[3];
                for (int k = 0; k < 3; ++k) {
                    from[k] = r == 5 ? feed.handle[k] : feed.tip[k];
                    to[k] = r == 5 ? feed.tip[k] + dir[k] * reach
                                   : feed.tip[k] + ways[r][k] * sign[r] * reach;
                }
                groundray::BladeHit ray;
                uintptr_t parts = 0, vtable = 0;
                if (!groundray::CastBlade(from, to, ignore, &ray)) {
                    continue;
                }
                const uintptr_t person = CharacterIn(jin, ray, &parts);
                if (!person || !ReadValue(person, &vtable) || vtable != g_base + kPersonVtable ||
                    parts != person + kPartsOf || IsAlly(person)) {
                    continue;
                }
                bool seen = false;
                for (int i = 0; i < count; ++i) {
                    seen = seen || who[i] == person;
                }
                float feet[3] = {};
                if (seen || !Read(person + 0x180, feet, sizeof(feet))) {
                    continue;
                }
                const float neck[3] = {feet[0] - feed.tip[0], feet[1] - feed.tip[1],
                                       feet[2] + tanto::kNeckAbove - feed.tip[2]};
                tanto::Foe& f = foes[count];
                f.id = person;
                f.neck = std::sqrt(neck[0] * neck[0] + neck[1] * neck[1] + neck[2] * neck[2]);
                // From behind, a little more reach (sneak.txt behind_reach, Sneak.h BehindExtra).
                {
                    float forward[3] = {};
                    const float back = std::isfinite(jinAt[0]) && Read(person + 0x150, forward, sizeof(forward))
                                           ? backstab::BackAngle(forward, feet, jinAt)
                                           : NAN;
                    f.extra = sneak::BehindExtra(back, behindReach);
                }
                f.alive = Health(person) > 0.0f && LifeOf(person) == 0;
                // In a Kage-Kubi's smoke he is blinded: the tanto may take him, aware or not.
                f.aware = (FoughtLately(person) || debugtools::InFight(person)) &&
                          !kagekubi::InSmoke(feet);
                uintptr_t ai = 0;
                if (!(ReadValue(person + 0xB8, &ai) && ai >= 0x10000 && Read(ai + 0x218, &flags[count], sizeof(uint32_t)))) {
                    flags[count] = 0;
                }
                who[count++] = person;
            }
        }
    }
    const char* why = "";
    const uint64_t fire = gate.Update(now, armed, foes, count, feed.config.neck, &why);
    // What it sees, when that changes (for the headset test), at most 4 a second.
    static uintptr_t saidWho = 0;
    static const char* saidWhy = "";
    static ULONGLONG saidAt = 0;
    if (count > 0 && (who[0] != saidWho || std::strcmp(why, saidWhy) != 0) && now - saidAt >= 250) {
        saidWho = who[0];
        saidWhy = why;
        saidAt = now;
        Log("tanto: %llX's neck %.0f cm from the tip (%s, %s, AI flags %08X; %s)%s%s",
            static_cast<unsigned long long>(who[0]), foes[0].neck,
            foes[0].alive ? "alive" : "dead", foes[0].aware ? "AWARE of Jin" : "unaware",
            flags[0], foes[0].extra > 0.0f ? "from behind: more reach" : "not from behind",
            fire ? "" : ": no assassination, ", fire ? "" : why);
    } else if (count == 0) {
        saidWho = 0;
    }
    if (!fire) {
        return;
    }
    const uintptr_t target = static_cast<uintptr_t>(fire);
    float neck = 0.0f;
    for (int i = 0; i < count; ++i) {
        neck = who[i] == target ? foes[i].neck : neck;
    }
    Log("tanto: ASSASSINATE %llX, his neck %.0f cm from the tip (within %.0f), crouched: %s "
        "for the game's assassination, and Jin's body is the game's",
        static_cast<unsigned long long>(target), neck, feed.config.neck,
        tanto::ButtonName(feed.config.button));
    StartMove(gamemove::Kind::Assassination, target, nullptr);
    arbiter::NoteHit();
    xr::HitLanded(1.0f, true);
    KiKill(target, "an assassination");
}

}  // namespace

bool AskGuard(GuardAsk* out) { return AskGuardByKey(out); }

void Install(uintptr_t base) {
    g_base = base;
    for (const Code* code :
         {&kSetup, &kTarget, &kWeapon, &kPlace, &kAmount, &kBlockAmount, &kSetBlock, &kTags, &kFlag,
          &kSubmit, &kRelease, &kFreeTags, &kSideOfTarget, &kSideOfWeapon, &kAllowed, &kPart, &kNewId, &kWindow}) {
        if (std::memcmp(reinterpret_cast<const void*>(base + code->offset), code->bytes,
                        sizeof(code->bytes)) != 0) {
            Log("real hit: NOT ready, +0x%llX is not as expected",
                static_cast<unsigned long long>(code->offset));
            return;
        }
    }
    g_addTagReady.store(std::memcmp(reinterpret_cast<const void*>(base + kAddTag.offset),
                                    kAddTag.bytes, sizeof(kAddTag.bytes)) == 0);
    g_dodgeReady.store(
        std::memcmp(reinterpret_cast<const void*>(base + kTestDodge.offset), kTestDodge.bytes,
                    sizeof(kTestDodge.bytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(base + kReact.offset), kReact.bytes,
                    sizeof(kReact.bytes)) == 0);
    Log("guard: the game's incoming-attack test: %s", g_dodgeReady.load() ? "ready" : "NOT ready");
    g_pairReady.store(std::memcmp(reinterpret_cast<const void*>(base + kPair.offset), kPair.bytes,
                                  sizeof(kPair.bytes)) == 0);
    if (std::memcmp(reinterpret_cast<const void*>(base + kSolo.offset), kSolo.bytes,
                    sizeof(kSolo.bytes)) == 0 &&
        std::memcmp(reinterpret_cast<const void*>(base + kSoloFire.offset), kSoloFire.bytes,
                    sizeof(kSoloFire.bytes)) == 0) {
        g_soloHook = safetyhook::create_mid(reinterpret_cast<void*>(base + kSoloFire.offset),
                                            &OnSoloFire);
    }
    g_soloReady.store(static_cast<bool>(g_soloHook));
    Log("guard: solo reactions: %s", g_soloReady.load() ? "ready (react_solo.txt fires them)"
                                                        : "NOT ready");
    Log("guard: pair reactions: %s", g_pairReady.load() ? "ready (pair_react.txt turns them on)"
                                                        : "NOT ready");
    if (std::memcmp(reinterpret_cast<const void*>(base + kSpecUpdate.offset), kSpecUpdate.bytes,
                    sizeof(kSpecUpdate.bytes)) == 0) {
        g_specUpdateHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSpecUpdate.offset),
                                                     reinterpret_cast<void*>(&OnSpecUpdate));
    }
    Log("guard: the enemy move update's missing-person check: %s",
        g_specUpdateHook ? "ON" : "NOT installed (the code is not as expected)");
    g_hook = safetyhook::create_mid(reinterpret_cast<void*>(base + kWindow.offset), TSV_PERF_MID(OnWindow, "RealHit: OnWindow"));
    g_ready.store(static_cast<bool>(g_hook));
    Log("real hit: %s", g_hook ? "ready (real_hits.txt turns it on)" : "NOT ready");
    // Animals are told apart by the game's own flags of their archetype (AnimalKind.h).
    uint32_t flags[animal::kArchetypes] = {};
    const bool same = Read(base + animal::kFlagsTable, flags, sizeof(flags)) &&
                      animal::SameFlags(flags, animal::kArchetypes);
    g_animalsReady.store(g_hook && same);
    Log("animal hit: %s", !g_hook ? "NOT ready"
                          : same  ? "ready (animal_hits.txt turns it on)"
                                  : "NOT ready, the archetype flags at +0x1821E80 are not as "
                                    "expected: no animal is hit, and people as before");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
    g_soloHook = {};
    g_specUpdateHook = {};
}

void SetBlockCooldown(uint32_t ms) {
    ms = ms > blockcooldown::kMostMs ? blockcooldown::kMostMs : ms;
    static std::atomic<bool> said{false};
    const uint32_t was = g_blockCooldownMs.exchange(ms, std::memory_order_relaxed);
    const bool first = !said.exchange(true);
    if (was == ms && !first) {
        return;
    }
    if (ms > 0) {
        Log("block cooldown: %u ms (real_hits.txt block_cooldown): after a guard stops an "
            "attack, the player's weapons hit nobody for that long (the game's own counter still "
            "plays)",
            ms);
    } else {
        Log("block cooldown: none (real_hits.txt block_cooldown 0): a hit may land at once after "
            "a block");
    }
}

void SetOn(bool on) {
    if (g_on.exchange(on) != on) {
        Log("real hit: swings hit enemies: %s", on ? "ON" : "off");
    }
}

void SetAimTarget(bool on) {
    if (g_aimOn.exchange(on) != on) {
        Log("guard: aim_target.txt: VR swings set Jin's attack target: %s", on ? "ON" : "off");
    }
}

void SetBrowse(bool on) {
    if (g_browseOn.exchange(on) != on) {
        Log("guard: react_browse.txt: VR swings play enemies' abilities in turn: %s",
            on ? "ON" : "off");
    }
}

void SetSoloReact(bool on) {
    if (g_soloOn.exchange(on) != on) {
        Log("guard: react_solo.txt: VR swings fire each class's own reaction: %s", on ? "ON" : "off");
    }
}

void SetPairReact(bool on) {
    if (g_pairOn.exchange(on) != on) {
        Log("guard: pair_react.txt: enemies play their class's reaction to VR swings: %s",
            on ? "ON" : "off");
    }
}

void OnPairStart(uintptr_t comp, uintptr_t info) {
    if (g_replaying.load(std::memory_order_relaxed) || !g_ready.load(std::memory_order_relaxed)) {
        return;
    }
    uintptr_t owner = 0, partner = 0, katana = 0, block = 0, vt = 0;
    int archetype = -1;
    if (!ReadValue(comp + 0x28, &owner) || !ReadValue(owner, &vt) || vt != g_base + kPersonVtable ||
        !ReadValue(info, &partner) || !ReadValue(partner, &vt) || vt != g_base + kHeroVtable ||
        !ReadValue(info + 8, &katana) || !ReadValue(katana, &vt) || vt != g_base + kWeaponVtable ||
        !ReadValue(info + 0x18, &block) || !ReadValue(owner + 0x3E84, &archetype)) {
        return;
    }
    static Capture c;
    c.archetype = archetype;
    c.tick = GetTickCount64();
    if (!Read(info, c.info, kInfoSize) || !Read(block, c.block, kBlockSize)) {
        return;
    }
    g_katana.store(katana, std::memory_order_relaxed);
    std::lock_guard lock(g_captureMutex);
    Capture* slot = &g_captures[0];
    for (Capture& k : g_captures) {
        if (k.archetype == archetype) {
            slot = &k;
            break;
        }
        if (k.tick < slot->tick) {
            slot = &k;
        }
    }
    *slot = c;
    static int logged = 0;
    if (logged++ < 40) {
        uint64_t anim = 0;
        std::memcpy(&anim, c.block, 8);
        Log("guard: pair: captured class %d's reaction to Jin (animation %llX)", archetype,
            static_cast<unsigned long long>(anim));
    }
}

void SetGaze(float heading) {
    g_gaze.store(heading, std::memory_order_relaxed);
    g_gazeTick.store(GetTickCount64(), std::memory_order_relaxed);
}

bool Gaze(float* heading) {
    if (GetTickCount64() - g_gazeTick.load(std::memory_order_relaxed) >= 500) {
        return false;
    }
    *heading = g_gaze.load(std::memory_order_relaxed);
    return true;
}

void NoteFoe(uintptr_t foe) {
    if (!foe || IsAlly(foe)) {  // the damage hook sees Jin's hits on allies too (Sides.h)
        return;
    }
    for (auto& f : g_foes) {
        if (f.load(std::memory_order_relaxed) == foe) {
            return;
        }
    }
    g_foes[g_foeNext.fetch_add(1) % kFoes].store(foe, std::memory_order_relaxed);
}

void SetHitKind(int kind) {
    if (g_hitKind.exchange(kind) != kind) {
        Log("guard: hit_kind.txt: the player's hits carry outcome %d (and the linked bit 0x4000)%s", kind,
            kind < 0 ? " (left as set up)" : "");
    }
}

void SetGuardReact(bool on) {
    if (g_guardReact.exchange(on) != on) {
        Log("guard: a strong two-hand swing his guard stops %s",
            on ? "staggers him (ON)" : "is no hit like the rest (guard_react.txt 0)");
    }
}

void SetExtraTag(uint64_t tag) {
    if (g_extraTag.exchange(tag) != tag) {
        if (tag) {
            Log("guard: hit_tag.txt ON: every hit of the player's also carries tag %016llX%s",
                static_cast<unsigned long long>(tag),
                g_addTagReady.load() ? "" : " (but NOT ready: +0x8594A0 is not as expected)");
        } else {
            Log("guard: hit_tag.txt off");
        }
    }
}

void SetProps(bool on) {
    if (g_props.exchange(on) != on) {
        Log("prophit: real swings break breakable props (crates, pots, lanterns): %s",
            on ? "ON" : "off");
    }
}

bool PropsOn() { return g_props.load(std::memory_order_relaxed); }

void SetAnimals(bool on) {
    if (g_animals.exchange(on) != on) {
        Log("animal hit: real swings hit animals: %s%s", on ? "ON" : "off",
            on && !g_animalsReady.load() ? " (but NOT ready)" : "");
    }
}

void SetHeavySwings(bool on) {
    if (g_heavyOn.exchange(on) != on) {
        Log("combat: heavy swings (a big, hard swing is Jin's heavy attack): %s",
            on ? "ON" : "off (no_heavy_swing.txt: every swing is the light attack)");
    }
}

void SetDamageByHit(bool on) {
    if (g_damageByHit.exchange(on) != on) {
        Log("damage: by how hard and where: %s", on ? "ON" : "off");
    }
}

int LastHits(damage::Landed* out, int most) {
    std::lock_guard guard(g_landedLock);
    int n = 0;
    for (unsigned i = 0; i < 16 && n < most; ++i) {
        const damage::Landed& landed = g_landed[(g_landedNext - 1 - i) % 16];
        if (landed.tick) {
            out[n++] = landed;
        }
    }
    return n;
}

uintptr_t JinWeapon() { return g_seen.load(std::memory_order_relaxed); }

void SetTantoImpale(const tantoimpale::Config& c) {
    {
        static bool said = false;
        std::lock_guard lock(g_tantoImpaleLock);
        if (said && c == g_tantoImpale) return;
        said = true;
        g_tantoImpale = c;
    }
    char words[400];
    tantoimpale::Describe(c, words, sizeof(words));
    Log("%s: %s", tantoimpale::kName, words);
}

bool TantoImpaleRunning() {
    return g_moving.load(std::memory_order_relaxed) && g_moveTanto.load(std::memory_order_relaxed);
}

void SetTantoHold(const backstab::Hold& hold) {
    std::lock_guard guard(g_tantoHoldLock);
    g_tantoHold = hold;
    g_tantoHoldTick = GetTickCount64();
}

bool CounterKillOn(uintptr_t victim) {
    return victim != 0 && g_moving.load(std::memory_order_relaxed) &&
           g_counterKill.load(std::memory_order_relaxed) == victim;
}

bool TantoAssassinationRunning() {
    return g_moving.load(std::memory_order_relaxed) && g_moveAssassin.load(std::memory_order_relaxed);
}

bool TakeTantoAssassinationEnd(backstab::Hold* before) {
    if (!g_moveAssassin.load(std::memory_order_relaxed) || g_moving.load(std::memory_order_relaxed)) {
        return false;
    }
    g_moveAssassin.store(false, std::memory_order_relaxed);
    std::lock_guard guard(g_tantoHoldLock);
    *before = g_assassinBefore;
    return true;
}

void SetDodgeCounter(const dodgecounter::Config& c) {
    {
        static bool said = false;
        std::lock_guard lock(g_dodgeCounterLock);
        if (said && c == g_dodgeCounter) return;
        said = true;
        g_dodgeCounter = c;
    }
    dodgewindow::Set(c.window, c.dodgeLeast);
    blockhit::SetPerfectSlow(c.slow);
    dodgewindow::SetParry(c.parryWindow, c.perfectSpeed);
    char words[1024];
    dodgecounter::Describe(c, words, sizeof(words));
    Log("%s: %s", dodgecounter::kName, words);
}

void SetFinishers(bool on) {
    if (g_finishers.exchange(on) != on) {
        Log("finisher: killing swings are the game's attack: %s", on ? "ON" : "off");
    }
}

void SetTwoHand(const katanafinish::Settings& s) {
    static bool told = false;
    {
        std::lock_guard guard(g_twoHandLock);
        if (told && s == g_twoHandSettings) return;
        told = true;
        g_twoHandSettings = s;
    }
    Log("%s: %s: both hands on a katana-class blade and the right trigger held, a strike is one of the game's kills%s "
        "(the head: within %.0f cm of the neck joint, or over it; the beheading %s); finishers.txt `two_hand ...`",
        katanafinish::kName, s.on ? "ON" : "off", s.head ? ", on the head the beheading" : "", s.reach,
        s.full ? "FULL (the long one)" : "quick");
}

void SetMoveFeel(bool free) {
    if (g_movesFree.exchange(free) != free) {
        Log("finisher: the game's moves play %s", free ? "freely (its whole body, eased, ended by "
                                                         "Jin's action)"
                                                       : "as before (finisher_old_feel.txt)");
    }
}

bool MovesFree() { return g_movesFree.load(std::memory_order_relaxed); }

uintptr_t FinishTarget() {
    // Not before X (LB is let go first, kLetGoForXMs): the pull waits for the move. With
    // MovesFree, not after it lands either: the game's paired move places the two then, and
    // pulling them to kContact fought it (bout 65).
    return g_moving.load(std::memory_order_relaxed) &&
                   g_movePulls.load(std::memory_order_relaxed) &&
                   !(g_movesFree.load(std::memory_order_relaxed) &&
                     g_moveLanded.load(std::memory_order_relaxed)) &&
                   GetTickCount64() >= g_moveXAt.load(std::memory_order_relaxed)
               ? g_finishTarget.load(std::memory_order_relaxed)
               : 0;
}

bool Finishing() {
    return g_moving.load(std::memory_order_relaxed) &&
           (!g_moveIsEndSuffering.load(std::memory_order_relaxed) ||
            g_moveActed.load(std::memory_order_relaxed));
}

bool InGameMoveNow(uintptr_t person) { return person && InGameMove(person); }

int RankNow(uintptr_t person) { return person ? ReactRank(person) : 0; }

bool ShieldStands(uintptr_t bearer, bool broken) {
    return bearer && Health(bearer) > 0.0f && !Suffering(bearer) && !blockhit::SlowMotion() &&
           !mushin::Active() && !kanashibari::IsBound(bearer) && !InGameMove(bearer) &&
           (broken || (!Broken(bearer) && !guardstagger::Down(g_guardBook.Find(bearer), GetTickCount64())));
}

bool MushinStrikeHolds() {
    return g_moving.load(std::memory_order_relaxed) &&
           g_moveIsMushin.load(std::memory_order_relaxed);
}

bool MushinStrikeBusy() {
    return MushinStrikeHolds() || g_lateHitAt.load(std::memory_order_relaxed) != 0 ||
           g_diveFallback.load(std::memory_order_relaxed) != 0 ||
           g_ownDashBusy.load(std::memory_order_relaxed);
}

void NoteGameHit(uintptr_t target, uint32_t flags) {
    if (!target || !gamemove::GameOwnHit(flags)) {
        return;  // the mod's own hits carry 0x10000000
    }
    g_gameHitTarget.store(target, std::memory_order_relaxed);
    g_gameHitTick.store(GetTickCount64(), std::memory_order_relaxed);
}

void NoteJinMoveStart(uint64_t key, uintptr_t target) {
    g_jinMoveKey.store(key, std::memory_order_relaxed);
    g_jinMoveTarget.store(target, std::memory_order_relaxed);
    g_jinMoveTick.store(GetTickCount64(), std::memory_order_relaxed);
    g_jinMoves.fetch_add(1, std::memory_order_relaxed);
}

uint64_t LastJinMoveStartMs() { return g_jinMoveTick.load(std::memory_order_relaxed); }

bool KillMoveConfirmed() {
    return Finishing() && g_moveConfirmed.load(std::memory_order_relaxed);
}


bool MoveAskedNow(gamemove::Kind* kind, uintptr_t* target) {
    if (!Finishing() || g_moveConfirmed.load(std::memory_order_relaxed)) return false;
    *kind = static_cast<gamemove::Kind>(g_moveKindNow.load(std::memory_order_relaxed));
    *target = g_finishTarget.load(std::memory_order_relaxed);
    return true;
}

bool MoveNow(gamemove::Kind* kind, uintptr_t* target, uint64_t* lock) {
    if (!KillMoveConfirmed()) {
        return false;
    }
    *kind = static_cast<gamemove::Kind>(g_moveKindNow.load(std::memory_order_relaxed));
    *target = g_finishTarget.load(std::memory_order_relaxed);
    const uint64_t at = g_moveXAt.load(std::memory_order_relaxed);
    *lock = at ? at : 1;
    return true;
}

bool BreakMove(MoveBreak* out) {
    const uint64_t now = GetTickCount64();
    std::lock_guard guard(g_moveLock);
    if (!g_move.running()) {
        return false;
    }
    const uintptr_t target = g_finishTarget.load(std::memory_order_relaxed);
    out->kind = g_move.kind();
    out->target = target;
    out->landed = g_move.phase() == gamemove::Phase::Landed;
    out->sinceX = now >= g_move.startedAt() ? now - g_move.startedAt() : 0;
    out->health = target ? Health(target) : 0.0f;
    out->life = target ? LifeOf(target) : -1;
    out->lateKill = false;
    g_move.Cancel();
    g_moving.store(false, std::memory_order_relaxed);
    g_moveLanded.store(false, std::memory_order_relaxed);
    g_dive.on = false;
    if (out->kind == gamemove::Kind::EndSuffering) {
        input::ReleaseAttack();               // its held X
        fakeattack::ExpectEndSuffering(0);    // a later X is the player's
    }
    // Past its kill point (the game's blow landed) and he still stands: the killing hit now, made
    // by the late hit once the move is over (below in Update), as after a miss.
    if (out->landed && target && out->health > 0.0f && out->life == 0 && g_pendingKnown) {
        g_pendingKills = true;
        g_lateHitWho = "lock break";
        g_lateHitAt.store(now, std::memory_order_relaxed);
        out->lateKill = true;
    }
    return true;
}

bool StrikableNow(uintptr_t target) { return target && Strikable(target) && LifeOf(target) == 0; }

bool SpellHit(uintptr_t jin, uintptr_t ignore, uintptr_t target, float strikes, const char* why, SpellStrike* out) {
    SpellStrike none;
    return SpellHitOn(jin, ignore, target, strikes, why, out ? out : &none);
}

bool IsBoss(uintptr_t person) { return person && BossForCut(person); }

float TipSpeed() {
    const uint64_t at = g_tipTick.load(std::memory_order_relaxed);
    return at != 0 && PoseFresh(at, GetTickCount64()) ? g_tipSpeed.load(std::memory_order_relaxed)
                                                   : -1.0f;
}

bool CurrentMove(gamemove::Kind* kind, uintptr_t* target) {
    if (!Finishing()) {
        return false;
    }
    std::lock_guard guard(g_moveLock);
    *kind = g_move.kind();
    *target = g_finishTarget.load(std::memory_order_relaxed);
    return true;
}

const char* MoveName() {
    std::lock_guard guard(g_moveLock);
    return g_move.profile().name;
}

bool StartGameMove(gamemove::Kind kind, uintptr_t target) {
    const bool started = StartMove(kind, target, nullptr);
    if (started) {
        Log("finisher: the game's %s on %llX", gamemove::ProfileOf(kind).name,
            static_cast<unsigned long long>(target));
    }
    return started;
}

void SetGuards(bool on, const std::string& text) {
    const enemyguard::Settings s = enemyguard::Parse(text);
    const float was = g_guardCutPower.exchange(s.cut);
    const bool aiWas = g_guardAi.exchange(s.ai);
    if (g_guards.exchange(on) != on || was != s.cut || aiWas != s.ai) {
        Log("guard: shields and weapons stop swings: %s; %s; the guard cut asks power x%.2f%s "
            "(enemy_guards.txt `cut`)",
            on ? "ON" : "off",
            s.ai ? "ai: only his raised guard (the game's guard window) stops the blade, where "
                   "the blade meets his weapon or shield; no forced pose"
                 : "his weapon, shield or guard window stops a swing",
            s.cut, s.cut > 0.0f ? "" : " (0: every swing cuts through)");
    }
    enemydefend::SetHoldWhileThreatened(on && s.ai);
}

void SetGuardStagger(bool exists, const std::string& text) {
    const guardstagger::Config c = guardstagger::Parse(text, exists);
    {
        static bool said = false;
        std::lock_guard guard(g_staggerLock);
        if (said && c == g_staggerConfig) {
            return;
        }
        said = true;
        g_staggerConfig = c;
    }
    if (!c.on) {
        Log("guard stagger: off (%s): the old rules for a guard that stops the blade",
            exists ? "the file says so" : "no guard_stagger.txt");
        return;
    }
    const auto ladder = [](const guardstagger::Ladder& l, char* out, size_t size) {
        std::snprintf(out, size, "none");
        size_t used = 0;
        for (const guardstagger::Ask a : l.asks) {
            if (a == guardstagger::Ask::None || used >= size) {
                break;
            }
            const int n = std::snprintf(out + used, size - used, "%s%s", used ? " " : "", guardstagger::Name(a));
            used += n > 0 ? static_cast<size_t>(n) : 0;
        }
    };
    char light[64], strong[64], broke[64];
    ladder(c.light, light, sizeof(light));
    ladder(c.strong, strong, sizeof(strong));
    ladder(c.broke, broke, sizeof(broke));
    using guardstagger::Foe;
    Log("guard stagger: ON; a x1 swing wears normal %.2f, brute %.2f, elite %.2f, boss %.2f of his guard, "
        "heavy x%.2f, landed x%.2f; reactions from x%.2f, heavy from x%.2f, gap %u ms; down %u ms, open %u "
        "ms; recovers %.2f a second after %u ms; shields: cut %.2f, arc %.0f, reads %.2f, hold %u ms; finish "
        "at %.2f; light [%s], strong [%s], break [%s]",
        c.share[static_cast<int>(Foe::Normal)], c.share[static_cast<int>(Foe::Brute)],
        c.share[static_cast<int>(Foe::Elite)], c.share[static_cast<int>(Foe::Boss)], c.heavy, c.landed,
        c.solid, c.heavyAt, c.gapMs, c.downMs, c.openMs, c.recover, c.restMs, c.shieldCut, c.arc, c.reads,
        c.holdMs, c.finish, light, strong, broke);
}

void SetGuardBreak(bool on) {
    if (g_guardBreak.exchange(on) != on) {
        Log("guard: swings that a guard stops wear it down, and break it: %s",
            on ? "ON" : "off");
    }
}

bool JinIsDead() { return g_dead.load(std::memory_order_relaxed); }
bool JinIsDowned() { return g_downed.load(std::memory_order_relaxed); }
bool JinIsDown() { return jindown::Down(JinIsDead(), JinIsDowned()); }

void JinState(bool* healthRead, float* health, bool* lifeRead, int32_t* life) {
    // Not read for half a second (no Jin, a load): nothing known.
    const ULONGLONG tick = g_jinReadTick.load(std::memory_order_relaxed);
    const int read = tick && GetTickCount64() - tick <= 500 ? g_jinRead.load(std::memory_order_relaxed) : 0;
    *healthRead = (read & 1) != 0;
    *lifeRead = (read & 2) != 0;
    *health = g_jinHealth.load(std::memory_order_relaxed);
    *life = g_jinLife.load(std::memory_order_relaxed);
}

void NoteAttackerOfJin(uintptr_t attacker) {
    genjutsu::NoteAttacker(attacker);  // Genjutsu's killer, when a hit would kill Jin
    kanashibari::NoteAttacker(attacker);  // a bound enemy's hit does nothing (Kanashibari.h)
    rescue::NoteAttacker(attacker);  // the lock break's log: who struck (LockBreak.h)
    // The aim and the tell know him from his first attack on Jin. Before the lock: NoteFoe
    // asks IsAlly, which takes it too.
    NoteFoe(attacker);
    const int side = SideOf(attacker);
    std::lock_guard lock(g_sidesLock);
    if (g_hostile.NoteAttacker(attacker, side)) {
        Log("real hit: the enemies are side %d of the game's (%d different attackers of Jin, "
            "none of side %d): side %d is Jin's, and his blade and guard leave them alone",
            g_hostile.hostile(), g_hostile.attackers(g_hostile.hostile()),
            3 - g_hostile.hostile(), 3 - g_hostile.hostile());
    }
}

bool IsAlly(uintptr_t person) {
    if (ghostclones::IsClone(person)) return true;  // Ghost Host's visible clones
    if (jutsu::IsSpiritDog(person)) return true;    // the Spirit Dog (SpiritDog.h)
    const int side = SideOf(person);
    std::lock_guard lock(g_sidesLock);
    return g_hostile.Ally(side);
}

bool IsEnemy(uintptr_t person) {
    const int side = SideOf(person);
    std::lock_guard lock(g_sidesLock);
    return side != 0 && side == g_hostile.hostile();
}

int SideOfPerson(uintptr_t person) { return SideOf(person); }

int HostileSide() {
    std::lock_guard lock(g_sidesLock);
    return g_hostile.hostile();
}

void SetBlade(const float model[swing::kPoints][3], const float world[swing::kPoints][3],
              bool tanto, float foreign, const foreignweapon::Shares* shares) {
    std::lock_guard guard(g_lock);
    g_tick = model && world ? GetTickCount64() : 0;
    if (g_tick != 0) {
        g_bladeHeldAt.store(g_tick, std::memory_order_relaxed);
        std::memcpy(g_model, model, sizeof(g_model));
        std::memcpy(g_world, world, sizeof(g_world));
        g_mainTanto = tanto;
        g_mainForeign = std::isfinite(foreign) && foreign > 0.0f ? foreign : 0.0f;
        g_mainShares = g_mainForeign > 0.0f && shares ? *shares : foreignweapon::Shares{};
        // Its row of the defense rules grades its parries (DefenseEvents.h).
        blockhit::SetHandWeapon(false, tanto                 ? defense::Weapon::Tanto
                                       : g_mainForeign > 0.0f ? defense::Weapon::Foreign
                                                              : defense::Weapon::Katana);
    }
}

void SetSecondBlade(const float model[swing::kPoints][3], const float world[swing::kPoints][3],
                    bool tanto, float foreign, const foreignweapon::Shares* shares) {
    std::lock_guard guard(g_secondLock);
    const ULONGLONG was = g_tick2;
    g_tick2 = model && world ? GetTickCount64() : 0;
    if (g_tick2 != 0) {
        g_bladeHeldAt.store(g_tick2, std::memory_order_relaxed);
        std::memcpy(g_model2, model, sizeof(g_model2));
        std::memcpy(g_world2, world, sizeof(g_world2));
        const float f = std::isfinite(foreign) && foreign > 0.0f ? foreign : 0.0f;
        if (was == 0 || g_tick2 - was > 500 || g_secondTanto != tanto || (g_secondForeign > 0.0f) != (f > 0.0f)) {
            Log("real hit: a second blade in the other hand (%s): its own swings and cuts",
                f > 0.0f ? "an enemy's weapon" : tanto ? "the tanto" : "the katana");
        }
        g_secondTanto = tanto;
        g_secondForeign = f;
        g_secondShares = f > 0.0f && shares ? *shares : foreignweapon::Shares{};
        blockhit::SetHandWeapon(true, tanto      ? defense::Weapon::Tanto
                                      : f > 0.0f ? defense::Weapon::Foreign
                                                 : defense::Weapon::Katana);
    }
}

void SetTanto(const TantoFeed& feed) {
    std::lock_guard guard(g_tantoLock);
    g_tanto = feed;
    g_tantoTick = GetTickCount64();
    g_tantoFedAt.store(g_tantoTick, std::memory_order_relaxed);
    if (feed.held) {
        g_tantoHeldAt.store(g_tantoTick, std::memory_order_relaxed);
    }
}

RightHand RightHandNow() {
    const uint64_t now = GetTickCount64();
    const auto within = [now](const std::atomic<uint64_t>& at, uint64_t ms) {
        const uint64_t t = at.load(std::memory_order_relaxed);
        return t != 0 && now - t <= ms;
    };
    RightHand hand;
    hand.posed = within(g_tantoFedAt, 1000);
    hand.tanto = within(g_tantoHeldAt, 100);
    hand.blade = within(g_bladeHeldAt, 100);
    return hand;
}

void SetScabbard(const ScabbardFeed& feed) {
    std::lock_guard guard(g_scabbardLock);
    g_scabbard = feed;
    g_scabbardTick = GetTickCount64();
}

void SetShield(const ShieldFeed& feed) {
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    std::lock_guard guard(g_shieldLock);
    const int s = feed.side == 0 ? 0 : 1;
    g_shield[s] = feed;
    g_shieldTick[s] = GetTickCount64();
    if (feed.held) {
        g_heldShield[s] = feed;
        g_heldShieldTick[s] = g_shieldTick[s];
        g_heldShieldTime[s] = static_cast<double>(time.QuadPart) / static_cast<double>(frequency.QuadPart);
        g_heldShieldOf[s] = ++g_heldShieldNumber;
    }
}

namespace {
std::atomic<uint32_t> g_chargedPunches{0};
}  // namespace

uint32_t ChargedPunches() { return g_chargedPunches.load(std::memory_order_relaxed); }

void SetParryKick(const parrykick::Settings& settings) {
    std::lock_guard lock(g_parryKickLock);
    g_parryKick = settings;
}

void SetFists(const FistFeed& feed) {
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    std::lock_guard guard(g_fistLock);
    g_fists = feed;
    g_fistTick = GetTickCount64();
    g_fistTime = static_cast<double>(time.QuadPart) / static_cast<double>(frequency.QuadPart);
    ++g_fistNumber;
}

bool TantoInHand() {
    std::lock_guard guard(g_tantoLock);
    return g_tanto.held && g_tantoTick != 0 && PoseFresh(g_tantoTick, GetTickCount64());
}

bool BladeInHand() {
    std::lock_guard guard(g_lock);
    return g_tick != 0 && PoseFresh(g_tick, GetTickCount64());
}

bool KatanaEnds(float first[3], float last[3]) {
    std::lock_guard guard(g_lock);
    if (g_tick == 0 || !PoseFresh(g_tick, GetTickCount64()) || g_mainTanto || g_mainForeign > 0.0f) {
        return false;
    }
    std::memcpy(first, g_world[0], sizeof(g_world[0]));
    std::memcpy(last, g_world[swing::kPoints - 1], sizeof(g_world[0]));
    return true;
}

bool HeldBladeEnds(bool tanto, float first[3], float last[3]) {
    const ULONGLONG now = GetTickCount64();
    {
        std::lock_guard guard(g_lock);
        if (g_tick != 0 && PoseFresh(g_tick, now) && g_mainTanto == tanto && !(g_mainForeign > 0.0f)) {
            std::memcpy(first, g_world[0], sizeof(g_world[0]));
            std::memcpy(last, g_world[swing::kPoints - 1], sizeof(g_world[0]));
            return true;
        }
    }
    std::lock_guard guard(g_secondLock);
    if (g_tick2 != 0 && PoseFresh(g_tick2, now) && g_secondTanto == tanto && !(g_secondForeign > 0.0f)) {
        std::memcpy(first, g_world2[0], sizeof(g_world2[0]));
        std::memcpy(last, g_world2[swing::kPoints - 1], sizeof(g_world2[0]));
        return true;
    }
    return false;
}

namespace {

static_assert(swing::kMostRays <= raybatch::kRays, "RayBatch.h holds an image's rays");

// The images whose rays were posted to the game's threads (RayBatch.h), oldest first.
raybatch::Pending<swing::kPoints> g_deferred;
raybatch::Ask g_deferredAsk;                                 // the camera's thread only
raybatch::Answer<groundray::BladeHit> g_deferredAnswer;      // the camera's thread only
uint32_t g_deferredId = 0;

void PostDeferred(uintptr_t ignore, bool props, const swing::Ray* rays, int count,
                  const float world[swing::kPoints][3]) {
    raybatch::Ask& ask = g_deferredAsk;
    ask.id = ++g_deferredId;
    ask.count = count;
    ask.ignore = ignore;
    ask.props = props;
    raybatch::Posted<swing::kPoints>* posted = g_deferred.Add(ask.id);
    posted->swing = g_swing.number();
    posted->count = count;
    std::memcpy(posted->last, g_last, sizeof(posted->last));
    std::memcpy(posted->world, world, sizeof(posted->world));
    for (int i = 0; i < count; ++i) {
        std::memcpy(ask.from[i], rays[i].from, sizeof(ask.from[i]));
        std::memcpy(ask.to[i], rays[i].to, sizeof(ask.to[i]));
        ask.use[i] = g_swing.speed(rays[i].point) >= swing::kTouch;
        posted->point[i] = rays[i].point;
    }
    groundray::PostBlade(ask);
}

// --- A held scabbard's blunt hits (Scabbard.h, scabbard.txt) -------------------------------

// A ray of a blunt blow (a held scabbard, a fist: `what`) met something: a person (never an
// ally, an animal, Jin's horse) that `swing` may hit, alive, and the hit at the ray with the
// katana's weapon object (FindKatana, sheathed too, or the last seen weapon of Jin's), its
// speed capped, its own attack id. `hit->amount` is the katana's plain hit; `before` his health,
// `speed` the blow's. The target, or 0. `refused` (may be null): why a person the ray met took
// no hit (null when the ray met nobody, or he was already hit in this blow). Just after a block
// (BlockCooldown.h) the blow is held on him: no hit, and none for the rest of it (swing.Hit).
template <class Blow>
uintptr_t BluntTarget(uintptr_t jin, const groundray::BladeHit& ray, const float velocity[3],
                      Blow& swing, const char* what, Hit* out, float* before, float* speed,
                      const char** refused = nullptr, bool* animalOut = nullptr) {
    const char* unused = nullptr;
    const char*& no = refused ? *refused : unused;
    no = nullptr;
    uintptr_t parts = 0;
    animal::Class cls = animal::Class::Other;
    const uintptr_t target = CharacterIn(jin, ray, &parts, &cls);
    if (!target || parts != target + kPartsOf) {
        return 0;
    }
    animal::Seen seen;
    const animal::Target judged = Judge(target, cls, &seen);
    // A fist (`animalOut` given) may hit a hostile animal too (animal_hits.txt; never Jin's own
    // horse): the owner punched a bear in bout 231 (12:26:37-46) and every punch was refused.
    const bool beast = animalOut && judged == animal::Target::Animal;
    if (animalOut) {
        *animalOut = beast;
    }
    if (judged != animal::Target::Person && !beast) {
        no = "not a person (an animal, a horse or a prop)";
        return 0;
    }
    if (!beast && IsAlly(target)) {
        no = "an ally";
        return 0;
    }
    if (!swing.May(target)) {
        return 0;  // already hit in this blow
    }
    *before = Health(target);
    if (!(*before > 0.0f)) {
        no = "no health left (dead or downed)";
        return 0;
    }
    // The attack cooldown after a block (BlockCooldown.h, real_hits.txt block_cooldown).
    if (const HeldNow held = BlockHeld(); held.holds) {
        float fast = 0.0f;
        for (int k = 0; k < 3; ++k) {
            fast += velocity[k] * velocity[k];
        }
        HoldHit(held, what, target, std::sqrt(fast), beast ? " (an animal)" : "");
        swing.Hit(target);  // the rest of this blow leaves him alone
        no = "held, just after a block (block_cooldown)";
        return 0;
    }
    const uintptr_t weapon = FindLender(jin);
    if (!weapon) {
        no = "no weapon object of Jin's to lend the hit (no katana, tanto or last weapon)";
        return 0;
    }
    Hit& hit = *out;
    if (const char* why = ReadWeapon(weapon, &hit)) {
        static uint64_t said = 0;
        if (GetTickCount64() - said >= 2000) {
            said = GetTickCount64();
            Log("blunt: no hit with %s: %s", what, why);
        }
        no = why;
        return 0;
    }
    bool may = false;
    if (!MayHit(weapon, target, &may) || !may) {
        no = "the game's sides do not allow it";
        return 0;
    }
    float normal = 0.0f;
    *speed = 0.0f;
    for (int k = 0; k < 3; ++k) {
        hit.at[k] = ray.at[k];
        hit.speed[k] = velocity[k];
        normal += ray.normal[k] * ray.normal[k];
        *speed += velocity[k] * velocity[k];
    }
    normal = std::sqrt(normal);
    *speed = std::sqrt(*speed);
    if (!(normal > 0.9f && normal < 1.1f) || !std::isfinite(*speed)) {
        return 0;
    }
    for (int k = 0; k < 3; ++k) {
        hit.out[k] = ray.normal[k] / normal;
        hit.speed[k] *= *speed > kFastest ? kFastest / *speed : 1.0f;
    }
    hit.at[3] = 1.0f;
    hit.speed[3] = 3.0f;
    hit.target = target;
    hit.targetPart = ray.part;
    hit.id = Function<NewIdFn>(kNewId)();
    return target;
}

// A ray of the held scabbard met something: a person (never an ally, an animal, Jin's horse)
// takes the katana's hit times its blunt share. Its own attack id, no guard, no finisher, not
// kept for LastHits (no cuts or dismemberment). True if it was a hit.
bool BluntMeet(uintptr_t jin, const groundray::BladeHit& ray, const float velocity[3],
               bool poke, const ScabbardFeed& feed, scabbard::Swing* swing) {
    Hit hit;
    float before = 0.0f, speed = 0.0f;
    const uintptr_t target =
        BluntTarget(jin, ray, velocity, *swing, scabbard::KindName(feed.kind), &hit, &before, &speed);
    if (!target) {
        return false;
    }
    const float plain = hit.amount;
    hit.amount = scabbard::Amount(plain, feed.kind, poke, feed.config);
    if (!(hit.amount > 0.0f)) {
        return false;
    }
    Log("blunt: %s %s %llX (%.2f health) at %.0f cm/s: %.1f (the katana's %.1f, times %.2f)",
        scabbard::KindName(feed.kind), poke ? "POKES" : "hits",
        static_cast<unsigned long long>(target), before, speed, hit.amount, plain,
        scabbard::Share(feed.kind, poke, feed.config));
    if (!MakeHit(hit)) {
        return false;
    }
    swing->Hit(target);
    NoteFoe(target);
    FeelHit(hit.amount, before, hit.target);
    return true;
}

// Follows a held scabbard: three places along it and the line between its ends; while it
// moves fast enough, their rays (cast here, or on the game's threads an image later as the
// swing's are: RayBatch.h).
void BluntUpdate(uintptr_t jin, uintptr_t ignore, bool may, float dt) {
    constexpr int kPlaces = 3;
    constexpr int kRaysMade = kPlaces + 1;
    static scabbard::Swing swing;
    static float last[kPlaces][3] = {};
    static bool lastKnown = false;
    static uint32_t posted = 0, next = 0;
    static float postedVelocity[kRaysMade][3] = {};
    static bool postedPoke = false;
    static ScabbardFeed postedFeed;
    static raybatch::Answer<groundray::BladeHit> answer;
    ScabbardFeed feed;
    bool fresh = false;
    {
        std::lock_guard guard(g_scabbardLock);
        feed = g_scabbard;
        fresh = g_scabbardTick != 0 && PoseFresh(g_scabbardTick, GetTickCount64());
    }
    const bool on = may && fresh && feed.held && jin && ignore && scabbard::Hits(feed.config);
    if (posted && groundray::TakeBlade(posted, &answer)) {
        for (int i = 0; i < answer.count && on; ++i) {
            if (answer.hit[i] && BluntMeet(jin, answer.blade[i], postedVelocity[i], postedPoke,
                                           postedFeed, &swing)) {
                break;
            }
        }
        posted = 0;
    }
    if (!on || !(dt > 0.0f) || dt > 0.5f) {
        lastKnown = false;
        swing.Update(0.0f, feed.config);
        return;
    }
    float now[kPlaces][3];
    for (int i = 0; i < kPlaces; ++i) {
        const float t = static_cast<float>(i) / (kPlaces - 1);
        for (int k = 0; k < 3; ++k) {
            now[i][k] = feed.from[k] + (feed.to[k] - feed.from[k]) * t;
        }
    }
    float velocity[kRaysMade][3] = {};
    float fastest = 0.0f;
    bool jump = false;
    for (int i = 0; i < kPlaces && lastKnown; ++i) {
        float size = 0.0f;
        for (int k = 0; k < 3; ++k) {
            velocity[i][k] = (now[i][k] - last[i][k]) / dt;
            size += velocity[i][k] * velocity[i][k];
        }
        size = std::sqrt(size);
        jump = jump || !(size <= swing::kFastest);
        fastest = std::fmax(fastest, size);
    }
    std::memcpy(velocity[kPlaces], velocity[kPlaces - 1], sizeof(velocity[kPlaces]));
    swing.Update(lastKnown && !jump ? fastest : 0.0f, feed.config);
    {
        // The attack lunge (Lunge.h): each blow of the scabbard, at the blade's speeds.
        static lunge::Episode blows;
        const bool going = blows.Update(lastKnown && !jump ? fastest : 0.0f,
                                        attacklunge::Settings().bladeMin);
        LungeSwing(jin, ignore, lunge::Source::Blunt, blows.number(), going, blows.peak());
    }
    if (lastKnown && !jump && swing.fast()) {
        const bool poke = scabbard::IsPoke(velocity[kPlaces - 1], feed.from, feed.to);
        float from[kRaysMade][3], to[kRaysMade][3];
        for (int i = 0; i < kPlaces; ++i) {
            std::memcpy(from[i], last[i], sizeof(from[i]));
            std::memcpy(to[i], now[i], sizeof(to[i]));
        }
        std::memcpy(from[kPlaces], feed.from, sizeof(from[kPlaces]));
        std::memcpy(to[kPlaces], feed.to, sizeof(to[kPlaces]));
        if (groundray::CanCast()) {
            for (int i = 0; i < kRaysMade; ++i) {
                groundray::BladeHit ray;
                if (groundray::CastBlade(from[i], to[i], ignore, &ray) &&
                    BluntMeet(jin, ray, velocity[i], poke, feed, &swing)) {
                    break;
                }
            }
        } else if (!posted && groundray::CanDefer()) {
            raybatch::Ask ask;
            ask.id = posted = 0x80000000u | (++next & 0x7FFFFFFFu);
            ask.count = kRaysMade;
            ask.ignore = ignore;
            for (int i = 0; i < kRaysMade; ++i) {
                std::memcpy(ask.from[i], from[i], sizeof(ask.from[i]));
                std::memcpy(ask.to[i], to[i], sizeof(ask.to[i]));
                ask.use[i] = true;
            }
            std::memcpy(postedVelocity, velocity, sizeof(postedVelocity));
            postedPoke = poke;
            postedFeed = feed;
            groundray::PostBlade(ask);
        }
    }
    std::memcpy(last, now, sizeof(last));
    lastKnown = true;
}

// --- The bare hands' punches (Unarmed.h, hand_to_hand.txt, hand-to-hand H1) -----------------

// The charged punch (Charge.h, hand-to-hand H4): the charge it spent and the punch that spent
// it (unarmed::PunchSwing::number), so every person that one punch meets (up to four) is
// launched, and no later punch. The camera update only.
uint32_t g_chargeSpent = 0;
unsigned g_chargeSwing = 0;
bool g_chargeSpentAny = false;

// Who `target` is for the charged punch: his archetype (+0x3E84), the game's flags for it (the
// table at +0x1821E80; AnimalKind.h's copy if it cannot be read) and his most health (+0x1970).
void ChargeClass(uintptr_t target, int32_t* archetype, uint32_t* flags, float* most) {
    *archetype = -1;
    *flags = 0;
    *most = NAN;
    if (!ReadValue(target + animal::kArchetype, archetype)) {
        *archetype = -1;
    }
    if (animal::Known(*archetype)) {
        if (!g_base || !ReadValue(g_base + animal::kFlagsTable + static_cast<uintptr_t>(*archetype) * 4,
                                  flags)) {
            *flags = animal::kTable[*archetype].flags;
        }
    }
    float m = 0.0f;
    if (ReadValue(target + 0x1970, &m) && std::isfinite(m)) {
        *most = m;
    }
}

// The head punch (HeadKnock.h, hand_to_hand.txt head_ragdoll): a landed punch to his head at
// head_speed knocks him down, the game's own way (head_knock down: a Throw, an elite a
// Stumble; KnockDownGame.cpp) or, refused or with head_knock stun, the parry kick's way (his
// own Stun or guard break, and a knock-back); a boss takes a heavy stagger. Every head punch is logged. True if it
// gave him his reaction (`reaction` says which); false leaves the punch's own stagger.
bool HeadPunch(uintptr_t jin, uintptr_t target, const Hit& hit, float height, float speed,
               const float velocity[3], bool beast, bool killed, int side,
               const unarmed::Config& config, const char** reaction) {
    if (damage::PartAt(height) != damage::Part::Head) {
        return false;
    }
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    const headknock::Result r = headknock::Decide(config.head, height, speed, rank, beast, killed);
    const char* did = "";
    const char* live = nullptr;  // ragdoll.txt `live` (LiveRagdoll.h)
    bool took = false;
    if (r == headknock::Result::Knock) {
        // head_knock down: the game's own knock-down (a Throw along the punch: the fall and
        // its get-up) or, for an elite, its Stumble (KnockDown.h, KnockDownGame.cpp).
        const headknock::Ask ask = headknock::AskFor(config.head, rank);
        const char* refused = nullptr;
        static char asked[160];
        if (ask != headknock::Ask::Fallback) {
            float feet[3] = {}, mine[3] = {};
            float fromJin[2] = {0.0f, 0.0f};
            if (ReadValue(target + 0x180, &feet) && ReadValue(jin + 0x180, &mine)) {
                fromJin[0] = feet[0] - mine[0];
                fromJin[1] = feet[1] - mine[1];
            }
            float way[2] = {};
            if (!knockdown::WayOf(velocity, fromJin, way)) {
                refused = "no way to throw him";
            } else if (ask == headknock::Ask::Throw) {
                float v[4];
                knockdown::ThrowVelocity(way, knockdown::ThrowSpeed(speed, config.head.speed), v);
                refused = knockdown::RequestThrow(target, v);
                std::snprintf(asked, sizeof(asked), "the game's knock-down asked, %.0f cm/s along (%.2f %.2f)",
                              std::sqrt(v[0] * v[0] + v[1] * v[1]), way[0], way[1]);
            } else {
                float w[4];
                knockdown::StumbleWay(way, w);
                refused = knockdown::RequestStumble(target, w);
                std::snprintf(asked, sizeof(asked), "the game's stumble asked along (%.2f %.2f)", way[0], way[1]);
            }
        }
        if (ask != headknock::Ask::Fallback && !refused) {
            did = asked;
            took = true;
            *reaction = ask == headknock::Ask::Throw ? "KNOCKED DOWN (a head punch, the game's own fall)"
                                                     : "a STUMBLE (a head punch on an elite)";
        } else {
            const int code = parrykick::EffectFor(rank).reaction;
            const bool reacted =
                code != parrykick::kReactionNone && enemyreaction::OnKicked(target, jin, code);
            bool launched = false;
            const float distance = headknock::KnockDistance(config.head, rank);
            if (distance > 0.0f) {
                const float way[2] = {velocity[0], velocity[1]};
                launched = roommove::Launch(target, jin, way, distance, headknock::kKnockSeconds,
                                            "a head punch", false);
            }
            const char* fell = reacted ? (launched ? "his reaction played, knocked back" : "his reaction played")
                               : launched ? "his reaction did NOT start; knocked back"
                                          : "his reaction did NOT start, no knock-back";
            if (refused) {
                std::snprintf(asked, sizeof(asked), "%s refused (%s), so %s", headknock::AskName(ask),
                              refused, fell);
                did = asked;
            } else {
                did = fell;
            }
            took = reacted || launched;
            *reaction = took ? "KNOCKED DOWN (a head punch)" : "the head knock-down FAILED";
        }
        // ragdoll.txt `live`: a moment of the mod's ragdoll over that reaction (LiveRagdoll.h,
        // docs/LIVE-RAGDOLL.md). The reaction above stays: it is the fallback and the get-up.
        const ragdoll::Switch rs = ragdoll::Current();
        const liveragdoll::Start start =
            liveragdoll::Decide(rs.mode != ragdoll::Mode::Off, rs.live, rs.mode == ragdoll::Mode::On, took);
        live = liveragdoll::StartName(start);
        if (start == liveragdoll::Start::Yes || start == liveragdoll::Start::NotWriting) {
            const char* why = ragdoll::StartLive(target, jin, hit.at, velocity);
            if (why) live = why;
        }
    } else if (r == headknock::Result::Stagger) {
        if (g_guardReact.load(std::memory_order_relaxed) &&
            g_addTagReady.load(std::memory_order_relaxed)) {
            Hit blocked = hit;
            blocked.id = Function<NewIdFn>(kNewId)();
            blocked.amount = 0.0f;
            blocked.block = 0.0f;
            blocked.extraTag = kBlockedTag;
            took = MakeHit(blocked);
            did = took ? "a blocked-tag hit" : "the stagger hit FAILED";
        } else {
            did = "no stagger (guard_react.txt 0, or the tag hook is not in)";
        }
        *reaction = took ? "a heavy STAGGER (a head punch on a boss)" : "the head stagger FAILED";
    }
    Log("head punch: %s fist on %llX (%s) at %.0f cm/s, head_speed %.0f: %s%s%s%s%s",
        unarmed::HandName(side), static_cast<unsigned long long>(target),
        eliteboss::RankName(rank), speed, config.head.speed, headknock::Name(r),
        *did ? "; " : "", did, live ? "; " : "", live ? live : "");
    return took;
}

// The head punch launch (HeadLaunch.h, hand_to_hand.txt head_launch; the owner 2026-12-10: "when
// you punch them in the head, they go flying"): a hard head punch launches him as the parry kick
// does (ParryKick.h EffectFor): a normal enemy his Stun and the full launch, an elite his guard
// break (carried by the punch's hit) and half of it; a boss is left to the head knock's stagger.
struct HeadLaunchPlan {
    headlaunch::Result result = headlaunch::Result::Off;
    headlaunch::Effect effect;
    eliteboss::Rank rank = eliteboss::Rank::Normal;
    int32_t archetype = -1;
};

headlaunch::Quiet g_headLaunchQuiet;  // the camera update only (PunchMeet)

HeadLaunchPlan PlanHeadLaunch(uintptr_t target, float height, float speed, float before, bool beast,
                              const unarmed::Config& config) {
    HeadLaunchPlan plan;
    const headlaunch::Settings& s = config.headLaunch;
    headlaunch::Punch p;
    p.fist = true;  // the punch rays only follow a closed fist (FistGate.h, FistUpdate)
    p.speed = speed;
    p.height = height;
    p.beast = beast;
    p.ally = false;  // BluntTarget refuses an ally before a punch gets here
    p.alive = before > 0.0f;
    p.busy = mushin::Active() || challenge::Slowed() || g_moving.load(std::memory_order_relaxed) ||
             blockhit::SlowMotion();
    const uint64_t now = GetTickCount64();
    p.quiet = !g_headLaunchQuiet.Ready(target, now, s.quietMs);
    if (s.on && !beast && damage::PartAt(height) == damage::Part::Head) {
        uint32_t flags = 0;
        float most = NAN;
        ChargeClass(target, &plan.archetype, &flags, &most);
        p.rank = eliteboss::RankOf(flags, plan.archetype);
    }
    plan.rank = p.rank;
    plan.result = headlaunch::Decide(s, p);
    plan.effect = headlaunch::EffectFor(s, p.rank);
    if (headlaunch::Tells(plan.result)) {
        static uint64_t said = 0;
        static headlaunch::Result saidWhy = headlaunch::Result::Off;
        if (plan.result != saidWhy || now - said >= 1000) {
            said = now;
            saidWhy = plan.result;
            Log("hand-to-hand: head punch on %llX at %.0f cm/s (head_launch_speed %.0f): NO launch: %s",
                static_cast<unsigned long long>(target), speed, s.speed, headlaunch::Name(plan.result));
        }
    }
    return plan;
}

// After the punch's hit was made: his reaction and the launch. Returns what to log as the punch's
// stagger.
const char* HeadLaunch(uintptr_t jin, uintptr_t target, const HeadLaunchPlan& plan,
                       const float velocity[3], float speed, bool killed, int side,
                       const unarmed::Config& config) {
    g_headLaunchQuiet.Note(target, GetTickCount64());
    const headlaunch::Effect& e = plan.effect;
    const char* reaction = "no reaction (the punch killed him)";
    if (!killed && e.kick.reaction != parrykick::kReactionNone) {
        reaction = enemyreaction::OnKicked(target, jin, e.kick.reaction) ? parrykick::ReactionName(e.kick.reaction)
                                                                         : "his reaction did NOT start";
    }
    char what[64];
    std::snprintf(what, sizeof(what), "%s %s (a head punch)", eliteboss::RankName(plan.rank),
                  animal::Name(plan.archetype));
    bool launched = false;
    if (e.distance > 0.0f) {
        const float way[2] = {velocity[0], velocity[1]};  // if he stands on Jin
        launched = roommove::Launch(target, jin, way, e.distance, e.seconds, what, killed);
    }
    xr::CuePulse(0.6f, 120);
    Log("hand-to-hand: head punch LAUNCH %llX %s (%.0f cm/s, %s, the %s fist, head_launch_speed "
        "%.0f): %.0f cm over %.2f s, %s%s; %s%s",
        static_cast<unsigned long long>(target), animal::Name(plan.archetype), speed,
        eliteboss::RankName(plan.rank), unarmed::HandName(side), config.headLaunch.speed, e.distance,
        e.seconds, e.distance > 0.0f ? (launched ? "launched" : "NOT launched (his place could not be read)")
                                     : "no launch (head_launch 0)",
        e.kick.guardBreak ? ", his guard BROKEN" : "", reaction, killed ? "; KILLED" : "");
    return launched ? "LAUNCHED (a hard head punch)" : "the head punch launch FAILED";
}

// hit_react.txt (HitReactGame.h, docs/HIT-REACTIONS.md stage 1): a landed punch to his head kicks
// it back with the blow, on top of whatever reaction the punch gave him. Logs whether it is taken.
void HeadKick(uintptr_t jin, uintptr_t target, const float at[3], const float velocity[3], float height,
              bool killed) {
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    // The give (BoneGive.h) has the head too; stage 1's kick is for a rig it cannot take.
    if (!hitreact::body::NotePunch(jin, target, at, velocity, height, killed, animal::Name(archetype),
                                   static_cast<int>(rank))) {
        hitreact::NotePunch(jin, target, at, velocity, height, killed, animal::Name(archetype),
                            static_cast<int>(rank));
    }
}

// hit_react.txt, the give (HitReactBodyGame.h): a landed punch, kick or bash pushes the bone it
// struck along the blow. Logs whether taken.
void BodyKick(uintptr_t jin, uintptr_t target, const float at[3], const float velocity[3], float height,
              bool killed) {
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    hitreact::body::NotePunch(jin, target, at, velocity, height, killed, animal::Name(archetype),
                              static_cast<int>(rank));
}

// A ray of a fist met something: through the held scabbard's blunt path (BluntTarget), a person
// takes the katana's hit by the fist's own scale. The fist is the bare hands' hand weapon
// (unarmed::BareHands, HandWeapon.h): its knuckles' strike, its speed band, its wear, its
// stagger and its buzz are the def's data, the same path a claw or a gauntlet takes. At the charge's MAX
// (`charged`, the right fist only), it is the charged punch instead. True if it was a hit.
// `tier` the hand's closure (PunchAssist.h): below 2 a share of the punch and no critical (no
// stagger, knock-down, launch or charge). `assisted`: the magnet's ray, not the knuckles'.
// `velocity` is the punch's way at its peak speed.
bool PunchMeet(uintptr_t jin, const groundray::BladeHit& ray, const float velocity[3], bool jab,
               int side, const unarmed::Config& config, unarmed::PunchSwing* swing,
               bool charged, uint32_t chargeId, int tier = 2, bool assisted = false,
               bool dash = false) {
    const bool critical = punchassist::Critical(tier);
    const float share = punchassist::Share(config.assist, tier);
    char how[112];
    std::snprintf(how, sizeof(how), "%s%s", punchassist::TierName(tier),
                  dash       ? ", the PUNCH DASH (through his guard)"
                  : assisted ? ", ASSISTED (the magnet)"
                             : "");
    Hit hit;
    float before = 0.0f, speed = 0.0f;
    const char* refused = nullptr;
    bool beast = false;  // a hostile animal (BluntTarget)
    const uintptr_t target =
        BluntTarget(jin, ray, velocity, *swing, "a fist", &hit, &before, &speed, &refused, &beast);
    if (!target) {
        if (refused) {
            static uint64_t said = 0;
            const uint64_t now = GetTickCount64();
            if (now - said >= 1000) {
                said = now;
                Log("punch: the %s fist met a person but NO hit: %s", unarmed::HandName(side),
                    refused);
            }
        }
        return false;
    }
    // The swing that kicked him (the parry kick) is no punch on him too, and spends no charge.
    if (target == g_kickedFoe.load(std::memory_order_relaxed) &&
        GetTickCount64() - g_kickedTick.load(std::memory_order_relaxed) < kKickedNoPunchMs) {
        swing->Hit(target);
        return false;
    }
    float feet[3] = {};
    const float measured = ReadValue(target + 0x180, &feet) ? ray.at[2] - feet[2] : NAN;
    // His head or not by his own neck joint, else head_at (PunchHead.h; the fixed 160 cm missed
    // most head punches). The rest of the pipeline reads the part as a height (PipelineHeight).
    float neck[3] = {NAN, NAN, NAN};
    int neckJoint = -1;
    const bool neckKnown =
        !beast && config.headPart.joint && dismember::NeckPoint(jin, target, neck, &neckJoint);
    const punchhead::Where where = punchhead::Decide(config.headPart, measured, ray.at, neck, neckKnown);
    const float height = punchhead::PipelineHeight(where.part, measured);
    char part[64];
    if (where.rule == punchhead::Rule::Joint) {
        std::snprintf(part, sizeof(part), "%s (joint %d, %.0f cm)",
                      where.part == damage::Part::Head ? "HEAD" : damage::Name(where.part), neckJoint,
                      where.distance);
    } else {
        std::snprintf(part, sizeof(part), "%s (by height, head_at %.0f)",
                      where.part == damage::Part::Head ? "HEAD" : damage::Name(where.part),
                      config.headPart.at);
    }
    const float plain = hit.amount;
    const weapon::HandWeaponDef hands = unarmed::BareHands(config);
    const weapon::StrikeSurface& knuckles = hands.strikes[0];
    hit.amount = weapon::StrikeAmount(knuckles, hands.speed, plain, speed, jab, height) * share;
    if (!(hit.amount > 0.0f)) {
        return false;
    }
    // A full fist's punch in a perfect's slow motion is its counter too; never the punch dash's.
    if (critical && !beast && !dash && PerfectOpen()) {
        PerfectCounter(target, plain, before, &hit, "punch");
    }
    // H3 and H4: the charged right punch, once per charge (each person this one punch meets).
    const bool chargedHit = !beast && critical && side == 1 && charged && unarmed::Charges(config) &&
                            (!g_chargeSpentAny || g_chargeSpent != chargeId ||
                             g_chargeSwing == swing->number());
    if (!chargedHit) {
        // A landed punch chips his health, wears his guard toward the game's own guard break
        // (a stun), staggers him, and buzzes the hand that punched (Unarmed.h, bout 229).
        // An animal has no guard of a person's: no wear, no break, no stagger (damage only).
        const broken::Guard was = beast ? broken::Guard{} : GuardOf(target);
        const float wear = !beast && was.left > broken::kEmpty
                               ? weapon::StrikeWear(hands, was.most, speed) * share
                               : 0.0f;
        // The head punch launch (HeadLaunch.h), decided before the hit so that an elite's
        // guard break rides on it. Only a full fist's (the critical).
        HeadLaunchPlan launchPlan;
        if (critical) {
            launchPlan = PlanHeadLaunch(target, height, speed, before, beast, config);
        }
        const bool launches = critical && launchPlan.result == headlaunch::Result::Launch;
        const bool breaks = launches ? launchPlan.effect.kick.guardBreak
                                     : wear > 0.0f && broken::Breaks(was, wear);
        hit.block = launches && breaks ? charge::kGuardBreak
                    : breaks           ? broken::BreakingBlock(was, wear)
                                       : wear;
        if (launches || dash) {
            // As the parry kick's: the launch lands through his guard; the punch dash, as
            // Mushin's dash-cut, always lands.
            hit.throughGuard = true;
        }
        if (!MakeHit(hit)) {
            Log("punch: %s hit %llX at %.0f cm/s FAILED", unarmed::HandName(side),
                static_cast<unsigned long long>(target), speed);
            return false;
        }
        swing->Hit(target);
        NoteFoe(target);
        xr::PunchPulse(side, weapon::StrikeFeel(hands, speed));
        const bool killed = !(before > hit.amount);
        if (where.part == damage::Part::Head && !beast && critical) {
            HeadKick(jin, target, ray.at, velocity, measured, killed);
        } else if (!beast) {
            BodyKick(jin, target, ray.at, velocity, measured, killed);
        }
        static weapon::StaggerQuiet quiet;
        const char* stagger = "no stagger (nostagger, or slower than stagger)";
        const char* head = nullptr;  // the head punch's knock-down (HeadKnock.h)
        if (!critical) {
            stagger = "no stagger, knock-down or launch (not a full fist: no critical)";
        } else if (launches) {
            stagger = HeadLaunch(jin, target, launchPlan, velocity, speed, killed, side, config);
        } else if (launchPlan.result == headlaunch::Result::Quiet) {
            stagger = "no knock-down (he was launched just now)";
        } else if (HeadPunch(jin, target, hit, height, speed, velocity, beast, killed, side, config, &head)) {
            stagger = head;
        } else if (killed) {
            stagger = "no stagger (the punch killed him)";
        } else if (beast) {
            stagger = "no stagger (an animal: damage only)";
        } else if (breaks) {
            stagger = "no stagger hit (the game's guard break is his reaction)";
        } else if (!weapon::StrikeStaggers(hands.stagger, speed)) {
        } else if (!g_guardReact.load(std::memory_order_relaxed)) {
            stagger = "no stagger (guard_react.txt 0)";
        } else if (!g_addTagReady.load(std::memory_order_relaxed)) {
            stagger = "no stagger (the tag hook is not in)";
        } else if (!quiet.Take(target, GetTickCount64(), hands.stagger.quietMs)) {
            stagger = "no stagger (he staggered from a punch just now)";
        } else {
            Hit blocked = hit;
            blocked.id = Function<NewIdFn>(kNewId)();
            blocked.amount = 0.0f;
            blocked.block = 0.0f;
            blocked.extraTag = kBlockedTag;
            stagger = MakeHit(blocked) ? "STAGGERS him (a blocked-tag hit, no damage)"
                                       : "the stagger hit FAILED";
        }
        Log("punch: %s hit %llX at %.0f cm/s (its peak), amount %.1f (a %s to the %s at %.0f cm, "
            "%.2f health; the katana's %.1f times %.2f, the fist's scale %.2f, %s: x%.2f); guard "
            "%.1f of %.1f, wear %.1f%s; %s%s",
            unarmed::HandName(side), static_cast<unsigned long long>(target), speed, hit.amount,
            jab ? "jab" : "hook", part, measured, before, plain,
            knuckles.damage, weapon::ScaleAt(hands.speed, speed), how, share, was.left, was.most,
            hit.block, breaks ? ": BREAKS it (the game's guard break, a stun)" : "", stagger,
            killed ? "; KILLED" : "");
        return true;
    }
    Log("punch: %s hit %llX at %.0f cm/s (its peak), amount %.1f (a %s to the %s at %.0f cm, "
        "%.2f health; the katana's %.1f times %.2f, the fist's scale %.2f, %s): the CHARGED punch",
        unarmed::HandName(side), static_cast<unsigned long long>(target), speed, hit.amount,
        jab ? "jab" : "hook", part, measured, before, plain,
        knuckles.damage, weapon::ScaleAt(hands.speed, speed), how);
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, &archetype, &flags, &most);
    const charge::Outcome outcome = charge::OutcomeFor(flags, archetype);
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    const float punch = hit.amount;
    hit.amount = charge::Amount(outcome, before, plain, punch);
    hit.throughGuard = true;
    if (outcome == charge::Outcome::Strong) {
        hit.block = charge::kGuardBreak;  // his guard broken too (Broken.h)
    }
    const bool made = MakeHit(hit);
    const bool killed = made && !(before > hit.amount);
    if (made && where.part == damage::Part::Head && !beast) {
        HeadKick(jin, target, ray.at, velocity, measured, killed);
    } else if (made && !beast) {
        BodyKick(jin, target, ray.at, velocity, measured, killed);
    }
    Log("charge punch: right hit %llX (%s %s, archetype %d, flags %08X, most health %.0f) at %.0f "
        "cm/s: %s, %.1f into %.2f health (%s; the punch alone %.1f)%s",
        static_cast<unsigned long long>(target), eliteboss::RankName(rank), animal::Name(archetype),
        archetype, flags, most, speed, killed ? "KILLED" : "not killed", hit.amount, before,
        outcome == charge::Outcome::Kill ? "a normal enemy: one hit kills"
                                         : "an elite or a boss: a strong hit, no one hit kill",
        punch, made ? "" : ": the hit FAILED");
    if (!made) {
        return false;
    }
    swing->Hit(target);
    NoteFoe(target);
    FeelHit(hit.amount, before, hit.target);
    if (!g_chargeSpentAny || g_chargeSpent != chargeId) {
        g_chargeSpentAny = true;
        g_chargeSpent = chargeId;
        g_chargeSwing = swing->number();
        g_chargedPunches.fetch_add(1, std::memory_order_relaxed);
        // The lightning (a placeholder, as Mushin's: the game's own is not reachable yet): a
        // sharp tick and a strong pulse in both hands.
        xr::TickPulse(1.0f);
        xr::CuePulse(1.0f, 220);
        Log("charge: effect: LIGHTNING on the punch (a placeholder: a sharp pulse in both hands)");
    }
    char what[64];
    std::snprintf(what, sizeof(what), "%s %s", eliteboss::RankName(rank), animal::Name(archetype));
    const float way[2] = {velocity[0], velocity[1]};
    const float distance = config.charge.launch * 100.0f;
    if (!roommove::Launch(target, jin, way, distance, config.charge.launchTime, what, killed)) {
        Log("charge punch: %llX %s %s, NOT launched (his place could not be read)",
            static_cast<unsigned long long>(target), what, killed ? "killed" : "hit");
    }
    return true;
}

// The camera update: the walls ahead of the launched (RoomMove.cpp LaunchRays), cast here when
// this thread may, else on the game's threads an image later (RayBatch.h, a blade's ray: people in
// the way stop him too, so it starts outside him).
void LaunchWalls(uintptr_t ignore) {
    constexpr float kSkin = 45.0f;  // cm: a deferred ray starts out of his own body
    static uint32_t posted = 0, next = 0;
    static uintptr_t postedWho[launch::kMost] = {};
    static raybatch::Answer<groundray::BladeHit> answer;
    if (posted && groundray::TakeBlade(posted, &answer)) {
        for (int i = 0; i < answer.count && i < launch::kMost; ++i) {
            if (answer.hit[i]) {
                roommove::LaunchWall(postedWho[i], answer.blade[i].at);
            }
        }
        posted = 0;
    }
    roommove::LaunchRay rays[launch::kMost];
    const int count = roommove::LaunchRays(rays, launch::kMost);
    if (count <= 0 || !ignore) {
        return;
    }
    if (groundray::CanCast()) {
        for (int i = 0; i < count; ++i) {
            float at[3], normal[3];
            int surface = -1;
            if (groundray::CastSolid(rays[i].from, rays[i].to, ignore, groundray::kSolidFlag, at,
                                     normal, &surface)) {
                roommove::LaunchWall(rays[i].person, at);
            }
        }
    } else if (!posted && groundray::CanDefer()) {
        raybatch::Ask ask;
        ask.id = posted = 0x20000000u | (++next & 0x1FFFFFFFu);
        ask.count = count;
        ask.ignore = ignore;
        for (int i = 0; i < count; ++i) {
            float way[3] = {rays[i].to[0] - rays[i].from[0], rays[i].to[1] - rays[i].from[1], 0.0f};
            const float size = std::hypot(way[0], way[1]);
            const float skin = size > kSkin + 1.0f ? kSkin / size : 0.0f;
            for (int k = 0; k < 3; ++k) {
                ask.from[i][k] = rays[i].from[k] + way[k] * skin;
                ask.to[i][k] = rays[i].to[k];
            }
            ask.use[i] = skin > 0.0f;
            postedWho[i] = rays[i].person;
        }
        groundray::PostBlade(ask);
    }
}

// The parry kick (ParryKick.h, parry_kick.txt; captures/H2H-PARRY-KICK-RESEARCH-2026-12-07.md
// P0 and P1). Each new pose feed: a perfect arm parry (blockhit::LastArmPerfect) arms it; the
// fastest forearm's wrist end against Jin's root is the swing; the parried attacker is the only
// target. `probe` logs only (and with `ask`, asks the game's kick by key at him, K2); otherwise
// the mod's kick: the hand weapon's hardest strike x damage through his guard, his own Stun or
// guard-break reaction (or a stagger for a boss), and the charged punch's launch.
void ParryKickUpdate(uintptr_t jin, uintptr_t ignore, bool may) {
    static parrykick::Machine machine;
    static float last[2][3] = {};
    static bool lastKnown[2] = {};
    static float lastRoot[3] = {};
    static double lastTime = 0.0;
    static uint32_t lastNumber = 0;
    static parrykick::Why lastWhy = parrykick::Why::Idle;
    static uint32_t whyParry = 0;
    static float bestSwing = 0.0f;
    // `ask` (K2): what happened 0.5 s after the game's kick was asked.
    static uintptr_t askedAt = 0;
    static uint64_t askedTick = 0, askedMove = 0;
    static bool askedDrawn = false;
    parrykick::Settings s;
    {
        std::lock_guard lock(g_parryKickLock);
        s = g_parryKick;
    }
    FistFeed feed;
    bool fresh = false;
    double time = 0.0;
    uint32_t number = 0;
    {
        std::lock_guard guard(g_fistLock);
        feed = g_fists;
        fresh = g_fistTick != 0 && PoseFresh(g_fistTick, GetTickCount64());
        time = g_fistTime;
        number = g_fistNumber;
    }
    const uint64_t now = GetTickCount64();
    if (askedTick && now - askedTick >= 500) {
        const uintptr_t katana = jin ? FindKatana(jin) : 0;
        const uint64_t move = katana ? KatanaMoveKey(katana) : 0;
        Log("parry kick (probe K2): 0.5 s after the ask at %llX: the katana's move %016llX (was "
            "%016llX: %s), the katana %s (was %s)",
            static_cast<unsigned long long>(askedAt), static_cast<unsigned long long>(move),
            static_cast<unsigned long long>(askedMove), move != askedMove ? "CHANGED" : "the same",
            feed.katanaDrawn ? "IN A HAND" : "stored", askedDrawn ? "in a hand" : "stored");
        askedTick = 0;
    }
    if (s.mode == parrykick::Mode::Off || !jin || !fresh || !unarmed::Guards(feed.config)) {
        machine.Clear();
        lastKnown[0] = lastKnown[1] = false;
        lastNumber = number;
        return;
    }
    blockhit::ArmPerfect p;
    if (blockhit::LastArmPerfect(&p)) {
        parrykick::Parry parry;
        parry.number = p.number;
        parry.owner = p.owner;
        parry.arm = p.arm;
        parry.atMs = p.tick;
        parry.byMod = p.byMod;
        if (machine.Arm(parry, now, s)) {
            whyParry = p.number;
            lastWhy = parrykick::Why::Waiting;
            bestSwing = 0.0f;
            if (s.mode == parrykick::Mode::Kick) {
                xr::PunchPulse(p.arm == 0 ? 0 : 1, 0.5f);  // ready (the probe only logs)
            }
            Log("parry kick: ARMED by a perfect %s arm parry of %llX (%s, the arm's swing %.0f "
                "cm/s): a swing of %.0f cm/s within %u ms kicks him%s",
                unarmed::HandName(p.arm == 0 ? 0 : 1), static_cast<unsigned long long>(p.owner),
                p.byMod ? "the mod met it" : "LB for the game's guard", p.swing, s.swing,
                s.windowMs, s.mode == parrykick::Mode::Probe ? " (PROBE: logs only)" : "");
        }
    }
    if (number == lastNumber) {
        return;  // the same feed
    }
    lastNumber = number;
    const float dt = static_cast<float>(time - lastTime);
    lastTime = time;
    // The swing: the fastest forearm's wrist end against Jin's root.
    parrykick::Swing fastest;
    for (int side = 0; side < 2; ++side) {
        if (!feed.arm[side]) {
            lastKnown[side] = false;
            continue;
        }
        const float* wrist = feed.forearm[side][1];
        if (lastKnown[side] && dt > 0.0f && dt <= 0.5f) {
            float v[3], size = 0.0f;
            for (int k = 0; k < 3; ++k) {
                v[k] = (wrist[k] - last[side][k]) / dt - (feed.root[k] - lastRoot[k]) / dt;
                size += v[k] * v[k];
            }
            size = std::sqrt(size);
            if (std::isfinite(size) && size <= swing::kFastest && size > fastest.speed) {
                fastest.known = true;
                fastest.arm = side;
                fastest.speed = size;
                std::memcpy(fastest.way, v, sizeof(fastest.way));
            }
        }
        std::memcpy(last[side], wrist, sizeof(last[side]));
        lastKnown[side] = true;
    }
    std::memcpy(lastRoot, feed.root, sizeof(lastRoot));
    if (!machine.armed()) {
        return;
    }
    const uintptr_t foe = static_cast<uintptr_t>(machine.parry().owner);
    parrykick::Target target;
    float jinAt[3] = {}, foeAt[3] = {};
    target.strikable = StrikableNow(foe) && Read(jin + 0x180, jinAt, sizeof(jinAt)) &&
                       Read(foe + 0x180, foeAt, sizeof(foeAt));
    target.toHim[0] = foeAt[0] - jinAt[0];
    target.toHim[1] = foeAt[1] - jinAt[1];
    const float forward[2] = {feed.forward[0], feed.forward[1]};
    const blockhit::PerfectNow perfect = blockhit::Perfect();
    // The forearm's own perfect slows the world too (PerfectSlow.h): the kick stays its answer.
    const bool slowAfterBlade = machine.parry().byMod && blockhit::SlowMotion() &&
                                !(perfect.on && perfect.attacker == foe);
    const bool busy = !may || mushin::Active() || challenge::Slowed() ||
                      g_moving.load(std::memory_order_relaxed) || slowAfterBlade;
    if (fastest.known) {
        bestSwing = std::fmax(bestSwing, fastest.speed);
    }
    const parrykick::Why why = machine.Step(now, fastest, target, forward, busy, s);
    const float apart = parrykick::FlatLength(target.toHim);
    if (why != parrykick::Why::Kick) {
        // Each reason once per parry (and the window's end), so the log says why no kick.
        if (why != lastWhy && why != parrykick::Why::Waiting && why != parrykick::Why::Idle) {
            Log("parry kick: %s: %s (the %s arm %.0f cm/s, the fastest yet %.0f; he is %.1f m "
                "away, %.0f deg off Jin's facing; the swing %.0f deg off him)",
                why == parrykick::Why::Expired ? "NO kick" : "not yet",
                parrykick::WhyName(why), fastest.arm == 0 ? "left" : "right", fastest.speed, bestSwing,
                apart / 100.0f, parrykick::FlatAngle(forward, target.toHim),
                parrykick::FlatAngle(fastest.way, target.toHim));
        }
        lastWhy = why;
        return;
    }
    lastWhy = why;
    int32_t archetype = -1;
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(foe, &archetype, &flags, &most);
    const eliteboss::Rank rank = eliteboss::RankOf(flags, archetype);
    const parrykick::Effect effect = parrykick::EffectFor(rank);
    const weapon::HandWeaponDef hands = unarmed::BareHands(feed.config);
    const float launch = s.launch * effect.launchShare;
    char what[64];
    std::snprintf(what, sizeof(what), "%s %s", eliteboss::RankName(rank), animal::Name(archetype));
    const char* armName = unarmed::HandName(fastest.arm == 0 ? 0 : 1);
    if (s.mode == parrykick::Mode::Probe) {
        Log("parry kick (PROBE): WOULD kick %llX (%s, archetype %d, flags %08X) with the %s arm "
            "at %.0f cm/s, %.1f m away, %u ms after the parry: %.2fx the hardest punch through "
            "his guard%s, %s%s, launched %.1f m",
            static_cast<unsigned long long>(foe), what, archetype, flags, armName, fastest.speed,
            apart / 100.0f, static_cast<unsigned>(now - machine.parry().atMs), s.damage,
            effect.guardBreak ? " and his guard broken" : "", parrykick::ReactionName(effect.reaction),
            effect.stagger ? " (a stagger)" : "", launch / 100.0f);
        if (s.ask) {
            const uintptr_t katana = FindKatana(jin);
            askedMove = katana ? KatanaMoveKey(katana) : 0;
            askedDrawn = feed.katanaDrawn;
            const char* no = nullptr;
            bool yes = false;
            int reason = 0;
            uint64_t current = 0;
            const bool asked = AskDive(jin, foe, s.key, &no, &yes, &reason, &current);
            Log("parry kick (probe K2): asked the game's kick %016llX at %llX (the katana %s, its "
                "move %016llX): %s%s%s",
                static_cast<unsigned long long>(s.key), static_cast<unsigned long long>(foe),
                askedDrawn ? "in a hand" : "stored", static_cast<unsigned long long>(current),
                !asked ? "could NOT be asked: " : yes ? "the game said YES" : "the game said no",
                !asked ? (no ? no : "?") : "", asked && yes ? (reason == 123 ? " (reason 123)" : " (reason 117)") : "");
            if (asked) {
                askedAt = foe;
                askedTick = now;
            }
        }
        return;
    }
    // The mod's kick (P1).
    Hit hit;
    float plain = 25.0f;
    const char* no = ignore ? RayHitOn(jin, ignore, foe, &hit, &plain) : "Jin is not known";
    if (no) {
        Log("parry kick: on %llX (%s) FAILED: %s", static_cast<unsigned long long>(foe), what, no);
        return;
    }
    const float before = Health(foe);
    hit.amount = parrykick::KickAmount(hands, plain, s);
    hit.throughGuard = true;
    if (effect.guardBreak) {
        hit.block = charge::kGuardBreak;
    }
    const bool made = hit.amount > 0.0f && MakeHit(hit);
    const bool killed = made && !(before > hit.amount);
    if (made) {
        g_kickedFoe.store(foe, std::memory_order_relaxed);
        g_kickedTick.store(now, std::memory_order_relaxed);
        NoteFoe(foe);
        arbiter::NoteHit();
        xr::PunchPulse(fastest.arm == 0 ? 0 : 1, 1.0f);
        xr::CuePulse(0.6f, 120);
    }
    const char* reaction = "none";
    if (!made) {
        reaction = "none (the hit failed)";
    } else if (killed) {
        reaction = "none (the kick killed him)";
    } else if (effect.reaction != parrykick::kReactionNone) {
        reaction = enemyreaction::OnKicked(foe, jin, effect.reaction) ? parrykick::ReactionName(effect.reaction)
                                                                      : "his reaction did NOT start";
    } else if (effect.stagger && g_guardReact.load(std::memory_order_relaxed) &&
               g_addTagReady.load(std::memory_order_relaxed)) {
        Hit blocked = hit;
        blocked.id = Function<NewIdFn>(kNewId)();
        blocked.amount = 0.0f;
        blocked.block = 0.0f;
        blocked.extraTag = kBlockedTag;
        reaction = MakeHit(blocked) ? "a stagger (a blocked-tag hit)" : "the stagger hit FAILED";
    } else if (effect.stagger) {
        reaction = "no stagger (guard_react.txt 0, or the tag hook is not in)";
    }
    if (made) {
        // hit_react.txt: a kick is no slower than kKickCmS for the give, whatever the arm's swing was.
        constexpr float kKickCmS = 700.0f;
        const float times = std::fmax(1.0f, kKickCmS / std::fmax(1.0f, fastest.speed));
        const float way[3] = {fastest.way[0] * times, fastest.way[1] * times, fastest.way[2] * times};
        BodyKick(jin, foe, hit.at, way, hit.at[2] - foeAt[2], killed);
    }
    bool launched = false;
    if (made && launch > 0.0f) {
        const float way[2] = {target.toHim[0], target.toHim[1]};
        launched = roommove::Launch(foe, jin, way, launch, s.launchTime, what, killed);
    }
    Log("parry kick: KICKED %llX (%s, archetype %d, flags %08X) with the %s arm at %.0f cm/s, %.1f "
        "m away, %u ms after the parry: %.1f into %.2f health (%.2fx the hardest punch, the "
        "katana's %.1f), through his guard%s%s; %s; %s%s",
        static_cast<unsigned long long>(foe), what, archetype, flags, armName, fastest.speed,
        apart / 100.0f, static_cast<unsigned>(now - machine.parry().atMs), hit.amount, before,
        s.damage, plain, effect.guardBreak ? ", his guard BROKEN" : "",
        made ? "" : ": the hit FAILED", reaction,
        launch > 0.0f ? (launched ? "launched" : "NOT launched (his place could not be read)")
                      : "no launch (a boss or a duel, or launch 0)",
        killed ? "; KILLED" : "");
}

// The punch dash (PunchDash.h, hand_to_hand.txt `dash`): a fast punch aimed at an enemy out of
// reach dashes Jin to him (Mushin's own dash: roommove::SetDash, real time, no game move) and
// lands the punch as he arrives (PunchMeet: its peak, its closure, a full fist's stagger,
// knock-down and launch, through his guard). The camera update only (FistUpdate).
struct PunchDashRun {
    bool live = false;
    uintptr_t target = 0;
    uint64_t at = 0;
    int side = 1;
    float peak = 0.0f;
    float aimUp = 110.0f;  // cm over his feet: where the fist was aimed (his head or body)
    bool jab = false;
    int tier = 2;
    bool charged = false;
    uint32_t chargeId = 0;
    unarmed::Config config;
    unarmed::PunchSwing swing;  // its own: one hit, on him
    const char* why = nullptr;  // due, but no hit yet: why
    int link = 0;               // its place in the chain (1: the first)
};
PunchDashRun g_punchDash;
punchdash::Chain g_punchChain;

void EndPunchDash(bool letGo) {
    if (letGo && g_punchDash.live) {
        roommove::SetDash(0);
    }
    g_punchDash.live = false;
}

// Whether another dash, or a game's move, has Jin.
bool OtherDashRuns() {
    return g_ownDash.live || g_mushinDashAt != 0 || g_fury.chain.live() ||
           (g_kage.step() != kagekubi::Step::Off && g_kage.step() != kagekubi::Step::Done);
}

// A punch at its peak (`side`, `number` its own): dash if it may and someone is in the cone.
// `fist` the knuckles now, `way` the fist's motion against Jin (cm/s), `root` Jin's feet.
void PunchDashAsk(uintptr_t jin, int side, uint32_t number, float peak, bool landed, bool jab,
                  const float fist[3], const float way[3], const FistFeed& feed) {
    static uint32_t asked[2] = {};
    static uint64_t said = 0;
    // Raiken (Raiken.h, docs/RAIKEN.md): in its focus (Mushin's, begun by the fists' stance) the
    // punch dash is its flurry: raiken.txt's `dash`, `reach`, `cone` and `chain`, and Mushin's
    // focus is no game move for it.
    const bool raiken = mushin::RaikenOn();
    punchdash::Settings s = feed.config.dash;
    if (raiken) {
        const raiken::Settings r = raiken::Current();
        s.on = r.dash;
        s.reach = r.reach;
        s.cone = r.cone;
        s.chain = r.chain;
    }
    punchdash::Gate g;
    g.on = s.on;
    g.peak = peak;
    g.speed = s.speed;
    g.landed = landed;
    g.tried = asked[side] == number;
    g.armSprint = feed.armSprint;
    g.gameMove = g_moving.load(std::memory_order_relaxed) || roommove::PairMoves() ||
                 (mushin::Active() && !raiken) || challenge::Slowed();
    g.dashing = g_punchDash.live || OtherDashRuns();
    g.onFoot = roommove::OnFoot();
    punchdash::No no = punchdash::Check(g);
    if (no == punchdash::No::Off || no == punchdash::No::Slow || no == punchdash::No::Tried) {
        return;  // every slow hand movement: not said
    }
    asked[side] = number;
    const uint64_t now = GetTickCount64();
    punchdash::Foe foes[kFoes];
    int n = 0;
    punchdash::Pick pick;
    float gaze = 0.0f;
    bool gazeKnown = false;
    if (no == punchdash::No::None) {
        for (auto& f : g_foes) {
            const uintptr_t foe = f.load(std::memory_order_relaxed);
            float there[3];
            bool twice = false;
            for (int i = 0; i < n; ++i) twice = twice || foes[i].who == foe;
            if (twice || !LungeFoe(foe, there) || LifeOf(foe) != 0) {
                continue;
            }
            foes[n].who = foe;
            std::memcpy(foes[n].at, there, sizeof(foes[n].at));
            ++n;
        }
        gazeKnown = Gaze(&gaze);
        const uint64_t avoid = g_punchChain.Avoid(now, s.chain);
        pick = punchdash::Choose(s, feed.root, gazeKnown, gaze, way, foes, n, avoid);
        if (pick.index < 0) {
            no = punchdash::No::NoTarget;
        }
    }
    if (no != punchdash::No::None) {
        if (now - said >= 500) {
            said = now;
            Log("punch dash: the %s fist's punch (peak %.0f cm/s) does NOT dash: %s (%d enemies "
                "known, the gaze %s)",
                unarmed::HandName(side), peak, punchdash::Name(no), n,
                gazeKnown ? "known" : "not known");
        }
        return;
    }
    const uintptr_t target = static_cast<uintptr_t>(foes[pick.index].who);
    const bool chained = g_punchChain.Open(now, s.chain);
    PunchDashRun& d = g_punchDash;
    d = PunchDashRun{};
    d.live = true;
    d.target = target;
    d.at = now;
    d.side = side;
    d.peak = peak;
    d.jab = jab;
    d.tier = feed.tier[side];
    d.charged = feed.charged;
    d.chargeId = feed.chargeId;
    d.config = feed.config;
    d.swing.Update(std::fmax(peak, feed.config.light), feed.config);  // a punch of its own
    d.link = chained ? g_punchChain.links() + 1 : 1;
    // Where the fist was aimed: its height over Jin's feet, on his body's line (PunchAssist.h).
    const float up = fist[2] - feed.root[2];
    d.aimUp = std::isfinite(up) ? std::fmax(punchassist::kHipsUp, std::fmin(170.0f, up)) : 110.0f;
    NoteFoe(target);
    roommove::NoteFoe(target);
    roommove::SetDash(target);  // to his centre, fast; let go as the punch lands
    Log("punch dash: the %s fist (%s, peak %.0f cm/s, %s) DASHES to %llX, %.1f m away, %.0f deg "
        "off the %s (dash_reach %.1f m, dash_cone %.0f): Mushin's own dash, %s%s",
        unarmed::HandName(side), punchassist::TierName(d.tier), peak, jab ? "a jab" : "a hook",
        static_cast<unsigned long long>(target), pick.gap / 100.0f, pick.off,
        pick.byGaze ? "gaze" : "fist's way", s.reach / 100.0f, s.cone,
        raiken ? "RAIKEN's flurry (raiken.txt's reach and cone)" : "real time",
        chained ? "; the CHAIN's next link" : "");
}

// Each camera update while a punch dash runs: the pull, and the punch as Jin arrives.
// `swings` the fists' own punches (a fist that reached him first is the landing).
void PunchDashStep(uintptr_t jin, uintptr_t ignore, bool on, unarmed::PunchSwing swings[2]) {
    PunchDashRun& d = g_punchDash;
    if (!d.live) {
        return;
    }
    const uint64_t now = GetTickCount64();
    const uintptr_t target = d.target;
    const uint64_t since = now - d.at;
    if (g_ownDash.live || (g_kage.step() != kagekubi::Step::Off && g_kage.step() != kagekubi::Step::Done)) {
        Log("punch dash: on %llX: another dash took Jin after %llu ms (Mushin's, the challenge's or "
            "Kage-Kubi's): the punch dash ends",
            static_cast<unsigned long long>(target), static_cast<unsigned long long>(since));
        EndPunchDash(false);
        return;
    }
    if (!on || !jin || !ignore) {
        Log("punch dash: on %llX: ENDED after %llu ms: the fists stopped (Jin down, a game's move, "
            "the arm sprint, or the hits not ready)",
            static_cast<unsigned long long>(target), static_cast<unsigned long long>(since));
        g_punchChain.Missed();
        EndPunchDash(true);
        return;
    }
    if (!Strikable(target) || LifeOf(target) != 0) {
        Log("punch dash: on %llX: he is dead, dying or gone %llu ms in: no punch, the pull lets go",
            static_cast<unsigned long long>(target), static_cast<unsigned long long>(since));
        EndPunchDash(true);
        return;
    }
    // The fist itself got there first (its rays or the magnet): that is the landing.
    const unarmed::PunchSwing& own = swings[d.side];
    if (own.hits() > 0 && !own.May(target) && own.fast()) {
        Log("punch dash: on %llX: the %s fist's own punch landed on him %llu ms in: the pull lets go",
            static_cast<unsigned long long>(target), unarmed::HandName(d.side),
            static_cast<unsigned long long>(since));
        g_punchChain.Landed(target, now);
        EndPunchDash(true);
        return;
    }
    const float apart = ApartOnGround(jin, target);
    const owndash::Step step = owndash::StepAt(apart, since);
    if (step == owndash::Step::Missed) {
        Log("punch dash: on %llX: MISSED after %llu ms (%s), %.1f m apart: the pull lets go",
            static_cast<unsigned long long>(target), static_cast<unsigned long long>(since),
            d.why ? d.why : "never close enough", apart / 100.0f);
        g_punchChain.Missed();
        EndPunchDash(true);
        return;
    }
    if (!owndash::HitDue(step)) {
        return;
    }
    if (g_moving.load(std::memory_order_relaxed)) {
        d.why = "a game's move is playing (no hit into it)";
        return;
    }
    Hit unused;
    float plain = 25.0f;
    groundray::BladeHit met;
    if (const char* why = RayHitOn(jin, ignore, target, &unused, &plain, nullptr, &met, d.aimUp)) {
        d.why = why;  // again on the next update, until the dash's time is over
        return;
    }
    float from[3] = {}, there[3] = {};
    float velocity[3] = {};
    if (Read(jin + 0x180, from, sizeof(from)) && Read(target + 0x180, there, sizeof(there))) {
        from[2] += 130.0f;
        there[2] += d.aimUp;
        punchdash::Toward(from, there, d.peak, velocity);
    }
    const bool landed = PunchMeet(jin, met, velocity, d.jab, d.side, d.config, &d.swing, d.charged,
                                  d.chargeId, d.tier, false, true);
    if (landed && mushin::RaikenOn()) {
        mushin::NoteDashStrike(target, "Raiken's dash punch");  // the focus's lightning
    }
    if (landed) {
        swings[d.side].Hit(target);  // the fist's own rays do not hit him again in this punch
        arbiter::NoteHit();
        g_punchChain.Landed(target, now);
    } else {
        g_punchChain.Missed();
    }
    Log("punch dash: on %llX: the punch %s %llu ms in (%s, %.1f m apart, aimed %.0f cm up)%s",
        static_cast<unsigned long long>(target), landed ? "LANDED" : "was REFUSED (see punch:)",
        static_cast<unsigned long long>(since),
        step == owndash::Step::HitArrived ? "as he arrived" : "at the dash's time", apart / 100.0f,
        d.aimUp, landed ? (d.link > 1 ? "; the chain goes on" : "; the chain is open") : "");
    EndPunchDash(true);
}

// Follows the fists (hand_to_hand.txt): for each closed fist, three places along its knuckles
// and the line between their ends, once per feed; while it moves fast enough against Jin's root
// (unarmed::PunchSwing), their rays, cast here or on the game's threads an image later, as
// BluntUpdate's.
void FistUpdate(uintptr_t jin, uintptr_t ignore, bool may) {
    constexpr int kPlaces = 3;
    constexpr int kEach = kPlaces + 1;
    constexpr int kRaysMade = 2 * kEach + 2;  // each fist's knuckles, and the magnet's (PunchAssist.h)
    static_assert(kRaysMade <= raybatch::kRays, "RayBatch.h holds the fists' rays");
    static unarmed::PunchSwing swings[2];
    static float last[2][kPlaces][3] = {};
    static bool lastKnown[2] = {};
    static float lastRoot[3] = {};
    static bool rootKnown = false;
    static double lastTime = 0.0;
    static uint32_t lastNumber = 0;
    static uint32_t posted = 0, next = 0;
    static float postedVelocity[kRaysMade][3] = {};
    static int postedSide[kRaysMade] = {};
    static bool postedAssist[kRaysMade] = {};
    static bool postedJab[2] = {};
    static int postedTier[2] = {2, 2};
    static bool postedCharged = false;
    static uint32_t postedChargeId = 0;
    static unarmed::Config postedConfig;
    static raybatch::Answer<groundray::BladeHit> answer;
    FistFeed feed;
    bool fresh = false;
    double time = 0.0;
    uint32_t number = 0;
    {
        std::lock_guard guard(g_fistLock);
        feed = g_fists;
        fresh = g_fistTick != 0 && PoseFresh(g_fistTick, GetTickCount64());
        time = g_fistTime;
        number = g_fistNumber;
    }
    // No punches while the arm sprint drives his steps (bout 292: running arm swings punched).
    const bool on = may && fresh && jin && ignore && unarmed::Punches(feed.config) && !feed.armSprint;
    if (posted && groundray::TakeBlade(posted, &answer)) {
        bool done[2] = {};
        for (int i = 0; i < answer.count && on; ++i) {
            const int side = postedSide[i];
            if (!done[side] && answer.hit[i] &&
                (!postedAssist[i] || swings[side].hits() == 0) &&
                PunchMeet(jin, answer.blade[i], postedVelocity[i], postedJab[side], side,
                          postedConfig, &swings[side], postedCharged, postedChargeId,
                          postedTier[side], postedAssist[i])) {
                done[side] = true;
            }
        }
        posted = 0;
    }
    // The punch dash (PunchDash.h): the pull, and the punch as Jin arrives.
    PunchDashStep(jin, ignore, on, swings);
    if (!on) {
        for (int side = 0; side < 2; ++side) {
            lastKnown[side] = false;
            swings[side].Update(0.0f, feed.config);
        }
        rootKnown = false;
        return;
    }
    if (number == lastNumber) {
        return;  // the same feed: each is followed once
    }
    lastNumber = number;
    const float dt = static_cast<float>(time - lastTime);
    lastTime = time;
    const bool timed = rootKnown && dt > 0.0f && dt <= 0.5f;
    float rootMove[3] = {};
    for (int k = 0; k < 3 && timed; ++k) {
        rootMove[k] = (feed.root[k] - lastRoot[k]) / dt;  // Jin's own motion: not the fist's
    }
    // The enemies near (PunchAssist.h): each one's line from his hips to his neck.
    punchassist::Body bodies[kFoes];
    int bodyCount = 0;
    if (feed.fist[0] || feed.fist[1]) {
        for (auto& f : g_foes) {
            const uintptr_t foe = f.load(std::memory_order_relaxed);
            float feet[3];
            bool twice = false;
            for (int i = 0; i < bodyCount; ++i) twice = twice || bodies[i].who == foe;
            if (twice || !LungeFoe(foe, feet) ||
                !(punchassist::FlatGap(feet, feed.root) <= feed.config.assist.reach + 100.0f)) {
                continue;
            }
            float neck[3];
            int joint = -1;
            const bool neckKnown = dismember::NeckPoint(jin, foe, neck, &joint) &&
                                   std::isfinite(neck[0] + neck[1] + neck[2]) &&
                                   neck[2] > feet[2] + punchassist::kHipsUp;
            bodies[bodyCount++] = punchassist::BodyAt(foe, feet, neckKnown ? neck : nullptr);
        }
    }
    const bool foeInFront =
        punchassist::InReachInFront(feed.config.assist, feed.root, feed.forward, bodies, bodyCount);
    float from[kRaysMade][3], to[kRaysMade][3], velocity[kRaysMade][3];
    int sideOf[kRaysMade] = {};
    bool assistOf[kRaysMade] = {};
    int count = 0;
    bool jab[2] = {};
    for (int side = 0; side < 2; ++side) {
        // An open or half-closed hand punches only with an enemy in reach in front: a swinging
        // arm is no punch (the owner, 2026-12-11).
        if (!feed.fist[side] || (!punchassist::Critical(feed.tier[side]) && !foeInFront)) {
            lastKnown[side] = false;
            swings[side].Update(0.0f, feed.config);
            continue;
        }
        const float* a = feed.knuckles[side][0];
        const float* b = feed.knuckles[side][1];
        float now[kPlaces][3];
        for (int i = 0; i < kPlaces; ++i) {
            const float t = static_cast<float>(i) / (kPlaces - 1);
            for (int k = 0; k < 3; ++k) {
                now[i][k] = a[k] + (b[k] - a[k]) * t;
            }
        }
        const bool known = timed && lastKnown[side];
        float v[kEach][3] = {};
        float fastest = 0.0f;
        bool jump = false;
        for (int i = 0; i < kPlaces && known; ++i) {
            float size = 0.0f;
            for (int k = 0; k < 3; ++k) {
                v[i][k] = (now[i][k] - last[side][i][k]) / dt - rootMove[k];
                size += v[i][k] * v[i][k];
            }
            size = std::sqrt(size);
            jump = jump || !(size <= swing::kFastest);
            fastest = std::fmax(fastest, size);
        }
        std::memcpy(v[kPlaces], v[kPlaces - 1], sizeof(v[kPlaces]));
        swings[side].Update(known && !jump ? fastest : 0.0f, feed.config);
        uint32_t punchNumber = 0;
        {
            // The attack lunge (Lunge.h): each punch, its own number on each side.
            static lunge::Episode punches[2];
            const bool going = punches[side].Update(known && !jump ? fastest : 0.0f,
                                                    attacklunge::Settings().fistMin);
            punchNumber = punches[side].number();
            if (!g_punchDash.live) {  // the punch dash pulls Jin itself
                LungeSwing(jin, ignore, side == 1 ? lunge::Source::Fist : lunge::Source::LeftFist,
                           punches[side].number(), going, punches[side].peak());
            }
        }
        const float peak = swings[side].peak();
        if (known && !jump && swings[side].fast()) {
            jab[side] = unarmed::IsJab(v[kPlaces - 1], a, b);
            for (int i = 0; i < kEach; ++i) {
                std::memcpy(from[count], i < kPlaces ? last[side][i] : a, sizeof(from[count]));
                std::memcpy(to[count], i < kPlaces ? now[i] : b, sizeof(to[count]));
                punchassist::PeakVelocity(v[i], peak, velocity[count]);
                sideOf[count] = side;
                ++count;
            }
            // The magnet: no hit yet in this punch, and the fist within his volume.
            if (swings[side].hits() == 0) {
                const punchassist::Pick pick = punchassist::Choose(
                    feed.config.assist, b, v[kPlaces - 1], feed.root, peak, bodies, bodyCount);
                if (pick.index >= 0 && punchassist::RayThrough(b, pick.point, v[kPlaces - 1],
                                                               30.0f, from[count], to[count])) {
                    float way[3];
                    for (int k = 0; k < 3; ++k) way[k] = to[count][k] - from[count][k];
                    // Its speed is the punch's peak, along the ray.
                    const float len = std::sqrt(way[0] * way[0] + way[1] * way[1] + way[2] * way[2]);
                    for (int k = 0; k < 3 && len > 1e-3f; ++k) velocity[count][k] = way[k] / len * peak;
                    sideOf[count] = side;
                    assistOf[count] = true;
                    ++count;
                    static uint64_t said = 0;
                    const uint64_t tick = GetTickCount64();
                    if (tick - said >= 250) {
                        said = tick;
                        Log("punch assist: the %s fist (%s, peak %.0f cm/s) is %.0f cm from %llX's "
                            "body (within %.0f): a ray to him",
                            unarmed::HandName(side), punchassist::TierName(feed.tier[side]), peak,
                            pick.gap, static_cast<unsigned long long>(bodies[pick.index].who),
                            pick.radius);
                    }
                }
            }
            // The punch dash (PunchDash.h): a fast punch at an enemy out of reach dashes to him.
            PunchDashAsk(jin, side, punchNumber, peak, swings[side].hits() > 0, jab[side], b,
                         v[kPlaces - 1], feed);
        }
        std::memcpy(last[side], now, sizeof(last[side]));
        lastKnown[side] = true;
    }
    std::memcpy(lastRoot, feed.root, sizeof(lastRoot));
    rootKnown = true;
    if (count == 0) {
        return;
    }
    if (groundray::CanCast()) {
        bool done[2] = {};
        for (int i = 0; i < count; ++i) {
            const int side = sideOf[i];
            groundray::BladeHit ray;
            if (!done[side] && (!assistOf[i] || swings[side].hits() == 0) &&
                groundray::CastBlade(from[i], to[i], ignore, &ray) &&
                PunchMeet(jin, ray, velocity[i], jab[side], side, feed.config, &swings[side],
                          feed.charged, feed.chargeId, feed.tier[side], assistOf[i])) {
                done[side] = true;
            }
        }
    } else if (!posted && groundray::CanDefer()) {
        raybatch::Ask ask;
        ask.id = posted = 0x40000000u | (++next & 0x3FFFFFFFu);
        ask.count = count;
        ask.ignore = ignore;
        for (int i = 0; i < count; ++i) {
            std::memcpy(ask.from[i], from[i], sizeof(ask.from[i]));
            std::memcpy(ask.to[i], to[i], sizeof(ask.to[i]));
            ask.use[i] = true;
        }
        std::memcpy(postedVelocity, velocity, sizeof(postedVelocity));
        std::memcpy(postedSide, sideOf, sizeof(postedSide));
        std::memcpy(postedAssist, assistOf, sizeof(postedAssist));
        std::memcpy(postedJab, jab, sizeof(postedJab));
        postedTier[0] = feed.tier[0];
        postedTier[1] = feed.tier[1];
        postedCharged = feed.charged;
        postedChargeId = feed.chargeId;
        postedConfig = feed.config;
        groundray::PostBlade(ask);
    }
}

// --- A held shield's counter and bash (ShieldBash.h, enemy_weapons.txt; 2026-12-16) ------------

// The bumps, launches, counters and the rest, said every 10 s while there were any. The camera
// update only.
shieldbash::Tally g_bashTally;

void SayBashTally(uint64_t now) {
    if (!g_bashTally.Due(now)) {
        return;
    }
    Log("shield bash: in the last %llu s: %d bump(s), %d launch(es), %d counter(s); %d held by "
        "block_cooldown, %d person(s) met with its rim or back (not its face)",
        static_cast<unsigned long long>(shieldbash::kEveryMs / 1000), g_bashTally.bumps,
        g_bashTally.launches, g_bashTally.counters, g_bashTally.held, g_bashTally.edge);
    g_bashTally.Clear(now);
}

// His rank (EliteBoss.h) and archetype, as the charged punch reads them.
eliteboss::Rank RankOfPerson(uintptr_t target, int32_t* archetype) {
    uint32_t flags = 0;
    float most = NAN;
    ChargeClass(target, archetype, &flags, &most);
    return eliteboss::RankOf(flags, *archetype);
}

// His recoil or bump: the game's Stumble along `way` (unit, on the ground; KnockDownGame.h); when
// the game refuses it, or for a boss (`boss`), a stagger: a hit with the blocked tag and no damage,
// as a punch's. `like`: a hit on him to copy for it, or null: a ray from Jin's chest makes one
// (RayHitOn). What it did, for the log (written into `text`).
const char* StumbleOrStagger(uintptr_t jin, uintptr_t ignore, uintptr_t target, const float way[2], bool boss,
                             const Hit* like, char* text, size_t size) {
    const char* refused = nullptr;
    if (!boss) {
        float w[4];
        knockdown::StumbleWay(way, w);
        refused = knockdown::RequestStumble(target, w);
        if (!refused) {
            std::snprintf(text, size, "the game's STUMBLE along (%.2f %.2f)", way[0], way[1]);
            return text;
        }
    }
    char first[112] = "";
    if (refused) {
        std::snprintf(first, sizeof(first), "the game's Stumble refused (%s), so ", refused);
    }
    if (!g_guardReact.load(std::memory_order_relaxed) || !g_addTagReady.load(std::memory_order_relaxed)) {
        std::snprintf(text, size, "%sno stagger (guard_react.txt 0, or the tag hook is not in)", first);
        return text;
    }
    Hit blocked;
    float plain = 0.0f;
    const char* no = nullptr;
    if (like) {
        blocked = *like;
    } else if (!jin || !ignore) {
        no = "Jin is not known";
    } else {
        no = RayHitOn(jin, ignore, target, &blocked, &plain);
    }
    if (no) {
        std::snprintf(text, size, "%sno stagger: %s", first, no);
        return text;
    }
    blocked.id = Function<NewIdFn>(kNewId)();
    blocked.amount = 0.0f;
    blocked.block = 0.0f;
    blocked.extraTag = kBlockedTag;
    blocked.throughGuard = false;
    std::snprintf(text, size, "%s%s", first,
                  MakeHit(blocked) ? "a STAGGER (a blocked-tag hit, no damage)" : "the stagger hit FAILED");
    return text;
}

// The perfect counter's kill as the game's finisher (dodge_counter.txt `counter_finisher`), as he
// arrives at a normal enemy: the slow motion over at once, then the katana's finisher (its key, else
// X) or the tanto's assassination, with the mod's killing hit behind it if it never lands. Not for
// an elite or a boss, a swing that takes a head or a limb off (that cut is the kill), an enemy's
// weapon or no katana. False: nothing was started, the dash's own hit follows.


bool CounterFinisher(uintptr_t jin, uintptr_t ignore, uintptr_t target, const CounterCut& cc) {
    const float health = Health(target);
    const char* no = !DodgeCounterConfig().finisher            ? "`counter_finisher own`"
                     : ReactRank(target) >= 2                  ? "a boss"
                     : !(health > 0.0f) || LifeOf(target) != 0 ? "he is down already"
                     : g_moving.load(std::memory_order_relaxed) || Finishing() ? "a game move is playing"
                     : cc.foreign                              ? "an enemy's weapon in the hand"
                     : !g_finishers.load(std::memory_order_relaxed) ? "finishers.txt"
                     : !cc.tanto && !KatanaOwned()             ? "no katana is owned"
                     : mushin::Active()                        ? "Mushin keeps the samurai's body free"
                                                               : nullptr;
    Hit own;
    float plain = 0.0f;
    const char* how = nullptr;
    if (!no) no = ignore ? IaiCut(jin, ignore, target, &own, &plain, &how) : "the samurai's body is not known";
    // An elite or a brute: only when the counter's heavy hit is the kill.
    if (!no && KillRank(target) > 0 &&
        health > parrycounter::Amount(plain, health, KillRank(target), DodgeCounterConfig().parryCounterDamage)) {
        no = "an elite or a brute, and the heavy hit does not kill";
    }
    if (!no) {
        own.amount = health + 1.0f;
        own.throughGuard = true;
        Hit placed = own;
        dismember::Blow b;
        char cut[640];
        if (CounterBlow(jin, target, cc, true, health, &placed, &b) && dismember::Qualifies(b, cut, sizeof(cut))) {
            no = "the swing takes a part off: the player's own kill";
        }
    }
    if (no) {
        Log("%s: no finisher on %llX (%s): the mod's own hit", parrycounter::kName,
            static_cast<unsigned long long>(target), no);
        return false;
    }
    blockhit::CounterUsed();
    blockhit::EndPerfect("its finisher");
    roommove::SetDash(0);  // the game's move pulls him now
    const uint64_t now = GetTickCount64();
    bool started = false;
    uint64_t yesKey = 0;
    const char* why = nullptr;
    g_counterKill.store(target, std::memory_order_relaxed);  // before it starts: nothing breaks it
    // One of the game's kills, never one of the last two (the owner: "perfect kills should vary in animation
    // ... it should be alot of different ones"): the katana's forty, or the hidden tanto's, the stomach
    // stab among them; the plunge only when nothing else is taken.
    katanafinish::Context context;
    context.stroke = cc.thrust ? katanafinish::kThrust : 0;
    context.brute = FoeOf(target).foe == guardstagger::Foe::Brute;
    int asked = 0;
    const katanafinish::Kill* play =
        PlayKill(parrycounter::kName, jin, target, own, context,
                 cc.tanto ? katanafinish::Blade::Tanto : katanafinish::Blade::Katana, health, plain, false, now, &asked);
    started = play != nullptr;
    const char* kill = started ? play->name : "?";
    if (started) {
        yesKey = play->key;
    } else {
        why = "the game took none of its kills";
    }
    if (!started) g_counterKill.store(0, std::memory_order_relaxed);
    Log("%s: the FINISHER on %llX %s%s%s%s (key %016llX; %.1f of his health)", parrycounter::kName,
        static_cast<unsigned long long>(target), started ? "asked: the game's " : "NOT started: ",
        started ? kill : why ? why : "?",
        started ? ", the mod's killing hit behind it" : "", started ? "" : ": the mod's own hit",
        static_cast<unsigned long long>(yesKey), health);
    if (!started) return false;
    arbiter::NoteHit();
    xr::HitLanded(1.0f, true);
    KiKill(target, "a perfect counter's finisher");
    return true;
}

// The first clean hit in a perfect's slow motion (PerfectSlow.h): the counter, once. `hit` raised to
// a kill on a normal enemy, to `parry_counter_damage` times the weapon's `plain` hit on an elite or
// a boss (a sure kill's cap as the dash-kill's), through his guard. False when there is none.
bool PerfectCounter(uintptr_t target, float plain, float health, Hit* hit, const char* what) {
    const blockhit::PerfectNow p = blockhit::Perfect();
    if (!p.counter || !(health > 0.0f)) {
        return false;
    }
    const int rank = KillRank(target);
    const float was = hit->amount;
    const float amount =
        SureCap(target, parrycounter::Amount(plain, health, rank, DodgeCounterConfig().parryCounterDamage),
                "the perfect counter");
    hit->amount = std::fmax(was, amount);
    hit->throughGuard = true;
    blockhit::CounterUsed();
    Log("perfect counter: #%u, the %s %llu ms after the %s on %llX (%s%s): %.1f (the blow's own %.1f) into "
        "%.2f health, through his guard: %s",
        p.number, what, static_cast<unsigned long long>(p.since), p.dodge ? "perfect dodge" : "perfect parry",
        static_cast<unsigned long long>(target), rank <= 0 ? "normal" : rank == 1 ? "elite" : "boss",
        p.attacker == target ? ", the attacker" : "", hit->amount, was, health,
        health > hit->amount ? "not a kill" : "a kill");
    return true;
}

// The attacker of a perfect parry whose slow motion is the mod's reels, once (the game staggers him
// itself for its own). Not for a held shield's parry: that is ShieldCounter's, below. The camera update.
void PerfectStagger(uintptr_t jin, uintptr_t ignore, bool may) {
    static uint32_t seen = 0;
    const blockhit::PerfectNow p = blockhit::Perfect();
    if (!p.on || p.number == seen) {
        return;
    }
    seen = p.number;
    if (!may || !p.byMod || p.dodge || p.shield || !p.attacker) {
        return;
    }
    if (!StrikableNow(p.attacker)) {
        Log("perfect slow: #%u: %llX does not reel: dead, down, gone or an ally", p.number,
            static_cast<unsigned long long>(p.attacker));
        return;
    }
    float feet[3] = {}, mine[3] = {};
    float fromJin[2] = {0.0f, 0.0f};
    if (jin && ReadValue(p.attacker + 0x180, &feet) && ReadValue(jin + 0x180, &mine)) {
        fromJin[0] = feet[0] - mine[0];
        fromJin[1] = feet[1] - mine[1];
    }
    float way[2] = {0.0f, 0.0f};
    // With the finisher a stagger, not the game's Stumble (bout 373: "I think he ends up falling down all
    // weapons": it put him on his hands and knees, where no finisher stands him up again).
    const bool light = ReactRank(p.attacker) == 2 || DodgeCounterConfig().finisher;
    char text[224];
    const char* did = knockdown::WayOf(nullptr, fromJin, way) || light
                          ? StumbleOrStagger(jin, ignore, p.attacker, way, light, nullptr, text, sizeof(text))
                          : "no way from you to him";
    Log("perfect slow: #%u: the attacker %llX REELS: %s", p.number,
        static_cast<unsigned long long>(p.attacker), did);
}

// The shield's counter (ShieldBash.h): a parry by a held shield that the mod met
// (blockhit::LastShieldParry) makes the attacker recoil, once each, as a blade's parry does. `may`:
// Jin up and in no game's move. Never held by the block cooldown: it is that block. The camera
// update (the thread the mod meets attacks on).
void ShieldCounter(uintptr_t jin, uintptr_t ignore, bool may, const shieldbash::Config& config) {
    static uint32_t seen = 0;
    blockhit::ShieldParry p;
    if (!blockhit::LastShieldParry(&p) || p.number == seen) {
        return;
    }
    seen = p.number;
    const uint64_t now = GetTickCount64();
    const uint64_t age = now > p.tick ? now - p.tick : 0;
    const bool parry = p.guard == blade::Guard::Soft || p.guard == blade::Guard::Perfect;
    const char* name = p.name && p.name[0] ? p.name : "a shield";
    const char* hand = unarmed::HandName(p.arm == 0 ? 0 : 1);
    const uintptr_t target = p.owner;
    if (const char* no = shieldbash::CounterWhyNot(config.on, !may, parry, age)) {
        Log("shield counter: %s (the %s hand) parried %llX's strike: no recoil: %s", name, hand,
            static_cast<unsigned long long>(target), no);
        return;
    }
    if (!target || !Strikable(target)) {
        Log("shield counter: %s (the %s hand) parried %llX's strike: no recoil: not a person to strike "
            "(dead, an ally, or not known)",
            name, hand, static_cast<unsigned long long>(target));
        return;
    }
    int32_t archetype = -1;
    const eliteboss::Rank rank = RankOfPerson(target, &archetype);
    // Away from the player: from Jin to him.
    float feet[3] = {}, mine[3] = {};
    float fromJin[2] = {0.0f, 0.0f};
    if (jin && ReadValue(target + 0x180, &feet) && ReadValue(jin + 0x180, &mine)) {
        fromJin[0] = feet[0] - mine[0];
        fromJin[1] = feet[1] - mine[1];
    }
    float way[2] = {0.0f, 0.0f};
    const bool wayKnown = knockdown::WayOf(nullptr, fromJin, way);
    char text[224];
    const char* did = wayKnown || rank == eliteboss::Rank::Boss
                          ? StumbleOrStagger(jin, ignore, target, way, rank == eliteboss::Rank::Boss, nullptr, text,
                                             sizeof(text))
                          : "no recoil: no way from the player to him";
    ++g_bashTally.counters;
    Log("shield counter: %s (the %s hand) PARRIED %llX's strike (%s %s; a %s, the shield swung %.0f cm/s "
        "into it, %llu ms ago): he RECOILS: %s (the counter is the block itself: block_cooldown does not "
        "hold it)",
        name, hand, static_cast<unsigned long long>(target), eliteboss::RankName(rank), animal::Name(archetype),
        blade::Name(p.guard), p.swing, static_cast<unsigned long long>(age), did);
}

// A held shield's face in one image, for its rays' meetings (ShieldBashMeet).
struct BashFace {
    float normal[3] = {};  // its outer face (unit)
    float centre[3] = {};  // its middle
    float root[3] = {};    // Jin's place: a push is measured away from it, toward whom it meets
    int side = -1;         // the hand: 0 the left, 1 the right
    float mass = 0.0f;
    const char* name = "a shield";  // a literal
    shieldbash::Config config;
};

// A ray of a held shield met something at `velocity` (that point's, cm/s, Jin's run left out): a
// person its face drives into at shield_bash_hit or more along it is BUMPED, at
// shield_bash_launch SENT FLYING (ShieldBash.h). Through the blunt path (BluntTarget: a person,
// alive, no ally, once a stroke; held just after a block). True if it hit.
bool ShieldBashMeet(uintptr_t jin, uintptr_t ignore, const groundray::BladeHit& ray, const float velocity[3],
                    const BashFace& face, shieldbash::Stroke* stroke) {
    const float toward[3] = {ray.at[0] - face.root[0], ray.at[1] - face.root[1], 0.0f};
    shieldbash::Facing f = shieldbash::PushToward(velocity, toward);
    f.ahead = shieldbash::FaceInto(face.normal, velocity, face.centre, ray.at).ahead;  // for the log
    const shieldbash::Grade grade = f.ok ? shieldbash::GradeOf(f.push, face.config) : shieldbash::Grade::None;
    const int side = face.side == 0 ? 0 : 1;
    const char* hand = unarmed::HandName(side);
    if (grade == shieldbash::Grade::None) {
        // A person met, but not by its face driving in: said once a stroke.
        static uint32_t saidStroke = 0;
        uintptr_t parts = 0;
        const uintptr_t who = CharacterIn(jin, ray, &parts);
        if (who && stroke->May(who) && saidStroke != stroke->number()) {
            saidStroke = stroke->number();
            if (!f.ok) {
                ++g_bashTally.edge;
            }
            Log("shield bash: %s (the %s hand) met %llX at %.0f cm/s, but NO bash: %s (%.0f cm/s toward "
                "him, %.0f deg off that; the point %.0f cm %s it)",
                face.name, hand, static_cast<unsigned long long>(who), f.speed,
                f.ok ? "slower than shield_bash_hit toward him" : f.why, f.push, f.off, std::fabs(f.ahead),
                f.ahead < 0.0f ? "behind" : "in front of");
        }
        return false;
    }
    Hit hit;
    float before = 0.0f, speed = 0.0f;
    const char* refused = nullptr;
    const uintptr_t target =
        BluntTarget(jin, ray, velocity, *stroke, "a held shield", &hit, &before, &speed, &refused);
    if (!target) {
        if (refused && std::strncmp(refused, "held", 4) == 0) {
            ++g_bashTally.held;  // BluntTarget logged it ("hit held:")
            stroke->Spend();     // and the rest of this stroke hits nobody (BlockCooldown.h)
        } else if (refused) {
            static uint64_t said = 0;
            const uint64_t now = GetTickCount64();
            if (now - said >= 1000) {
                said = now;
                Log("shield bash: %s (the %s hand) met a person but NO bash: %s", face.name, hand, refused);
            }
        }
        return false;
    }
    // The swing that kicked him (the parry kick) is no bash on him too.
    if (target == g_kickedFoe.load(std::memory_order_relaxed) &&
        GetTickCount64() - g_kickedTick.load(std::memory_order_relaxed) < kKickedNoPunchMs) {
        stroke->Hit(target);
        return false;
    }
    const shieldbash::Config c = shieldbash::Valid(face.config);
    int32_t archetype = -1;
    const eliteboss::Rank rank = RankOfPerson(target, &archetype);
    char what[64];
    std::snprintf(what, sizeof(what), "%s %s", eliteboss::RankName(rank), animal::Name(archetype));
    // A launch only where the game may have one: not in Mushin, a standoff, a game's move or the
    // game's slow motion (as the head punch's launch); a bump then.
    const bool busy = mushin::Active() || challenge::Slowed() || g_moving.load(std::memory_order_relaxed) ||
                      blockhit::SlowMotion();
    const bool launch = grade == shieldbash::Grade::Launch && !busy;
    float feet[3] = {}, mine[3] = {};
    float fromJin[2] = {0.0f, 0.0f};
    float measured = NAN;
    if (ReadValue(target + 0x180, &feet)) {
        measured = ray.at[2] - feet[2];
        if (jin && ReadValue(jin + 0x180, &mine)) {
            fromJin[0] = feet[0] - mine[0];
            fromJin[1] = feet[1] - mine[1];
        }
    }
    float way[2] = {0.0f, 0.0f};
    const bool wayKnown = shieldbash::LaunchWay(velocity, fromJin, way);
    const float plain = hit.amount;
    hit.amount = plain * c.damage;
    if (PerfectOpen()) {
        PerfectCounter(target, plain, before, &hit, "shield bash");
    }
    char text[224];
    if (!launch) {
        // A BUMP: a little damage, his guard worn a bit (broken when little is left), and the
        // game's Stumble along the push.
        const broken::Guard was = GuardOf(target);
        const float wear = was.left > broken::kEmpty && std::isfinite(was.most) && was.most > 0.0f
                               ? was.most * shieldbash::kHitWear
                               : 0.0f;
        const bool breaks = wear > 0.0f && broken::Breaks(was, wear);
        hit.block = breaks ? broken::BreakingBlock(was, wear) : wear;
        shieldsound::Bash(side, face.name, jin, target, ray.at, f.push, false);  // before its hit's sounds
        if (!MakeHit(hit)) {
            Log("shield bash: %s (the %s hand) bump on %llX at %.0f cm/s FAILED", face.name, hand,
                static_cast<unsigned long long>(target), f.push);
            return false;
        }
        stroke->Hit(target);
        NoteFoe(target);
        const bool killed = hit.amount > 0.0f && !(before > hit.amount);
        xr::PunchPulse(side, 0.85f);  // a heavy thud in the hand that holds it
        BodyKick(jin, target, ray.at, velocity, measured, killed);
        const char* reaction = killed   ? "no bump (the bash killed him)"
                               : breaks ? "his guard BROKEN: the game's guard break is his reaction"
                               : !wayKnown
                                   ? "no bump (no way to push him)"
                                   : StumbleOrStagger(jin, ignore, target, way, rank == eliteboss::Rank::Boss, &hit,
                                                      text, sizeof(text));
        ++g_bashTally.bumps;
        Log("shield bash: %s (the %s hand) BUMPS %llX (%s) at %.0f cm/s along its face (%.0f cm/s, %.0f deg "
            "off it; shield_bash_hit %.0f, shield_bash_launch %.0f)%s: %.1f into %.2f health (x%.2f of the "
            "katana's %.1f); his guard %.1f of %.1f, worn %.1f%s; %s%s",
            face.name, hand, static_cast<unsigned long long>(target), what, f.push, f.speed, f.off, c.hit,
            c.launch,
            grade == shieldbash::Grade::Launch
                ? " (hard enough to launch, but Mushin, a standoff, a game's move or its slow motion: a bump)"
                : "",
            hit.amount, before, c.damage, plain, was.left, was.most, hit.block, breaks ? ": BREAKS it" : "",
            reaction, killed ? "; KILLED" : "");
        return true;
    }
    // A LAUNCH, by his rank as the parry kick (ParryKick.h EffectFor): through his guard; a normal
    // enemy knocked down the game's way and sent flying, an elite his guard broken and half the
    // flight, a boss a stagger.
    const parrykick::Effect effect = parrykick::EffectFor(rank);
    const float impulse = shieldbash::Impulse(f.push, face.mass, c);
    hit.throughGuard = true;
    if (effect.guardBreak) {
        hit.block = charge::kGuardBreak;
    }
    shieldsound::Bash(side, face.name, jin, target, ray.at, f.push, true);  // before its hit's sounds
    if (!MakeHit(hit)) {
        Log("shield bash: %s (the %s hand) launch of %llX at %.0f cm/s FAILED", face.name, hand,
            static_cast<unsigned long long>(target), f.push);
        return false;
    }
    stroke->Hit(target);
    NoteFoe(target);
    const bool killed = hit.amount > 0.0f && !(before > hit.amount);
    // His fall: a normal enemy the game's knock-down along the push (a Throw), a boss a stagger.
    const float throwSpeed = shieldbash::ThrowSpeed(impulse, c);
    bool thrown = false;
    char fall[160] = "";
    if (killed) {
        std::snprintf(fall, sizeof(fall), "no fall of his own (the bash killed him)");
    } else if (rank == eliteboss::Rank::Boss) {
        std::snprintf(fall, sizeof(fall), "a boss: %s",
                      StumbleOrStagger(jin, ignore, target, way, true, &hit, text, sizeof(text)));
    } else if (rank != eliteboss::Rank::Normal) {
        std::snprintf(fall, sizeof(fall), "an elite: no knock-down");
    } else if (!(throwSpeed > 0.0f)) {
        std::snprintf(fall, sizeof(fall), "no knock-down (shield_bash_force 0)");
    } else if (!wayKnown) {
        std::snprintf(fall, sizeof(fall), "no knock-down (no way to throw him)");
    } else {
        float v[4];
        knockdown::ThrowVelocity(way, throwSpeed, v);
        v[2] = shieldbash::ThrowLift(impulse);
        const char* no = knockdown::RequestThrow(target, v);
        thrown = no == nullptr;
        if (thrown) {
            std::snprintf(fall, sizeof(fall), "the game's KNOCK-DOWN (a Throw at %.0f cm/s, %.0f up)", throwSpeed,
                          v[2]);
        } else {
            std::snprintf(fall, sizeof(fall), "the game's knock-down refused (%s)", no);
        }
    }
    // His reaction when he did not fall the game's way: the parry kick's (a normal enemy his Stun,
    // an elite his guard break).
    const char* reaction = "";
    if (!killed && !thrown && effect.reaction != parrykick::kReactionNone) {
        reaction = enemyreaction::OnKicked(target, jin, effect.reaction) ? parrykick::ReactionName(effect.reaction)
                                                                         : "his reaction did NOT start";
    }
    // The flight, along the shield's motion (not from the player to him: a sideways bash sends him
    // sideways).
    const float distance = shieldbash::LaunchDistance(impulse, c) * effect.launchShare;
    bool launched = false;
    if (distance > 0.0f && wayKnown) {
        launched = roommove::Launch(target, 0, way, distance, shieldbash::kLaunchSeconds, what, killed);
    }
    // ragdoll.txt `live`: a moment of the mod's ragdoll over it, the shield's push as the blow.
    const ragdoll::Switch rs = ragdoll::Current();
    const liveragdoll::Start start =
        liveragdoll::Decide(rs.mode != ragdoll::Mode::Off, rs.live, rs.mode == ragdoll::Mode::On, !killed);
    const char* live = liveragdoll::StartName(start);
    if (start == liveragdoll::Start::Yes || start == liveragdoll::Start::NotWriting) {
        const float shove[3] = {velocity[0] * impulse, velocity[1] * impulse, velocity[2] * impulse};
        if (const char* why = ragdoll::StartLive(target, jin, hit.at, shove)) live = why;
    }
    xr::PunchPulse(side, 1.0f);  // a heavier thud: the hand, and both
    xr::CuePulse(0.7f, 160, haptics::Category::Impact);
    BodyKick(jin, target, ray.at, velocity, measured, killed);
    ++g_bashTally.launches;
    Log("shield bash: %s (the %s hand) SENDS %llX (%s) FLYING at %.0f cm/s along its face (%.0f cm/s, %.0f deg "
        "off it; shield_bash_launch %.0f), impulse x%.2f (mass %.2f, force x%.2f): %.1f into %.2f health (x%.2f "
        "of the katana's %.1f), through his guard%s; %s%s%s; %s %.1f m in %.2f s along (%.2f %.2f); %s%s",
        face.name, hand, static_cast<unsigned long long>(target), what, f.push, f.speed, f.off, c.launch, impulse,
        face.mass, c.force, hit.amount, before, c.damage, plain, effect.guardBreak ? ", his guard BROKEN" : "",
        fall, *reaction ? "; " : "", reaction,
        distance > 0.0f ? (launched ? "launched" : "NOT launched (his place could not be read)")
                        : "no flight (a boss, or shield_bash_force 0)",
        distance / 100.0f, shieldbash::kLaunchSeconds, way[0], way[1], live, killed ? "; KILLED" : "");
    return true;
}

// Follows a held shield's face (ShieldBash.h): five points on it (its middle, its rims across,
// its ends) and two lines across it; while its face drives at shield_bash_hit or more, their rays
// (cast here, or on the game's threads an image later as the swing's are: RayBatch.h). Its
// counter too (ShieldCounter). The camera update.
void ShieldBashUpdate(uintptr_t jin, uintptr_t ignore, bool may) {
    constexpr int kPoints = shieldbash::kFacePoints;
    constexpr int kRaysMade = kPoints + 2;  // and its face's two lines, across and along
    static_assert(kRaysMade <= raybatch::kRays, "RayBatch.h holds the shield's rays");
    static shieldbash::Stroke stroke;
    static float last[kPoints][3] = {};
    static float lastRoot[3] = {};
    static bool lastKnown = false;
    static double lastTime = 0.0;
    static uint32_t lastNumber = 0;
    static int lastSide = -1;
    static uint32_t posted = 0, next = 0;
    static float postedVelocity[kRaysMade][3] = {};
    static BashFace postedFace;
    static raybatch::Answer<groundray::BladeHit> answer;
    static shieldbash::Config lastConfig;  // the counter's, between feeds
    const uint64_t now = GetTickCount64();
    ShieldFeed feed;
    bool fresh = false;
    double time = 0.0;
    uint32_t number = 0;
    {
        std::lock_guard guard(g_shieldLock);
        const auto heldNow = [&](int s) { return g_heldShieldTick[s] != 0 && now - g_heldShieldTick[s] <= 100; };
        const int s = !heldNow(1) && heldNow(0) ? 0 : 1;
        feed = g_heldShield[s];
        fresh = heldNow(s);
        time = g_heldShieldTime[s];
        number = g_heldShieldOf[s];
    }
    SayBashTally(now);
    if (fresh) {
        lastConfig = feed.bash;
    }
    ShieldCounter(jin, ignore, may, lastConfig);
    PerfectStagger(jin, ignore, may);
    const bool on = may && fresh && feed.held && jin && ignore && feed.bash.on && (feed.side == 0 || feed.side == 1);
    const shieldbash::Config config = shieldbash::Valid(feed.bash);
    if (posted && groundray::TakeBlade(posted, &answer)) {
        for (int i = 0; i < answer.count && on; ++i) {
            if (answer.hit[i] && ShieldBashMeet(jin, ignore, answer.blade[i], postedVelocity[i], postedFace, &stroke)) {
                break;
            }
        }
        posted = 0;
    }
    if (!on) {
        lastKnown = false;
        stroke.Update(0.0f, config.hit);
        return;
    }
    if (number == lastNumber) {
        return;  // the same feed: each is followed once
    }
    lastNumber = number;
    const float dt = static_cast<float>(time - lastTime);
    lastTime = time;
    if (feed.side != lastSide) {
        lastKnown = false;  // taken in the other hand
        lastSide = feed.side;
    }
    BashFace face;
    if (!shieldbash::OuterFace(feed.frame, face.normal)) {
        lastKnown = false;
        stroke.Update(0.0f, config.hit);
        return;
    }
    float local[kPoints][3], here[kPoints][3];
    shieldbash::FaceLocal(feed.face, local);
    for (int i = 0; i < kPoints; ++i) {
        shieldbash::ToWorld(local[i], feed.frame, here[i]);
    }
    std::memcpy(face.centre, here[0], sizeof(face.centre));
    std::memcpy(face.root, feed.root, sizeof(face.root));
    face.side = feed.side;
    face.mass = feed.mass;
    face.name = feed.name && feed.name[0] ? feed.name : "a shield";
    face.config = feed.bash;
    const bool timed = lastKnown && dt > 0.0f && dt <= 0.5f;
    float rootMove[3] = {};
    for (int k = 0; k < 3 && timed; ++k) {
        rootMove[k] = (feed.root[k] - lastRoot[k]) / dt;  // Jin's own motion: not the shield's
    }
    float velocity[kRaysMade][3] = {};
    float best = 0.0f;
    bool jump = false;
    for (int i = 0; i < kPoints && timed; ++i) {
        float size = 0.0f, push = 0.0f;
        for (int k = 0; k < 3; ++k) {
            velocity[i][k] = (here[i][k] - last[i][k]) / dt - rootMove[k];
            size += velocity[i][k] * velocity[i][k];
        }
        {  // away from Jin on the ground: toward whoever it can meet (PushToward)
            const float out[3] = {here[i][0] - feed.root[0], here[i][1] - feed.root[1], 0.0f};
            push = shieldbash::PushToward(velocity[i], out).push;
        }
        jump = jump || !(std::sqrt(size) <= swing::kFastest);
        if (std::isfinite(push)) {
            best = std::fmax(best, push);
        }
    }
    // Its two lines move as its middle does.
    std::memcpy(velocity[kPoints], velocity[0], sizeof(velocity[kPoints]));
    std::memcpy(velocity[kPoints + 1], velocity[0], sizeof(velocity[kPoints + 1]));
    stroke.Update(timed && !jump ? best : 0.0f, config.hit);
    if (timed && !jump && stroke.fast()) {
        float from[kRaysMade][3], to[kRaysMade][3];
        for (int i = 0; i < kPoints; ++i) {
            std::memcpy(from[i], last[i], sizeof(from[i]));
            std::memcpy(to[i], here[i], sizeof(to[i]));
        }
        std::memcpy(from[kPoints], here[1], sizeof(from[kPoints]));  // across its middle, rim to rim
        std::memcpy(to[kPoints], here[2], sizeof(to[kPoints]));
        std::memcpy(from[kPoints + 1], here[3], sizeof(from[kPoints + 1]));  // along it, end to end
        std::memcpy(to[kPoints + 1], here[4], sizeof(to[kPoints + 1]));
        if (groundray::CanCast()) {
            for (int i = 0; i < kRaysMade; ++i) {
                groundray::BladeHit ray;
                if (groundray::CastBlade(from[i], to[i], ignore, &ray) &&
                    ShieldBashMeet(jin, ignore, ray, velocity[i], face, &stroke)) {
                    break;
                }
            }
        } else if (!posted && groundray::CanDefer()) {
            raybatch::Ask ask;
            ask.id = posted = 0x08000000u | (++next & 0x07FFFFFFu);
            ask.count = kRaysMade;
            ask.ignore = ignore;
            for (int i = 0; i < kRaysMade; ++i) {
                std::memcpy(ask.from[i], from[i], sizeof(ask.from[i]));
                std::memcpy(ask.to[i], to[i], sizeof(ask.to[i]));
                ask.use[i] = true;
            }
            std::memcpy(postedVelocity, velocity, sizeof(postedVelocity));
            postedFace = face;
            groundray::PostBlade(ask);
        }
    }
    std::memcpy(last, here, sizeof(last));
    std::memcpy(lastRoot, feed.root, sizeof(lastRoot));
    lastKnown = true;
}

// Judges the answers that came, as the loop in Update judges its own rays: in order, the
// first that Meet takes ends it; breakables where the blade met nothing it took. Only for
// the swing they were made in, while it has not hit yet.
void TakeDeferred(uintptr_t jin, uintptr_t ignore) {
    static bool told = false;
    raybatch::Answer<groundray::BladeHit>& answer = g_deferredAnswer;
    for (int n = 0; n < g_deferred.count();) {
        raybatch::Posted<swing::kPoints>& p = g_deferred.at(n);
        if (p.swing != g_swing.number() || g_swing.spent()) {
            g_deferred.Remove(n);
            continue;
        }
        if (!groundray::TakeBlade(p.id, &answer)) {
            ++n;
            continue;
        }
        if (!told) {
            told = true;
            Log("real hit: no ray of the game's on this thread (%lu) yet: the swing rays are "
                "cast on the game's own threads, an image later (RayBatch.h)",
                GetCurrentThreadId());
        }
        bool hit = false;
        const int count = answer.count < p.count ? answer.count : p.count;
        for (int i = 0; i < count && !hit && !g_failed.load(); ++i) {
            if (answer.hit[i]) {
                const groundray::BladeHit& ray = answer.blade[i];
                const int point = i < 3 * swing::kReach ? p.point[i]
                                                        : swing::Nearest(p.world, ray.at);
                hit = Meet(jin, ignore, ray, point, p.last[point], p.world[point], p.world[0],
                           p.world[swing::kPoints - 1]);
            }
            if (!hit && answer.prop[i]) {
                const groundray::BladeHit& ray = answer.propHit[i];
                const int point = i < 3 * swing::kReach ? p.point[i]
                                                        : swing::Nearest(p.world, ray.at);
                MeetProp(jin, answer.prop[i], answer.propType[i], ray, point, p.last[point],
                         p.world[point], p.world[0], p.world[swing::kPoints - 1]);
            }
        }
        if (hit) {
            debugtools::SwingRays(count, true);  // miss_mark.txt
        }
        g_deferred.Remove(n);
    }
}

// Follows one held blade's swing and casts its rays (Meet, MeetProp): `main` is the first
// track (the katana whenever it is in a hand, else the tanto: DualWield.h FirstBlade), with the enemies told of its swings, the
// aim, the heavy swing and the game's moves; else the second hand's blade (dual_wield.txt),
// whose state the caller has swapped in (SwapTrack): its own swing and cuts only. `known`: the
// pose fed it in the last 100 ms.
void FollowTrack(uintptr_t jin, uintptr_t ignore, bool dead, bool known,
                 const float model[swing::kPoints][3], const float world[swing::kPoints][3],
                 float dt, ULONGLONG now, bool twoHands, bool main, LARGE_INTEGER time,
                 LARGE_INTEGER frequency) {
    const swinggate::Shut shut = swinggate::WhyShut(
        dead, g_on.load(std::memory_order_relaxed), g_ready.load(std::memory_order_relaxed),
        g_failed.load(), jin && ignore, known,
        groundray::CanCast() || groundray::CanDefer());  // RayBatch.h: or on the game's threads
    if (main) {
        // With the blade in his hand but the path shut, once a second, and once as it opens
        // (bout 163: no swing was seen for a minute, and the log never said why).
        static ULONGLONG shutLogged = 0, shutSince = 0;
        static unsigned shutImages = 0;
        static swinggate::Shut shutWas = swinggate::Shut::Open;
        const bool told = known && shut != swinggate::Shut::Open &&
                          shut != swinggate::Shut::Off && shut != swinggate::Shut::Dead;
        if (told) {
            shutSince = shutImages == 0 ? now : shutSince;
            ++shutImages;
            if (now - shutLogged >= 1000) {
                Log("real hit: no swings: %s (thread %lu, %u image(s) with the blade, %.1f s)",
                    swinggate::Name(shut), GetCurrentThreadId(), shutImages,
                    static_cast<double>(now - shutSince) / 1000.0);
                shutLogged = now;
            }
            shutWas = shut;
        } else if (shut == swinggate::Shut::Open && shutImages != 0) {
            Log("real hit: swings open again on thread %lu (shut %.1f s: %s)",
                GetCurrentThreadId(), static_cast<double>(now - shutSince) / 1000.0,
                swinggate::Name(shutWas));
            shutImages = 0;
        }
    }
    if (shut != swinggate::Shut::Open) {
        g_deferred.Clear();
        Stop();
        if (!main) {
            return;  // the second blade tells nobody, so it has nothing to end
        }
        // The swing is over with the blade out of the hand (put away, dropped, the bow out),
        // and so is a fake attack of it: no blade, no swing (the combat arbiter).
        if (g_wasActive) {
            g_wasActive = false;
            arbiter::OnSwingEnd();
        }
        fakeattack::Update(false);
        return;
    }
    g_swing.Update(model, dt);
    if (main) {
        Follow(now);
        FollowWear(now);
        g_tipSpeed.store(g_swing.speed(swing::kPoints - 1), std::memory_order_relaxed);
        g_tipTick.store(now, std::memory_order_relaxed);
        SayRefused();
        FeedFoes(now);
        Aim(jin, now, twoHands, world[swing::kPoints - 1]);
        LungeSwing(jin, ignore, lunge::Source::Blade, g_swing.number(), g_swing.active(),
                   g_swing.peak());
        FreshFeed(now);
        DodgeCounter(jin);
        TantoImpale(jin, ignore);
        ParryOwnStrike(jin, GetTickCount64(), world, dt);
    }
    {
        bool jump = false;
        float speeds[swing::kPoints];
        for (int i = 0; i < swing::kPoints; ++i) {
            const float d[3] = {world[i][0] - g_worldWas[i][0], world[i][1] - g_worldWas[i][1],
                                world[i][2] - g_worldWas[i][2]};
            const float moved = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
            speeds[i] = dt > 0.0f ? moved / dt : 0.0f;
            jump = jump || moved > swing::kFarthest || !(speeds[i] <= swing::kFastest);
        }
        for (int i = 0; i < swing::kPoints; ++i) {
            g_worldSpeed[i] = g_worldKnown && !jump && dt > 0.0f ? speeds[i] : 0.0f;
        }
        if (main) {
            const int last = swing::kPoints - 1;
            std::lock_guard guard(g_lock);
            for (int k = 0; k < 3; ++k) {
                g_tipMove[k] = g_worldKnown && !jump && dt > 0.0f
                                   ? (world[last][k] - g_worldWas[last][k]) / dt
                                   : NAN;
            }
        }
        std::memcpy(g_worldWas, world, sizeof(world));
        g_worldKnown = true;
        float at[3];
        if (main && Read(jin + 0x180, at, sizeof(at)) && dt > 0.0f) {  // once an image
            const float d[3] = {at[0] - g_jinWas[0], at[1] - g_jinWas[1], 0.0f};
            const float speed = std::sqrt(d[0] * d[0] + d[1] * d[1]) / dt;
            // While a pair of the game's holds Jin (his hit reaction, a block or a parry: his
            // comp +0x10B0 is not -1), the game moves him, not the player: that is no run-up,
            // and must not ask more of a cut (bout 106: knocked back at 425 cm/s by a
            // spike-shieldman, the next cuts of 44 and 67 cm were judged flicks).
            int pairState = -1;
            uintptr_t jinComp = 0;
            const bool held = Read(jin + 0x9C8, &jinComp, sizeof(jinComp)) && jinComp >= 0x10000 &&
                              Read(jinComp + 0x10B0, &pairState, sizeof(pairState)) &&
                              pairState != -1;
            if (g_jinKnown && speed < swing::kFastest && !held) {
                g_run += (speed - g_run) * (1.0f - std::exp(-dt / 0.15f));
            } else {
                g_run = 0.0f;
            }
            std::memcpy(g_jinWas, at, sizeof(at));
            g_jinKnown = true;
        }
    }
    g_since = std::fmin(g_since + dt, swing::kStill);
    float most = 0.0f;
    for (int i = 0; i < swing::kPoints && g_lastKnown; ++i) {
        for (int k = 0; k < 3; ++k) {
            most = std::fmax(most, std::fabs(world[i][k] - g_last[i][k]));
        }
    }
    TakeDeferred(jin, ignore);  // the rays of earlier images, cast on the game's threads
    if (g_lastKnown && most < 0.001f) {
        return;  // the other image of a stereo pair
    }
    if (main) {
        debugtools::SwingImage(world[0], world[swing::kPoints - 1], g_swing.speed(swing::kPoints - 1),
                               g_swing.active(), g_swing.spent(), g_swing.number(), g_run);
    }
    if (g_lastKnown && g_swing.active() && !g_swing.spent() && most <= swing::kFarthest) {
        // Where the blade went, and where it is now: more than the drawn one (BladeReach.h).
        swing::Ray rays[swing::kMostRays];
        const int count = swing::Rays(g_last, world, rays);
        bool hit = false;
        const bool props = g_props.load(std::memory_order_relaxed);
        // No ray of the game's on this thread yet (bout 163): the hook at the start of the
        // game's ray function casts them on its own thread, and TakeDeferred judges them.
        const bool here = groundray::CanCast();
        if (!here) {
            PostDeferred(ignore, props, rays, count, world);
        }
        for (int i = 0; i < count && here && !hit && !g_failed.load(); ++i) {
            groundray::BladeHit ray;
            if (g_swing.speed(rays[i].point) < swing::kTouch) {
                continue;
            }
            if (groundray::CastBlade(rays[i].from, rays[i].to, ignore, &ray)) {
                const int point = i < 3 * swing::kReach ? rays[i].point
                                                        : swing::Nearest(world, ray.at);
                hit = Meet(jin, ignore, ray, point, g_last[point], world[point], world[0],
                           world[swing::kPoints - 1]);
            }
            // prop_hits.txt: breakables on the way, whatever their flags (PropKind.h).
            groundray::BladeHit propRay;
            int type = -1;
            if (!hit && props) {
                if (const uintptr_t prop =
                        groundray::CastProp(rays[i].from, rays[i].to, ignore, &propRay, &type)) {
                    const int point = i < 3 * swing::kReach ? rays[i].point
                                                            : swing::Nearest(world, propRay.at);
                    MeetProp(jin, prop, type, propRay, point, g_last[point], world[point],
                             world[0], world[swing::kPoints - 1]);
                }
            }
        }
        if (main) {
            debugtools::SwingRays(count, hit);  // miss_mark.txt (posted ones: judged later)
        }
        LARGE_INTEGER done{};
        QueryPerformanceCounter(&done);
        g_slowest = std::fmax(g_slowest,
                              1.0e6 * static_cast<double>(done.QuadPart - time.QuadPart) /
                                  static_cast<double>(frequency.QuadPart));
        if (now - g_slowTick >= 5000) {
            g_slowTick = now;
            Log("real hit: %d rays a swing image, %.0f us at most", count, g_slowest);
            g_slowest = 0.0;
        }
    }
    std::memcpy(g_last, world, sizeof(g_last));
    g_lastKnown = true;
    g_since = 0.0f;
}

// The second hand's blade (dual_wield.txt): all of a swing's state, swapped in for the while it
// is followed (SwapTrack), so that Meet, the rays and the deferred rays work on it unchanged.
// Its swings are numbered from kSecondSwings, never the first track's numbers.
constexpr uint32_t kSecondSwings = 1000000;
struct Track {
    Track() { swing.NumberFrom(kSecondSwings); }
    swing::Swing swing;
    float last[swing::kPoints][3] = {};
    bool lastKnown = false;
    float since = 0.0f;
    float worldSpeed[swing::kPoints] = {};
    float worldWas[swing::kPoints][3] = {};
    bool worldKnown = false;
    bool wasActive = false;
    bool fightThisSwing = false;
    bool toldThisSwing = false;
    heavy::Latch heavy;
    uintptr_t toldFoes[fakeattack::kMostFoes] = {};
    int toldCount = 0;
    bool toldHeavy = false;
    uint64_t toldImpactMs = 0;
    uint32_t metSwing = 0;
    uint32_t swingNumber = 0;
    uint32_t attackId = 0;
    raybatch::Pending<swing::kPoints> deferred;
    TipTrack tip;
};
Track g_otherTrack;  // the camera update's own

void SwapTrack(Track& t) {
    std::swap(g_swing, t.swing);
    std::swap(g_last, t.last);
    std::swap(g_lastKnown, t.lastKnown);
    std::swap(g_since, t.since);
    std::swap(g_worldSpeed, t.worldSpeed);
    std::swap(g_worldWas, t.worldWas);
    std::swap(g_worldKnown, t.worldKnown);
    std::swap(g_wasActive, t.wasActive);
    std::swap(g_fightThisSwing, t.fightThisSwing);
    std::swap(g_toldThisSwing, t.toldThisSwing);
    std::swap(g_heavy, t.heavy);
    std::swap(g_toldFoes, t.toldFoes);
    std::swap(g_toldCount, t.toldCount);
    std::swap(g_toldHeavy, t.toldHeavy);
    std::swap(g_toldImpactMs, t.toldImpactMs);
    std::swap(g_metSwing, t.metSwing);
    std::swap(g_swingNumber, t.swingNumber);
    std::swap(g_attackId, t.attackId);
    std::swap(g_deferred, t.deferred);
    std::swap(g_tip, t.tip);
}


// --- Ghost Host (GhostHost.h): the hand-sign spell's echo strikes --------------------------
//
// The cast comes from the XR thread (CastGhostHost); everything else is the camera update's
// own (GhostHostStep, in Update next to the dashes, where rays may be cast).
std::mutex g_ghostLock;
ghosthost::Config g_ghostConfig;  // ghost_host.txt (SetGhostHost)
std::atomic<bool> g_ghostAsk{false};
std::atomic<float> g_ghostAskPower{1.0f};  // the cast's (Jutsu.h PowerOf)
float g_ghostPower = 1.0f;                 // the live host's: more ghosts (the camera update)
std::atomic<bool> g_ghostUp{false};  // g_ghost.live, for any thread (the toggle)
std::atomic<uint32_t> g_jinStruck{0};  // hits on Jin with damage (NoteJinStruck)

struct GhostRun {
    bool live = false;
    uint64_t at = 0;
    uint64_t listedAt = 0;
    uintptr_t foes[ghosthost::kMostGhosts] = {};
    int count = 0;
    ghosthost::EchoTimer echo;
    uint32_t struckSeen = 0;
    int swings = 0;     // echoed
    int hits = 0;       // echo hits made
    int taken = 0;      // hits Jin took
    float spent = 0.0f; // Resolve taken (cast included)
    bool emptied = false; // Ki: a running cost (a hit dealt or taken) found it empty
    uint64_t struckAt = 0;  // the last strike or echo (the ghosts' own strike counts from it)
    int strikes = 0;        // the ghosts' own strikes (volleys)
    int ownHits = 0;        // hits of those
    int smokes = 0;         // spirit smokes made
    int sounds = 0;         // spawn-in sounds played
    ghosthost::SmokeGate smoke;
};
GhostRun g_ghost;  // the camera update's own

ghosthost::Config GhostConfig() {
    std::lock_guard lock(g_ghostLock);
    return g_ghostConfig;
}

// The enemies in the fight near Jin, added to the ghosts (up to `most`); the dead let go.
void GhostList(const ghosthost::Config& c, GhostRun& r) {
    int kept = 0;
    for (int i = 0; i < r.count; ++i) {
        if (Strikable(r.foes[i]) && LifeOf(r.foes[i]) == 0) r.foes[kept++] = r.foes[i];
    }
    r.count = kept;
    debugtools::NearFoe listed[32];
    debugtools::FoeCount count;
    const int n = debugtools::AllFoesNear(listed, 32, c.range * 100.0f, &count);
    const int most = jutsu::Empowered(c.most, g_ghostPower, ghosthost::kMostGhosts);
    for (int i = 0; i < n && r.count < most; ++i) {
        const uintptr_t who = listed[i].who;
        if (!who || !(listed[i].aware || FoughtLately(who) || debugtools::InFight(who))) continue;
        if (ghostclones::IsClone(who)) continue;
        if (!Strikable(who) || LifeOf(who) != 0) continue;
        bool have = false;
        for (int k = 0; k < r.count && !have; ++k) have = r.foes[k] == who;
        if (!have) r.foes[r.count++] = who;
    }
}

// The ghost's anchor for `foe`, at chest height (the world, cm).
bool GhostAnchor(uintptr_t jin, uintptr_t foe, float anchorCm, float out[3], float* apart) {
    float a[3] = {}, b[3] = {};
    if (!Read(jin + 0x180, a, sizeof(a)) || !Read(foe + 0x180, b, sizeof(b))) return false;
    float flat[2];
    if (!ghosthost::Anchor(a, b, anchorCm, flat)) return false;
    out[0] = flat[0];
    out[1] = flat[1];
    out[2] = b[2] + 130.0f;
    if (apart) *apart = std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
    // A visible clone up for him (ghost_host.txt "visible"): the echo comes from its chest.
    float c[3] = {};
    const uintptr_t clone = ghostclones::CloneFor(foe);
    if (clone && Read(clone + 0x180, c, sizeof(c)) && std::isfinite(c[0] + c[1] + c[2])) {
        out[0] = c[0];
        out[1] = c[1];
        out[2] = c[2] + 130.0f;
    }
    return true;
}

// Iai's empty flash (IaiGame.cpp: a fast draw with no enemy to dash to): a glint off the blade's
// tip along its motion, so the draw never feels dead.
void EmptyFlashNow() {
    static uint32_t count = 0;
    sparks::Burst burst;
    {
        std::lock_guard guard(g_lock);
        const int last = swing::kPoints - 1;
        for (int k = 0; k < 3; ++k) {
            burst.at[k] = g_world[last][k];
            burst.away[k] = std::isfinite(g_tipMove[k]) ? g_tipMove[k] : (k == 2 ? 1.0f : 0.0f);
        }
    }
    if (!std::isfinite(burst.at[0] + burst.at[1] + burst.at[2])) return;
    burst.power = 0.7f;
    burst.size = 0.6f;
    burst.seed = 0x165667B1u * ++count;
    blockhit::Contact(&burst, -1, true);
}

// Sparks where a ghost stands or strikes (sparks.txt shows them; the newest two are drawn).
void GhostSparks(const float at[3], float power) {
    static uint32_t count = 0;
    sparks::Burst burst;
    for (int k = 0; k < 3; ++k) {
        burst.at[k] = at[k];
        burst.away[k] = k == 2 ? 1.0f : 0.0f;
    }
    burst.power = power;
    burst.size = 0.6f;
    burst.seed = 0x27D4EB2Fu * ++count;
    blockhit::Contact(&burst, -1, true);
}

// The ghost's look and sound (2026-12-11, the owner: "it didn't do anything"): the game's smoke
// bomb set off at `feet` (the spirit smoke; GhostHost.h SmokeGate paces it), and the Legends
// spawn-in's cue played there (Spirit's, which plays on this build). The game's thread.
constexpr uint64_t kGhostSound = fxcat::NameHash("fx_legends_player_spawn_in");
void GhostShow(uintptr_t jin, GhostRun& r, int slot, const float feet[3], const ghosthost::Config& c,
               uint64_t now, const char* why) {
    if (!std::isfinite(feet[0] + feet[1] + feet[2])) return;
    static bool toldNoSmoke = false;
    bool fused = false;
    if (r.smoke.Allow(slot, now, c.smoke)) {
        if (smokeatpoint::Ready(&fused) && fused) {
            if (smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, feet, smokeatpoint::kLiftDefault, 0.0f,
                                    why)) {
                ++r.smokes;
            }
        } else if (!toldNoSmoke) {
            toldNoSmoke = true;
            Log("%s: the spirit smoke: the game's smoke bomb code was not found (SmokeAtPoint): "
                "the ghosts show by their sound, sparks and the hits' blood only",
                ghosthost::kName);
        }
    }
    static uint64_t soundAt = 0;
    if (jin && now >= soundAt + 120) {  // one cue for strikes in the same moment
        soundAt = now;
        if (chihomura::SoundPlayOnce(jin, kGhostSound, feet) == 1) ++r.sounds;
    }
}

// Ki while on (KiGame.h), else Jin's Resolve.
bool GhostResolve(float* value) { return ki::Read(g_base, value); }

// Ghost Host's cost: Ki's keys while on (ki.txt `cost ghost_host`), else ghost_host.txt's.
float GhostCost(const ghosthost::Config& c) { return ki::Cost(ki::Ability::GhostHost, c.cost); }

void GhostSpend(const ghosthost::Config& c, GhostRun& r, float amount, const char* what) {
    if (!(amount > 0.0f) || c.dry) return;
    if (ki::Free()) return;  // free (ki.txt free; or, with ki.txt off, infinite_resolve.txt)
    float before = 0.0f, after = 0.0f;
    const bool known = GhostResolve(&before);
    const bool spent = known && ki::Spend(g_base, ki::Ability::GhostHost, amount);
    GhostResolve(&after);
    if (spent) r.spent += amount;
    if (ki::On() && r.live && std::strcmp(what, "the cast") != 0 && !(after > 0.001f)) r.emptied = true;
    Log("%s: %.2f %s for %s: %s", ghosthost::kName, amount, ki::Unit(), what,
        !known   ? "Resolve is not known (mushin.txt `resolve at`): not spent"
        : spent  ? "spent"
                 : "the write FAILED");
    if (spent) Log("%s: %s %.2f -> %.2f", ghosthost::kName, ki::Unit(), before, after);
}

// The spell ends (`why`): the clones go, the log's summary. Turned off by its sign: each ghost
// vanishes in the spirit smoke, a firm pulse and the banner "Ghost Host: off".
void GhostEnd(uintptr_t jin, const ghosthost::Config& c, ghosthost::End why, uint64_t now) {
    const bool toggled = why == ghosthost::End::Toggled;
    int puffs = 0;
    if (toggled && jin && c.smoke > 0.0f) {
        bool fused = false;
        const bool smoke = smokeatpoint::Ready(&fused) && fused;
        for (int i = 0; smoke && i < g_ghost.count; ++i) {
            float anchor[3];
            if (!GhostAnchor(jin, g_ghost.foes[i], c.anchor, anchor, nullptr)) continue;
            const float feet[3] = {anchor[0], anchor[1], anchor[2] - 130.0f};
            if (smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, feet, smokeatpoint::kLiftDefault, 0.0f,
                                    "Ghost Host: a ghost vanishes")) {
                ++puffs;
            }
        }
        float at[3] = {};
        if (Read(jin + 0x180, at, sizeof(at)) && chihomura::SoundPlayOnce(jin, kGhostSound, at) == 1) {
            ++g_ghost.sounds;
        }
    }
    g_ghost.live = false;
    g_ghostUp.store(false, std::memory_order_relaxed);
    ghostclones::End(ghosthost::EndName(why));
    mushin::SkillGust(0.3f);
    if (toggled) {
        xr::CuePulse(0.6f, 160);
        xr::debugpanellayer::ShowBanner("Ghost Host: off", 2000, ki::kYawDeg, ki::kPitchDeg);
    }
    Log("%s: ENDS (%s) after %.1f s: %d swing(s) echoed, %d own strike(s), %d echo hit(s) "
        "(%d of them the ghosts' own), %d hit(s) taken, %.2f Resolve spent; %d spirit smoke(s), "
        "%d sound(s)%s",
        ghosthost::kName, ghosthost::EndName(why), (now - g_ghost.at) / 1000.0, g_ghost.swings,
        g_ghost.strikes, g_ghost.hits, g_ghost.ownHits, g_ghost.taken, g_ghost.spent, g_ghost.smokes,
        g_ghost.sounds, toggled ? (puffs > 0 ? "; the ghosts vanish in smoke, banner \"Ghost Host: off\""
                                             : "; banner \"Ghost Host: off\" (no smoke made)")
                                : "");
}

void GhostStart(uintptr_t jin, const ghosthost::Config& c, uint64_t now, bool dead) {
    if (!c.on) {
        Log("%s: cast, but ghost_host.txt says \"off\": nothing happens", ghosthost::kName);
        jutsu::Refund(jutsu::Spell::GhostHost, "ghost_host.txt says off");
        return;
    }
    if (!jin || dead) {
        Log("%s: cast, but Jin is not known or down: nothing happens", ghosthost::kName);
        jutsu::Refund(jutsu::Spell::GhostHost, "Jin is not known or down");
        return;
    }
    if (g_ghost.live) {
        GhostEnd(jin, c, ghosthost::End::Toggled, now);  // the toggle: its sign again turns it off
        return;
    }
    float resolve = 0.0f;
    const bool known = GhostResolve(&resolve);
    const bool free = ki::Free();
    if (c.resolveProbe) {
        // P3: a direct write of -0.5; does the HUD's bar follow?
        float after = 0.0f;
        const bool wrote = known && mushin::SpendJinResolve(g_base, 0.5f);
        const bool read = GhostResolve(&after);
        Log("%s: RESOLVE PROBE: before %.3f%s, a direct write of -0.5 %s, after %.3f%s: say "
            "whether the HUD's Resolve bar moved now (or only at the game's next change)",
            ghosthost::kName, resolve, known ? "" : " (NOT known)", wrote ? "made" : "NOT made",
            after, read ? "" : " (NOT read)");
        if (read) resolve = after;
    }
    ghosthost::Config paying = c;
    paying.cost = GhostCost(c);
    if (!ghosthost::MayCast(paying, known, resolve, free)) {
        Log("%s: refused: %.2f %s, it costs %.2f", ghosthost::kName, resolve, ki::Unit(),
            paying.cost);
        ki::Refuse(ki::Ability::GhostHost, ki::Refusal::NotEnough, resolve, paying.cost);
        jutsu::Refund(jutsu::Spell::GhostHost, "Ghost Host refused it (Resolve)");
        return;
    }
    g_ghost = GhostRun{};
    g_ghost.live = true;
    g_ghostUp.store(true, std::memory_order_relaxed);
    g_ghost.at = now;
    g_ghost.listedAt = now;
    g_ghost.struckAt = now;
    g_ghost.struckSeen = g_jinStruck.load(std::memory_order_relaxed);
    g_ghost.echo.Skip(g_swing.number());  // the swing now (if any) is not echoed
    GhostList(c, g_ghost);
    GhostSpend(c, g_ghost, paying.cost, "the cast");
    mushin::SkillGust(0.6f);  // the clone's wind (mushin_wind.txt), and a long pulse
    char list[ghosthost::kMostGhosts * 32] = "";
    char lasts[48];
    if (c.time > 0.0f) {
        std::snprintf(lasts, sizeof(lasts), "%.0f s", c.time);
    } else {
        std::snprintf(lasts, sizeof(lasts), "until its sign turns it off");
    }
    for (int i = 0; i < g_ghost.count; ++i) {
        float anchor[3], apart = 0.0f;
        const bool placed = GhostAnchor(jin, g_ghost.foes[i], c.anchor, anchor, &apart);
        if (placed) {
            GhostSparks(anchor, 0.7f);
            const float feet[3] = {anchor[0], anchor[1], anchor[2] - 130.0f};
            GhostShow(jin, g_ghost, i, feet, c, now, "Ghost Host: a ghost appears");
        }
        char one[48];
        std::snprintf(one, sizeof(one), "%s%llX %.1f m", i ? ", " : "",
                      static_cast<unsigned long long>(g_ghost.foes[i]), apart / 100.0f);
        std::strncat(list, one, sizeof(list) - std::strlen(list) - 1);
    }
    ghostclones::Begin(c, jin, g_ghost.foes, g_ghost.count, now);
    Log("%s: UP%s: %d ghost(s) (%s), %.0f%% of the weapon's damage per echo, %s, %.2f "
        "Resolve a hit dealt, %.2f a hit taken%s; the ghosts strike on their own %s; spirit smoke "
        "%s (%d made at the cast)",
        ghosthost::kName, c.dry ? " (DRY: no hits, no Resolve)" : "", g_ghost.count,
        g_ghost.count ? list : "no enemy in the fight yet", c.echo * 100.0f, lasts, c.perHit,
        c.perTaken, free ? " (infinite_resolve.txt: free)" : "",
        c.strike > 0.0f ? "every few s (ghost_host.txt strike)" : "never (strike 0)",
        c.smoke > 0.0f ? "on" : "off (smoke 0)", g_ghost.smokes);
}

// The echo of swing `number`: one hit on every ghosted enemy Jin's blade did not meet. `own`:
// the ghosts' own strike instead (no swing; free), GhostHost.h `strike`.
void GhostEcho(uintptr_t jin, uintptr_t ignore, const ghosthost::Config& c, uint32_t number,
               bool own, uint64_t now) {
    const bool heavy = !own && g_heavyOn.load(std::memory_order_relaxed) && g_heavy.HeavyIn(number);
    const char* kind = own ? "the ghosts' own strike" : "swing";
    int made = 0, tried = 0;
    for (int i = 0; i < g_ghost.count; ++i) {
        const uintptr_t foe = g_ghost.foes[i];
        if (!Strikable(foe) || LifeOf(foe) != 0) continue;
        if (!own && BladeMetIn(number, foe)) {
            if (c.dry) {
                Log("%s DRY: swing %u: %llX skipped (Jin's own blade met him)", ghosthost::kName,
                    number, static_cast<unsigned long long>(foe));
            }
            continue;
        }
        ++tried;
        float anchor[3], apart = 0.0f;
        if (!GhostAnchor(jin, foe, c.anchor, anchor, &apart)) continue;
        Hit hit;
        float plain = 25.0f;
        groundray::BladeHit met;
        const char* why = RayHitOn(jin, ignore, foe, &hit, &plain, anchor, &met);
        const bool guarding = (g_pairOn.load(std::memory_order_relaxed) && ReactingToJin(foe)) ||
                              (g_soloOn.load(std::memory_order_relaxed) && SoloReactingNow(foe));
        const float health = Health(foe);
        hit.amount = ghosthost::EchoAmount(plain, c.echo);
        hit.throughGuard = heavy;
        if (c.dry || why) {
            Log("%s%s: %s %u on %llX, %.1f m from Jin: %s; %s, %.1f damage (%.0f%% of %.1f) "
                "into %.2f health%s",
                ghosthost::kName, c.dry ? " DRY" : "", kind, number, static_cast<unsigned long long>(foe),
                apart / 100.0f, why ? why : "the ray from his ghost reaches him",
                guarding ? (heavy ? "he guards, a heavy swing: through it" : "he guards: blocked")
                         : "not guarding",
                hit.amount, c.echo * 100.0f, plain, health, c.dry ? " (no hit: dry)" : ": no hit");
            continue;
        }
        if (!MakeHit(hit)) {
            Log("%s: %s %u on %llX: the game's hit was NOT made", ghosthost::kName, kind, number,
                static_cast<unsigned long long>(foe));
            continue;
        }
        ++made;
        GhostSparks(met.at, 0.8f);
        float feet[3] = {};
        if (Read(foe + 0x180, feet, sizeof(feet))) {
            GhostShow(jin, g_ghost, i, feet, c, now, "Ghost Host: a ghost strikes");
        }
        Log("%s: %s %u: echo hit on %llX, %.1f m away, %.1f damage into %.2f health%s",
            ghosthost::kName, kind, number, static_cast<unsigned long long>(foe), apart / 100.0f,
            hit.amount, health,
            guarding ? (heavy ? " (he guards: a heavy swing goes through)" : " (he guards: blocked)")
                     : "");
    }
    g_ghost.struckAt = now;
    g_ghost.hits += made;
    if (own) {
        ++g_ghost.strikes;
        g_ghost.ownHits += made;
        if (tried == 0 && !c.dry) {
            Log("%s: the ghosts' own strike %u: no ghosted enemy to strike (%d ghost(s))",
                ghosthost::kName, number, g_ghost.count);
        }
        return;  // free: the cast paid for them
    }
    ++g_ghost.swings;
    if (made > 0) {
        char what[64];
        std::snprintf(what, sizeof(what), "%d echo hit(s) of swing %u", made, number);
        GhostSpend(c, g_ghost, ghosthost::Drain(c, made, 0), what);
    } else if (tried == 0 && !c.dry) {
        Log("%s: swing %u: no ghosted enemy to echo on (%d ghost(s))", ghosthost::kName, number,
            g_ghost.count);
    }
}

void GhostHostStep(uintptr_t jin, uintptr_t ignore, bool dead, uint64_t now) {
    const bool ask = g_ghostAsk.exchange(false, std::memory_order_relaxed);
    if (!ask && !g_ghost.live) return;
    const ghosthost::Config c = GhostConfig();
    const bool may = g_ready.load(std::memory_order_relaxed) && !g_failed.load();
    if (ask) {
        if (!may) {
            Log("%s: cast, but the real hits are not ready (or failed): nothing happens",
                ghosthost::kName);
            jutsu::Refund(jutsu::Spell::GhostHost, "the real hits are not ready");
        } else {
            // A cast (not the toggle's off): its power, for this host.
            if (!g_ghost.live) {
                g_ghostPower = g_ghostAskPower.load(std::memory_order_relaxed);
                if (g_ghostPower != 1.0f) {
                    Log("%s: EMPOWERED (two hands): up to %d ghosts (x%.1f)", ghosthost::kName,
                        jutsu::Empowered(c.most, g_ghostPower, ghosthost::kMostGhosts), g_ghostPower);
                }
            }
            GhostStart(jin, c, now, dead);
        }
    }
    if (!g_ghost.live) return;
    if (now - g_ghost.listedAt >= 1000) {  // newcomers to the fight get a ghost too
        g_ghost.listedAt = now;
        GhostList(c, g_ghost);
    }
    ghostclones::Step(c, jin, g_ghost.foes, g_ghost.count, now);  // "visible": the clones
    // Hits Jin took while it lasts.
    const uint32_t struck = g_jinStruck.load(std::memory_order_relaxed);
    const int taken = static_cast<int>(struck - g_ghost.struckSeen);
    g_ghost.struckSeen = struck;
    if (taken > 0) {
        g_ghost.taken += taken;
        char what[48];
        std::snprintf(what, sizeof(what), "%d hit(s) Jin took", taken);
        GhostSpend(c, g_ghost, ghosthost::Drain(c, 0, taken), what);
    }
    // The player's swings: each that is a cut or a thrust, fast enough, echoes at its end.
    const bool qualified = g_swing.active() && g_swing.peak() >= c.speed &&
                           g_swing.Judge(100.0f, g_run).stroke != swing::Stroke::None;
    const uint32_t echo = g_ghost.echo.Update(g_swing.number(), g_swing.active(), qualified, now);
    if (echo != 0 && jin && ignore && may && !dead && !g_moving.load(std::memory_order_relaxed)) {
        ghostclones::Swing(c, echo);  // "visible": each clone is asked an attack at its enemy
        GhostEcho(jin, ignore, c, echo, false, now);
    } else if (jin && ignore && may && !dead && !g_moving.load(std::memory_order_relaxed) &&
               ghosthost::StrikeDue(c, g_ghost.struckAt, now, g_ghost.count)) {
        // The ghosts' own strike (GhostHost.h `strike`): with no swing of Jin's (his sword may
        // be sheathed), each ghosted enemy is struck by his ghost, seen and heard.
        const uint32_t number = static_cast<uint32_t>(g_ghost.strikes + 1);
        ghostclones::Swing(c, number);
        GhostEcho(jin, ignore, c, number, true, now);
    }
    ghosthost::World w;
    w.down = dead || g_downed.load(std::memory_order_relaxed);
    w.riding = g_mounts.mount() != 0;
    w.cutscene = clockslot::CutsceneNow(now);
    w.menu = clockslot::MenuNow(now);
    w.resolveKnown = GhostResolve(&w.resolve);
    // Ki: the cast may take the last key; it ends when a hit's cost finds Ki empty, not at once.
    if (ki::On() && !g_ghost.emptied) w.resolve = w.resolve > 1.0f ? w.resolve : 1.0f;
    w.free = ki::Free();
    w.foes = g_ghost.count;
    const ghosthost::End end = ghosthost::EndNow(c, w, now - g_ghost.at);
    if (end != ghosthost::End::None) GhostEnd(jin, c, end, now);
}

}  // namespace

void EmptyFlash() { EmptyFlashNow(); }

void SetGhostHost(bool exists, const std::string& text) {
    const ghosthost::Config c = ghosthost::Parse(exists, text);
    ghosthost::Config was;
    {
        std::lock_guard lock(g_ghostLock);
        was = g_ghostConfig;
        g_ghostConfig = c;
    }
    static bool told = false;
    if (!told || was.on != c.on || was.dry != c.dry || was.resolveProbe != c.resolveProbe ||
        was.echo != c.echo || was.time != c.time || was.range != c.range || was.most != c.most ||
        was.cost != c.cost || was.perHit != c.perHit || was.perTaken != c.perTaken ||
        was.speed != c.speed || was.anchor != c.anchor || was.strike != c.strike ||
        was.smoke != c.smoke || was.visible != c.visible ||
        was.visibleProbe != c.visibleProbe || was.attackKey != c.attackKey) {
        told = true;
        Log("%s: ghost_host.txt %s: %s%s%s; echo %.2f of the weapon's damage, %.0f s, within %.0f m, "
            "at most %d ghosts %.0f cm in front of each, cost %.2f, %.2f a hit dealt, %.2f a hit "
            "taken, swings from %.0f cm/s; the ghosts' own strike every %.1f s (0: none), the spirit "
            "smoke at most every %.1f s a ghost (0: none)%s%s%s",
            ghosthost::kName, exists ? "there" : "not there", c.on ? "ON" : "OFF",
            c.dry ? ", DRY (P2: logs, no hits, no Resolve)" : "",
            c.resolveProbe ? ", RESOLVE PROBE (P3)" : "", c.echo, c.time, c.range, c.most,
            c.anchor, c.cost, c.perHit, c.perTaken, c.speed, c.strike, c.smoke,
            c.visible ? "; VISIBLE: real clones of the game's (the echo where none is made)" : "",
            c.visibleProbe ? "; VISIBLE PROBE (read only)" : "",
            c.badLines ? " (some lines not understood)" : "");
        if (c.attackKey) {
            Log("%s: each clone is asked the attack %016llX", ghosthost::kName,
                static_cast<unsigned long long>(c.attackKey));
        }
    }
}

void CastGhostHost(float power) {
    g_ghostAskPower.store(power, std::memory_order_relaxed);
    g_ghostAsk.store(true, std::memory_order_relaxed);
}

bool GhostHostUp() { return g_ghostUp.load(std::memory_order_relaxed); }

void AskChainDash(uintptr_t target, bool sure) {
    g_chainSure.store(sure, std::memory_order_relaxed);
    g_chainAsk.store(target, std::memory_order_relaxed);
}

void CastHachiman(bool spend, float resolve, float power) {
    g_furyPower.store(power, std::memory_order_relaxed);
    g_furySpend.store(spend, std::memory_order_relaxed);
    g_furyResolve.store(resolve, std::memory_order_relaxed);
    g_furyAsk.store(GetTickCount64(), std::memory_order_relaxed);
}

// Genjutsu's stab (Genjutsu.h, GenjutsuGame.cpp), the camera update only: Jin was put behind his
// killer; here the game's own stealth kill is asked at him (the hidden tanto's keys, as the
// lethal tanto's trigger asks it: AskBackstab, Kind::Backstab with the mod's killing hit behind
// it), else the mod's own killing hit through his guard (IaiCut's rays, his health and one more).
std::atomic<uintptr_t> g_genjutsuAsk{0};

void GenjutsuStrikeStep(uintptr_t jin, uintptr_t ignore, bool dead) {
    const uintptr_t target = g_genjutsuAsk.exchange(0, std::memory_order_relaxed);
    if (!target) return;
    const char* tag = genjutsu::kName;
    if (kagekubi::Slowed()) kagekubi::EndSlow("Genjutsu's stab (the game's move plays at 1)");
    if (!jin || dead || !StrikableNow(target)) {
        Log("%s: the stab on %llX NOT made: %s", tag, static_cast<unsigned long long>(target),
            !jin ? "Jin is not found" : dead ? "Jin is down" : "he is dead, down or gone already");
        genjutsu::Struck(target, false, "not made");
        return;
    }
    const float health = Health(target);
    Hit own;
    float plain = 0.0f;
    const char* how = nullptr;
    const char* fail = ignore ? IaiCut(jin, ignore, target, &own, &plain, &how)
                              : "Jin's body is not known";
    if (!fail) {
        own.amount = health + 1.0f;
        own.throughGuard = true;
    }
    const bool canHit = !fail && g_on.load(std::memory_order_relaxed) &&
                        g_ready.load(std::memory_order_relaxed) && !g_failed.load();
    // The game's stealth kill, asked.
    const char* askWhy = nullptr;
    uint64_t yesKey = 0;
    if (!g_moving.load(std::memory_order_relaxed)) {
        const uint64_t now = GetTickCount64();
        uintptr_t holder = 0;
        int32_t moveBefore = gamemove::kMoveStateUnknown;
        if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
            uintptr_t was = 0;
            ReadValue(holder + kAttackTarget, &was);
            if (was != target) WriteTarget(holder + kAttackTarget, target);
            if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) {
                moveBefore = gamemove::kMoveStateUnknown;
            }
        }
        const int64_t action = JinAction(jin);
        const uint64_t moveTick = g_jinMoves.load(std::memory_order_relaxed);
        {
            std::lock_guard guard(g_tantoHoldLock);
            g_assassinBefore = g_tantoHold;
        }
        {
            std::lock_guard guard(g_moveLock);
            g_dive = DiveAsk{};
            g_pendingHit = own;
            g_pendingKnown = canHit;
            g_pendingKills = canHit;
            g_finishTarget.store(target, std::memory_order_relaxed);
            g_moveXAt.store(now, std::memory_order_relaxed);
            g_move.Start(gamemove::Kind::Backstab, now, MoveValue(gamemove::Kind::Backstab, target),
                         action, false, 1.0f, moveBefore);
            g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
            g_moveLanded.store(false, std::memory_order_relaxed);
            g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
            g_moveActed.store(false, std::memory_order_relaxed);
            g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
            g_moveIsMushin.store(false, std::memory_order_relaxed);
            g_moveTanto.store(false, std::memory_order_relaxed);
            g_moveAssassin.store(true, std::memory_order_relaxed);
            g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
            g_moveConfirmed.store(false, std::memory_order_relaxed);
            g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
            g_moving.store(true, std::memory_order_relaxed);
        }
        AskBackstab(jin, target, &askWhy, &yesKey);
        if (yesKey) {
            if (g_jinMoves.load(std::memory_order_relaxed) != moveTick) {
                std::lock_guard guard(g_moveLock);
                g_move.NoteStarted(now);
            }
            Log("%s: the game PLAYS its stealth kill %016llX on %llX from behind (%.1f health; the "
                "mod's killing hit behind it%s)",
                tag, static_cast<unsigned long long>(yesKey), static_cast<unsigned long long>(target),
                health, canHit ? "" : ": NONE, the game's move alone");
            genjutsu::Struck(target, true, "the game's stealth kill");
            return;
        }
        {
            std::lock_guard guard(g_moveLock);
            g_move.Cancel();
            g_moveAssassin.store(false, std::memory_order_relaxed);
            g_moving.store(false, std::memory_order_relaxed);
            g_pendingKnown = false;
            g_pendingKills = false;
        }
    }
    // The mod's own killing hit.
    bool killed = false;
    float before = 0.0f;
    const bool made = canHit && IaiMakeCut(own, plain, plain > 0.0f ? (health + 1.0f) / plain : 1.0f,
                                           800.0f, &killed, &before);
    Log("%s: the game's stealth kill %s (%s): the mod's own killing hit on %llX %s (%.1f into %.1f "
        "health, through his guard, by %s)%s",
        tag, g_moving.load(std::memory_order_relaxed) ? "not asked" : "REFUSED",
        askWhy ? askWhy : g_moving.load(std::memory_order_relaxed) ? "a game move has Jin" : "no to every key",
        static_cast<unsigned long long>(target), made ? "MADE" : "FAILED", own.amount, before,
        how ? how : fail ? fail : "?", killed ? "; he dies" : "");
    genjutsu::Struck(target, made, made ? "the mod's own killing hit" : "nothing landed");
}

// The air assassination (AirAssassin.h, docs/TANTO.md "From the air"), the camera update only: with
// the tanto in the hand, off the ground, the enemy under the landing is chosen (the jump's flight
// is pulled toward him, BigJumpGame.cpp OnAir), the game's own kill from above is asked at him, and
// at the contact the mod's killing hit if the game says no. A stab in the air: Backstab, above.

// The game's kill from above asked at `target` as the lethal tanto's is (Kind::Backstab: watched,
// followed by the view, protected, ended by its own clock; `own` behind it when `canHit`). True:
// it took it. `*why`: why not.
namespace {
bool AskFromAbove(uintptr_t jin, uintptr_t target, const airassassin::Settings& s, const Hit& own,
                  bool canHit, uint64_t now, uint64_t* yesKey, const char** why) {
    *yesKey = 0;
    *why = nullptr;
    if (g_moving.load(std::memory_order_relaxed)) {
        *why = "a game move has the body";
        return false;
    }
    enemydodge::LetGo(target, "a kill of the game's starts on him");
    uintptr_t holder = 0, comp = 0;
    int32_t value = 0;
    if (ReadValue(target + kHolder, &comp) && comp >= 0x10000 &&
        ReadValue(comp + gamemove::kMoveStateOffset, &value)) {
        if ((*why = backstab::PairRefusal(value, backstab::kStateUnread)) != nullptr) return false;
    }
    int32_t moveBefore = gamemove::kMoveStateUnknown;
    if (ReadValue(jin + kHolder, &holder) && holder >= 0x10000) {
        uintptr_t was = 0;
        ReadValue(holder + kAttackTarget, &was);
        if (was != target) WriteTarget(holder + kAttackTarget, target);
        if (!ReadValue(holder + gamemove::kMoveStateOffset, &moveBefore)) {
            moveBefore = gamemove::kMoveStateUnknown;
        }
    }
    const int64_t action = JinAction(jin);
    const uint64_t moveTick = g_jinMoves.load(std::memory_order_relaxed);
    {
        std::lock_guard guard(g_tantoHoldLock);
        g_assassinBefore = g_tantoHold;
    }
    {
        std::lock_guard guard(g_moveLock);
        g_dive = DiveAsk{};
        g_pendingHit = own;
        g_pendingKnown = canHit;
        g_pendingKills = canHit;
        g_finishTarget.store(target, std::memory_order_relaxed);
        g_moveXAt.store(now, std::memory_order_relaxed);
        g_move.Start(gamemove::Kind::Backstab, now, MoveValue(gamemove::Kind::Backstab, target), action,
                     false, 1.0f, moveBefore);
        g_movePulls.store(g_move.profile().pulls, std::memory_order_relaxed);
        g_moveLanded.store(false, std::memory_order_relaxed);
        g_move.SetEndByAction(g_movesFree.load(std::memory_order_relaxed));
        g_moveActed.store(false, std::memory_order_relaxed);
        g_moveIsEndSuffering.store(false, std::memory_order_relaxed);
        g_moveIsMushin.store(false, std::memory_order_relaxed);
        g_moveTanto.store(false, std::memory_order_relaxed);
        g_moveAssassin.store(true, std::memory_order_relaxed);
        g_moveKindNow.store(static_cast<int>(g_move.kind()), std::memory_order_relaxed);
        g_moveConfirmed.store(false, std::memory_order_relaxed);
        g_moveJinHealth.store(g_jinHealth.load(std::memory_order_relaxed), std::memory_order_relaxed);
        g_moving.store(true, std::memory_order_relaxed);
    }
    if (kagekubi::Slowed()) kagekubi::EndSlow("the kill from above (the game's move plays at 1)");
    uint64_t keys[airassassin::kMostKeys] = {};
    const int keyCount = airassassin::KeysFor(s, keys);
    const bool asked = keyCount > 0 && AskBackstab(jin, target, why, yesKey, keys, keyCount);
    if (*yesKey) {
        if (g_jinMoves.load(std::memory_order_relaxed) != moveTick) {
            std::lock_guard guard(g_moveLock);
            g_move.NoteStarted(now);
        }
        return true;
    }
    {
        std::lock_guard guard(g_moveLock);
        g_move.Cancel();
        g_moveAssassin.store(false, std::memory_order_relaxed);
        g_moving.store(false, std::memory_order_relaxed);
        g_pendingKnown = false;
        g_pendingKills = false;
    }
    if (asked) *why = "no to every key";
    return false;
}
}  // namespace

void AirAssassinStep(uintptr_t jin, uintptr_t ignore, bool dead, uint64_t now, float dt, bool ready) {
    TantoFeed feed;
    uint64_t tick = 0;
    {
        std::lock_guard guard(g_tantoLock);
        feed = g_tanto;
        tick = g_tantoTick;
    }
    const airassassin::Settings& s = feed.config.air;
    const bool fresh = tick != 0 && PoseFresh(tick, now);
    airassassin::Image in;
    in.now = now;
    in.dt = dt;
    // Only with the tanto out: its feed says whether the samurai is off the ground.
    in.airborne = fresh && feed.airborne;
    // Not in Mushin's focus or the challenge's slowdown: their own strikes rule there (as Backstab).
    in.armed = fresh && feed.held && feed.config.on && ready && !dead && jin &&
               !g_moving.load(std::memory_order_relaxed) && !mushin::Active() && !challenge::Slowed() &&
               !g_airDash.live();  // the dash has him: its strike is the player's own
    if (!jin || !Read(jin + 0x180, in.at, sizeof(in.at))) {
        g_airFlight = airassassin::Flight{};
        return;
    }
    airassassin::Foe foes[16];
    int n = 0;
    if (s.on && s.land && in.armed && g_airFlight.Near(now)) {
        static debugtools::NearFoe nearby[16];
        const int listed = debugtools::AllFoesNear(nearby, 16, 1500.0f, nullptr);
        for (int i = 0; i < listed; ++i) {
            if (!StrikableNow(nearby[i].who) ||
                !Read(nearby[i].who + 0x180, foes[n].feet, sizeof(foes[n].feet))) {
                continue;
            }
            foes[n].boss = BossForCut(nearby[i].who);
            foes[n++].id = nearby[i].who;
        }
    }
    const airassassin::Decision d = g_airFlight.Update(s, in, foes, n);
    if (d.act == airassassin::Act::None) {
        // Why a fall with the tanto out struck nobody: once a flight, as it ends.
        static bool flew = false;
        if (flew && !g_airFlight.airborne() && !g_airFlight.spent() && feed.held) {
            Log("%s: down again, nobody struck: %s (%d living enemies near; the top %.0f cm over the feet now)",
                airassassin::kName, d.why, n, g_airFlight.top() - in.at[2]);
        }
        flew = g_airFlight.airborne() && feed.held && s.on;
        return;
    }
    const uintptr_t target = static_cast<uintptr_t>(foes[d.foe].id);
    airassassin::Shared& live = airassassin::Live();
    live.x.store(foes[d.foe].feet[0], std::memory_order_relaxed);
    live.y.store(foes[d.foe].feet[1], std::memory_order_relaxed);
    live.z.store(foes[d.foe].feet[2], std::memory_order_relaxed);
    live.accel.store(s.accel, std::memory_order_relaxed);
    live.steerAt.store(now, std::memory_order_release);
    if (d.first) {
        xr::TickPulse(0.25f);
        Log("%s: %llX is under the landing: %.0f cm off it, %.0f cm away on the flat and %.0f under, the fall "
            "%.0f cm/s: pulled toward him",
            airassassin::kName, static_cast<unsigned long long>(target), d.miss, d.flat, d.over,
            g_airFlight.velocity()[2]);
    }
    if (d.act == airassassin::Act::Follow) return;
    // The mod's killing hit, ready behind the ask.
    Hit own;
    float plain = 0.0f;
    const char* how = nullptr;
    const float health = Health(target);
    const char* fail = ignore ? IaiCut(jin, ignore, target, &own, &plain, &how) : "Jin's body is not known";
    if (!fail) {
        own.amount = health + 1.0f;
        own.throughGuard = true;
    }
    uint64_t yesKey = 0;
    const char* why = "asked enough this flight";
    bool yes = false;
    if (g_airFlight.MayAsk()) {
        yes = AskFromAbove(jin, target, s, own, !fail, now, &yesKey, &why);
        g_airFlight.NoteAsk(now);
        Log("%s: ask %d at %llX, %.0f cm away on the flat and %.0f under, after %.0f cm of fall: %s%s%s%016llX",
            airassassin::kName, g_airFlight.asks(), static_cast<unsigned long long>(target), d.flat, d.over,
            d.fallen, yes ? "the game PLAYS its kill from above" : "the game's kill NOT played: ",
            yes ? "" : why ? why : "?", yes ? ", key " : ", first key ",
            static_cast<unsigned long long>(yes ? yesKey : s.keys[0]));
    }
    bool made = false;
    if (!yes && d.act == airassassin::Act::Strike) {
        made = !fail && MakeHit(own);
        if (made) {
            arbiter::NoteHit();
            roommove::NoteFoe(target);
            FeelHit(own.amount, health, target);
        }
        Log("%s: landing on %llX: the mod's own killing hit %s (%.1f into %.1f health, by %s)",
            airassassin::kName, static_cast<unsigned long long>(target), made ? "MADE" : "FAILED",
            own.amount, health, fail ? fail : how ? how : "?");
    }
    if (yes || d.act == airassassin::Act::Strike) {
        g_airFlight.Spend();
        live.steerAt.store(0, std::memory_order_relaxed);
    }
    if (yes || made) {
        live.killAt.store(now, std::memory_order_relaxed);
        if (yes) {
            arbiter::NoteHit();
            xr::HitLanded(1.0f, true);
            KiKill(target, "an assassination from the air");
        }
    }
}

// --- The air dash (AirDash.h, docs/TANTO.md "The air dash"), the camera update only ----------------
namespace {

airdash::Air g_airDashAir;  // this time off the ground

// Something of the world between the samurai's chest and the enemy's (a person is none; nor is what
// stands within 60 cm of the enemy).
bool WorldBetween(uintptr_t jin, uintptr_t ignore, const float me[3], const float feet[3]) {
    const float from[3] = {me[0], me[1], me[2] + 130.0f};
    const float to[3] = {feet[0], feet[1], feet[2] + 110.0f};
    groundray::BladeHit ray;
    uintptr_t parts = 0;
    return ignore && groundray::CastBlade(from, to, ignore, &ray) && !CharacterIn(jin, ray, &parts) &&
           backstab::Distance(ray.at, to) > 60.0f;
}

// The dash's slow motion now, and its first and last line. Each image.
void AirDashSlow(uint64_t now) {
    static float was = 1.0f;
    static uint64_t slowedAt = 0;
    const float scale = g_airDash.Scale(now);
    if (scale == 1.0f && was == 1.0f) return;
    clockslot::WantAirDash(scale);
    if (was == 1.0f) {
        slowedAt = now;
        Log("%s: slowed: the world eases to the slow motion, the samurai and the hands in real time", airdash::kName);
    } else if (scale == 1.0f) {
        Log("%s: back to real time after %llu ms of it (%s)", airdash::kName,
            static_cast<unsigned long long>(now - slowedAt), airdash::EndName(g_airDash.end()));
    }
    was = scale;
}

// The strike by itself, at the one chosen (AirDash.h `auto`): the player's own path from here
// (AirDashStrike), as a stab of the tanto or a cut along the dash. Not made (he cannot be read):
// tried again next image, the player's own blade still counting.
void AirDashAuto(uintptr_t jin, uintptr_t ignore, uintptr_t target, bool tanto, uint64_t now) {
    Hit hit;
    float plain = 0.0f;
    const char* how = nullptr;
    const char* fail = ignore ? IaiCut(jin, ignore, target, &hit, &plain, &how) : "the body is not known";
    float feet[3] = {};
    if (!fail && !Read(target + 0x180, feet, sizeof(feet))) fail = "the enemy is not read";
    static uint64_t said = 0;
    if (fail) {
        if (now - said > 1000) {
            said = now;
            Log("%s: the strike by itself at %llX not made: %s", airdash::kName,
                static_cast<unsigned long long>(target), fail);
        }
        return;
    }
    damage::Landed landed;
    landed.tick = now;
    landed.target = target;
    landed.height = hit.at[2] - feet[2];
    landed.speed = std::fmax(TipSpeed(), 800.0f);
    landed.amount = plain;
    landed.thrust = tanto;
    for (int k = 0; k < 3; ++k) {
        landed.at[k] = hit.at[k];
        landed.move[k] = hit.speed[k];
    }
    Log("%s: no strike of the player's %.2f s after arriving: it strikes by itself (by %s)", airdash::kName,
        static_cast<float>(g_airDash.since(now) - g_airDash.arrivedAfter()) / 1000.0f, how ? how : "?");
    // Between the blades' tracks: the main hand's, as it is in the hand now.
    const bool tantoWas = g_trackTanto;
    const float foreignWas = g_trackForeign;
    g_trackTanto = tanto;
    {
        std::lock_guard guard(g_lock);
        g_trackForeign = g_mainForeign;
    }
    AirDashStrike(jin, target, hit, landed, tanto, false, nullptr, nullptr);
    g_trackTanto = tantoWas;
    g_trackForeign = foreignWas;
}

void AirDashStep(uintptr_t jin, uintptr_t ignore, bool dead, uint64_t now, bool ready) {
    TantoFeed feed;
    uint64_t tick = 0;
    {
        std::lock_guard guard(g_tantoLock);
        feed = g_tanto;
        tick = g_tantoTick;
    }
    const airdash::Settings& s = feed.config.air.dash;
    static airdash::Settings told;
    static bool toldOnce = false;
    if (tick != 0 && (!toldOnce || told != s)) {
        toldOnce = true;
        told = s;
        Log("%s: %s: with the right trigger held in the air, to the enemy looked at (within %.0f deg) or the "
            "nearest ahead, within %.0f m, at %.0f cm/s; %.0f cm in front of them (the tanto %.0f), %.0f over their "
            "feet; the world x%.2f for at most %.1f s; the strike by itself %.2f s after arriving (4: never; "
            "tanto.txt `air dash ...`)",
            airdash::kName, s.on && feed.config.on ? "ON" : "off", s.gaze, s.reach / 100.0f, s.speed, s.stand,
            s.standTanto, s.over, s.slow, s.time, s.autoStrike);
    }
    const bool fresh = tick != 0 && PoseFresh(tick, now);
    airdash::Image in;
    in.now = now;
    in.airborne = fresh && feed.airborne;
    in.trigger = xr::TriggerHeld(1);
    const bool tanto = fresh && feed.held;
    bool blade = tanto;  // the tanto, the katana, or an enemy's weapon
    {
        std::lock_guard guard(g_lock);
        blade = blade || swinggate::Fresh(g_tick, now, 100);
    }
    airdash::Shared& live = airdash::Live();
    const bool usable = s.on && feed.config.on && ready && !dead && jin && blade &&
                        Read(jin + 0x180, in.at, sizeof(in.at));
    in.armed = usable && !g_moving.load(std::memory_order_relaxed) && !Finishing() && !mushin::Active() &&
               !challenge::Slowed() && !kagekubi::Running() && !kagekubi::Slowed() && !g_ownDash.live &&
               !clockslot::CutsceneNow(now) && !clockslot::MenuNow(now);
    g_airDashAir.Update(in.airborne, now);
    // The right trigger in the air with a blade is the dash's alone: not the game's RT
    // (HeadTracking.cpp), not Chi-Homura's hold.
    static bool pressSpent = false;
    if (usable && in.airborne) {
        live.bladeAt.store(now, std::memory_order_relaxed);
        if (in.trigger && !pressSpent) {
            pressSpent = true;
            chihomura::TriggerSpent("the air dash's");
        }
    }
    if (!in.trigger) pressSpent = false;
    float heading = 0.0f;
    const bool headingKnown = Gaze(&heading);
    if (!g_airDash.live()) {
        const bool jump = airdash::InJumpFlight(now);
        if (in.armed && in.trigger && in.airborne &&
            g_airDashAir.Ready(s, now, jump, g_airFlight.velocity()[2])) {
            static debugtools::NearFoe nearby[32];
            airdash::Foe foes[32];
            int n = 0;
            const int listed = debugtools::AllFoesNear(nearby, 32, s.reach, nullptr);
            for (int i = 0; i < listed; ++i) {
                if (!StrikableNow(nearby[i].who) ||
                    !Read(nearby[i].who + 0x180, foes[n].feet, sizeof(foes[n].feet))) {
                    continue;
                }
                foes[n].boss = BossForCut(nearby[i].who);
                foes[n++].id = nearby[i].who;
            }
            airdash::Choice c;
            int walls = 0;
            for (int tries = 0; tries < 4; ++tries) {
                c = airdash::Pick(s, in.at, headingKnown, heading, foes, n);
                if (c.foe < 0 || !WorldBetween(jin, ignore, in.at, foes[c.foe].feet)) break;
                foes[c.foe].blocked = true;
                ++walls;
                c.foe = -1;
            }
            if (c.foe >= 0) {
                const airdash::Foe& f = foes[c.foe];
                g_airDash.Begin(f.id, now, tanto ? s.standTanto : s.stand, s, headingKnown, heading);
                g_airDashAir.Spend();
                live.byFlight.store(0, std::memory_order_relaxed);
                live.byCommit.store(0, std::memory_order_relaxed);
                roommove::NoteFoe(static_cast<uintptr_t>(f.id));
                xr::TickPulse(0.35f);
                Log("%s: chosen: %llX, %s (%.0f deg off the gaze, %.1f m away, %.0f cm under the feet; %d in "
                    "reach, %d behind a wall)%s, with %s",
                    airdash::kName, static_cast<unsigned long long>(f.id),
                    c.gazed        ? "looked at"
                    : headingKnown ? "the nearest ahead"
                                   : "the nearest (no gaze known)",
                    c.off, c.apart / 100.0f, in.at[2] - f.feet[2], c.inReach, walls,
                    f.boss ? ", a boss: no instant kill" : "", tanto ? "the tanto" : "the blade");
                Log("%s: from %s, about %.0f cm/s over the ground in real time", airdash::kName,
                    jump ? "the jump's flight" : "a fall", s.speed);
            } else {
                static uint64_t saidFor = 0;  // once a flight
                if (saidFor != g_airDashAir.flight()) {
                    saidFor = g_airDashAir.flight();
                    Log("%s: the trigger is held in the air, but nobody to dash to: %d listed, %d in reach (%.0f m), "
                        "%d behind a wall, the rest behind the player",
                        airdash::kName, n, c.inReach, s.reach / 100.0f, walls);
                }
            }
        }
    }
    if (g_airDash.live()) {
        const uintptr_t target = static_cast<uintptr_t>(g_airDash.target());
        in.foe = StrikableNow(target) && Read(target + 0x180, in.feet, sizeof(in.feet));
        static uint32_t swings = 0;
        if (g_airDash.since(now) == 0) swings = g_swing.number();
        const airdash::Step step = g_airDash.Update(in);
        if (step.flies) {
            live.x.store(step.to[0], std::memory_order_relaxed);
            live.y.store(step.to[1], std::memory_order_relaxed);
            live.z.store(step.to[2], std::memory_order_relaxed);
            live.gravity.store(s.gravity, std::memory_order_relaxed);
            if (step.began > 0.0f) live.left.store(step.began, std::memory_order_relaxed);
        }
        live.flyAt.store(step.flies ? now : 0, std::memory_order_release);
        airassassin::Live().killAt.store(now, std::memory_order_relaxed);  // no fall damage (LandsSafe)
        if (step.began > 0.0f) {
            Log("%s: a leap of %.2f s to %.0f cm away: at first %.0f cm/s %s, then gravity's (%.0f cm/s2)", airdash::kName,
                step.began, step.left, std::fabs((step.to[2] - in.at[2]) / step.began + 0.5f * s.gravity * step.began),
                (step.to[2] - in.at[2]) / step.began + 0.5f * s.gravity * step.began >= 0.0f ? "up" : "down", s.gravity);
        }
        if (step.arrived) {
            Log("%s: there after %llu ms, %.0f cm from the point%s: the strike is open for %.1f s more",
                airdash::kName, static_cast<unsigned long long>(g_airDash.since(now)), step.left,
                in.airborne ? "" : ", on the ground", s.time - static_cast<float>(g_airDash.since(now)) / 1000.0f);
        }
        if (g_airDash.AutoDue(now) && !BossForCut(target)) {
            AirDashAuto(jin, ignore, target, tanto, now);
        }
        if (step.ended != airdash::End::None) {
            Log("%s: missed %llX after %llu ms: %s (%u swings; %s; moved by the jump's flight in %u updates, by the move "
                "commit in %u)",
                airdash::kName, static_cast<unsigned long long>(target),
                static_cast<unsigned long long>(g_airDash.since(now)), airdash::EndName(step.ended),
                g_swing.number() - swings, g_airDash.arrived() ? "there" : "still on the way",
                live.byFlight.load(std::memory_order_relaxed), live.byCommit.load(std::memory_order_relaxed));
        }
    }
    live.target.store(g_airDash.live() ? g_airDash.target() : 0, std::memory_order_relaxed);
    // The rest of this flight: the gentle rules of a fall do not strike for the player.
    if (g_airDashAir.spent() && in.airborne) g_airFlight.Spend();
    AirDashSlow(now);
}

bool AirDashStrike(uintptr_t jin, uintptr_t target, const Hit& hit, const damage::Landed& landed, bool thrust,
                   bool suffering, const float hilt[3], const float tip[3]) {
    const uint64_t now = GetTickCount64();
    const uint64_t since = g_airDash.since(now);
    const bool boss = BossForCut(target);
    const float before = Health(target);
    airdash::Shared& live = airdash::Live();
    // It connects: real time at once, and nothing pulls him any more.
    g_airDash.Struck(now);
    live.flyAt.store(0, std::memory_order_release);
    airassassin::Live().killAt.store(now, std::memory_order_relaxed);
    Log("%s: struck %llX%s after %llu ms with a %s of %s at %.0f cm/s, %.0f cm over the feet (moved by the jump's "
        "flight in %u updates, by the move commit in %u)",
        airdash::kName, static_cast<unsigned long long>(target),
        target == g_airDash.target() ? "" : " (not the one chosen)", static_cast<unsigned long long>(since),
        thrust ? "stab" : "cut",
        g_trackForeign > 0.0f ? "an enemy's weapon" : g_trackTanto ? "the tanto" : "the katana", landed.speed,
        landed.height, live.byFlight.load(std::memory_order_relaxed), live.byCommit.load(std::memory_order_relaxed));
    AirDashSlow(now);
    if (boss || suffering) {
        Log("%s: %llX is %s: the hit as any other", airdash::kName, static_cast<unsigned long long>(target),
            boss ? "a boss, no instant kill" : "down already");
        return false;
    }
    Hit own = hit;
    own.amount = backstab::KillAmount(hit.amount, before);
    own.throughGuard = true;
    const char* why = nullptr;
    // The owner, bout 373: "give the katana the same assassination air dash the tanto has".
    const bool katana = !g_trackTanto && !g_secondTrack && !(g_trackForeign > 0.0f) && KatanaOwned();
    if (g_trackTanto || katana) {
        // The assassination: the game's own kill from above, as a landing on him asks it.
        tanto::Config config;
        {
            std::lock_guard guard(g_tantoLock);
            config = g_tanto.config;
        }
        // One of the kills from above, never one of the last two ("mix it up", bout 377); then tanto.txt's
        // own keys.
        katanafinish::Context context;
        context.air = true;
        context.brute = FoeOf(target).foe == guardstagger::Foe::Brute;
        int asked = 0;
        const katanafinish::Kill* play =
            PlayKill(airdash::kName, jin, target, own, context,
                     katana ? katanafinish::Blade::Katana : katanafinish::Blade::Tanto, before, 2.0f * before, false, now, &asked);
        uint64_t yesKey = play ? play->key : 0;
        if (play || AskFromAbove(jin, target, config.air, own, true, now, &yesKey, &why)) {
            // Deeper into it (the owner, bout 378: "start a little deeper into the animation so it's more
            // smooth"): the clip's first `skip` s pass at kSkipFactor, for the two of them only.
            const float skip = config.air.dash.skip;
            if (skip > 0.0f) {
                const float hold = skip / airdash::kSkipFactor;
                const int his = mushin::HoldTime(jin, airdash::kSkipFactor, hold);
                const int theirs = his >= 0 ? mushin::HoldTime(target, airdash::kSkipFactor, hold) : -1;
                if (his >= 0 && theirs < 0) mushin::ReleaseTime(his);  // never one without the other
                Log("%s: the clip's first %.2f s in %.2f s (x%.0f on the two of them): %s", airdash::kName, skip, hold,
                    airdash::kSkipFactor, theirs >= 0 ? "held" : "NOT held: from its start");
            }
            Log("%s: the game PLAYS its kill from above on %llX, key %016llX", airdash::kName,
                static_cast<unsigned long long>(target), static_cast<unsigned long long>(yesKey));
            arbiter::NoteHit();
            xr::HitLanded(1.0f, true);
            KiKill(target, "an assassination from the air");
            return true;
        }
        if (katana) Log("%s: the kill from above NOT taken (%s): the katana's finisher", airdash::kName, why ? why : "?");
    }
    if (g_trackTanto) {
        // Its killing hit, below.
    } else if (g_secondTrack || g_trackForeign > 0.0f || !KatanaOwned() ||
               !g_finishers.load(std::memory_order_relaxed)) {
        why = "no game finisher with this blade";
    } else {
        // The finisher, as any killing swing's (Meet): a cut that takes a part off is the
        // player's own; else the game's, by its key only.
        char cut[640];
        if (dismember::Qualifies(BlowOf(own, thrust, landed.speed, true, before, hilt, tip, "a real hit", false, false),
                                 cut, sizeof(cut))) {
            why = "the cut takes a part off: the player's own";
        } else {
            LowerHealth(target, 10.0f);  // so that the game's own attack (a katana's 25) kills, as Meet's
            if (StartMove(gamemove::Kind::Finisher, target, &own, false, true)) {
                {
                    std::lock_guard guard(g_moveLock);
                    g_pendingKills = true;
                }
                Log("%s: the game's finisher on %llX, asked by key", airdash::kName,
                    static_cast<unsigned long long>(target));
                arbiter::NoteHit();
                xr::HitLanded(1.0f, true);
                KiKill(target, "the game's finisher from the air");
                return true;
            }
            why = "the game did not take its finisher by key (no button in the air)";
        }
    }
    const bool made = MakeHit(own);
    Log("%s: the mod's own killing hit on %llX %s (%s; %.1f into %.1f health, through the guard)", airdash::kName,
        static_cast<unsigned long long>(target), made ? "MADE" : "FAILED", why ? why : "?", own.amount, before);
    if (!made) return true;
    arbiter::NoteHit();
    damage::Landed kept = landed;
    kept.amount = own.amount;
    kept.killed = true;
    Remember(kept);
    FeelHit(own.amount, before, target);
    ToDismember(own, thrust, landed.speed, true, before, hilt, tip, "a real hit", false, false);
    return true;
}

}  // namespace

void GenjutsuStrike(uintptr_t target) { g_genjutsuAsk.store(target, std::memory_order_relaxed); }

void NoteJinStruck(float amount) {
    if (amount > 0.0f) g_jinStruck.fetch_add(1, std::memory_order_relaxed);
}

std::atomic<uintptr_t> g_rayIgnore{0};
uintptr_t RayIgnore() { return g_rayIgnore.load(std::memory_order_relaxed); }

void Update(uintptr_t jin, uintptr_t ignore, bool twoHands) {
    g_rayIgnore.store(ignore, std::memory_order_relaxed);
    SayHeldCount(GetTickCount64());  // the attack cooldown's held hits (BlockCooldown.h)
    StaggerStep(jin, ignore);        // guards broken, whole again, recovering (GuardStagger.h)
    shieldstop::Step(jin);           // the shields near him, for the drawn blade (ShieldStop.h)
    bladebody::Step(jin, mushin::Active() ? "Mushin" : MushinStrikeBusy() || g_iai.live ? "a dash cut"
                         : g_airDash.live() ? "the air dash" : nullptr);  // and the bodies (BladeBody.h)
    static LARGE_INTEGER last{};
    LARGE_INTEGER time{}, frequency{};
    QueryPerformanceCounter(&time);
    QueryPerformanceFrequency(&frequency);
    const float dt = static_cast<float>(static_cast<double>(time.QuadPart - last.QuadPart) /
                                        static_cast<double>(frequency.QuadPart));
    last = time;
    if (jin && g_jin.exchange(jin, std::memory_order_relaxed) != jin) {
        g_seen.store(0, std::memory_order_relaxed);  // after a load, for example
        g_followed = 0;
        std::lock_guard sides(g_sidesLock);
        g_hostile.Reset();
    }
    // vr_input.txt `horse_call_direct` / `heal_direct` (DirectAsk.h): the asks waiting.
    ServeDirectAsks(jin);
    if (jin) {
        uintptr_t mount = 0;
        const uintptr_t was = g_mounts.mount();
        ReadValue(jin + animal::kMount, &mount);
        g_mounts.Update(jin, mount);
        if (mount != was && mount) {
            Log("animal hit: Jin rides %llX, his own horse: never hit",
                static_cast<unsigned long long>(mount));
        }
    }
    float health = 1.0f;
    int32_t life = 0;
    const bool healthRead = jin && ReadValue(jin + kHealth, &health);
    const bool lifeRead = jin && ReadValue(jin + gamemove::kLifeState, &life);
    const bool dead = healthRead && gamemove::JinDead(lifeRead, life, health);
    static int32_t lastLife = 0;
    static bool lastNoHealth = false;
    const bool noHealth = healthRead && !(health > 0.0f);
    if (lifeRead && (life != lastLife || noHealth != lastNoHealth)) {
        Log("real hit: Jin's life state %d, health %.1f%s", life, health,
            noHealth && !dead ? " (no health, but not dead: downed, his sword stays)" : "");
    }
    lastLife = lifeRead ? life : lastLife;
    lastNoHealth = noHealth;
    g_jinHealth.store(health, std::memory_order_relaxed);
    g_jinLife.store(life, std::memory_order_relaxed);
    g_jinRead.store((healthRead ? 1 : 0) | (lifeRead ? 2 : 0), std::memory_order_relaxed);
    g_jinReadTick.store(GetTickCount64(), std::memory_order_relaxed);
    const bool downed = healthRead && lifeRead && life == gamemove::kDowned && noHealth;
    if (g_downed.exchange(downed, std::memory_order_relaxed) != downed) {
        Log("real hit: Jin is %s", downed ? "DOWNED: no swings, hits, guards, parries or counters; the game "
                                            "has his body and arms, and his weapons drop (JinDown.h)"
                                          : "no longer downed: his swings and body are the player's again");
    }
    if (g_dead.exchange(dead, std::memory_order_relaxed) != dead) {
        Log("real hit: Jin is %s", dead ? "dead: no hits, and his hands let go" : "alive");
    }
    // Downed or dead (JinDown.h): every step below that strikes, counters or guards for him is
    // shut, as for his death (before 2026-12-11 only his death shut them: a down still swung,
    // parried and countered).
    const bool out = jindown::Down(dead, downed);
    const ULONGLONG now = GetTickCount64();
    // The game's move: did it land, play out, or miss (then the player's own hit)?
    {
        std::lock_guard guard(g_moveLock);
        if (g_move.running()) {
            const uintptr_t target = g_finishTarget.load(std::memory_order_relaxed);
            // X's target (+0x530) stays the swing's enemy until the move lands: written again
            // whenever the game changes it, and logged at the landing or the miss.
            static uint32_t rewrites = 0;
            static uintptr_t gameTarget = 0;  // what the game had put there last
            static uintptr_t keptFor = 0;
            if (keptFor != target) {
                keptFor = target;
                rewrites = 0;
                gameTarget = 0;
            }
            uintptr_t slotHolder = 0, inSlot = 0;
            const bool slotKnown = jin && ReadValue(jin + kHolder, &slotHolder) &&
                                   slotHolder >= 0x10000 &&
                                   ReadValue(slotHolder + kAttackTarget, &inSlot);
            if (slotKnown && g_move.phase() == gamemove::Phase::Waiting && target &&
                inSlot != target && WriteTarget(slotHolder + kAttackTarget, target)) {
                ++rewrites;
                gameTarget = inSlot;
            }
            const int64_t action = JinAction(jin);
            // The end-suffering the game did not offer (FakeAttack refused X's plain attack):
            // let go of X and hand back at once, before his body was ever the game's.
            if (g_move.kind() == gamemove::Kind::EndSuffering &&
                g_move.phase() == gamemove::Phase::Waiting &&
                fakeattack::EndSufferingResult() < 0) {
                input::ReleaseAttack();
                fakeattack::ExpectEndSuffering(0);  // no more refusals: a later X is the player's
                g_move.Cancel();
                g_moving.store(false, std::memory_order_relaxed);
                g_moveLanded.store(false, std::memory_order_relaxed);
                g_missedTarget.store(target, std::memory_order_relaxed);
                g_missedAt.store(now, std::memory_order_relaxed);
                Log("finisher: the game's end-suffering was not offered: X let go, handed back at "
                    "once (step closer to him and swing again)");
                return;
            }
            // The lock break's root (LockBreak.h): the kill move is real once it landed or its
            // enemy is in a pair with Jin; a hit on Jin before that means it never started (bout
            // 364, 14:48:25: the victim's own blow 24 ms after X, Jin's hit reaction taken for the
            // finisher, his guard and blade held off for 1.6 s, then the second blow killed him).
            if (lockbreak::IsKillMove(g_move.kind()) && !g_moveConfirmed.load(std::memory_order_relaxed)) {
                const bool paired = target && ReactingToJin(target);
                if (lockbreak::Confirmed(g_move.phase() == gamemove::Phase::Landed, paired)) {
                    g_moveConfirmed.store(true, std::memory_order_relaxed);
                    Log("finisher: the game's %s on %llX STARTED for real %llu ms after X (%s)",
                        g_move.profile().name, static_cast<unsigned long long>(target),
                        static_cast<unsigned long long>(now >= g_move.startedAt() ? now - g_move.startedAt() : 0),
                        paired ? "he is in a pair with Jin" : "its blow landed");
                } else if (healthRead &&
                           lockbreak::HitBeforeStart(g_move.phase() == gamemove::Phase::Waiting, false,
                                                     g_moveJinHealth.load(std::memory_order_relaxed),
                                                     health)) {
                    const char* name = g_move.profile().name;
                    const gamemove::Kind kind = g_move.kind();
                    const float healthAtX = g_moveJinHealth.load(std::memory_order_relaxed);
                    const uint64_t since = now >= g_move.startedAt() ? now - g_move.startedAt() : 0;
                    g_move.Cancel();
                    g_moving.store(false, std::memory_order_relaxed);
                    g_moveLanded.store(false, std::memory_order_relaxed);
                    g_dive.on = false;
                    if (kind == gamemove::Kind::EndSuffering) {
                        input::ReleaseAttack();
                        fakeattack::ExpectEndSuffering(0);
                    }
                    // The swing that asked for it did reach him: the player's own hit, as when X
                    // starts nothing; never into a pair of his (bout 23: a hit made in a paired
                    // move, then a crash).
                    const float left = target ? Health(target) : 0.0f;
                    uintptr_t targetComp = 0;
                    int32_t targetPair = 0;
                    const bool unpaired = target && ReadValue(target + kHolder, &targetComp) &&
                                          targetComp >= 0x10000 &&
                                          ReadValue(targetComp + 0x10B0, &targetPair) && targetPair == -1;
                    bool made = false;
                    if (g_pendingKnown && unpaired && left > 0.0f && LifeOf(target) == 0) {
                        made = MakeHit(g_pendingHit);
                        if (made) {
                            g_followed = target;
                            g_followedKind = nullptr;
                            g_before = left;
                            g_followTick = now;
                        }
                    }
                    Log("finisher: the game's %s on %llX did NOT start: Jin was hit %llu ms after X, "
                        "before it landed (health %.1f -> %.1f; his hit reaction is not the move): "
                        "handed back at once (his guard, blade and view stay his, no rescue wave); "
                        "the player's hit %s",
                        name, static_cast<unsigned long long>(target),
                        static_cast<unsigned long long>(since), static_cast<double>(healthAtX),
                        static_cast<double>(health),
                        made              ? "is made"
                        : !g_pendingKnown ? "none known"
                        : !unpaired       ? "NOT made (he is in a pair)"
                                          : "NOT made (he is down or gone)");
                }
            }
            // Jin's own melee move: its end with nothing landed is the move's miss (GameMove.h
            // kMoveOverMs), not 1.6 s later.
            int32_t jinMove = gamemove::kMoveStateUnknown;
            if (!slotKnown || !ReadValue(slotHolder + gamemove::kMoveStateOffset, &jinMove)) {
                jinMove = gamemove::kMoveStateUnknown;
            }
            // The dive: Jin's move began after its ask (NoteJinMoveStart): it started.
            if (g_dive.on && !g_dive.started &&
                g_jinMoves.load(std::memory_order_relaxed) != g_dive.moveTick) {
                g_dive.started = true;
                g_dive.startedKey = g_jinMoveKey.load(std::memory_order_relaxed);
                g_dive.startedAt = g_jinMoveTarget.load(std::memory_order_relaxed);
                g_move.NoteStarted(now);
                char when[160] = "";
                if (g_dive.window) {
                    std::snprintf(when, sizeof(when),
                                  "; in the counter window, the slow motion %s%llu ms; Jin's "
                                  "action %lld at the first ask, %lld now",
                                  g_dive.slowEndedAt ? "over for " : "on, ",
                                  static_cast<unsigned long long>(
                                      g_dive.slowEndedAt ? now - g_dive.slowEndedAt : 0),
                                  static_cast<long long>(g_dive.actionFirst),
                                  static_cast<long long>(action));
                }
                Log("%s: the dive STARTED %llu ms after its first ask (%d ask(s), the game said "
                    "yes to reason %d%s, time scale %.2f at the yes%s): Jin's move %016llX at "
                    "%llX%s",
                    g_dive.who ? g_dive.who : mushin::kName,
                    static_cast<unsigned long long>(now - g_dive.firstAt), g_dive.asks,
                    g_dive.yesReason,
                    g_dive.yesReason == mushin::kDiveReason        ? " (by its key)"
                    : g_dive.yesReason == mushin::kDiveReasonDodge ? " (the counter window's)"
                                                                   : " (none seen)",
                    g_dive.yesScale, when, static_cast<unsigned long long>(g_dive.startedKey),
                    static_cast<unsigned long long>(g_dive.startedAt),
                    g_dive.startedKey == mushin::kDiveMove ? " (the dash strike's own)"
                    : mushin::DiveRow(g_dive.startedKey)
                        ? " (another row of the dive's ability: the game's own dodge counter)"
                    : g_dive.startedAt == target ? " (another move, at him)"
                                                 : " (another move)");
            }
            // The game's own hit by Jin since X (or the dive's ask): the move landed, whatever
            // it did to his health (GameMove.h GameOwnHit). On another enemy: said, not counted.
            bool gameHit = false;
            {
                const uint64_t hitAt = g_gameHitTick.load(std::memory_order_relaxed);
                const uintptr_t hitOn = g_gameHitTarget.load(std::memory_order_relaxed);
                static uint64_t toldOther = 0;
                if (hitAt && hitAt >= g_move.startedAt() && g_move.phase() == gamemove::Phase::Waiting) {
                    if (hitOn == target) {
                        gameHit = true;
                    } else if (toldOther != hitAt) {
                        toldOther = hitAt;
                        Log("finisher: the game's %s hit %llX, not its enemy %llX (not counted as "
                            "its landing)",
                            g_move.profile().name, static_cast<unsigned long long>(hitOn),
                            static_cast<unsigned long long>(target));
                    }
                }
            }
            // After it lands: what gives the body back before its time (GameMove.h AfterLanding).
            gamemove::AfterLanding after;
            {
                static uint32_t strokes = 0;
                static uint64_t strokeAt = 0, stickSince = 0;
                const uint32_t strokesNow = arbiter::HandStrokes();
                const uint64_t in = g_move.sinceLanded(now);
                if (!in) strokeAt = 0;
                if (strokesNow != strokes) {
                    strokes = strokesNow;
                    strokeAt = in;
                }
                int rest = 0, touch = 0;
                float stick = 0.0f;
                if (!xr::LeftThumbSensors(&rest, &touch, &stick) || !(stick >= 0.6f)) {
                    stickSince = 0;
                } else if (!stickSince) {
                    stickSince = now;
                }
                const KillRun& run = g_killRun;
                if (in && run.target == target && !run.full && run.thing) {
                    const uint64_t move = KatanaMoveKey(run.thing);
                    after.weaponOver = move != 0 && run.move == run.key && move != run.key;
                    after.weaponOver = after.weaponOver || (run.move != 0 && run.move != run.key && run.seen);
                }
                const katanafinish::Settings words = TwoHandSettings();
                after.wants = in && !(run.target == target && run.full) &&
                              gamemove::WantsControl(in, strokeAt, stickSince ? now - stickSince : 0,
                                                     static_cast<uint32_t>(words.release * 1000.0f),
                                                     static_cast<uint32_t>(words.releaseStick * 1000.0f));
            }
            const gamemove::Event event = g_move.Update(now, MoveValue(g_move.kind(), target),
                                                        action, jinMove, gameHit, after);
            if (g_move.actionAfter() >= 0 || fakeattack::EndSufferingResult() > 0) {
                g_moveActed.store(true, std::memory_order_relaxed);
            }
            const char* name = g_move.profile().name;
            // Every change of Jin's action in the move, to see where the game's move ends.
            static int64_t seenAction = gamemove::kUnknown;
            static uintptr_t seenTarget = 0;
            if (seenTarget != target) {
                seenTarget = target;
                seenAction = action;
            } else if (action != seenAction && action != gamemove::kUnknown) {
                Log("finisher: Jin's action %lld in the game's %s (%s)",
                    static_cast<long long>(action), name,
                    event == gamemove::Event::Done      ? "at its end"
                    : event == gamemove::Event::Landed  ? "as it landed"
                    : g_move.phase() == gamemove::Phase::Landed ? "after it landed"
                                                                : "before it landed");
                seenAction = action;
            }
            if ((event == gamemove::Event::Landed || event == gamemove::Event::Missed ||
                 event == gamemove::Event::NotStarted) &&
                (rewrites > 0 || event != gamemove::Event::Landed || (slotKnown && inSlot != target))) {
                Log("finisher: X's target at the %s: %llX (the swing's enemy %llX); the game changed "
                    "it %u times, last to %llX, and it was written back",
                    event == gamemove::Event::Landed ? "landing" : "miss",
                    static_cast<unsigned long long>(slotKnown ? inSlot : 0),
                    static_cast<unsigned long long>(target), rewrites,
                    static_cast<unsigned long long>(gameTarget));
            }
            if (event == gamemove::Event::Landed) {
                g_moveLanded.store(true, std::memory_order_relaxed);
                Log("finisher: the game's %s landed %llu ms after X (%.2f health left, life "
                    "state %d; Jin's action changed %lld ms after X)%s",
                    name, static_cast<unsigned long long>(g_move.landedAfter()), Health(target),
                    LifeOf(target), static_cast<long long>(g_move.actionAfter()),
                    g_move.landedByHit() ? ": the game's own hit on him (his health did not fall)"
                                         : "");
            } else if (event == gamemove::Event::Missed ||
                       event == gamemove::Event::NotStarted) {
                g_missedTarget.store(target, std::memory_order_relaxed);
                g_missedAt.store(now, std::memory_order_relaxed);
                // Handed back at once: the pull and the game's hold on his body end here.
                char why[192];
                if (event == gamemove::Event::NotStarted && g_move.waitsForNote() &&
                    g_dive.on) {
                    std::snprintf(why, sizeof(why),
                                  "its asks through the counter window started nothing in "
                                  "%llu ms (Jin's action %lld at the first ask, %lld now)",
                                  static_cast<unsigned long long>(now - g_dive.firstAt),
                                  static_cast<long long>(g_dive.actionFirst),
                                  static_cast<long long>(JinAction(jin)));
                } else if (event == gamemove::Event::NotStarted) {
                    std::snprintf(why, sizeof(why),
                                  "%s started nothing in %u ms (Jin's action is still %lld)",
                                  gamemove::AskedByKey(g_move.kind()) ? "its ask" : "X",
                                  g_move.profile().startMs, static_cast<long long>(JinAction(jin)));
                } else if (g_move.missedByJinsMove()) {
                    std::snprintf(why, sizeof(why),
                                  "it did not land: Jin's own move ended %llu ms after X (his "
                                  "action changed %lld ms after X)",
                                  static_cast<unsigned long long>(g_move.jinsMoveEndedAfter()),
                                  static_cast<long long>(g_move.actionAfter()));
                } else {
                    std::snprintf(why, sizeof(why),
                                  "it did not land (Jin's action changed %lld ms after X)",
                                  static_cast<long long>(g_move.actionAfter()));
                }
                // A move that started is the game's: no hit of the player's into the middle of
                // it (bout 23: a hit made in a paired move, then a crash).
                const bool started = g_move.actionAfter() >= 0;
                if (!started && g_move.kind() == gamemove::Kind::TantoImpale) {
                    // The tanto impale's dive never started (TantoImpale.h AfterRefusal): X while
                    // the game's slow motion lasts (the parry's counter, or the dodge's dash
                    // strike), the tanto kept in the hand and, with `fallback own`, the mod's
                    // own strike behind it; after the slow motion, the mod's own counter strike
                    // within reach (`own`), else nothing.
                    const tantoimpale::Config tc = TantoImpaleConfig();
                    const defense::After after = tantoimpale::AfterRefusal(
                        tc, blockhit::SlowMotion(), FlatApart(jin, target));
                    const bool x = after == defense::After::PressX;
                    if (x) {
                        g_diveFallbackKind.store(
                            static_cast<int>(g_tantoAskDodge ? gamemove::Kind::DodgeDash
                                                             : gamemove::Kind::Counter),
                            std::memory_order_relaxed);
                        g_diveFallbackTanto.store(true, std::memory_order_relaxed);
                        g_diveFallbackOwn.store(tc.fallback == defense::Fallback::Own,
                                                std::memory_order_relaxed);
                        g_diveFallback.store(target, std::memory_order_relaxed);
                    } else if (after == defense::After::OwnStrike) {
                        g_tantoOwnStrike.store(target, std::memory_order_relaxed);
                    }
                    Log("%s: the dive: %s (%d ask(s), the game said %s; the katana's move was "
                        "%016llX at the first): %s",
                        tantoimpale::kName, why, g_dive.asks,
                        g_dive.yesReason == mushin::kDiveReason        ? "yes to reason 123"
                        : g_dive.yesReason == mushin::kDiveReasonDodge ? "yes to reason 117"
                                                                       : "no to reasons 123 and 117",
                        static_cast<unsigned long long>(g_dive.katanaMove),
                        x ? (g_tantoAskDodge ? "X instead, in the slow motion (the dodge's dash "
                                               "strike), the tanto kept in the hand"
                                             : "X instead, in the slow motion (the parry's own "
                                               "counter), the tanto kept in the hand")
                        : after == defense::After::OwnStrike
                            ? "the mod's own counter strike (the slow motion is over)"
                            : "nothing more (the slow motion is over, or he is out of reach)");
                } else if (!started && g_move.kind() == gamemove::Kind::MushinDive) {
                    g_diveFallbackKind.store(static_cast<int>(gamemove::Kind::Mushin),
                                             std::memory_order_relaxed);
                    // The game refused the dive (nothing started): X now, the old way, with the
                    // same fallback hit (after the lock: StartMove takes it).
                    g_diveFallback.store(target, std::memory_order_relaxed);
                    Log("%s: the dive: %s (%d ask(s), the game said %s; the katana's move was "
                        "%016llX at the first): X instead (on an unaware enemy the press goes to "
                        "the katana: the game's assassinations are the tanto's)",
                        g_dive.who ? g_dive.who : mushin::kName, why, g_dive.asks,
                        g_dive.yesReason == mushin::kDiveReason        ? "yes to reason 123"
                        : g_dive.yesReason == mushin::kDiveReasonDodge ? "yes to reason 117"
                                                                       : "no to reasons 123 and 117",
                        static_cast<unsigned long long>(g_dive.katanaMove));
                } else if (gamemove::LateHitAfterMiss(g_move.kind(), started, g_pendingKnown)) {
                    const uint64_t wait = g_move.missedByJinsMove() ? 0 : 400;
                    g_lateHitAt.store(now + wait, std::memory_order_relaxed);
                    g_lateHitWho = name;
                    Log("finisher: the game's %s: %s: handed back; it always lands: the player's "
                        "hit in %llu ms, once Jin's move is over%s",
                        name, why, static_cast<unsigned long long>(wait),
                        g_pendingKills ? " (a kill)" : "");
                } else if (started) {
                    Log("finisher: the game's %s: %s: handed back, no hit of the player's (the "
                        "game's move had started)",
                        name, why);
                } else if (g_pendingKnown && Health(target) > 0.0f && MakeHit(g_pendingHit)) {
                    g_followed = target;  // its health a moment after this hit, not the swing
                    g_followedKind = nullptr;
                    g_before = Health(target);
                    g_followTick = now;
                    Log("finisher: the game's %s: %s: handed back, the player's hit is made",
                        name, why);
                } else {
                    Log("finisher: the game's %s: %s: handed back", name, why);
                }
            }
            if (event == gamemove::Event::Done) {
                Log("finisher: the game's %s ended %s, %llu ms after X, %llu after it landed", name,
                    gamemove::EndedByText(g_move.endedBy()),
                    static_cast<unsigned long long>(now - g_move.startedAt()),
                    static_cast<unsigned long long>(
                        g_move.landedAfter() ? now - g_move.startedAt() - g_move.landedAfter() : 0));
                seenTarget = 0;
                // Mushin's strike landed but left him standing when it was meant to kill (his
                // guard took the game's hit, or it did less than planned): the player's hit now,
                // so that it always lands (only a fallback: the game's hit normally kills).
                if ((gamemove::IsMushin(g_move.kind()) ||
                     g_move.kind() == gamemove::Kind::Backstab) &&
                    g_pendingKnown && g_pendingKills &&
                    g_move.landedAfter() > 0 && Health(target) > 0.0f && LifeOf(target) == 0) {
                    g_lateHitAt.store(now, std::memory_order_relaxed);
                    g_lateHitWho = nullptr;  // Mushin's
                    Log("%s: the game's %s landed but left %llX standing (%.2f health): the "
                        "player's hit now",
                        mushin::kName, name, static_cast<unsigned long long>(target),
                        Health(target));
                }
            } else if (event != gamemove::Event::Nothing && event != gamemove::Event::Landed) {
                seenTarget = 0;
            }
            if (!g_move.running()) {
                g_moving.store(false, std::memory_order_relaxed);
                g_moveLanded.store(false, std::memory_order_relaxed);
                g_dive.on = false;
            }
        }
    }
    // The dive: asked again while nothing started, as the game asks its own each frame until
    // Jin can start it. For 200 ms (Mushin.h AskDiveAgain); in a counter window (the dodge
    // counter's, StartDive's `window`) on every image while the slow motion lasts and a little
    // after (AskDiveInWindow), then X (GiveUpStart). Outside the lock (the game's code runs).
    if (g_dive.on && !g_dive.gaveUp && g_moving.load(std::memory_order_relaxed) && jin &&
        g_jinMoves.load(std::memory_order_relaxed) == g_dive.moveTick) {
        bool again = false;
        if (g_dive.window) {
            const bool slow = blockhit::SlowMotion();
            if (!slow && !g_dive.slowEndedAt) {
                g_dive.slowEndedAt = now;
            }
            again = mushin::AskDiveInWindow(now - g_dive.firstAt, g_dive.asks, g_dive.started,
                                            slow, slow ? 0 : now - g_dive.slowEndedAt);
            if (!again && !g_dive.started) {
                g_dive.gaveUp = true;
                {
                    std::lock_guard guard(g_moveLock);
                    g_move.GiveUpStart();  // its next update says NotStarted: X
                }
                Log("%s: the dive's asks are over: %d ask(s) in %llu ms (the game said %s), the "
                    "slow motion %s; Jin's action %lld at the first ask, %lld now",
                    g_dive.who, g_dive.asks, static_cast<unsigned long long>(now - g_dive.firstAt),
                    g_dive.yesReason ? "yes, but nothing started" : "no to every one",
                    slow ? "still on" : "over", static_cast<long long>(g_dive.actionFirst),
                    static_cast<long long>(JinAction(jin)));
            }
        } else {
            again = mushin::AskDiveAgain(now - g_dive.firstAt, g_dive.asks, g_dive.started);
        }
        const char* why = nullptr;
        bool yes = false;
        int yesReason = 0;
        if (!again) {
            // nothing more to ask
        } else if (AskDive(jin, g_dive.target, g_dive.key, &why, &yes, &yesReason)) {
            ++g_dive.asks;
            g_dive.askedOk = g_dive.askedOk || yes;
            g_dive.yesReason = g_dive.yesReason ? g_dive.yesReason : yesReason;
            if (yes && !g_dive.yesAt) {
                g_dive.yesAt = now;
                g_dive.yesScale = blockhit::GameTimeScale();
            }
        } else {
            g_dive.asks = mushin::kDiveWindowMostAsks;  // no more: it fails as it is
            Log("%s: the dive could not be asked again: %s", g_dive.who ? g_dive.who : mushin::kName,
                why ? why : "?");
        }
    }
    // Mushin's dive that the game never started: X on him now (the old strike), the same
    // fallback hit behind it.
    if (const uintptr_t target = g_diveFallback.exchange(0, std::memory_order_relaxed);
        target && jin && !out && !g_moving.load(std::memory_order_relaxed)) {
        Hit fallback;
        bool known = false, kills = false;
        {
            std::lock_guard guard(g_moveLock);
            fallback = g_pendingHit;
            known = g_pendingKnown;
            kills = g_pendingKills;
        }
        const auto kind =
            static_cast<gamemove::Kind>(g_diveFallbackKind.load(std::memory_order_relaxed));
        const bool tantoX = g_diveFallbackTanto.exchange(false, std::memory_order_relaxed);
        const bool own = g_diveFallbackOwn.exchange(false, std::memory_order_relaxed);
        if (Strikable(target) && (tantoX || kind == gamemove::Kind::Counter)) {
            // The tanto impale's: the parry's counter (or the dodge's dash strike) by X, the tanto
            // kept in the hand; with `fallback own` the mod's own strike behind it, made if the X
            // starts nothing (DefenseEvents.h AfterRefusal).
            const char* ownWhy = "";
            if (own && ignore) {
                Hit cut;
                float plain = 0.0f;
                const char* how = nullptr;
                if (const char* fail = IaiCut(jin, ignore, target, &cut, &plain, &how)) {
                    ownWhy = fail;
                } else {
                    cut.amount = iai::HitAmount(plain, Health(target), TantoImpaleConfig().damage);
                    cut.throughGuard = true;
                    fallback = cut;
                    known = true;
                    ownWhy = "the mod's own strike behind it";
                }
            }
            if (StartMove(kind, target, known ? &fallback : nullptr, false)) {
                g_moveTanto.store(true, std::memory_order_relaxed);
                Log("%s: X pressed at %llX (%s)%s%s", tantoimpale::kName,
                    static_cast<unsigned long long>(target),
                    kind == gamemove::Kind::DodgeDash ? "the dodge's dash strike"
                                                      : "the parry's counter",
                    *ownWhy ? "; " : "", ownWhy);
            }
        } else if (Strikable(target)) {
            StartMove(gamemove::Kind::Mushin, target, known ? &fallback : nullptr, false);
            std::lock_guard guard(g_moveLock);
            g_pendingKills = kills;
        }
    }
    // The tanto's own counter strike, its dive refused after the slow motion (TantoImpale.h
    // AfterRefusal).
    if (const uintptr_t target = g_tantoOwnStrike.exchange(0, std::memory_order_relaxed);
        target && jin && !out && !g_moving.load(std::memory_order_relaxed) && StrikableNow(target)) {
        TantoOwnStrike(jin, ignore, target, TantoImpaleConfig().damage,
                       "its dive refused, the slow motion over");
    }
    // Mushin: a strike that missed after Jin's move began lands now (g_lateHitAt).
    if (const uint64_t at = g_lateHitAt.load(std::memory_order_relaxed); at && now >= at &&
        !g_moving.load(std::memory_order_relaxed)) {
        g_lateHitAt.store(0, std::memory_order_relaxed);
        std::lock_guard guard(g_moveLock);
        const uintptr_t target = g_pendingHit.target;
        const float left = target ? Health(target) : 0.0f;
        if (g_pendingKnown && left > 0.0f) {
            if (g_pendingKills && g_pendingHit.amount <= left) {
                g_pendingHit.amount = left + 1.0f;
            }
            const bool made = MakeHit(g_pendingHit);
            Log("%s: the strike's hit on %llX made late (%.1f into %.2f health)%s",
                g_lateHitWho ? g_lateHitWho : mushin::kName,
                static_cast<unsigned long long>(target), g_pendingHit.amount, left,
                made ? "" : ": FAILED");
            if (made) {
                g_followed = target;  // its health a moment after this hit
                g_followedKind = nullptr;
                g_before = left;
                g_followTick = now;
            }
        }
    }
    // Mushin: the draw-cut chose an enemy in front for the dash (MushinGame.h).
    if (const uintptr_t target = mushin::TakeDashTarget();
        target && jin && ignore && !out && g_on.load(std::memory_order_relaxed) &&
        g_ready.load(std::memory_order_relaxed) && !g_failed.load() &&
        !g_moving.load(std::memory_order_relaxed)) {
        DashStrike(jin, ignore, target);
    }
    // The challenge's chain-slash: a link asked starts Mushin's own dash (below).
    ChainDashStep(jin, ignore, out,
                  g_on.load(std::memory_order_relaxed) && g_ready.load(std::memory_order_relaxed) &&
                      !g_failed.load());
    // Mushin's own dash (after bout 220): the pull, and the mod's hit as Jin arrives.
    OwnDashStep(jin, ignore, out, now);
    // Hachiman's Fury (Hachiman.h): a hand sign's chain of dash-cuts (or the game's flurry).
    HachimanStep(jin, ignore, out, now);
    // Genjutsu (GenjutsuGame.h): the stab behind the killer after the swap.
    GenjutsuStrikeStep(jin, ignore, out);
    // The air dash (AirDash.h), before the gentler rules of a fall, which wait while it runs.
    AirDashStep(jin, ignore, out, now,
                g_on.load(std::memory_order_relaxed) && g_ready.load(std::memory_order_relaxed) &&
                    !g_failed.load());
    // The tanto from the air (AirAssassin.h): the landing's target, the game's kill, or the mod's.
    AirAssassinStep(jin, ignore, out, now, dt,
                    g_on.load(std::memory_order_relaxed) && g_ready.load(std::memory_order_relaxed) &&
                        !g_failed.load());
    TwoHandStep(jin, now, out, twoHands);  // the two-hand finishers (KatanaFinish.h)
    // The Iai Flash (IaiGame.h): the game's counter asked at him, followed; the fallback hit.
    IaiStep(jin, ignore, out, now,
            g_on.load(std::memory_order_relaxed) && g_ready.load(std::memory_order_relaxed) &&
                !g_failed.load());
    EndMushinDash(now);
    // Kage-Kubi (KageKubiGame.h): the blink to the pose job's target, then the game's cut.
    KageStep(jin, ignore, out, now,
             g_ready.load(std::memory_order_relaxed) && !g_failed.load());
    // Ghost Host (GhostHost.h): the cast, the echo of each swing, the drain and the end.
    GhostHostStep(jin, ignore, out, now);
    // Kemuri (JutsuGame.h): the smoke a hand sign asked for, at Jin's feet.
    jutsu::GameStep(jin, out, now);
    float model[swing::kPoints][3], world[swing::kPoints][3];
    bool known = false;
    {
        std::lock_guard guard(g_lock);
        known = swinggate::Fresh(g_tick, now, 100);  // ShowBlade's thread may be ahead
        std::memcpy(model, g_model, sizeof(model));
        std::memcpy(world, g_world, sizeof(world));
        g_trackTanto = g_mainTanto;
        g_trackForeign = g_mainForeign;
        g_trackShares = g_mainShares;
    }
    // tanto_impale.txt (TantoImpale.h): the parry window's life, and the probe's lines.
    TantoImpaleWatch(jin, now);
    ParryOwnWatch(now);  // parry_counter (ParryCounter.h): the katana's own counter window
    TallySay(GetTickCount64());
    // The second hand's blade (dual_wield.txt, SetSecondBlade).
    float model2[swing::kPoints][3], world2[swing::kPoints][3];
    bool known2 = false, tanto2 = false;
    float foreign2 = 0.0f;
    foreignweapon::Shares shares2;
    {
        std::lock_guard guard(g_secondLock);
        known2 = swinggate::Fresh(g_tick2, now, 100);
        std::memcpy(model2, g_model2, sizeof(model2));
        std::memcpy(world2, g_world2, sizeof(world2));
        tanto2 = g_secondTanto;
        foreign2 = g_secondForeign;
        shares2 = g_secondShares;
    }
    g_twoHands = twoHands;
    // In the game's finisher or counter, no guard of the blade's: an LB press then turned
    // the game's attack into a block (2026-12-02: LB 0.13 s after X, with both hands on the
    // sword), so the player seemed to keep the move from the game.
    const bool blade = known && !out && !Finishing();
    {
        // A held scabbard guards too (scabbard.txt), and hits (BluntUpdate).
        ScabbardFeed held;
        bool fresh = false;
        {
            std::lock_guard guard(g_scabbardLock);
            held = g_scabbard;
            fresh = g_scabbardTick != 0 && PoseFresh(g_scabbardTick, now);
        }
        const bool guards = fresh && held.held && !out && !Finishing() &&
                            scabbard::Blocks(held.config);
        // A blade in the other hand guards as a blade, with its own swing (dual_wield.txt);
        // the hand that holds it holds no scabbard.
        const bool second = known2 && !out && !Finishing();
        if (second) {
            blockhit::SetHeldGuard(world2[0], world2[swing::kPoints - 1], true);
        } else {
            blockhit::SetHeldGuard(guards ? held.from : nullptr, guards ? held.to : nullptr);
        }
        BluntUpdate(jin, ignore,
                    !out && !Finishing() && g_on.load(std::memory_order_relaxed) &&
                        g_ready.load(std::memory_order_relaxed) && !g_failed.load(),
                    dt);
        // The bare hands (hand_to_hand.txt, Unarmed.h): the forearms guard, the fists punch.
        FistFeed fists;
        bool fistsFresh = false;
        {
            std::lock_guard guard(g_fistLock);
            fists = g_fists;
            fistsFresh = g_fistTick != 0 && PoseFresh(g_fistTick, now);
        }
        blockhit::ArmGuards arms;
        arms.on = fistsFresh && !out && !Finishing() && unarmed::Guards(fists.config);
        // Why it is not, for the log: the game's finisher or move has his arms (the live log of
        // 2026-12-11: every "off" came at a finisher, a menu, or Jin downed), no pose of his arms
        // (a menu, a cutscene), or the file.
        arms.offWhy = !unarmed::Guards(fists.config) ? " (hand_to_hand.txt: noguard, or the file is "
                                                       "not there)"
                      : out                         ? " (Jin is down)"
                      : Finishing()                  ? " (a game's move has his arms: a finisher, "
                                                       "a counter, a grab)"
                      : !fistsFresh                  ? " (no fresh pose of his arms: a menu, a "
                                                       "cutscene)"
                                                     : nullptr;
        arms.reach = fists.config.reach;
        arms.soft = fists.config.soft;
        arms.perfect = fists.config.perfect;
        for (int side = 0; side < 2; ++side) {
            arms.known[side] = fists.arm[side];
            arms.guards[side] = fists.arm[side] && fists.guards[side];
            arms.place[side] = fists.place[side];
            arms.mayParry[side] = fists.mayParry[side];
            std::memcpy(arms.from[side], fists.forearm[side][0], sizeof(arms.from[side]));
            std::memcpy(arms.to[side], fists.forearm[side][1], sizeof(arms.to[side]));
        }
        std::memcpy(arms.root, fists.root, sizeof(arms.root));
        arms.katanaDrawn = fists.katanaDrawn;
        // A held shield (ShieldGuard.h, 2026-12-12): its hand's guard is the shield's, whatever
        // hand_to_hand.txt says of the forearms; the other forearm keeps its own.
        for (int s = 0; s < 2; ++s) {
            ShieldFeed shield;
            bool shieldFresh = false;
            {
                std::lock_guard guard(g_shieldLock);
                shield = g_shield[s];
                shieldFresh = g_shieldTick[s] != 0 && PoseFresh(g_shieldTick[s], now);
            }
            if (shieldFresh && shield.side == s && !out && !Finishing()) {
                if (!arms.on) {
                    for (int side = 0; side < 2; ++side) {
                        arms.guards[side] = false;  // the forearms' guard is off: only the shield
                    }
                    arms.on = true;
                    arms.offWhy = nullptr;
                }
                arms.known[s] = true;
                arms.guards[s] = shieldguard::Guards(true, arms.guards[s]);
                arms.mayParry[s] = true;  // swung into the attack, a shield parries
                arms.shield[s] = true;
                arms.shieldReach[s] = shield.radius;
                arms.shieldName[s] = shield.name;
                std::memcpy(arms.from[s], shield.from, sizeof(arms.from[s]));
                std::memcpy(arms.to[s], shield.to, sizeof(arms.to[s]));
            }
        }
        blockhit::SetArmGuards(arms);
        // Before the punches: a swing that kicks is no punch on him too.
        ParryKickUpdate(jin, ignore,
                        !out && !Finishing() && g_on.load(std::memory_order_relaxed) &&
                            g_ready.load(std::memory_order_relaxed) && !g_failed.load());
        FistUpdate(jin, ignore,
                   !out && !Finishing() && g_on.load(std::memory_order_relaxed) &&
                       g_ready.load(std::memory_order_relaxed) && !g_failed.load());
        // A held shield's counter and bash (ShieldBash.h, enemy_weapons.txt): before the walls,
        // so that a launch has its walls in this image.
        ShieldBashUpdate(jin, ignore,
                         !out && !Finishing() && g_on.load(std::memory_order_relaxed) &&
                             g_ready.load(std::memory_order_relaxed) && !g_failed.load());
        LaunchWalls(ignore);  // the charged punch's and the shield's launches: the walls ahead of them
    }
    blockhit::Update(jin, blade ? world[0] : nullptr,
                     blade ? world[swing::kPoints - 1] : nullptr, twoHands);
    arrows::Update(jin, blade ? world[0] : nullptr, blade ? world[swing::kPoints - 1] : nullptr,
                   twoHands);
    // The blades push the grass too (grass_touch.txt).
    if (blade) grasstouch::NoteBlade(0, world[0], world[swing::kPoints - 1]);
    if (known2) grasstouch::NoteBlade(1, world2[0], world2[swing::kPoints - 1]);
    // The tanto's assassination (tanto.txt), whether real hits are on or not.
    if (g_ready.load(std::memory_order_relaxed) && !g_failed.load()) {
        TantoLook(jin, ignore, now);
    }
    FollowTrack(jin, ignore, out, known, model, world, dt, now, twoHands, true, time, frequency);
    // The second hand's blade (dual_wield.txt): its own track, swapped in. Followed while it
    // is fed, and once more after, so that its swing ends.
    static bool secondWas = false;
    if (known2 || secondWas) {
        const bool twoWas = g_twoHands;
        SwapTrack(g_otherTrack);
        g_secondTrack = true;
        g_trackTanto = tanto2;
        g_trackForeign = foreign2;
        const foreignweapon::Shares mainShares = g_trackShares;
        g_trackShares = shares2;
        g_twoHands = false;
        FollowTrack(jin, ignore, out, known2 && !Finishing(), model2, world2, dt, now, false, false,
                    time, frequency);
        g_twoHands = twoWas;
        g_trackShares = mainShares;
        g_secondTrack = false;
        SwapTrack(g_otherTrack);
    }
    secondWas = known2;
}

void SetCrouched(bool crouched) { g_crouched.store(crouched, std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "realhit"; }
    bool Install(const feature::InstallCtx& c) override {
        realhit::Install(c.base);
        return true;
    }
    void Remove() override {
        realhit::Remove();
    }
    // The image's body block, after the arbiter's row (P5): `twoHands`, the left hand on the
    // hilt too, not only its grip held from further off.
    void OnBody(const feature::BodyCtx& c) override {
        realhit::Update(c.jin, c.ignore, c.twoHands);
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        switch (v.Point()) {
            case feature::SwitchPoint::AfterPhysicalBlocks: {
                // real_hits.txt makes real swings hit enemies.
                // enemy_guards.txt: his weapon and shield stop swings; `cut <power>` the swing
                // that cuts through them anyway (EnemyGuard.h).
                bool guardsOn = false;
                const std::string guardsText =
                    switches::SwitchText(v.Dir(), L"enemy_guards.txt", &guardsOn);
                realhit::SetGuards(guardsOn, guardsText);
                // finishers.txt: killing swings are the game's finishers; its words are the two-hand
                // finishers' (KatanaFinish.h).
                bool finishersOn = false;
                const std::string finishersText = switches::SwitchText(v.Dir(), L"finishers.txt", &finishersOn);
                realhit::SetFinishers(finishersOn);
                realhit::SetTwoHand(katanafinish::Parse(finishersText));
                // finisher_old_feel.txt: the mod keeps turning and centring his body in the game's
                // moves, with the old blend and timing (RealHit.h SetMoveFeel).
                realhit::SetMoveFeel(!switches::SwitchOn(v.Dir(), L"finisher_old_feel.txt"));
                // guard_break.txt: swings that an enemy's guard stops wear it down, and break it.
                realhit::SetGuardBreak(switches::SwitchOn(v.Dir(), L"guard_break.txt"));
                // guard_stagger.txt: guards wear, he reacts, and they break (GuardStagger.h); live.
                bool staggerOn = false;
                const std::string staggerText =
                    switches::SwitchText(v.Dir(), L"guard_stagger.txt", &staggerOn);
                realhit::SetGuardStagger(staggerOn, staggerText);
                // shield_stop.txt: an enemy's shield stops the drawn blade at any speed (ShieldStop.h).
                bool stopOn = false;
                const std::string stopText = switches::SwitchText(v.Dir(), L"shield_stop.txt", &stopOn);
                shieldstop::SetFile(stopOn, stopText);
                // blade_body.txt: the drawn blade stops in an enemy's body (BladeBody.h).
                bool bodyOn = false;
                const std::string bodyText = switches::SwitchText(v.Dir(), L"blade_body.txt", &bodyOn);
                bladebody::SetFile(bodyOn, bodyText);
                break;
            }
            case feature::SwitchPoint::AfterCombatPace: {
                realhit::SetDamageByHit(switches::SwitchOn(v.Dir(), L"damage_by_hit.txt"));
                break;
            }
            case feature::SwitchPoint::AfterArrowAssist: {
                // no_heavy_swing.txt: every swing is the light attack (HeavySwing.h).
                realhit::SetHeavySwings(!switches::SwitchOn(v.Dir(), L"no_heavy_swing.txt"));
                // prop_hits.txt: real swings break breakable props (PropKind.h, RealHit.h).
                realhit::SetProps(switches::SwitchOn(v.Dir(), L"prop_hits.txt"));
                // animal_hits.txt: real swings hit animals too (AnimalKind.h).
                realhit::SetAnimals(switches::SwitchOn(v.Dir(), L"animal_hits.txt"));
                // hit_tag.txt: a tag hash in hex for every hit (empty: the one asked before the
                // guard-break branch, 0027FF8070A4ED1C). An experiment toward enemies who guard.
                {
                    uint64_t tag = 0;
                    switches::Stream file(v.Dir(), L"hit_tag.txt");
                    if (file) {
                        std::string text;
                        file >> text;
                        tag = text.empty() ? 0x0027FF8070A4ED1Cull : std::strtoull(text.c_str(), nullptr, 16);
                    }
                    realhit::SetExtraTag(tag);
                }
                {
                    int react = 1;
                    switches::Stream file(v.Dir(), L"guard_react.txt");
                    if (file) {
                        file >> react;
                    }
                    realhit::SetGuardReact(react != 0);
                }
                {
                    int kind = -1;
                    switches::Stream file(v.Dir(), L"hit_kind.txt");
                    if (file && !(file >> kind)) {
                        kind = 9;  // an empty file: the game's own attacks' kind
                    }
                    realhit::SetHitKind(kind);
                }
                break;
            }
            case feature::SwitchPoint::AfterReactions: {
                realhit::SetAimTarget(switches::SwitchOn(v.Dir(), L"aim_target.txt"));
                realhit::SetPairReact(switches::SwitchOn(v.Dir(), L"pair_react.txt"));
                realhit::SetSoloReact(switches::SwitchOn(v.Dir(), L"react_solo.txt"));
                realhit::SetBrowse(switches::SwitchOn(v.Dir(), L"react_browse.txt"));
                break;
            }
            case feature::SwitchPoint::AfterHandToHand: {
                // parry_kick.txt (ParryKick.h): a perfect arm parry, then an arm swing, kicks the
                // parried attacker. OFF without the file; `probe` logs only. Needs hand_to_hand.txt.
                {
                    switches::Stream file(v.Dir(), L"parry_kick.txt");
                    const bool exists = static_cast<bool>(file);
                    std::string text;
                    if (exists) {
                        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                        if (text.size() > 4096) {
                            text.resize(4096);
                        }
                    }
                    const parrykick::Settings next = parrykick::Parse(exists, text);
                    static parrykick::Settings was;
                    static bool said = false;
                    if (!said || next != was) {
                        Log("parry kick: %s (parry_kick.txt)%s: a swing of %.0f cm/s %u to %u ms after a "
                            "perfect arm parry, within %.0f deg, %.1f m; %.2fx the hardest punch; launch "
                            "%.1f m in %.2f s (an elite half, a boss none)%s%llX",
                            parrykick::ModeName(next.mode),
                            next.mode == parrykick::Mode::Probe && next.ask ? ", and ASKS the game's kick"
                                                                            : "",
                            next.swing, next.afterMs, next.windowMs, next.cone, next.reach / 100.0f,
                            next.damage, next.launch / 100.0f, next.launchTime, "; the key ",
                            static_cast<unsigned long long>(next.key));
                        said = true;
                        was = next;
                    }
                    realhit::SetParryKick(next);
                }
                break;
            }
            case feature::SwitchPoint::AfterKageKubi: {
                // ghost_host.txt: the Ghost Host spell (GhostHost.h, cast by a hand sign,
                // hand_signs.txt). On with no file; "off", "dry" (P2), "resolve probe" (P3).
                {
                    switches::Stream file(v.Dir(), L"ghost_host.txt");
                    const bool exists = static_cast<bool>(file);
                    std::string text;
                    if (exists) {
                        text.assign(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>());
                        if (text.size() > 4096) {
                            text.resize(4096);
                        }
                    }
                    realhit::SetGhostHost(exists, text);
                }
                break;
            }
            case feature::SwitchPoint::AfterMushinLock: {
                // real_hits.txt's word block_cooldown <ms> (BlockCooldown.h): the attack cooldown
                // after a block; 50 ms without it, 0 for none. Read live.
                bool on = false;
                const std::string text = switches::SwitchText(v.Dir(), L"real_hits.txt", &on);
                realhit::SetOn(on);
                realhit::SetBlockCooldown(blockcooldown::Parse(text));
                break;
            }
            case feature::SwitchPoint::AfterPoleParry: {
                // dodge_counter.txt: after a perfect dodge, a swing at an enemy out of reach asks the
                // dash strike (DodgeCounter.h); on without it.
                {
                    switches::Stream file(v.Dir(), L"dodge_counter.txt");
                    std::string text;
                    if (file) {
                        text.assign(std::istreambuf_iterator<char>(file), {});
                    }
                    realhit::SetDodgeCounter(dodgecounter::Parse(text));
                }
                // tanto_impale.txt: after a tanto perfect parry, a real swing at an enemy within reach
                // asks the dive (TantoImpale.h); "probe" logs only; off without it.
                {
                    switches::Stream file(v.Dir(), L"tanto_impale.txt");
                    std::string text;
                    const bool exists = static_cast<bool>(file);
                    if (file) {
                        text.assign(std::istreambuf_iterator<char>(file), {});
                    }
                    realhit::SetTantoImpale(tantoimpale::Parse(exists, text));
                }
                break;
            }
            default:
                break;
        }
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::realhit
