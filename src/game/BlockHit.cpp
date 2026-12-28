#include "game/BlockHit.h"
#include "game/TrainingYardGame.h"
#include "feature/Feature.h"
#include "game/CombatStatesGame.h"
#include "game/JinArms.h"
#include "game/SlowMotion.h"

#include <windows.h>
#include <intrin.h>  // _ReturnAddress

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
#include "game/AnimalKind.h"
#include "game/BladeBlock.h"
#include "game/BloodGame.h"
#include "game/ChallengeGame.h"
#include "game/ContactSparks.h"
#include "game/CutsceneSkipGame.h"
#include "game/DirectAsk.h"
#include "game/DirectBlock.h"
#include "game/DodgeWindowGame.h"
#include "game/GameSound.h"
#include "game/GhostClones.h"
#include "game/HitLog.h"
#include "game/KageKubiGame.h"
#include "game/Mushin.h"
#include "game/MushinGame.h"
#include "game/NativeDrop.h"
#include "game/ParriesOnly.h"
#include "game/Lunge.h"
#include "game/NoGlintsGame.h"
#include "game/RoomMove.h"
#include "game/ShieldBrace.h"
#include "game/ShieldGuard.h"
#include "game/HurtReactGame.h"
#include "game/ShieldSoundGame.h"
#include "game/SpiritGame.h"
#include "game/ParryWindow.h"
#include "game/PoleParry.h"
#include "game/RealHit.h"
#include "game/Recoil.h"
#include "game/Unarmed.h"
#include "game/WeaponCollide.h"
#include "xr/HeadTracking.h"
#include "xr/ViGEmGamepad.h"

namespace tsv::blockhit {

// DirectBlock.h (migration step 5): the game's guard asked by key, held by the mod; LB as
// before when it is not asked (block_direct off, no key learned yet, the pad holding LB already,
// no_katana.txt) or the game says no. Every LB for the game opens the learning window.
bool GuardForGame(unsigned ms, bool again, unsigned gapMs, bool keepLonger, const char* what) {
    namespace db = directblock;
    const uint64_t now = GetTickCount64();
    // Downed or dead (JinDown.h): no guard asked, no LB (an arrow's swat too).
    if (realhit::JinIsDown()) {
        static int refused = 0;
        if (++refused <= 8 || refused % 50 == 0) {
            Log("direct: the guard for %s NOT asked and no LB: Jin is %s (%d so far)", what,
                realhit::JinIsDead() ? "dead" : "DOWNED", refused);
        }
        return false;
    }
    combatstates::NoteSamuraiGuard(what);
    uint64_t keys[2] = {};
    const int n = db::KeysToAsk(db::LearnedKey(db::Slot::Press), db::LearnedKey(db::Slot::Down), keys);
    const bool padHolding = input::LeftShoulderHoldLeft() > 0 && !db::Held().Holding(now);
    const db::Route route = db::Choose(directask::OnBlock(), input::NoGameBlock(), n, padHolding);
    static int notAskedLogged = 0;
    if (route == db::Route::Ask) {
        realhit::GuardAsk ask;
        if (realhit::AskGuard(&ask)) {
            const uint64_t was = db::Held().Left(now);
            db::Held().Begin(now, ms, ask.thing, again && keepLonger);
            input::NoteDirectGuard();
            Log("direct: the guard for %s%s asked by key %016llX (reason %d) on Jin's katana %llX "
                "(its move was %016llX): the game TOOK it, held by the mod %llu ms (no LB)%s",
                what, again ? " AGAIN (a new start)" : "", static_cast<unsigned long long>(ask.key),
                ask.reason, static_cast<unsigned long long>(ask.thing),
                static_cast<unsigned long long>(ask.current),
                static_cast<unsigned long long>(db::Held().Left(now)),
                was ? " (an asked guard was still held)" : "");
            return true;
        }
        Log("direct: the guard for %s NOT taken (%s%s%s; its move was %016llX): LB instead", what,
            ask.why ? directask::AnswerName(directask::Answer::Unavailable)
                    : directask::AnswerName(directask::Answer::No),
            ask.why ? ": " : "", ask.why ? ask.why : "", static_cast<unsigned long long>(ask.current));
        // The pad's LB takes over: an asked guard still held is let go into it.
        const uint64_t left = db::Held().Left(now);
        db::Held().End();
        if (keepLonger && left > ms) ms = static_cast<unsigned>(left);
    } else if (route != db::Route::PadHolding && notAskedLogged < 20) {
        ++notAskedLogged;
        Log("direct: the guard for %s: %s", what, db::RouteName(route));
    }
    db::ExpectGuard(now);
    if (again) {
        input::ReleaseThenHoldLeftShoulder(gapMs, ms, keepLonger, input::PressWho::BlockHit);
    } else {
        input::HoldLeftShoulder(ms, input::PressWho::BlockHit);
    }
    return false;
}

namespace {

// (request, mode): where every hit is asked for. Who asks also cleans up, and nobody uses
// what it returns. Real hits check these bytes too, before this hook is there.
constexpr uintptr_t kSubmit = 0x85AA40;
constexpr uint8_t kSubmitBytes[12] = {0x48, 0x89, 0x74, 0x24, 0x10, 0x57,
                                      0x48, 0x83, 0xEC, 0x20, 0x83, 0x79};
constexpr uintptr_t kId = 0x04;  // in a request: the attack's id, or -1
constexpr uintptr_t kTarget = 0x18;
constexpr uintptr_t kBy = 0x30;  // the weapon
constexpr uint32_t kNoId = 0xFFFFFFFF;
constexpr uintptr_t kWeaponVtable = 0x1208CB0;
constexpr uintptr_t kWindow = 0x778;   // in a weapon: 1 while its attack can hit
constexpr uintptr_t kMatrix = 0x150;   // its place: rows X, Y, Z and the position
constexpr float kLength = 100.0f;      // cm along its Z, as the game itself uses
constexpr uintptr_t kBox = 0x290;      // in a weapon's data: its box, as x y z 1, twice
constexpr float kShortest = 20.0f;     // cm: a box shorter or longer is not a weapon's
constexpr float kLongest = 400.0f;
constexpr float kPoleLength = 150.0f;  // longer: a spear or a naginata
constexpr ULONGLONG kAfterDodgeMs = 700;  // no LB this soon after B
constexpr int kWeapons = 16;
constexpr ULONGLONG kFollowMs = 60000;
constexpr ULONGLONG kFreshMs = 100;
constexpr unsigned kDownLetGoMs = 150;  // LB kept up this long from each image Jin is down

struct Weapon {
    uintptr_t weapon = 0;
    ULONGLONG tick = 0;
    blade::Recent recent;
    bool long_ = false;  // logged as a long one
    float length = 0.0f;  // cm, from its box, or 0
    blade::Approach approach;  // a pole's point toward the player's blade
    blade::Motion motion;
    blade::Cover cover;
    uint32_t id = kNoId;  // the last attack that was looked at
    bool open = false;     // its hit window, as last told
    bool pressed = false;  // LB was pressed for this window (game_parry.txt)
    blade::Guard pressGuard = blade::Guard::None;
    double openedAt = 0.0;
    double pressedAt = 0.0;
    double meetAt = 0.0;   // when the blades were to meet, as LB went down
    bool landed = false;   // its push was shown (recoil.txt)
    float health = 0.0f;   // Jin's, as LB went down
    int32_t type = -1;     // the game's type of it, or -1
    bool bySecond = false; // it crosses the held guard (the other hand's), not the blade
    ULONGLONG pressTick = 0;  // GetTickCount64 at the last press, for a dodge after it
    // The attack the mod met itself (BladeBlock.h MetAttackHolds): its id, when, and whether
    // its hit window shut since.
    uint32_t metId = kNoId;
    double metAt = -1.0;
    bool metShut = false;
    bool metLogged = false;  // "no LB for the game" said for it
    // hand_to_hand.txt (Unarmed.h): how it crossed each forearm just now, and the forearm LB
    // was pressed for (PressArm), or -1.
    blade::Recent arms[2];
    int pressArm = -1;
    // Its last hit on Jin that the blade did not meet (Now()), or below 0; and the attack whose
    // too-late guard was said (BladeBlock.h HitCameUnmet).
    double unmetAt = -1.0;
    uint32_t lateId = kNoId;
    double notParryLog = -10.0;  // "not a parry" said for it then (ParriesOnly.h), for Press
    bool pulling = false;  // the magnet pulls the drawn blade to it (MagneticBlock.h)
};

// Windows that opened or closed, from any thread, for the camera update to pick up. Every
// fighter's, allies' too, until TakeWindows keeps the enemies near Jin: in a big fight (the
// intro's beach, bout 133) 16 could be overwritten before a camera update took them, and a
// block now waits for its window (MayPressBeforeWindow).
constexpr int kPending = 64;
std::atomic<uint64_t> g_pending[kPending];  // the weapon, and bit 0 = open
std::atomic<uint32_t> g_pendingNext{0};
// Weapons whose attack on Jin the game began to grade (NoteAttackComing, any thread): followed
// from then on, before any hit window or hit (a red thrust's window came never: live 2026-12-11
// 12:25:48.254, the spear first seen at its hit, with one sample of it).
constexpr int kComingSlots = 16;
std::atomic<uint64_t> g_coming[kComingSlots];
std::atomic<uint32_t> g_comingNext{0};
std::atomic<bool> g_gameParry{false};
// physical_blocks.txt (ParriesOnly.h): a guard held still blocks nothing, only parries count.
std::atomic<bool> g_parriesOnly{true};
bool OnlyParries() { return g_parriesOnly.load(std::memory_order_relaxed); }
// physical_blocks.txt's magnet words (MagneticBlock.h), and what became of the attacks since the
// last 10 s line (the camera update's, and Show's from any thread).
std::mutex g_magLock;
magblock::Settings g_mag;
bool g_magSaid = false;
magblock::Counts g_magCounts;
magblock::Settings Mag() {
    std::lock_guard lock(g_magLock);
    return g_mag;
}
void CountAttack(blade::Guard guard, bool byMagnet) {
    std::lock_guard lock(g_magLock);
    g_magCounts.Add(guard);
    g_magCounts.captured += byMagnet && guard == blade::Guard::Block;
}
// Where the magnet pulls the drawn blade (MagnetTarget): set by the camera update, read by the
// pose job; and the pull it shows (NotePulled).
std::mutex g_pullLock;
float g_pullTarget[3] = {};
ULONGLONG g_pullTick = 0;  // 0: none
std::atomic<float> g_pulledNow{0.0f};
// Show, with the magnet's chip and capture (below Meets).
void ShowMet(const Met& met, float chip, const magblock::Capture* capture);
// A perfect parry seen (ShowMet): its slow motion (PerfectSlow.h, below UpdateSlowMotion).
void JudgePerfect(const Met& met, uint32_t contact);
bool PerfectLately(uint64_t ms);
float Chip(const Weapon* weapon);
constexpr float kNearJin = 600.0f;  // cm: the attacker is no further than this
constexpr unsigned kTapMs = 150;    // a parry
constexpr float kPerfectAfterMs = 150.0f;  // a perfect's guard, after the blades meet
constexpr float kPerfectMostMs = 700.0f;
constexpr unsigned kHoldMs = 1600;  // a block: held through the hit, so not a parry
constexpr float kComing = 150.0f;   // cm: an attack this near, closing in, is about to land
// recoil.txt: when the game's guard lands, for the push. The game's block makes a hit on Jin
// with no damage (BlockedOnJin); its parries make none, so they land when the blades touch,
// or just after they were to meet.
constexpr float kTouch = 20.0f;     // cm between the blades
constexpr double kLateMeet = 0.05;  // s
std::atomic<bool> g_recoil{false};
std::atomic<float> g_recoilStrength{1.0f};
std::atomic<float> g_recoilSettle{recoil::kSettle};
constexpr int kBlocked = 4;
std::atomic<uintptr_t> g_blocked[kBlocked];  // attackers whose hit on Jin the game blocked
std::atomic<uint32_t> g_blockedNext{0};
// The last guard that stopped an attack (NoteAttackStopped): the attack cooldown after a block.
std::mutex g_stoppedLock;
Stopped g_stopped;
std::atomic<ULONGLONG> g_perfectTick{0};  // a perfect parry was pressed
constexpr ULONGLONG kCounterMs = 2000;
// The weapons in the hands (SetHandWeapons, DefenseEvents.h): their rows grade their parries.
std::atomic<int> g_handWeapon[2] = {static_cast<int>(defense::Weapon::Katana),
                                    static_cast<int>(defense::Weapon::Katana)};
// The last blade fed for that track (RealHit SetBlade), or the bare hands when Jin's arms say no
// blade is in either hand (JinArms.h; docs/NO-KATANA.md: a fist-only Jin's events said "katana").
defense::Weapon HandWeapon(bool second) {
    const arms::Arms& state = arms::Global();
    if (state.Fed() && !arms::BladeInHand(state.Get())) {
        return defense::Weapon::Hands;
    }
    return static_cast<defense::Weapon>(g_handWeapon[second ? 1 : 0].load(std::memory_order_relaxed));
}
const defense::Rules& RulesOfHand(bool second) { return defense::RulesFor(HandWeapon(second)); }
defense::Kind KindOf(blade::Guard guard) {
    return guard == blade::Guard::Perfect ? defense::Kind::PerfectParry
           : guard == blade::Guard::Soft  ? defense::Kind::Parry
                                          : defense::Kind::Block;
}
// One defense event of the mod's own grade on the bus (DefenseEvents.h): a guard of the blade
// (`weapon` its hand's) or of an arm (Hands).
void PublishGuard(blade::Guard guard, defense::Weapon weapon, int hand, uintptr_t attacker,
                  float apart, float off, float swing) {
    if (guard == blade::Guard::None) {
        return;
    }
    defense::Event e;
    e.kind = KindOf(guard);
    e.source = defense::Source::Mod;
    e.weapon = weapon;
    e.time = GetTickCount64();
    e.attacker = attacker;
    e.hand = hand;
    e.quality = defense::QualityOf(e.kind);
    e.apart = apart;
    e.off = off;
    e.swing = swing;
    e.gameWindow = CounterWindow();
    e.timeScale = GameTimeScale();
    defense::Global().Publish(e);
}
// Whom the mod pressed LB for (Swing.h GuardFoes), and whom Jin guarded against for the
// next kGuardingMs, in which his blade does not hit them (GuardingFoes): RealHit asks.
std::mutex g_guardFoesLock;
swing::GuardFoes g_guardFoes;
swing::GuardingFoes g_guarding;

void StartGuarding(swing::GuardingWhy why, uintptr_t foe) {
    std::lock_guard lock(g_guardFoesLock);
    g_guarding.Start(why, foe, GetTickCount64());
}

constexpr unsigned kGapMs = 40;     // LB let go between a block and the parry after it
constexpr double kRearm = 1.4;      // s after a press with no window, the next can come
constexpr double kTooLate = 0.06;   // s: a hit this soon after the press, the game cannot use
// How long before the blades meet LB goes down, by what the blade makes of the attack
// (parry_timing.txt: perfect, soft and block, in seconds). The pad takes a frame or two.
std::atomic<float> g_lead[3] = {0.10f, 0.25f, 1.20f};
// parry_swing.txt: <soft> <perfect>, the swing speeds in cm/s.
std::atomic<float> g_swing[2] = {blade::kSoftSwing, blade::kPerfectSwing};
// The perfect parry's swing: perfect_speed (ParryWindow.h, the owner's 100 cm/s), else
// parry_swing.txt's eased by parry_window, never below the soft one's.
float PerfectSwing() {
    return parrywindow::PerfectSpeedOr(g_swing[1].load(std::memory_order_relaxed), parrywindow::X(),
                                       g_swing[0].load(std::memory_order_relaxed));
}
// pole_parry.txt (PoleParry.h): how a pole's thrust is parried.
std::mutex g_poleLock;
blade::PoleParry g_pole;
// Eased by parry_window (ParryWindow.h): every grade of a pole's parry reads it here.
blade::PoleParry Pole() {
    std::lock_guard lock(g_poleLock);
    return blade::ParriesOnlyPole(parrywindow::Pole(g_pole, parrywindow::X()), OnlyParries());
}

// Where the player's blade tip was just now, from its hilt, for how fast it turns. A push
// or a thrust moves the hilt with it, so it is not a swing.
constexpr int kTips = 32;
struct Tip {
    double time = 0.0;
    float at[3] = {};
    float hilt[3] = {};  // the hilt itself (in the world), for a reverse blade's turn (MineAt)
};
Tip g_tips[kTips];
int g_tipNext = 0;
// The same for a second blade in the other hand (dual_wield.txt), swapped in (UseTips) while
// what it met is graded.
Tip g_tips2[kTips];
int g_tipNext2 = 0;

void AddTip(double now, const float hilt[3], const float tip[3]) {
    g_tipNext = (g_tipNext + 1) % kTips;
    g_tips[g_tipNext].time = now;
    for (int k = 0; k < 3; ++k) {
        g_tips[g_tipNext].at[k] = tip[k] - hilt[k];
        g_tips[g_tipNext].hilt[k] = hilt[k];
    }
}

void SwapTips() {
    std::swap(g_tips, g_tips2);
    std::swap(g_tipNext, g_tipNext2);
}

// While it lives, the second blade's tips are the ones Swing, Turned and TipVelocity read.
class UseTips {
public:
    explicit UseTips(bool second) : second_(second) {
        if (second_) {
            SwapTips();
        }
    }
    ~UseTips() {
        if (second_) {
            SwapTips();
        }
    }
    UseTips(const UseTips&) = delete;
    UseTips& operator=(const UseTips&) = delete;

private:
    bool second_;
};

// How the tip moves round the hilt now (cm/s), over 0.02 to 0.06 s. Zero if not known.
void TipVelocity(float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    const Tip& a = g_tips[g_tipNext];
    for (int j = 1; j < kTips; ++j) {
        const Tip& b = g_tips[(g_tipNext - j + kTips) % kTips];
        if (b.time <= 0.0 || a.time - b.time > 0.06) {
            return;
        }
        if (a.time - b.time >= 0.02) {
            const float dt = static_cast<float>(a.time - b.time);
            for (int k = 0; k < 3; ++k) {
                out[k] = (a.at[k] - b.at[k]) / dt;
            }
            return;
        }
    }
}

// The same for the hilt itself (cm/s, in the world), over the same images as TipVelocity.
void HiltVelocity(float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    const Tip& a = g_tips[g_tipNext];
    for (int j = 1; j < kTips; ++j) {
        const Tip& b = g_tips[(g_tipNext - j + kTips) % kTips];
        if (b.time <= 0.0 || a.time - b.time > 0.06) {
            return;
        }
        if (a.time - b.time >= 0.02) {
            const float dt = static_cast<float>(a.time - b.time);
            for (int k = 0; k < 3; ++k) {
                out[k] = (a.hilt[k] - b.hilt[k]) / dt;
            }
            return;
        }
    }
}

// dual_wield.txt (DualWield.h): whether the first blade and the second are held in REVERSE
// (SetGrips), from the camera update's pose.
std::atomic<bool> g_reverse[2] = {false, false};

// The player's blade's motion into an attack it meets `mine` along it (0 its hilt, 1 its
// tip), for blade::Against, of the tips in use (UseTips): its tip round its hilt as always
// (TipVelocity); for a blade held in reverse, where it meets round the place it turns about
// (BladeBlock.h MotionAt: swept by the forearm round the elbow, its part by the fist moves
// with the fist, not with its tip).
void MineAt(bool reverse, float mine, float out[3]) {
    TipVelocity(out);
    if (!reverse) {
        return;
    }
    float hiltMove[3], tipMove[3];
    HiltVelocity(hiltMove);
    const Tip& now = g_tips[g_tipNext];
    float tip[3];
    for (int k = 0; k < 3; ++k) {
        tipMove[k] = hiltMove[k] + out[k];
        tip[k] = now.hilt[k] + now.at[k];
    }
    blade::MotionAt(now.hilt, tip, hiltMove, tipMove,
                    std::isfinite(mine) ? std::fmax(0.0f, std::fmin(1.0f, mine)) : 0.5f, out);
}

// How far the blade turned in the last 0.3 s (degrees): the most between any place then and
// now.
float Turned(double now) {
    const Tip& latest = g_tips[g_tipNext];
    const float* b = latest.at;
    const float lb = std::sqrt(b[0] * b[0] + b[1] * b[1] + b[2] * b[2]);
    float most = 0.0f;
    for (int i = 1; i < kTips; ++i) {
        const Tip& a = g_tips[(g_tipNext - i + kTips) % kTips];
        if (a.time <= 0.0 || now - a.time > 0.3) {
            break;
        }
        const float la = std::sqrt(a.at[0] * a.at[0] + a.at[1] * a.at[1] + a.at[2] * a.at[2]);
        if (!(la > 1.0f && lb > 1.0f)) {
            continue;
        }
        const float c = (a.at[0] * b[0] + a.at[1] * b[1] + a.at[2] * b[2]) / (la * lb);
        const float angle = std::acos(std::fmin(1.0f, std::fmax(-1.0f, c))) * 57.29578f;
        most = std::isfinite(angle) && angle > most ? angle : most;
    }
    return most;
}

// The tip's fastest speed round the hilt in the last 0.15 s (cm/s), each over at least
// 0.02 s.
float Swing(double now) {
    float fastest = 0.0f;
    for (int i = 0; i < kTips; ++i) {
        const Tip& a = g_tips[(g_tipNext - i + kTips) % kTips];
        if (a.time <= 0.0 || now - a.time > 0.15) {
            break;
        }
        for (int j = i + 1; j < kTips; ++j) {
            const Tip& b = g_tips[(g_tipNext - j + kTips) % kTips];
            if (b.time <= 0.0 || a.time - b.time > 0.06) {
                break;
            }
            if (a.time - b.time < 0.02) {
                continue;
            }
            const float dx = a.at[0] - b.at[0], dy = a.at[1] - b.at[1], dz = a.at[2] - b.at[2];
            const float speed = std::sqrt(dx * dx + dy * dy + dz * dz) /
                                static_cast<float>(a.time - b.time);
            fastest = std::isfinite(speed) && speed > fastest ? speed : fastest;
            break;
        }
    }
    return fastest;
}

// For the clash in the controllers (xr/Haptics.h): how good the guard was, and what hit it.
haptics::GuardFeel FeelOf(blade::Guard guard, bool twoHands, float off, float along,
                          float swing) {
    haptics::GuardFeel feel;
    feel.guard = guard;
    feel.twoHands = twoHands;
    feel.off = off;
    feel.along = along;
    feel.swing = swing;
    return feel;
}

haptics::Attack AttackOf(int32_t type, float length, const float move[3]) {
    haptics::Attack attack;
    attack.mass = recoil::Mass(recoil::ClassOf(type, length));
    attack.speed = std::sqrt(move[0] * move[0] + move[1] * move[1] + move[2] * move[2]);
    return attack;
}

SafetyHookInline g_hook;
uintptr_t g_base = 0;
std::atomic<bool> g_ready{false};
std::atomic<bool> g_on{false};
std::atomic<DWORD> g_thread{0};  // the camera update's. The rest is only used on it.
uintptr_t g_jin = 0;
bool g_twoHands = false;
float g_hilt[3] = {}, g_tip[3] = {};
ULONGLONG g_bladeTick = 0;
// A held scabbard or sheath (SetHeldGuard), and whether the blade's ends are its now.
bool g_second = false;
float g_secondFrom[3] = {}, g_secondTo[3] = {};
bool g_bladeIsSecond = false;
bool g_secondBlade = false;  // the held guard is a blade in the other hand (dual_wield.txt)
// hand_to_hand.txt (SetArmGuards): the forearms, and how each moved just now.
ArmGuards g_arms;
unarmed::ArmTrack g_armTrack[2];
Weapon g_weapons[kWeapons];
LARGE_INTEGER g_frequency{};
float g_before = 0.0f;  // Jin's health at the last hit that could have been met
ULONGLONG g_checkTick = 0;
int g_rest = 0;  // requests of the same attack that were left out after the first

std::mutex g_metMutex;
Met g_met;
double g_metTime = 0.0;

// For the "parry slip:" line: the last time the blade was set against an attack, and the
// last hit on Jin that was not met. The camera update only.
struct LastGuard {
    double at = -1.0;  // Now(), or below 0 for none
    uintptr_t owner = 0;
    uintptr_t weapon = 0;
    blade::Guard guard = blade::Guard::None;
    bool twoHands = false;
    bool byMod = false;  // the mod met it (no LB)
    float health = 0.0f;
};
LastGuard g_lastGuard;
// The last perfect arm parry (LastArmPerfect, the parry kick).
std::mutex g_armPerfectLock;
ArmPerfect g_armPerfect;
void NoteArmPerfect(uintptr_t owner, int arm, bool byMod, float swing) {
    std::lock_guard lock(g_armPerfectLock);
    const uint32_t number = g_armPerfect.number + 1;
    g_armPerfect = ArmPerfect{};
    g_armPerfect.number = number == 0 ? 1 : number;
    g_armPerfect.owner = owner;
    g_armPerfect.arm = arm;
    g_armPerfect.tick = GetTickCount64();
    g_armPerfect.byMod = byMod;
    g_armPerfect.swing = swing;
}
// The last parry by a held shield the mod met (LastShieldParry, the shield's counter).
std::mutex g_shieldParryLock;
ShieldParry g_shieldParry;
void NoteShieldParry(uintptr_t owner, int arm, blade::Guard guard, float swing, const char* name) {
    std::lock_guard lock(g_shieldParryLock);
    const uint32_t number = g_shieldParry.number + 1;
    g_shieldParry = ShieldParry{};
    g_shieldParry.number = number == 0 ? 1 : number;
    g_shieldParry.owner = owner;
    g_shieldParry.arm = arm;
    g_shieldParry.guard = guard;
    g_shieldParry.tick = GetTickCount64();
    g_shieldParry.swing = swing;
    g_shieldParry.name = name ? name : "";
}
struct LastUnmet {
    double at = -1.0;
    uintptr_t owner = 0;
    const char* why = "";
    double sincePress = -1.0;  // s since LB went down for it, or below 0
};
LastUnmet g_lastUnmet;
bool g_slipLogged = false;  // for g_lastGuard
std::atomic<ULONGLONG> g_swordLeftTick{0};
std::atomic<const char*> g_swordLeftWhy{""};

// No C++ objects in here: it must not need unwinding.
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

// No C++ objects in here either.
bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) {
        return false;
    }
    __try {
        *reinterpret_cast<float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t OwnerOf(uintptr_t weapon) {
    uintptr_t vtable = 0, holder = 0, owner = 0;
    return ReadValue(weapon, &vtable) && vtable == g_base + kWeaponVtable &&
                   ReadValue(weapon + 0x5A8, &holder) && ReadValue(holder + 0x28, &owner)
               ? owner
               : 0;
}

// The kind of animal that `pawn` is (AnimalKind.h), or null for a person or anything else.
const char* AnimalOf(uintptr_t pawn) {
    uintptr_t vtable = 0;
    int32_t archetype = -1;
    if (!g_base || !ReadValue(pawn, &vtable) || vtable < g_base) {
        return nullptr;
    }
    animal::Seen seen;
    seen.target = pawn;
    seen.cls = animal::ClassOf(vtable - g_base);
    seen.archetype = animal::IsCharacter(seen.cls) &&
                             ReadValue(pawn + animal::kArchetype, &archetype)
                         ? archetype
                         : -1;
    return animal::IsAnimal(seen) ? animal::KindOf(seen) : nullptr;
}

// A hit on Jin that comes from no weapon: an animal's bite or claws, perhaps. The blade
// cannot meet those yet; the log says what they come from, once for each attack.
void NoteUnmet(uintptr_t by, uint32_t id) {
    static uint32_t lastId = kNoId;
    static ULONGLONG logged = 0;
    const ULONGLONG now = GetTickCount64();
    if (id == lastId || now - logged < 250) {
        return;
    }
    lastId = id;
    logged = now;
    uintptr_t vtable = 0;
    ReadValue(by, &vtable);
    const unsigned long long rva = vtable > g_base ? vtable - g_base : 0;
    if (const char* kind = AnimalOf(by)) {
        Log("animal attack: a %s (%llX) hits Jin with no weapon (attack %u): the blade cannot "
            "meet it yet",
            kind, static_cast<unsigned long long>(by), id);
    } else {
        Log("block: a hit on Jin from %llX (vtable +0x%llX), which is no weapon (attack %u): "
            "not met",
            static_cast<unsigned long long>(by), rva, id);
    }
}

double Now() {
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    return static_cast<double>(time.QuadPart) / static_cast<double>(g_frequency.QuadPart);
}

float Health() {
    float health = 0.0f;
    ReadValue(g_jin + 0x1974, &health);
    return health;
}

bool HasBlade() { return g_bladeTick != 0 && GetTickCount64() - g_bladeTick <= kFreshMs; }

void NoteGuard(const Weapon* weapon, uintptr_t owner, blade::Guard guard, bool byMod,
               double now) {
    // A perfect the mod judged: the game's grade of this attack makes it the game's perfect
    // (ParryWindow.h ForceGrade, DodgeWindowGame.cpp), its slow motion and counter window.
    if (guard == blade::Guard::Perfect && weapon && weapon->weapon) {
        dodgewindow::NoteParryPerfect(weapon->weapon, byMod, weapon->open);
    }
    g_lastGuard.at = now;
    g_lastGuard.owner = owner;
    g_lastGuard.weapon = weapon ? weapon->weapon : 0;
    g_lastGuard.guard = guard;
    g_lastGuard.twoHands = g_twoHands;
    g_lastGuard.byMod = byMod;
    g_lastGuard.health = Health();
    g_slipLogged = false;
}

void NoteHitNotMet(uintptr_t owner, const char* why, double sincePress, double now) {
    g_lastUnmet.at = now;
    g_lastUnmet.owner = owner;
    g_lastUnmet.why = why;
    g_lastUnmet.sincePress = sincePress;
}

// One line with what the blade, LB and the attack were doing when a guard slipped: Jin
// lost health, or the sword left his hand, within 1 s of the blade being set against an
// attack (BladeBlock.h IsSlip). Once for each guard.
void CheckSlip(const char* what, float before, float now, bool swordLeft) {
    const double time = Now();
    if (g_slipLogged || g_lastGuard.at < 0.0 ||
        !blade::IsSlip(time - g_lastGuard.at, before, now, swordLeft)) {
        return;
    }
    g_slipLogged = true;
    const Weapon* weapon = nullptr;
    for (const Weapon& each : g_weapons) {
        if (each.weapon && each.weapon == g_lastGuard.weapon) {
            weapon = &each;
        }
    }
    const ULONGLONG tick = GetTickCount64();
    const ULONGLONG guardPress = input::LastGuardPress();
    const bool unmetRecent = g_lastUnmet.at >= 0.0 && time - g_lastUnmet.at <= blade::kSlipWindow;
    const blade::Crossing nearest = weapon ? weapon->recent.Nearest(time) : blade::Crossing();
    Log("parry slip: %s %.0f ms after a %s with %s (%s) against %llX (type %d, %.0f cm); "
        "the last hit not met: %s%s by %llX %.0f ms ago, %.0f ms after its LB; LB %s now, "
        "the mod holds it %llu ms more; that attack: pressed %s, %.0f ms ago, window %s, opened "
        "%.0f ms after the press; last %s %lld ms ago, slow motion %d; blade %s, %s now, "
        "nearest %.1f cm; recoil %s; health %.1f -> %.1f (%.1f at the guard)",
        what, (time - g_lastGuard.at) * 1000.0, blade::Name(g_lastGuard.guard),
        g_lastGuard.twoHands ? "both hands" : "one hand",
        g_lastGuard.byMod ? "the mod met it" : "LB for the game",
        static_cast<unsigned long long>(g_lastGuard.owner), weapon ? weapon->type : -1,
        weapon ? weapon->length : 0.0f, unmetRecent ? g_lastUnmet.why : "none",
        unmetRecent && g_lastUnmet.owner == g_lastGuard.owner ? " (the same attacker)"
        : unmetRecent                                          ? " (ANOTHER attacker)"
                                                               : "",
        static_cast<unsigned long long>(unmetRecent ? g_lastUnmet.owner : 0),
        unmetRecent ? (time - g_lastUnmet.at) * 1000.0 : -1.0,
        unmetRecent ? g_lastUnmet.sincePress * 1000.0 : -1.0,
        input::LeftShoulderDown() ? "down" : "UP", input::LeftShoulderHoldLeft(),
        weapon && weapon->pressed ? "yes" : "no",
        weapon && weapon->pressed ? (time - weapon->pressedAt) * 1000.0 : -1.0,
        weapon && weapon->open ? "OPEN" : "shut",
        weapon && weapon->pressed && weapon->openedAt >= weapon->pressedAt
            ? (weapon->openedAt - weapon->pressedAt) * 1000.0
            : -1.0,
        input::LastGuardWasDodge() ? "B" : "LB",
        guardPress ? static_cast<long long>(tick - guardPress) : -1LL, SlowMotion() ? 1 : 0,
        HasBlade() ? "in the hand" : "NOT in the hand", g_twoHands ? "both hands" : "one hand",
        nearest.distance < 1.0e8f ? nearest.distance : -1.0f,
        g_recoil.load(std::memory_order_relaxed) ? "on" : "off", before, now,
        g_lastGuard.health);
}

void Look(Weapon* weapon, double now) {
    float m[16];
    if (!Read(weapon->weapon + kMatrix, m, sizeof(m))) {
        return;
    }
    const float size = std::sqrt(m[8] * m[8] + m[9] * m[9] + m[10] * m[10]);
    if (!(size > 0.5f && size < 2.0f)) {
        return;
    }
    const float way[3] = {m[8] / size, m[9] / size, m[10] / size};
    // Its whole length, from its box: a spear's point is 255 cm out, past the 100 cm the
    // game's own sword uses (2026-12-02: spearmen were hard to guard against).
    float low = 0.0f, high = kLength;
    uintptr_t data = 0;
    float box[8];
    if (ReadValue(weapon->weapon + 0x28, &data) && weapon->type < 0) {
        ReadValue(data + 0x330, &weapon->type);  // as RealHit.cpp TypeOf
    }
    if (data && Read(data + kBox, box, sizeof(box)) &&
        std::isfinite(box[2]) && std::isfinite(box[6]) && box[6] - box[2] >= kShortest &&
        box[6] - box[2] <= kLongest) {
        low = box[2];
        high = box[6];
        weapon->length = high - low;
        if (high - low > kPoleLength && !weapon->long_) {
            weapon->long_ = true;
            Log("parry: a weapon %.0f cm long (%.0f to %.0f): its whole length meets the blade",
                high - low, low, high);
        }
    }
    const float from[3] = {m[12] + way[0] * low, m[13] + way[1] * low, m[14] + way[2] * low};
    const float tip[3] = {m[12] + way[0] * high, m[13] + way[1] * high, m[14] + way[2] * high};
    weapon->motion.Add(now, m + 12, way);
    // The forearms that guard now (hand_to_hand.txt), each as a blade of the player's.
    for (int side = 0; side < 2; ++side) {
        if (g_arms.on && g_arms.guards[side]) {
            weapon->arms[side].Add(
                now, blade::Cross(weapon->motion, from, tip, g_arms.from[side], g_arms.to[side], low));
        }
    }
    if (!HasBlade()) {
        return;  // the forearms alone (no blade, no held guard)
    }
    // A held scabbard guards too (Scabbard.h): whichever of it and the blade is nearer.
    const float* hilt = g_hilt;
    const float* end = g_tip;
    weapon->bySecond = false;
    if (g_second && !g_bladeIsSecond) {
        const float middle[3] = {0.5f * (from[0] + tip[0]), 0.5f * (from[1] + tip[1]),
                                 0.5f * (from[2] + tip[2])};
        const auto nearest = [&](const float* a, const float* b) {
            return std::fmin(blade::PointToBlade(middle, a, b),
                             std::fmin(blade::PointToBlade(from, a, b),
                                       blade::PointToBlade(tip, a, b)));
        };
        if (nearest(g_secondFrom, g_secondTo) < nearest(g_hilt, g_tip)) {
            hilt = g_secondFrom;
            end = g_secondTo;
            weapon->bySecond = true;
        }
    }
    if (weapon->length > kPoleLength) {
        // Its point: whichever end is nearer the player's blade.
        weapon->approach.Update(now, std::fmin(blade::PointToBlade(from, hilt, end),
                                               blade::PointToBlade(tip, hilt, end)));
    }
    weapon->recent.Add(now, blade::Cross(weapon->motion, from, tip, hilt, end, low));
}

// How far out a weapon meets the blade: a pole's thrust further (pole_parry.txt `reach`).
float ReachOf(const Weapon& weapon) {
    return weapon.length > kPoleLength ? Pole().reach : 1.0f;
}

// The one to follow it with: its own, or the one that was not used for longest.
Weapon* Follow(uintptr_t address) {
    Weapon* use = &g_weapons[0];
    for (Weapon& weapon : g_weapons) {
        if (weapon.weapon == address) {
            weapon.tick = GetTickCount64();
            return &weapon;
        }
        if (weapon.tick < use->tick) {
            use = &weapon;
        }
    }
    use->weapon = address;
    use->tick = GetTickCount64();
    use->recent.Clear();
    use->motion = blade::Motion();
    use->cover = blade::Cover();
    use->id = kNoId;
    use->open = false;
    use->long_ = false;
    use->length = 0.0f;
    use->approach = blade::Approach();
    use->pressed = false;
    use->pressGuard = blade::Guard::None;
    use->openedAt = 0.0;
    use->pressedAt = 0.0;
    use->meetAt = 0.0;
    use->landed = false;
    use->health = 0.0f;
    use->type = -1;
    use->pressTick = 0;
    use->metId = kNoId;
    use->metAt = -1.0;
    use->metShut = false;
    use->metLogged = false;
    use->arms[0].Clear();
    use->arms[1].Clear();
    use->pressArm = -1;
    use->unmetAt = -1.0;
    use->lateId = kNoId;
    use->pulling = false;
    return use;
}

// Windows that opened or closed since the last frame. Enemies' only, and near Jin.
void TakeWindows(uintptr_t jin, double now) {
    // The attacks the game grades on Jin: followed now, so the blade's history of them is there
    // by their hit (and LB may be judged before it).
    for (std::atomic<uint64_t>& slot : g_coming) {
        const uintptr_t address = static_cast<uintptr_t>(slot.exchange(0, std::memory_order_acquire));
        const uintptr_t owner = address ? OwnerOf(address) : 0;
        float a[3] = {}, b[3] = {};
        if (!owner || owner == jin || realhit::IsAlly(owner) || !Read(owner + 0x180, a, sizeof(a)) ||
            !Read(jin + 0x180, b, sizeof(b))) {
            continue;
        }
        const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        if (dx * dx + dy * dy + dz * dz <= kNearJin * kNearJin) {
            Follow(address);
        }
    }
    for (std::atomic<uint64_t>& slot : g_pending) {
        const uint64_t value = slot.exchange(0, std::memory_order_acquire);
        if (!value) {
            continue;
        }
        const uintptr_t address = static_cast<uintptr_t>(value & ~1ull);
        const bool open = (value & 1) != 0;
        const uintptr_t owner = OwnerOf(address);
        float a[3] = {}, b[3] = {};
        if (!owner || owner == jin || !Read(owner + 0x180, a, sizeof(a)) ||
            !Read(jin + 0x180, b, sizeof(b))) {
            continue;
        }
        const float dx = a[0] - b[0], dy = a[1] - b[1], dz = a[2] - b[2];
        if (dx * dx + dy * dy + dz * dz > kNearJin * kNearJin) {
            continue;
        }
        // An ally's swing at a Mongol beside Jin is no attack on him (Sides.h).
        if (realhit::IsAlly(owner)) {
            continue;
        }
        if (open && realhit::IsEnemy(owner)) {
            realhit::NoteFoe(owner);  // he fights beside Jin: the aim and the tell know him
        }
        Weapon* weapon = Follow(address);
        if (open && !weapon->open) {
            weapon->openedAt = now;
            if (weapon->pressed) {
                StartGuarding(swing::GuardingWhy::Landed, owner);  // it lands
                Log("parry: the game's hit window opened %.0f ms after LB (for a %s)",
                    (now - weapon->pressedAt) * 1000.0, blade::Name(weapon->pressGuard));
            }
        }
        if (!open && weapon->open) {
            weapon->pressed = false;  // that attack is over: the next one gets its own press
            weapon->landed = false;
            weapon->metShut = true;   // the attack the mod met is over, too
        }
        weapon->open = open;
    }
}

// A block that waits for its attack's hit window (BladeBlock.h MayPressBeforeWindow): how
// many, said at most every 5 s.
uint32_t g_early = 0;
double g_earlyLog = 0.0;
void NoteEarly(uintptr_t owner, double now) {
    ++g_early;
    if (now - g_earlyLog >= 5.0) {
        g_earlyLog = now;
        Log("parry: %u block(s) waited for the attack's hit window (no LB before it; the last "
            "by %llX)",
            g_early, static_cast<unsigned long long>(owner));
        g_early = 0;
    }
}

constexpr double kMetSlowMost = 8.0;        // s: the longest slow motion the file allows, and more
constexpr uint64_t kMetSlowAfterMs = 400;
// Whether the attack the mod met itself still goes on (BladeBlock.h MetAttackHolds): its
// window not shut since, as the events say or the weapon has it now.
bool MetHolds(Weapon* weapon, double now) {
    if (weapon->metAt < 0.0) {
        return false;
    }
    uint8_t byte = 0;
    const bool shut = weapon->metShut || (ReadValue(weapon->weapon + kWindow, &byte) && byte != 1);
    // In the perfect's slow motion his attack lasts as long as the world is slow: the rest of it
    // stays the mod's until its window shuts (kMetHolds is in real time), and a moment after.
    if (!shut && now - weapon->metAt <= kMetSlowMost && PerfectLately(kMetSlowAfterMs)) {
        return true;
    }
    return blade::MetAttackHolds(now - weapon->metAt, shut);
}

// Whether B (the game's dodge) was pressed after this weapon's LB (BladeBlock.h PressCounts).
bool DodgedSince(const Weapon* weapon) {
    return weapon->pressTick != 0 && input::LastGuardWasDodge() &&
           input::LastGuardPress() > weapon->pressTick;
}

// Mushin's focus: LB is not pressed for the game (Press), said at most every 2 s.
double g_mushinNoPressLog = -10.0;
double g_perfectNoLog = -10.0;  // "no perfect against ... yet", at most every 0.25 s

// A perfect's guard is held through the hit (the game grades it then: live 2026-12-10, LB
// 263 ms before the hit and let go after 150 ms gave no perfect), and let go soon after for the
// counter: the blades' meeting (`eta` s) plus kPerfectAfterMs, kTapMs to kPerfectMostMs.
unsigned PerfectHoldMs(float eta) {
    const float ms = std::isfinite(eta) ? eta * 1000.0f + kPerfectAfterMs : 0.0f;
    return static_cast<unsigned>(std::fmin(std::fmax(ms, static_cast<float>(kTapMs)), kPerfectMostMs));
}

// How fast the attacker's blade where it crosses Jin's comes toward Jin's chest (cm/s), or NaN
// (BladeBlock.h PerfectMeets).
float TowardJin(const blade::Crossing& at) {
    constexpr float kChest = 130.0f;  // cm above his feet
    float feet[3] = {};
    if (!g_jin || at.distance >= 1.0e8f || !Read(g_jin + 0x180, feet, sizeof(feet))) {
        return std::nanf("");
    }
    const float chest[3] = {feet[0], feet[1], feet[2] + kChest};
    return blade::TowardPoint(at.at, at.move, chest);
}

// game_parry.txt: the blade is set to meet this weapon's open attack, so press LB once for it.
void Press(Weapon* weapon, uintptr_t owner, double now) {
    if (!g_gameParry.load(std::memory_order_relaxed)) {
        return;
    }
    // Not in Mushin's focus (the owner after bout 220: "it kept trying to lock me in this
    // blocking animation"): LB makes the attack the game's block, whose paired reaction takes
    // Jin's body (9 Blocked, 0.27 to 0.42 s each, bout 220 20:57:32 to :34). The blade's meeting
    // is the mod's own block instead (Meets: no animation of Jin's). `strike dive|x`: as before.
    if (mushin::Active() && mushin::StrikeMoveNow() == mushin::StrikeMove::Own) {
        if (now - g_mushinNoPressLog >= 2.0) {
            g_mushinNoPressLog = now;
            Log("parry: in %s's focus no LB for the game against %llX: the game's block is a "
                "paired animation that takes Jin's body; the mod's own block meets it",
                mushin::kName, static_cast<unsigned long long>(owner));
        }
        return;
    }
    // An attack the mod already met itself stays the mod's: LB now would hand the rest of its
    // requests to the game's late guard (bout 227: four deaths to poles).
    if (MetHolds(weapon, now)) {
        if (!weapon->metLogged) {
            weapon->metLogged = true;
            Log("parry: no LB for the game against %llX: the mod met this attack %.0f ms ago, "
                "and the rest of it is the mod's until its window shuts",
                static_cast<unsigned long long>(owner), (now - weapon->metAt) * 1000.0);
        }
        return;
    }
    // Its hit already came, and the blade did not meet it: a guard now is too late (BladeBlock.h
    // HitCameUnmet), not a parry of a blow that has landed.
    if (blade::HitCameUnmet(now - weapon->unmetAt)) {
        if (weapon->lateId != weapon->id) {
            weapon->lateId = weapon->id;
            Log("parry: no guard against %llX: its hit came %.0f ms ago and the blade did not meet it "
                "(too late)",
                static_cast<unsigned long long>(owner), (now - weapon->unmetAt) * 1000.0);
        }
        return;
    }
    // Before the dodge and slow motion below, so a press that was never used does not
    // stay set through them (bout 14: one 4095 ms old was still taken for the hit).
    if (weapon->pressed && !weapon->open && now - weapon->pressedAt > kRearm) {
        weapon->pressed = false;  // it never came
    }
    // Not over the player's own dodge (B), or in the game's slow motion after one or a
    // perfect parry: LB then turned the dash strike into a guard (2026-12-02).
    if (SlowMotion() || (input::LastGuardWasDodge() &&
                         GetTickCount64() - input::LastGuardPress() < kAfterDodgeMs)) {
        return;
    }
    // A block held early can still become a parry, once, if the swing comes after it. A parry
    // whose guard was let go before its strike may be pressed again, for a perfect only
    // (ParryWindow.h MayPressAgainForPerfect).
    const bool again = parrywindow::MayPressAgainForPerfect(
        weapon->pressed, weapon->pressGuard == blade::Guard::Block, input::LeftShoulderDown(), weapon->open,
        now - weapon->pressedAt);
    if (weapon->pressed && weapon->pressGuard != blade::Guard::Block && !again) {
        return;
    }
    blade::Crossing at;
    float eta = 0.0f;
    bool closing = weapon->recent.Closing(now, &at, &eta);
    bool byPoint = false;
    const bool pole = weapon->length > kPoleLength;
    const blade::PoleParry poleParry = Pole();
    if (pole) {
        // A thrust: timed by its point (BladeBlock.h ThrustTiming).
        const blade::Crossing closest = weapon->recent.Nearest(now);
        const float pointEta = weapon->approach.eta();
        if (blade::ThrustTiming(closest.distance, pointEta, poleParry.reach) &&
            (!closing || pointEta < eta)) {
            at = closest;
            eta = pointEta;
            closing = true;
            byPoint = true;
        }
    }
    if (!closing) {
        return;
    }
    // A second blade in the other hand (dual_wield.txt) is graded by its own swing, one hand.
    // A blade held in reverse by its own turn where it meets (MineAt), as a forward one.
    const bool second = weapon->bySecond && g_secondBlade;
    const bool reverse = g_reverse[second ? 1 : 0].load(std::memory_order_relaxed);
    float swing = 0.0f;
    blade::Guard guard = blade::Guard::None;
    float mine[3] = {};
    float turned = 0.0f;
    // The hand's weapon grades it by its own row (DefenseEvents.h: the katana's is 1, as before).
    const defense::Rules& rules = RulesOfHand(second);
    {
        const UseTips tips(second);
        swing = Swing(now);
        turned = Turned(now);
        const float gOff = defense::GradeAngle(rules, at.off);
        const float gSwing = defense::GradeSwing(rules, swing);
        const float gTurned = defense::GradeTurn(rules, turned);
        guard = blade::ClassifySwing(gOff, gSwing, g_twoHands && !second,
                                     g_swing[0].load(std::memory_order_relaxed), PerfectSwing(),
                                     gTurned, parrywindow::X());
        MineAt(reverse, at.mine, mine);
        guard = pole ? blade::ClassifyPoleThrust(gOff, gSwing, gTurned, mine, at.move, poleParry)
                     : blade::Against(guard, mine, at.move);
    }
    // Parries only (ParriesOnly.h): no LB for a plain block; a hit that meets it lands.
    if (OnlyParries() && guard == blade::Guard::Block) {
        if (now - weapon->notParryLog >= 0.5) {
            weapon->notParryLog = now;
            if (Mag().hold) {
                Log("parry: no LB against %llX for a held guard (blade %.0f cm/s, %s; a soft parry is %.0f, "
                    "%.1f cm apart): the mod meets it at its hit if the blade is in its path (hold_blocks)",
                    static_cast<unsigned long long>(owner), swing,
                    blade::NotParryWhy(swing, g_swing[0].load(std::memory_order_relaxed)),
                    g_swing[0].load(std::memory_order_relaxed), at.distance);
            } else {
                Log("parry: no LB against %llX: not a parry (blade %.0f cm/s, %s; a soft parry is %.0f): "
                    "parries only, a held guard blocks nothing",
                    static_cast<unsigned long long>(owner), swing,
                    blade::NotParryWhy(swing, g_swing[0].load(std::memory_order_relaxed)),
                    g_swing[0].load(std::memory_order_relaxed));
            }
        }
        return;
    }
    if (guard == blade::Guard::None || (weapon->pressed && guard == blade::Guard::Block) ||
        (again && guard != blade::Guard::Perfect)) {
        return;
    }
    // Its window as the weapon has it now, too, in case the event was not taken yet.
    uint8_t windowByte = 0;
    const bool windowOpen = weapon->open || (ReadValue(weapon->weapon + kWindow, &windowByte) &&
                                             windowByte == 1);
    if (again && windowOpen) {
        return;  // its last grade is past: the mod meets it at the hit
    }
    // An attack on Jin (BladeBlock.h PerfectMeets): its window open, the game grading it on Jin,
    // or a pole's thrust timed by its point. Without the game's grades hooked, the window alone
    // cannot tell early enough, so a soft parry is not held back then.
    const bool attackOn = windowOpen || byPoint || dodgewindow::ParryAttackComing(weapon->weapon);
    if (guard == blade::Guard::Soft && !attackOn && dodgewindow::ParryGradesHooked()) {
        return;  // no attack on Jin: his own swing toward a held blade is no parry
    }
    float towardJin = std::nanf("");
    if (guard == blade::Guard::Perfect) {
        towardJin = TowardJin(at);
        const blade::PerfectWhy why =
            blade::PerfectMeets(at.distance, eta, ReachOf(*weapon), byPoint, attackOn, towardJin);
        if (why != blade::PerfectWhy::Meets) {
            if (now - g_perfectNoLog >= 0.25) {
                g_perfectNoLog = now;
                Log("parry: no perfect against %llX yet: %s (%.1f cm apart, %.0f ms before they meet, "
                    "its blade %.0f cm/s toward Jin, %s)",
                    static_cast<unsigned long long>(owner), blade::PerfectWhyName(why), at.distance,
                    eta * 1000.0f, towardJin, windowOpen ? "its window open" : attackOn ? "the game grades it" : "no window");
            }
            // Apart: judged again as they close. No attack coming at Jin: no parry at all (his own
            // swing at a guarding foe is a cut, met by that foe's guard as the game has it).
            return;
        }
    }
    if (!blade::MayPressBeforeWindow(guard, windowOpen, byPoint)) {
        NoteEarly(owner, now);
        return;
    }
    float lead = g_lead[guard == blade::Guard::Perfect ? 0
                        : guard == blade::Guard::Soft  ? 1
                                                       : 2]
                     .load(std::memory_order_relaxed);
    if (pole) {
        // A pole's parry at contact, not early (pole_parry.txt soft_lead, perfect_lead).
        lead = blade::PoleLead(guard, poleParry, g_lead[2].load(std::memory_order_relaxed));
    }
    const float reach = ReachOf(*weapon);
    const bool coming =
        at.distance <= kComing * reach * (lead > 0.4f ? lead / 0.4f : 1.0f) && eta <= lead;
    if (!(coming ||
          (weapon->open && at.distance <= blade::kNear * defense::GradeReach(rules, reach)))) {
        return;
    }
    const bool upgrade = weapon->pressed && !again;
    weapon->pressed = true;
    weapon->pressedAt = now;
    weapon->pressTick = GetTickCount64();
    weapon->meetAt = now + std::fmin(eta, 1.5f);
    weapon->pressGuard = guard;
    weapon->pressArm = -1;
    if (!upgrade) {
        weapon->landed = false;
        weapon->health = Health();
    }
    if (guard != blade::Guard::Block) {
        StartGuarding(swing::GuardingWhy::Parry, owner);  // a parry, now
    }
    if (guard == blade::Guard::Perfect) {
        g_perfectTick.store(GetTickCount64(), std::memory_order_relaxed);
    }
    {
        // Before the press, so that it is never newer than the time the pad gives LB.
        std::lock_guard lock(g_guardFoesLock);
        g_guardFoes.Note(owner, GetTickCount64(), guard == blade::Guard::Block);
    }
    // Let go of the block for a moment, so the game sees a new press: its parry. A soft
    // parry goes on as the block after it, if the swing came early (3 of 3 such parries
    // lost health when the block was let go 190 ms after the new press). Not a perfect
    // one: LB is let go for the game's slow-motion counter, as before. By key (DirectBlock.h):
    // the guard asked again, a new start, the same hold.
    const bool byKey =
        upgrade ? GuardForGame(guard == blade::Guard::Perfect ? PerfectHoldMs(eta) : kTapMs, true, kGapMs,
                               guard == blade::Guard::Soft, blade::Name(guard))
                : GuardForGame(guard == blade::Guard::Block     ? kHoldMs
                               : guard == blade::Guard::Perfect ? PerfectHoldMs(eta)
                                                                : kTapMs,
                               false, 0, false, blade::Name(guard));
    NoteGuard(weapon, owner, guard, false, now);
    if (!g_recoil.load(std::memory_order_relaxed)) {
        // With recoil.txt, when it lands (Land).
        const float into = -(mine[0] * at.move[0] + mine[1] * at.move[1] + mine[2] * at.move[2]);
        const float theirs = std::sqrt(at.move[0] * at.move[0] + at.move[1] * at.move[1] +
                                       at.move[2] * at.move[2]);
        xr::ClashFelt(FeelOf(guard, g_twoHands, at.off, at.along,
                             theirs >= blade::kMoving ? std::fmax(0.0f, into / theirs) : swing),
                      AttackOf(weapon->type, weapon->length, at.move));
    }
    Log("parry: %s%s for %s by %llX, %s %.0f ms into its window, %.0f ms before they meet: %s "
        "(%.1f cm apart, %.1f deg from a right angle, swing %.0f cm/s, turned %.0f deg, %s)%s%s",
        byKey ? "the guard by key" : "LB",
        upgrade ? " AGAIN (the block becomes a parry)"
        : again ? " AGAIN (the earlier guard was let go before its strike)"
                : "",
        byPoint ? "a pole's thrust, timed by its point," : pole ? "a pole's attack" : "an attack",
        static_cast<unsigned long long>(owner), weapon->open ? "in" : "BEFORE",
        weapon->open ? (now - weapon->openedAt) * 1000.0 : 0.0, eta * 1000.0f,
        blade::Name(guard), at.distance, at.off, swing, turned,
        g_twoHands ? "both hands" : "one hand", reverse ? " (reverse grip)" : "",
        !pole                            ? ""
        : guard == blade::Guard::Perfect ? " (pole: a flick into the shaft)"
        : guard == blade::Guard::Soft    ? " (pole: the blade across its line)"
                                         : " (pole: not across its line)");
    if (guard == blade::Guard::Perfect) {
        Log("parry: the perfect's reason: %s (%.1f cm apart of %.0f, its blade %.0f cm/s toward Jin, %s)",
            blade::PerfectWhyName(blade::PerfectWhy::Meets), at.distance,
            blade::kPerfectApart * ReachOf(*weapon), towardJin,
            windowOpen ? "its window open" : byPoint ? "a thrust by its point" : "the game grades it on Jin");
    }
    PublishGuard(guard, HandWeapon(second), second ? 1 : 0, owner, at.distance, at.off, swing);
}

// Keeps the game's guard (the asked one, or the mod's LB) up `ms` more from now, if it is up: a
// shorter hold never cuts a longer one, and a guard already let go is not asked again here.
void KeepGuardUp(unsigned ms) {
    const uint64_t tick = GetTickCount64();
    directblock::Hold& held = directblock::Held();
    if (held.Holding(tick)) {
        if (held.Left(tick) * 2 < ms) held.Begin(tick, ms, held.Thing(), true);
        return;
    }
    const unsigned long long pad = input::LeftShoulderHoldLeft();
    if (pad > 0 && pad * 2 < ms) input::HoldLeftShoulder(ms, input::PressWho::BlockHit);
}

// A perfect's guard (Press) is held until its strike while the game grades that attack on Jin,
// then a little past the window's opening (ParryWindow.h PerfectGuardMoreMs), so the game's last
// grade before the strike sees the guard up and the mod's judgment makes it the game's perfect.
void HoldPerfect(Weapon* weapon, double now) {
    if (!weapon->pressed || weapon->pressGuard != blade::Guard::Perfect || weapon->pressArm >= 0 ||
        !g_gameParry.load(std::memory_order_relaxed) || !dodgewindow::ParryGradesHooked()) {
        return;
    }
    const double sinceOpen =
        weapon->open && weapon->openedAt >= weapon->pressedAt ? now - weapon->openedAt : -1.0;
    const unsigned ms = parrywindow::PerfectGuardMoreMs(now - weapon->pressedAt, sinceOpen,
                                                        dodgewindow::ParryAttackComing(weapon->weapon));
    if (ms) {
        KeepGuardUp(ms);
    }
}

bool ArmsOn() { return g_arms.on && (g_arms.guards[0] || g_arms.guards[1]); }

// The reach (cm) of a side's guard: a held shield's half width, else hand_to_hand.txt's.
float ArmReach(int side) {
    return shieldguard::Reach(g_arms.shield[side], g_arms.shieldReach[side], g_arms.reach);
}

// Each image (the camera update): how the forearms move, against his root.
void TrackArms(double now) {
    for (int side = 0; side < 2; ++side) {
        if (g_arms.on && g_arms.known[side]) {
            g_armTrack[side].Add(now, g_arms.from[side], g_arms.to[side], g_arms.root);
        } else {
            g_armTrack[side].Clear();
        }
    }
}

// Parries only (ParriesOnly.h): when a forearm's guard was last taken away (Now()) and its swing
// (cm/s), each side, for the log when the hit lands (LogArmsMissed).
double g_armNotParryAt[2] = {-10.0, -10.0};
float g_armNotParrySwing[2] = {0.0f, 0.0f};

// What the forearms make of this weapon's attack now (hand_to_hand.txt), beside the blade's
// (`bladeAt`, `bladeMet`): the guard that meets it by the collision layer's rule, the nearest
// that met (WeaponCollide.h PickGuard). The side of the forearm that takes it, or -1 (the blade
// keeps it, or nothing met it). `closing`: from the newest crossing as it closes in (for LB),
// not the nearest of the last 0.25 s.
int MeetArms(Weapon* weapon, double now, const blade::Crossing& bladeAt, bool bladeMet, bool closing,
             blade::Crossing* at, blade::Guard* guard, float* swing, float* eta = nullptr) {
    weaponcollide::GuardHit hits[3];
    hits[0].kind = weaponcollide::GuardKind::Blade;
    hits[0].met = bladeMet;
    hits[0].distance = bladeAt.distance;
    blade::Crossing crossed[2];
    blade::Guard grade[2] = {blade::Guard::None, blade::Guard::None};
    float swings[2] = {0.0f, 0.0f}, etas[2] = {1.0e9f, 1.0e9f};
    for (int side = 0; side < 2; ++side) {
        weaponcollide::GuardHit& hit = hits[1 + side];
        hit.kind = weaponcollide::GuardKind::Forearm;
        hit.side = side;
        if (!g_arms.on || !g_arms.guards[side]) {
            continue;
        }
        if (closing) {
            if (!weapon->arms[side].Closing(now, &crossed[side], &etas[side])) {
                continue;
            }
        } else {
            crossed[side] = weapon->arms[side].Nearest(now);
        }
        float move[3];
        g_armTrack[side].MotionAt(crossed[side].mine, move);
        // The bare hands' block surface (HandWeapon.h), hand_to_hand.txt's numbers. Closing
        // in, it is graded before it is in reach (PressArm times LB by `coming`).
        const weapon::BlockSurface forearm =
            unarmed::ForearmsOf(ArmReach(side), g_arms.soft,
                                parrywindow::PerfectSpeedOr(g_arms.perfect, parrywindow::X(), g_arms.soft));
        // A pole's attack (a spear's sweep or thrust): held across it is a soft parry, a flick
        // into it a perfect one (Unarmed.h PoleArmGrade, the owner 2026-12-11).
        const float reachScale = closing ? 1.0e6f : ReachOf(*weapon);
        // A shield (ShieldGuard.h) meets a pole as any attack.
        grade[side] = weapon->length > kPoleLength && !g_arms.shield[side]
                          ? unarmed::PoleArmGrade(forearm, crossed[side], move, g_arms.mayParry[side],
                                                  reachScale, &swings[side])
                          : weapon::GuardGrade(forearm, crossed[side], move, g_arms.mayParry[side],
                                               reachScale, &swings[side]);
        // Parries only: a forearm held still (or a hand that holds something) blocks nothing,
        // and one only held across a pole is no parry: the arm must swing into it.
        // A shield held still blocks, parries only or not (ShieldGuard.h Grade).
        const blade::Guard graded = grade[side];
        // hold_blocks (MagneticBlock.h) is the blade's: a bare forearm held still is still no guard.
        grade[side] = shieldguard::Grade(graded, g_arms.shield[side], swings[side], forearm.soft, OnlyParries());
        if (blade::ParriesOnlyDropped(graded, grade[side])) {
            g_armNotParryAt[side] = now;
            g_armNotParrySwing[side] = swings[side];
        }
        hit.met = grade[side] != blade::Guard::None;
        hit.distance = crossed[side].distance;
    }
    const int pick = weaponcollide::PickGuard(hits, 3);
    if (pick < 1) {
        return -1;
    }
    const int side = pick - 1;
    *at = crossed[side];
    *guard = grade[side];
    *swing = swings[side];
    if (eta) {
        *eta = etas[side];
    }
    return side;
}

// An attack that struck with the forearms' guard on and neither forearm met it: why, each side
// (where the arm was, or how far it was from the attack against the reach), on one line.
void LogArmsMissed(const Weapon* weapon, uintptr_t owner, double now) {
    if (!g_arms.on) {
        return;
    }
    char sides[2][96];
    for (int side = 0; side < 2; ++side) {
        const unarmed::ArmPlace place = static_cast<unarmed::ArmPlace>(g_arms.place[side]);
        if (!g_arms.known[side]) {
            std::snprintf(sides[side], sizeof(sides[side]), "not known");
        } else if (!g_arms.guards[side]) {
            std::snprintf(sides[side], sizeof(sides[side]), "no guard (%s)", unarmed::PlaceName(place));
        } else if (now - g_armNotParryAt[side] <= blade::kRecent) {
            std::snprintf(sides[side], sizeof(sides[side]),
                          "not a parry (arm %.0f cm/s, %s): parries only, the hit lands",
                          g_armNotParrySwing[side], blade::NotParryWhy(g_armNotParrySwing[side], g_arms.soft));
        } else {
            const blade::Crossing at = weapon->arms[side].Nearest(now);
            std::snprintf(sides[side], sizeof(sides[side]), "%s, %.1f cm from it (reach %.0f)",
                          g_arms.shield[side] ? "the held shield missed it" : unarmed::PlaceName(place),
                          at.distance < 1.0e8f ? at.distance : -1.0f,
                          ArmReach(side) * ReachOf(*weapon));
        }
    }
    Log("armguard: NOT met: the attack by %llX (%s, %.0f cm) struck: left %s; right %s",
        static_cast<unsigned long long>(owner), weapon->length > kPoleLength ? "a pole" : "a weapon",
        weapon->length, sides[0], sides[1]);
}

// "armguard: left parried 1A2B3C (12 cm along the forearm)" and what made it so.
void LogArm(int side, blade::Guard guard, uintptr_t owner, const blade::Crossing& at, float swing,
            const char* how) {
    if (g_arms.shield[side]) {
        // ShieldGuard.h: a held shield took it.
        Log("shield: %s, held in the %s hand, %s the attack by %llX: a %s, %.1f cm from its middle line "
            "(reach %.0f), swung %.0f cm/s, %s",
            g_arms.shieldName[side] && g_arms.shieldName[side][0] ? g_arms.shieldName[side] : "a shield",
            unarmed::HandName(side), guard == blade::Guard::Block ? "BLOCKED" : "PARRIED",
            static_cast<unsigned long long>(owner), blade::Name(guard), at.distance, ArmReach(side), swing, how);
        PublishGuard(guard, defense::Weapon::Hands, side, owner, at.distance, at.off, swing);
        return;
    }
    Log("armguard: %s %s %llX (%.0f cm along the forearm, %s): a %s, %.1f cm apart, the arm's "
        "swing %.0f cm/s, %s",
        unarmed::HandName(side), guard == blade::Guard::Block ? "blocked" : "parried",
        static_cast<unsigned long long>(owner),
        unarmed::AlongForearm(g_arms.from[side], g_arms.to[side], at.mine),
        unarmed::PlaceName(static_cast<unarmed::ArmPlace>(g_arms.place[side])), blade::Name(guard),
        at.distance, swing,
        how);
    PublishGuard(guard, defense::Weapon::Hands, side, owner, at.distance, at.off, swing);
}

// game_parry.txt with the katana in a hand (Unarmed.h ArmMayPressLB): a forearm set to meet
// this weapon's open attack, nearer it than the blade, presses LB as the blade would (Press),
// graded by the arm's own swing. Never with the katana stored: LB would draw it.
void PressArm(Weapon* weapon, uintptr_t owner, double now) {
    if (!unarmed::ArmMayPressLB(g_arms.katanaDrawn && HasBlade(),
                                g_gameParry.load(std::memory_order_relaxed)) ||
        !ArmsOn() || weapon->pressed || SlowMotion() || blade::HitCameUnmet(now - weapon->unmetAt) ||
        (mushin::Active() && mushin::StrikeMoveNow() == mushin::StrikeMove::Own) ||
        MetHolds(weapon, now) ||
        (input::LastGuardWasDodge() && GetTickCount64() - input::LastGuardPress() < kAfterDodgeMs)) {
        return;
    }
    blade::Crossing bladeAt, at;
    float bladeEta = 0.0f, eta = 1.0e9f, swing = 0.0f;
    const bool bladeClosing = weapon->recent.Closing(now, &bladeAt, &bladeEta);
    blade::Guard guard = blade::Guard::None;
    const int side = MeetArms(weapon, now, bladeAt, bladeClosing, true, &at, &guard, &swing, &eta);
    if (side < 0) {
        return;
    }
    uint8_t windowByte = 0;
    const bool windowOpen = weapon->open || (ReadValue(weapon->weapon + kWindow, &windowByte) &&
                                             windowByte == 1);
    if (!blade::MayPressBeforeWindow(guard, windowOpen, false)) {
        NoteEarly(owner, now);
        return;
    }
    const float lead = g_lead[guard == blade::Guard::Perfect ? 0
                              : guard == blade::Guard::Soft  ? 1
                                                             : 2]
                           .load(std::memory_order_relaxed);
    const float reach = ReachOf(*weapon);
    const bool coming =
        at.distance <= kComing * reach * (lead > 0.4f ? lead / 0.4f : 1.0f) && eta <= lead;
    if (!(coming || (weapon->open && at.distance <= ArmReach(side) * reach))) {
        return;
    }
    weapon->pressed = true;
    weapon->pressedAt = now;
    weapon->pressTick = GetTickCount64();
    weapon->meetAt = now + std::fmin(eta, 1.5f);
    weapon->pressGuard = guard;
    weapon->pressArm = side;
    weapon->landed = false;
    weapon->health = Health();
    if (guard != blade::Guard::Block) {
        StartGuarding(swing::GuardingWhy::Parry, owner);
    }
    if (guard == blade::Guard::Perfect) {
        g_perfectTick.store(GetTickCount64(), std::memory_order_relaxed);
        NoteArmPerfect(owner, side, false, swing);
    }
    {
        std::lock_guard lock(g_guardFoesLock);
        g_guardFoes.Note(owner, GetTickCount64(), guard == blade::Guard::Block);
    }
    if (g_arms.shield[side]) {  // before the game's guard makes its sounds
        shieldsound::GuardAsked(side, g_arms.shieldName[side], owner, at.at, swing,
                                static_cast<unsigned>(std::fmin(std::fmax(eta, 0.0f), 1.5f) * 1000.0f));
    }
    const bool byKey = GuardForGame(guard == blade::Guard::Block ? kHoldMs : kTapMs, false, 0, false,
                                    "a forearm's guard");
    NoteGuard(weapon, owner, guard, false, now);
    char how[112];
    std::snprintf(how, sizeof(how), "%s for the game's guard (the katana is in a hand), %.0f ms before they meet",
                  byKey ? "the guard by key" : "LB", eta * 1000.0f);
    LogArm(side, guard, owner, at, swing, how);
}

// What met the blade, for Show. `at` is where the blades were nearest; if they never were,
// the middle of the blade stands in.
Met MetBy(const Weapon* weapon, uintptr_t owner, blade::Guard guard, Source source,
          const blade::Crossing& at) {
    Met met;
    met.guard = guard;
    met.twoHands = g_twoHands;
    met.source = source;
    met.owner = owner;
    const bool crossed = at.distance < 1.0e8f;
    for (int k = 0; k < 3; ++k) {
        met.at[k] = crossed ? at.at[k] : 0.5f * (g_hilt[k] + g_tip[k]);
        met.move[k] = crossed ? at.move[k] : 0.0f;
    }
    if (crossed) {
        met.off = at.off;
        met.along = at.along;
    }
    // The blade's swing into the attack: against the way the enemy's blade moved, if known,
    // else its fastest just now.
    met.swing = Swing(Now());
    const float theirs = std::sqrt(met.move[0] * met.move[0] + met.move[1] * met.move[1] +
                                   met.move[2] * met.move[2]);
    if (theirs >= blade::kMoving && std::isfinite(theirs)) {
        float mine[3];
        TipVelocity(mine);
        const float into =
            -(mine[0] * met.move[0] + mine[1] * met.move[1] + mine[2] * met.move[2]) / theirs;
        met.swing = std::isfinite(into) ? std::fmax(0.0f, into) : met.swing;
    }
    if (weapon) {
        met.type = weapon->type;
        met.length = weapon->length;
    }
    float from[3] = {}, to[3] = {};
    if (owner && g_jin && Read(owner + 0x180, from, sizeof(from)) &&
        Read(g_jin + 0x180, to, sizeof(to))) {
        const float dx = to[0] - from[0], dy = to[1] - from[1];
        const float size = std::sqrt(dx * dx + dy * dy);
        if (size > 1.0f && std::isfinite(size)) {
            met.away[0] = dx / size;
            met.away[1] = dy / size;
        }
    }
    return met;
}

// hold_blocks' chip (MagneticBlock.h ChipDamage): a held block lets a little of the attack
// through, by its weight, and never Jin's last point of health. The health taken, or 0.
float Chip(const Weapon* weapon) {
    const magblock::Settings mag = Mag();
    float health = 0.0f, most = 0.0f;
    if (!g_jin || !(mag.chip > 0.0f) || !ReadValue(g_jin + 0x1974, &health) ||
        !ReadValue(g_jin + 0x1970, &most)) {
        return 0.0f;
    }
    const float mass = recoil::Mass(recoil::ClassOf(weapon ? weapon->type : -1, weapon ? weapon->length : 0.0f));
    const float chip = magblock::ChipDamage(mag.chip, mass, most, health);
    if (!(chip > 0.0f) || !WriteFloat(g_jin + 0x1974, health - chip)) {
        return 0.0f;
    }
    return chip;
}

// recoil.txt: the game's guard of this weapon's attack lands now, if it does.
void Land(Weapon* weapon, uintptr_t owner, double now) {
    if (!g_recoil.load(std::memory_order_relaxed) || !weapon->pressed || weapon->landed ||
        !weapon->open) {
        return;
    }
    const blade::Crossing at = weapon->recent.Nearest(now);
    // The game's block makes a blocked hit on Jin, which is more exact (TakeBlocked).
    const bool late = weapon->pressGuard != blade::Guard::Block &&
                      now >= weapon->meetAt + kLateMeet;
    if (!(at.distance <= kTouch) && !late) {
        return;
    }
    weapon->landed = true;
    if (Health() < weapon->health - 0.01f) {
        return;  // it hit him: the game's guard did not stop it
    }
    Met met = MetBy(weapon, owner, weapon->pressGuard, Source::GameParry, at);
    met.arm = weapon->pressArm;  // a forearm's LB (PressArm): no blade is pushed
    Show(met);
}

// recoil.txt: hits on Jin that the game blocked since the last frame (BlockedOnJin).
void TakeBlocked(double now) {
    for (std::atomic<uintptr_t>& slot : g_blocked) {
        const uintptr_t attacker = slot.exchange(0, std::memory_order_acquire);
        if (attacker) {
            realhit::NoteAttackerOfJin(attacker);  // the game blocked his hit on Jin
        }
        if (!attacker || !HasBlade()) {
            continue;
        }
        Weapon* found = nullptr;
        for (Weapon& weapon : g_weapons) {
            if (weapon.weapon && OwnerOf(weapon.weapon) == attacker &&
                (!found || weapon.pressed || weapon.open)) {
                found = &weapon;
            }
        }
        if (found && found->landed) {
            continue;  // its push was already shown
        }
        const blade::Guard guard =
            found && found->pressed ? found->pressGuard : blade::Guard::Block;
        if (found) {
            found->landed = true;
        }
        Met met = MetBy(found, attacker, guard, Source::GameBlock,
                        found ? found->recent.Nearest(now) : blade::Crossing());
        met.arm = found && found->pressed ? found->pressArm : -1;
        Show(met);
    }
}

// Whether the real blade meets the attack that this request is for.
// --- The shield brace (ShieldBrace.h, 2026-12-18) ----------------------------------------------

std::mutex g_braceLock;
shieldbrace::Shove g_braceShove[2];  // under g_braceLock
uint32_t g_braceNumber = 0;          // the camera update's
constexpr float kBraceBlow = 600.0f;  // cm/s: the blow's speed for its sound and feel (not measured)

// What kind of attack the hit of `address` (his gadget) is: the game's "can Jin block it" and
// whether the gadget is a shield.
shieldbrace::Kind BraceKind(uintptr_t address, int32_t* type, int* canBlock) {
    uintptr_t data = 0;
    *type = -1;
    if (ReadValue(address + 0x28, &data)) {
        ReadValue(data + 0x330, type);  // as Look
    }
    *canBlock = noglints::CanBlock(address, g_jin);
    return shieldbrace::KindOf(*canBlock, *type >= 0 && weapontypes::Is(*type, weapontypes::Kind::Shield));
}

// The held shield best turned toward `owner` (either hand), and how.
struct Brace {
    bool held = false;
    realhit::HeldShieldNow shield;
    shieldbrace::Facing facing;
};
Brace BraceToward(uintptr_t owner) {
    Brace best;
    float him[3] = {};
    const bool where = Read(owner + 0x180, him, sizeof(him));
    for (int side = 0; side < 2; ++side) {
        realhit::HeldShieldNow now;
        if (!realhit::HeldShield(side, &now)) continue;
        shieldbrace::Facing f;
        if (where) {
            f = shieldbrace::Faces(now.normal, now.centre, him);
        } else {
            f.why = "where he is is not known";
        }
        if (!best.held || (f.ok && !best.facing.ok) || (f.ok == best.facing.ok && f.off < best.facing.off)) {
            best.held = true;
            best.shield = now;
            best.facing = f;
        }
    }
    return best;
}

// The impact of a braced bash on the player: the body shoved back along the blow (the attack
// lunge's push), the shield arm knocked back (ShieldShove), a hard thump in that hand and both.
// Its words into `out` for the log.
void BraceShove(int side, uintptr_t owner, float mass, const shieldbash::Config& config, char* out, size_t size) {
    float him[3] = {}, mine[3] = {}, away[2] = {0.0f, 0.0f};
    const bool wayKnown = g_jin && Read(owner + 0x180, him, sizeof(him)) && Read(g_jin + 0x180, mine, sizeof(mine)) &&
                          shieldbrace::Away(him, mine, away);
    const shieldbash::Config c = shieldbash::Valid(config);
    const float body = wayKnown ? shieldbrace::PushCm(c.bracePush, mass) : 0.0f;
    if (body > 0.0f) {
        lunge::Request r;
        r.aim.toward = lunge::Toward::None;
        r.aim.who = 0;
        r.aim.way[0] = away[0];
        r.aim.way[1] = away[1];
        r.aim.gap = -1.0f;
        r.source = lunge::Source::Blunt;
        r.number = 0xB8000000u | (++g_braceNumber & 0x00FFFFFFu);
        r.speed = kBraceBlow;
        r.distance = body;
        r.seconds = shieldbrace::kPushSeconds;
        r.stopShort = 0.0f;
        roommove::Lunge(r);  // refused (and said) by the lunge's own gates: riding, a pair, a wall
    }
    const float arm = shieldbrace::ArmCm(mass);
    if (wayKnown && (side == 0 || side == 1)) {
        const float way[3] = {away[0], away[1], 0.0f};
        std::lock_guard lock(g_braceLock);
        g_braceShove[side].Start(way, arm, Now());
    }
    xr::PunchPulse(side == 0 ? 0 : 1, 1.0f);  // a hard thump in the shield's hand
    xr::CuePulse(0.8f, 160, haptics::Category::Impact);  // and the blow through both
    std::snprintf(out, size, "the body shoved %.0f cm back over %.2f s (shield_brace_push %.0f, x%.2f by his weapon), "
                  "the shield arm %.0f cm, a hard thump%s",
                  body, shieldbrace::kPushSeconds, c.bracePush, shieldbrace::Weight(mass), wayKnown ? arm : 0.0f,
                  wayKnown ? "" : " (no way from him to the player: no shove)");
}

bool Meets(uintptr_t request) {
    uintptr_t target = 0, address = 0;
    uint32_t id = kNoId;
    if (!g_on.load(std::memory_order_relaxed) ||
        GetCurrentThreadId() != g_thread.load(std::memory_order_relaxed) || !g_jin ||
        !ReadValue(request + kTarget, &target) || target != g_jin ||
        !ReadValue(request + kBy, &address) || !ReadValue(request + kId, &id) || id == kNoId) {
        return false;
    }
    const uintptr_t owner = OwnerOf(address);
    if (!owner) {
        NoteUnmet(address, id);
        return false;
    }
    if (owner == g_jin) {
        return false;
    }
    realhit::NoteAttackerOfJin(owner);  // his hit is on Jin: an enemy (Sides.h)
    // Downed or dead (JinDown.h): no hit on him is met or dropped by the mod; the game's own down
    // plays out (2026-12-11: the mod's guard kept him in his dying state).
    if (realhit::JinIsDown()) {
        static uint32_t passed = 0;
        if (++passed <= 8 || passed % 50 == 0) {
            Log("block: a hit on Jin by %llX passed to the game: Jin is %s, the mod meets nothing "
                "(%u so far)",
                static_cast<unsigned long long>(owner), realhit::JinIsDead() ? "dead" : "DOWNED", passed);
        }
        return false;
    }
    ghostclones::NoteAttack(owner, address);  // Ghost Host's clones learn his attack's key
    Weapon* weapon = Follow(address);
    dodgewindow::NoteParryHit(address);  // a judged perfect's answer: its hit came
    const double now = Now();
    // A dead man's hit (the mod's own counter killed him a frame before it came): no hit.
    float hisHealth = 0.0f, hisMost = 0.0f;
    if (ReadValue(owner + 0x1974, &hisHealth) && ReadValue(owner + 0x1970, &hisMost) &&
        blade::DeadAttacker(hisHealth, hisMost)) {
        if (weapon->id != id) {
            weapon->id = id;
            Log("block: the hit on Jin by %llX dropped: he has no health left (%.1f of %.1f): a dead "
                "man's blow",
                static_cast<unsigned long long>(owner), hisHealth, hisMost);
        }
        ++g_rest;
        return true;
    }
    // The rest of an attack the mod met itself: dropped too, whatever LB does now (bout 227).
    if (weapon->metId == id && MetHolds(weapon, now)) {
        ++g_rest;
        return true;
    }
    const bool dodged = DodgedSince(weapon);
    if (g_gameParry.load(std::memory_order_relaxed) && weapon->pressed &&
        now - weapon->pressedAt >= kTooLate &&
        !blade::PressCounts(weapon->pressGuard, now - weapon->pressedAt,
                            input::LeftShoulderDown(), dodged)) {
        // The game cannot guard it with LB up, or after a dodge: the mod meets it, as before
        // game_parry.txt.
        Log("parry: the attack by %llX comes %.0f ms after LB for a %s, and %s: the mod meets it",
            static_cast<unsigned long long>(owner), (now - weapon->pressedAt) * 1000.0,
            blade::Name(weapon->pressGuard),
            dodged ? "B (a dodge) came after it" : "LB is up");
        weapon->pressed = false;
    }
    // A perfect's guard: the game decided its outcome before the hit, by its grades of the
    // attack. If none of them saw Jin's guard up (it came too late, or the attack is unblockable),
    // the game's outcome hits him: the mod meets it instead, as with LB up.
    if (g_gameParry.load(std::memory_order_relaxed) && weapon->pressed &&
        weapon->pressGuard == blade::Guard::Perfect && now - weapon->pressedAt >= kTooLate &&
        dodgewindow::ParryGradesHooked() && !dodgewindow::ParryGuardSeen(weapon->weapon)) {
        Log("parry: the attack by %llX comes %.0f ms after the guard for a perfect parry, but the "
            "game's grades never saw that guard (%s): the mod meets it",
            static_cast<unsigned long long>(owner), (now - weapon->pressedAt) * 1000.0,
            dodgewindow::ParryGradeSoFar(weapon->weapon));
        weapon->pressed = false;
    }
    if (g_gameParry.load(std::memory_order_relaxed) && weapon->pressed &&
        now - weapon->pressedAt >= kTooLate) {
        if (weapon->id != id) {
            NoteHitNotMet(owner, "left to the game's guard", now - weapon->pressedAt, now);
            weapon->id = id;
            g_before = Health();
            g_checkTick = GetTickCount64();
            g_rest = 0;
            {
                std::lock_guard lock(g_magLock);
                ++g_magCounts.toGame;
            }
            Log("parry: the attack by %llX goes to the game (LB was pressed %.0f ms before, for "
                "a %s), health %.1f",
                static_cast<unsigned long long>(owner), (now - weapon->pressedAt) * 1000.0,
                blade::Name(weapon->pressGuard), g_before);
        }
        return false;
    }
    if (weapon->cover.Covers(now)) {
        ++g_rest;
        return true;
    }
    if (weapon->id == id) {
        return false;  // it hit Jin the first time, so it is too late to meet it
    }
    weapon->id = id;
    const bool held = HasBlade();
    const bool arms = ArmsOn();  // hand_to_hand.txt
    blade::Crossing at;
    blade::Guard guard = blade::Guard::None;
    bool reverse = false;
    float metSwing = -1.0f;
    magblock::Capture capture;  // the magnet's test (MagneticBlock.h)
    bool byMagnet = false;      // the block is the magnet's: a held guard in the path
    if (!held && arms) {
        Look(weapon, now);  // the forearms alone
    }
    if (held) {
        Look(weapon, now);
        const bool second = weapon->bySecond && g_secondBlade;  // dual_wield.txt
        // The hand's weapon by its own row (DefenseEvents.h: the katana's is 1, as before).
        const defense::Rules& rules = RulesOfHand(second);
        const float meetReach = defense::GradeReach(rules, ReachOf(*weapon));
        guard = blade::Meet(weapon->recent, now, g_twoHands, &at, meetReach);
        reverse = g_reverse[second ? 1 : 0].load(std::memory_order_relaxed);
        metSwing = -1.0f;
        const bool gameParry = g_gameParry.load(std::memory_order_relaxed);
        // A pole's attack within its reach is graded by the pole's own rule, not Meet's sword
        // angle (BladeBlock.h GradeAtHit).
        const bool pole = weapon->length > kPoleLength;
        // Parries only (ParriesOnly.h): graded by the swing there as with the game's parry, so a
        // blade held still is a block, and a block is no guard.
        const bool bySwing = gameParry || OnlyParries();
        bool grade = bySwing && blade::GradeAtHit(guard, pole, at.distance, blade::kNear * meetReach);
        // The blade a frame or two from meeting it as its hit comes (BladeBlock.h MeetsSoon).
        double soonMs = -1.0;
        if (guard == blade::Guard::None && !grade) {
            blade::Crossing latest;
            float eta = 0.0f;
            if (weapon->recent.Closing(now, &latest, &eta) &&
                blade::MeetsSoon(latest.distance, eta, blade::kNear * meetReach)) {
                at = latest;
                soonMs = eta * 1000.0;
                if (bySwing) {
                    grade = true;
                } else {
                    guard = blade::Classify(latest.off, g_twoHands);
                }
            }
        }
        // With the game's parry, the grade is by the swing there too, not the angle alone:
        // a blade held still is a block.
        if (grade) {
            const UseTips tips(second);
            const float swing = Swing(now);
            const float turned = Turned(now);
            const float gOff = defense::GradeAngle(rules, at.off);
            const float gSwing = defense::GradeSwing(rules, swing);
            const float gTurned = defense::GradeTurn(rules, turned);
            guard = blade::ClassifySwing(gOff, gSwing, g_twoHands && !second,
                                         g_swing[0].load(std::memory_order_relaxed), PerfectSwing(),
                                         gTurned, parrywindow::X());
            float mine[3];
            MineAt(reverse, at.mine, mine);
            guard = pole ? blade::ClassifyPoleThrust(gOff, gSwing, gTurned, mine, at.move, Pole())
                         : blade::Against(guard, mine, at.move);
            metSwing = swing;
            Log("block: no LB in time, so the mod meets it: swing %.0f cm/s%s%s", swing,
                pole ? " (a pole's: by the pole's rule)" : "",
                soonMs >= 0.0 ? " (the blade closing in, a frame or two from it)" : "");
        }
        // A perfect at the hit, too, only where the blades meet (BladeBlock.h PerfectMeets):
        // its hit is the attack on Jin, so only how far apart they are is asked; else soft.
        if (guard == blade::Guard::Perfect) {
            const blade::PerfectWhy why = blade::PerfectMeets(
                at.distance, soonMs >= 0.0 ? static_cast<float>(soonMs / 1000.0) : 1.0e9f,
                ReachOf(*weapon), false, true, blade::kTowardNotAsked);
            Log("block: at the hit by %llX, %s: %s (%.1f cm apart of %.0f)",
                static_cast<unsigned long long>(owner),
                why == blade::PerfectWhy::Meets ? "a perfect parry" : "a soft parry, not perfect",
                blade::PerfectWhyName(why), at.distance, blade::kPerfectApart * ReachOf(*weapon));
            if (why != blade::PerfectWhy::Meets) guard = blade::Guard::Soft;
        }
        // Blades that never came near each other do not meet (BladeBlock.h kMetApart). The owner, 2026-12-28:
        // "Some blocks are wierd as well": all of that session's soft parries came with the blades 40 to 71 cm apart.
        if (guard != blade::Guard::None && at.distance > blade::kMetApart * ReachOf(*weapon)) {
            blade::Crossing latest;
            float eta = 0.0f;
            const bool closing = weapon->recent.Closing(now, &latest, &eta) &&
                                 blade::MeetsSoon(latest.distance, eta, blade::kMetApart * ReachOf(*weapon));
            Log("block: at the hit by %llX the blades are %.1f cm apart (they meet within %.0f): %s",
                static_cast<unsigned long long>(owner), at.distance, blade::kMetApart * ReachOf(*weapon),
                closing ? "closing in, a frame or two from it: it counts" : "no contact, so no parry");
            if (!closing) guard = blade::Guard::None;
        }
        // Magnetic blocks (MagneticBlock.h): the blade captured the attack (near its path, across
        // it), so the blades meet; a guard held there blocks (hold_blocks), parries stay parries.
        // Its nearest crossing, or the newest when nearer (a frame from meeting).
        {
            const magblock::Settings mag = Mag();
            const float soft = g_swing[0].load(std::memory_order_relaxed);
            float capSwing = metSwing;
            if (!(capSwing >= 0.0f)) {
                const UseTips tips(second);
                capSwing = Swing(now);
            }
            blade::Crossing capAt = at.distance < 1.0e8f ? at : weapon->recent.Nearest(now);
            blade::Crossing newest;
            if (weapon->recent.Newest(now, &newest) && newest.distance < capAt.distance) {
                capAt = newest;
            }
            capture = magblock::Captures(capAt.distance, capAt.off, capSwing, mag.radius, soft);
            const blade::Guard graded = guard;
            guard = magblock::AtTheHit(graded, OnlyParries(), mag.hold, capture);
            byMagnet = guard == blade::Guard::Block && (graded != blade::Guard::Block || OnlyParries());
            if (byMagnet && graded == blade::Guard::None) {
                at = capAt;  // the contact is where it captured
            }
            if (metSwing < 0.0f) {
                metSwing = capSwing;
            }
            if (byMagnet) {
                Log("block: a guard in its path: a BLOCK by the magnet (blade %.0f cm/s, %s; %.1f cm apart, "
                    "it captures within %.0f; %.1f deg from a right angle; graded %s)",
                    capSwing, blade::NotParryWhy(capSwing, soft), capAt.distance, capture.radius, capAt.off,
                    blade::Name(graded));
            } else if (OnlyParries() && graded == blade::Guard::Block) {
                Log("block: not a parry (blade %.0f cm/s, %s; a soft parry is %.0f, %.1f cm apart): "
                    "parries only, the hit lands (the magnet: %s, within %.0f cm%s)",
                    capSwing, blade::NotParryWhy(capSwing, soft), soft, at.distance,
                    magblock::WhyName(capture.why), capture.radius,
                    mag.hold ? "" : "; hold_blocks off");
            }
        }
        PublishGuard(guard, HandWeapon(second), second ? 1 : 0, owner, at.distance, at.off,
                     metSwing);
    }
    g_before = Health();
    g_checkTick = GetTickCount64();
    g_rest = 0;
    const char* kind = AnimalOf(owner);
    Log("block: an attack by %llX%s%s: %s (%.1f cm apart, %.1f deg from a right angle to the "
        "attack, %.1f between the blades, %s), health %.1f%s",
        static_cast<unsigned long long>(owner), kind ? ", an animal: " : "",
        kind ? kind : "", blade::Name(guard), at.distance, at.off,
        at.blades,
        !held ? "no blade" : g_twoHands ? "both hands" : "one hand", g_before,
        held && reverse ? " (reverse grip)" : "");
    if (guard != blade::Guard::None) training::Note(training::Skill::Block);
    if (guard == blade::Guard::Perfect) training::Note(training::Skill::Parry);
    // A perfect the mod judged with the game's guard up (the asked guard still held, or LB down):
    // the hit goes to the game, whose grade of it is made its perfect parry (DodgeWindowGame.cpp)
    // with its slow motion and counter. Met by the mod, the hit would be dropped before the game
    // ever graded it (live 2026-12-10 20:15:26: "no LB in time, so the mod meets it": perfect,
    // and no perfect of the game's).
    // Only when the game's grades saw that guard: its outcome was fixed before the hit (live
    // 20:39:45.330 and :45.943: guard up at the hit, never at a grade; the hit landed).
    const bool guardUpNow = directblock::Held().Holding(GetTickCount64()) || input::LeftShoulderDown();
    const bool gradeSawGuard = !dodgewindow::ParryGradesHooked() || dodgewindow::ParryGuardSeen(address);
    if (held && guard == blade::Guard::Perfect && g_gameParry.load(std::memory_order_relaxed) && guardUpNow &&
        !gradeSawGuard) {
        Log("parry: perfect (mod) at the strike by %llX, the game's guard up, but its grades never saw it "
            "(%s): the mod meets it",
            static_cast<unsigned long long>(owner), dodgewindow::ParryGradeSoFar(address));
    }
    if (held && guard == blade::Guard::Perfect && g_gameParry.load(std::memory_order_relaxed) && guardUpNow &&
        gradeSawGuard) {
        NoteGuard(weapon, owner, guard, false, now);
        NoteHitNotMet(owner, "left to the game's guard (a perfect the mod judged)", -1.0, now);
        Log("parry: perfect (mod), the game's guard up: the attack by %llX goes to the game for its "
            "perfect parry",
            static_cast<unsigned long long>(owner));
        {
            std::lock_guard lock(g_magLock);
            ++g_magCounts.toGame;
        }
        return false;
    }
    // 2026-12-18, the shield brace (ShieldBrace.h): an enemy's bash, kick or smash (the game says no
    // guard stops it) or his shield's blow, met by a held shield's face turned toward him, is
    // BLOCKED: no damage, and the player takes its impact. Else as before (the guards below).
    int32_t braceType = -1;
    int canBlock = 99;
    const shieldbrace::Kind bashKind = BraceKind(address, &braceType, &canBlock);
    Brace brace;
    if (shieldbrace::IsBash(bashKind)) {
        brace = BraceToward(owner);
        const char* no = shieldbrace::WhyNot(!brace.held || brace.shield.bash.brace, brace.held, bashKind,
                                             brace.facing);
        const float mass = recoil::Mass(recoil::ClassOf(braceType >= 0 ? braceType : weapon->type, weapon->length));
        if (!no) {
            const int side = brace.shield.side;
            char shove[224];
            BraceShove(side, owner, mass, brace.shield.bash, shove, sizeof(shove));
            NoteGuard(weapon, owner, blade::Guard::Block, true, now);
            weapon->cover.Set(now);
            weapon->metId = id;  // the rest of it stays the mod's (MetHolds)
            weapon->metAt = now;
            weapon->metShut = false;
            weapon->metLogged = false;
            weapon->landed = true;
            StartGuarding(swing::GuardingWhy::Met, owner);
            Met met = MetBy(weapon, owner, blade::Guard::Block, Source::Met, blade::Crossing{});
            std::memcpy(met.at, brace.shield.centre, sizeof(met.at));
            float him[3] = {};
            if (Read(owner + 0x180, him, sizeof(him))) {
                float away[2];
                if (shieldbrace::Away(him, brace.shield.centre, away)) {
                    met.move[0] = away[0] * kBraceBlow;  // the blow's way, for its sound and feel
                    met.move[1] = away[1] * kBraceBlow;
                    met.move[2] = 0.0f;
                }
            }
            met.twoHands = false;
            met.swing = 0.0f;
            met.arm = side;
            if (braceType >= 0) met.type = braceType;
            CountAttack(blade::Guard::Block, false);
            if (!g_arms.shield[side]) {
                // Its own block sound even when the forearm guards are not on (ShowMet asks g_arms).
                shieldsound::GuardMet(side, brace.shield.name, owner, met.at, kBraceBlow, false, "the brace");
            }
            ShowMet(met, 0.0f, nullptr);
            Log("shield brace: %s by %llX (his gadget type %d, can Jin block it %d) met by %s (the %s hand; its "
                "face %.0f deg off him, %.0f cm from him): BLOCKED, no damage; %s",
                shieldbrace::KindName(bashKind), static_cast<unsigned long long>(owner), braceType, canBlock,
                brace.shield.name, unarmed::HandName(side), brace.facing.off, brace.facing.distance, shove);
            return true;
        }
        char shieldWas[160] = "";
        if (brace.held) {
            std::snprintf(shieldWas, sizeof(shieldWas), " (%s in the %s hand: its face %.0f deg off him, %.0f cm from him)",
                          brace.shield.name, unarmed::HandName(brace.shield.side), brace.facing.off,
                          brace.facing.distance);
        }
        Log("shield brace: %s by %llX (his gadget type %d, can Jin block it %d): NOT braced: %s%s; left to the "
            "guards (the blade: %s)",
            shieldbrace::KindName(bashKind), static_cast<unsigned long long>(owner), braceType, canBlock, no,
            shieldWas, held ? blade::Name(guard) : "none in the hand");
    }
    // The forearms (hand_to_hand.txt): one of them takes it when it is the nearest guard that
    // met it. The mod meets it: no LB here (the katana may be stored; LB would draw it).
    if (arms) {
        blade::Crossing armAt;
        blade::Guard armGuard = blade::Guard::None;
        float armSwing = 0.0f;
        const int side = MeetArms(weapon, now, at, held && guard != blade::Guard::None, false,
                                  &armAt, &armGuard, &armSwing);
        if (side >= 0) {
            char how[144];
            std::snprintf(how, sizeof(how), "the mod meets it (the blade: %s, %.1f cm)%s",
                          held ? blade::Name(guard) : "none in the hand", held ? at.distance : -1.0f,
                          weapon->length > kPoleLength ? ", a pole: by the pole's arm rule" : "");
            LogArm(side, armGuard, owner, armAt, armSwing, how);
            NoteGuard(weapon, owner, armGuard, true, now);
            if (armGuard == blade::Guard::Perfect) {
                NoteArmPerfect(owner, side, true, armSwing);
            }
            // A held shield swung into it: its counter (ShieldBash.h, RealHit.cpp ShieldCounter).
            if (g_arms.shield[side] && (armGuard == blade::Guard::Soft || armGuard == blade::Guard::Perfect)) {
                NoteShieldParry(owner, side, armGuard, armSwing, g_arms.shieldName[side]);
            }
            // 2026-12-18: a held shield's guard met a bash (ShieldBrace.h): its impact too.
            if (g_arms.shield[side] && shieldbrace::IsBash(bashKind)) {
                realhit::HeldShieldNow s;
                const shieldbash::Config config = realhit::HeldShield(side, &s) ? s.bash : shieldbash::Config{};
                if (config.brace) {
                    char shove[224];
                    BraceShove(side, owner,
                               recoil::Mass(recoil::ClassOf(braceType >= 0 ? braceType : weapon->type, weapon->length)),
                               config, shove, sizeof(shove));
                    Log("shield brace: %s by %llX met by the shield's own guard (%s): %s",
                        shieldbrace::KindName(bashKind), static_cast<unsigned long long>(owner),
                        blade::Name(armGuard), shove);
                }
            }
            weapon->cover.Set(now);
            weapon->metId = id;  // the rest of it stays the mod's (MetHolds)
            weapon->metAt = now;
            weapon->metShut = false;
            weapon->metLogged = false;
            weapon->landed = true;
            StartGuarding(swing::GuardingWhy::Met, owner);
            Met met = MetBy(weapon, owner, armGuard, Source::Met, armAt);
            met.twoHands = false;
            met.along = armAt.mine;
            met.swing = armSwing;
            met.arm = side;
            CountAttack(armGuard, false);
            ShowMet(met, 0.0f, nullptr);
            return true;
        }
    }
    if (guard == blade::Guard::None) {
        // 2026-12-18 (ShieldBrace.h): an ordinary strike that lands past a held shield turned toward
        // him is not braced (only bashes are); said, so a bash the game calls blockable shows here.
        if (!shieldbrace::IsBash(bashKind)) {
            const Brace past = BraceToward(owner);
            if (past.held && past.facing.ok) {
                Log("shield brace: an ordinary strike by %llX (his gadget type %d, can Jin block it %d) LANDS past "
                    "%s (the %s hand; its face %.0f deg off him, %.0f cm from him): not a bash, the guards' alone",
                    static_cast<unsigned long long>(owner), braceType, canBlock, past.shield.name,
                    unarmed::HandName(past.shield.side), past.facing.off, past.facing.distance);
            }
        }
        LogArmsMissed(weapon, owner, now);
        NoteHitNotMet(owner, held ? "the blade did not meet it" : "no blade", -1.0, now);
        weapon->unmetAt = now;  // it struck: no guard is judged against it now (Press)
        CountAttack(guard, false);
        return false;
    }
    NoteGuard(weapon, owner, guard, true, now);
    weapon->cover.Set(now);
    weapon->metId = id;
    weapon->metAt = now;
    weapon->metShut = false;
    weapon->metLogged = false;
    weapon->landed = true;  // the mod's own: the game's guard does not land as well
    StartGuarding(swing::GuardingWhy::Met, owner);
    // A held guard's block (hold_blocks) lets a little through: its chip, not a slip.
    const float chip = byMagnet && OnlyParries() ? Chip(weapon) : 0.0f;
    g_before -= chip;
    CountAttack(guard, byMagnet);
    ShowMet(MetBy(weapon, owner, guard, Source::Met, at), chip, held ? &capture : nullptr);
    return true;
}

// The down is the dying (JinDown.h, 2026-12-18): with final death, an attack's blow on the downed
// samurai (an enemy's weapon, an arrow) is dropped here (no damage, no reaction: the game's down is
// not started again) and brings the death closer (SpiritGame.cpp OnDownHit); the downed update's
// own killing hit (`from`, its return address) and a pair's kill move go to the game. The game's
// thread only, as Meets.
bool DropOnDown(uintptr_t request, uintptr_t from) {
    if (!realhit::JinIsDowned() || GetCurrentThreadId() != g_thread.load(std::memory_order_relaxed) || !g_jin) {
        return false;
    }
    uintptr_t target = 0, address = 0;
    uint32_t id = kNoId;
    if (!ReadValue(request + kTarget, &target) || target != g_jin) {
        return false;
    }
    const uintptr_t killReturn = spirit::DownKillReturn();
    const bool fromDownEnd = killReturn && from == killReturn;
    // The striker: an attack's hit (an id), by the owner of its weapon, or its thing (an arrow's)
    // when that is no weapon of a person's. Without an id (a fall, fire): none, as before.
    uintptr_t striker = 0;
    if (!fromDownEnd && ReadValue(request + kBy, &address) && ReadValue(request + kId, &id) && id != kNoId &&
        address) {
        const uintptr_t owner = OwnerOf(address);
        striker = owner ? owner : address;
    }
    if (striker == g_jin) striker = 0;
    int32_t pair = -1;
    uintptr_t comp = 0;
    if (ReadValue(g_jin + 0x9C8, &comp) && comp >= 0x10000) {  // his comp, +0x10B0 its pair state
        ReadValue(comp + 0x10B0, &pair);                         // (EnemyReaction.h kComp, kPairState)
    }
    return spirit::OnDownHit(striker, id, fromDownEnd, pair) == jindown::DownHit::Drop;
}

uintptr_t OnSubmit(uintptr_t request, int mode) {
    if (DropOnDown(request, reinterpret_cast<uintptr_t>(_ReturnAddress()))) {
        return 0;
    }
    return Meets(request) ? 0 : g_hook.call<uintptr_t>(request, mode);
}

// The magnet's pull (MagneticBlock.h): this weapon's attack is live (its hit window open, or the
// game grading it on Jin), not already met, and the drawn blade in the first hand captured it:
// where to pull the blade (`to`, cm in the world) and how far apart they are. Logged as it starts.
bool AimPull(Weapon* weapon, uintptr_t owner, double now, float to[3], float* apart) {
    const magblock::Settings mag = Mag();
    if (!(mag.strength > 0.0f) || g_bladeIsSecond || weapon->bySecond || MetHolds(weapon, now) ||
        weapon->cover.Clashes(now)) {
        return false;
    }
    uint8_t windowByte = 0;
    const bool live = weapon->open ||
                      (ReadValue(weapon->weapon + kWindow, &windowByte) && windowByte == 1) ||
                      dodgewindow::ParryAttackComing(weapon->weapon);
    blade::Crossing newest;
    if (!live || !weapon->recent.Newest(now, &newest)) {
        return false;
    }
    const float swing = Swing(now);
    const magblock::Capture capture = magblock::Captures(newest.distance, newest.off, swing, mag.radius,
                                                         g_swing[0].load(std::memory_order_relaxed));
    if (!capture.met()) {
        return false;
    }
    magblock::PullToward(newest.gap, mag.strength, mag.radius * magblock::kHeldScale, to);
    *apart = newest.distance;
    if (!weapon->pulling) {
        weapon->pulling = true;
        {
            std::lock_guard lock(g_magLock);
            ++g_magCounts.pulls;
        }
        Log("magblock: pull: the blade to the attack by %llX: %.1f cm apart (it captures within %.0f), "
            "%.1f deg from a right angle, blade %.0f cm/s, %s",
            static_cast<unsigned long long>(owner), newest.distance, capture.radius, newest.off, swing,
            weapon->open ? "its window open" : "the game grades it on Jin");
    }
    return true;
}

// Every 10 s while attacks come to the guard: what became of them.
void LogMagnetCounts(ULONGLONG tick) {
    static ULONGLONG last = 0;
    if (tick - last < 10000) {
        return;
    }
    last = tick;
    magblock::Counts counts;
    {
        std::lock_guard lock(g_magLock);
        counts = g_magCounts;
        g_magCounts = magblock::Counts();
    }
    if (counts.Any()) {
        Log("magblock: 10 s: %s", magblock::CountsText(counts).c_str());
    }
}

}  // namespace

void Install(uintptr_t base) {
    g_base = base;
    QueryPerformanceFrequency(&g_frequency);
    if (std::memcmp(reinterpret_cast<const void*>(base + kSubmit), kSubmitBytes,
                    sizeof(kSubmitBytes)) == 0) {
        g_hook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSubmit),
                                           reinterpret_cast<void*>(&OnSubmit));
    }
    g_ready.store(static_cast<bool>(g_hook));
    Log("block: %s", g_hook ? "ready (physical_blocks.txt turns it on)" : "NOT ready");
}

void Remove() {
    g_ready.store(false);
    g_hook = {};
}

void SetOn(bool on) {
    const bool use = on && g_ready.load(std::memory_order_relaxed);
    if (g_on.exchange(use) != use) {
        Log("block: physical blocks: %s", use ? "ON" : "off");
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void SetParriesOnly(bool only) {
    static bool said = false;
    if (g_parriesOnly.exchange(only) != only || !said) {
        said = true;
        if (only) {
            Log("block: parries only: ON (physical_blocks.txt; the word guard brings plain blocks back): "
                "a blade, held guard or forearm held still or slow in an attack's path blocks nothing, "
                "the hit lands; only a soft or perfect parry counts, and LB goes to the game only for "
                "a parry. The player's own LB never reaches the game while the sword is known "
                "(SwordButtons.h), so no block is held from the pad either");
        } else {
            Log("block: parries only: off (physical_blocks.txt says guard): plain blocks are back");
        }
    }
}

bool ParriesOnly() { return OnlyParries(); }

void SetMagnet(const magblock::Settings& settings) {
    bool changed = false;
    {
        std::lock_guard lock(g_magLock);
        changed = !g_magSaid || g_mag != settings;
        g_mag = settings;
        g_magSaid = true;
    }
    if (changed) {
        Log("block: magnetic blocks (physical_blocks.txt): %s", magblock::Text(settings).c_str());
    }
}

magblock::Settings Magnet() { return Mag(); }

bool MagnetOn() {
    const magblock::Settings mag = Mag();
    return On() && (mag.strength > 0.0f || mag.push > 0.0f);
}

bool MagnetTarget(float out[3]) {
    std::lock_guard lock(g_pullLock);
    for (int k = 0; k < 3; ++k) {
        out[k] = g_pullTarget[k];
    }
    return g_pullTick != 0 && GetTickCount64() - g_pullTick <= kFreshMs;
}

void NotePulled(float cm) {
    const float size = std::isfinite(cm) ? std::fmax(0.0f, cm) : 0.0f;
    g_pulledNow.store(size, std::memory_order_relaxed);
    std::lock_guard lock(g_magLock);
    g_magCounts.mostPull = std::fmax(g_magCounts.mostPull, size);
}

bool GameParry() {
    return g_on.load(std::memory_order_relaxed) && g_gameParry.load(std::memory_order_relaxed);
}

void SetGameParry(bool on) {
    if (g_gameParry.exchange(on) != on) {
        Log("parry: the game's own parry, with LB: %s", on ? "ON" : "off");
    }
}

void SetParryLeads(float perfect, float soft, float block) {
    const float in[3] = {perfect, soft, block};
    bool changed = false;
    for (int k = 0; k < 3; ++k) {
        const float value = std::isfinite(in[k]) ? std::fmin(std::fmax(in[k], 0.0f), 1.0f) : 0.0f;
        changed |= g_lead[k].exchange(value) != value;
    }
    if (changed) {
        Log("parry: LB goes down %.0f, %.0f and %.0f ms before the blades meet", perfect * 1000.0f,
            soft * 1000.0f, block * 1000.0f);
    }
}

// The game's slow motion (SlowMotion.h). Its time scale is read in Update; if it can not
// be, the mod's own perfect parry stands in, as before.
std::mutex g_slowLock;
slowmotion::Window g_slow;
bool g_scaleKnown = false;
bool g_slowFromDodge = false;  // the window came after B

// The slow motion after a perfect parry or dodge (PerfectSlow.h), under g_slowLock.
perfectslow::Settings g_perfectSet;
perfectslow::Slow g_perfect;
bool g_perfectSaid = false;
bool g_perfectShield = false;      // a held shield made it
float g_ownScale = NAN;            // the game's own time scale at the last image
std::atomic<int> g_dodgeGraded{0};  // a dodge the game graded perfect (its time), 0 none

// Why a perfect gives no slow motion of its own now, or null.
const char* PerfectBlocked() {
    return mushin::Active()      ? "Mushin's focus already has the world's time"
           : kagekubi::Slowed()   ? "Kage-Kubi's slowdown already has the world's time"
           : challenge::Slowed()  ? "the challenge's slow beat already has the world's time"
           : realhit::JinIsDown() ? "you are down"
                                  : nullptr;
}

// Each image, and as a perfect is judged. Under g_slowLock.
void StepPerfect(uint64_t now) {
    if (g_perfectSet.on) {
        if (const int graded = g_dodgeGraded.exchange(0, std::memory_order_relaxed)) {
            static int lastGraded = 0;
            if (graded != lastGraded) {
                lastGraded = graded;
                const uint64_t press = input::LastGuardPress();
                const uint64_t wait = perfectslow::GameWait(press && now >= press ? now - press : 0);
                if (g_perfect.Judge(now, perfectslow::Kind::Dodge, 0, wait)) {
                    g_perfectShield = false;
                    Log("%s: #%u judged: the game graded your dodge perfect: its slow motion within "
                        "%llu ms, else the mod's",
                        perfectslow::kName, g_perfect.number(), static_cast<unsigned long long>(wait));
                }
            }
        }
    }
    const uint64_t press = input::LastGuardPress();
    const bool dodge = input::LastGuardWasDodge();
    const bool recent = press && now >= press && now - press <= perfectslow::kAfterPressMs;
    const char* blocked = g_perfectSet.on ? PerfectBlocked() : nullptr;
    const bool was = g_perfect.on();
    const uint64_t opened = g_perfect.openedAt();
    const bool byMod = g_perfect.by() == perfectslow::By::Mod;
    const perfectslow::Event ev =
        g_perfect.Update(now, g_perfectSet, g_ownScale, recent, dodge, press, blocked != nullptr);
    const char* kind = perfectslow::KindName(g_perfect.kind());
    const unsigned number = g_perfect.number();
    const auto since = static_cast<unsigned long long>(now - g_perfect.judgedAt());
    bool publish = false;
    switch (ev) {
        case perfectslow::Event::OpenedByMod:
            Log("%s: #%u OPENED by the mod %llu ms after the %s (the mod met the hit itself: the game "
                "gives none): the world x%.2f for %.2f s, back over %.2f s, you at real speed",
                perfectslow::kName, number, since, kind, g_perfectSet.depth, g_perfectSet.holdMs / 1000.0f,
                g_perfectSet.returnMs / 1000.0f);
            break;
        case perfectslow::Event::OpenedLate:
            Log("%s: #%u OPENED by the mod %llu ms after the %s (the game's own did not come): the world "
                "x%.2f for %.2f s, back over %.2f s, you at real speed",
                perfectslow::kName, number, since, kind, g_perfectSet.depth, g_perfectSet.holdMs / 1000.0f,
                g_perfectSet.returnMs / 1000.0f);
            publish = g_perfect.kind() == perfectslow::Kind::Dodge;
            break;
        case perfectslow::Event::Granted:
            Log("%s: #%u GRANTED by the game (%s; its time scale %.2f, %lld ms after %s): its own slow "
                "motion, you at real speed",
                perfectslow::kName, number, kind, g_ownScale, press ? static_cast<long long>(now - press) : -1LL,
                dodge ? "B" : "LB");
            publish = true;
            break;
        case perfectslow::Event::Joined:
            Log("%s: #%u: the game's own came too, %llu ms after the mod's: one slow motion (the least of "
                "the two)",
                perfectslow::kName, number, static_cast<unsigned long long>(now - opened));
            break;
        case perfectslow::Event::Blocked:
            Log("%s: #%u %s: %s", perfectslow::kName, number, was ? "ENDED early" : "no slow motion of its own",
                blocked ? blocked : "dodge_counter.txt perfect_slow game");
            break;
        case perfectslow::Event::Ended:
            Log("%s: #%u ENDED after %.2f s (%s); the counter: %s", perfectslow::kName, number,
                (now - opened) / 1000.0f, byMod ? "the mod's" : "the game's",
                g_perfect.used() ? "landed" : "none");
            break;
        case perfectslow::Event::None: break;
    }
    if (publish) {
        // The bus, as the game's own window did (Ki, the tanto's and the dash-kill's windows).
        defense::Event e;
        e.kind = g_perfect.kind() == perfectslow::Kind::Dodge ? defense::Kind::PerfectDodge
                                                              : defense::Kind::PerfectParry;
        e.time = now;
        e.gameWindow = true;
        e.source = defense::Source::Game;
        e.weapon = HandWeapon(false);
        e.quality = defense::QualityOf(e.kind);
        e.timeScale = g_ownScale;
        defense::Global().Publish(e);
        if (e.kind == defense::Kind::PerfectParry) {
            NoteAttackStopped("the game's perfect parry (its slow motion)", 0);
        }
    }
    if (was || g_perfect.on()) {
        clockslot::WantPerfect(g_perfect.ScaleNow(now, g_perfectSet));
        // The game's own slow-motion mix, for the mod's (the game pushes it for its own).
        gamesound::SlowMix(g_perfect.by() == perfectslow::By::Mod ? 300u : 0u);
    }
}

void SetPerfectSlow(const perfectslow::Settings& settings) {
    std::lock_guard guard(g_slowLock);
    if (g_perfectSaid && settings == g_perfectSet) return;
    g_perfectSaid = true;
    g_perfectSet = settings;
    char words[400];
    perfectslow::Describe(settings, words, sizeof(words));
    Log("%s: %s", perfectslow::kName, words);
}

PerfectNow Perfect() {
    const uint64_t now = GetTickCount64();
    std::lock_guard guard(g_slowLock);
    PerfectNow p;
    p.number = g_perfect.number();
    p.on = g_perfectSet.on && g_perfect.on();
    p.byMod = g_perfect.by() == perfectslow::By::Mod;
    p.dodge = g_perfect.kind() == perfectslow::Kind::Dodge;
    p.counter = p.on && g_perfect.counter();
    p.attacker = g_perfect.attacker();
    p.since = now > g_perfect.judgedAt() ? now - g_perfect.judgedAt() : 0;
    p.shield = g_perfectShield;
    return p;
}

void NoteDodgePerfect(int time) { g_dodgeGraded.store(time, std::memory_order_relaxed); }

namespace {

bool PerfectLately(uint64_t ms) {
    const uint64_t now = GetTickCount64();
    std::lock_guard guard(g_slowLock);
    return g_perfectSet.on && g_perfect.Lately(now, ms);
}

// The shower of sparks: the blades met, perfect. Its slow motion, the game's or the mod's.
void JudgePerfect(const Met& met, uint32_t contact) {
    if (met.guard != blade::Guard::Perfect || met.source == Source::Guarded) return;
    const uint64_t now = GetTickCount64();
    const char* weapon = met.arm < 0 ? defense::WeaponName(HandWeapon(false))
                         : met.shield ? "held shield"
                                      : "forearm";
    std::lock_guard guard(g_slowLock);
    if (!g_perfectSet.on) return;
    const uint64_t press = input::LastGuardPress();
    const bool byMod = met.source == Source::Met;
    const uint64_t wait = byMod ? 0 : perfectslow::GameWait(press && now >= press ? now - press : 0);
    if (!g_perfect.Judge(now, perfectslow::Kind::Parry, met.owner, wait)) return;
    g_perfectShield = met.shield;
    char next[64] = "the mod met the hit: its own slow motion now";
    if (!byMod) {
        std::snprintf(next, sizeof(next), "the game's guard has it: %llu ms for its own",
                      static_cast<unsigned long long>(wait));
    }
    Log("%s: #%u judged: a perfect parry by the %s against %llX (contact %u): %s", perfectslow::kName,
        g_perfect.number(), weapon, static_cast<unsigned long long>(met.owner), contact, next);
    StepPerfect(now);
}

}  // namespace

void UpdateSlowMotion() {
    float scale = NAN;
    const bool known = g_base && ReadValue(g_base + slowmotion::kTimeScale, &scale);
    const float raw = scale;  // the clock's, whoever slows it
    // The focus slot (the standoff's kick, Mushin) slows the game's time too: only a scale
    // under it is the game's own slow motion (Mushin.h GameOwnScale).
    if (known) {
        scale = mushin::GameOwnScale(scale, clockslot::FocusScale());
    }
    const ULONGLONG now = GetTickCount64();
    std::lock_guard guard(g_slowLock);
    // The mod's own slow motion is as deep as the game's: the game's is read from its slots then.
    // (Bout 372: `raw` was taken after the mod's share was left out, always 1 here, so each perfect
    // dodge's slow motion was granted and over again every 60 ms and its counter never stood open.)
    if (known && g_perfect.on() && scale == 1.0f) {
        const float least = clockslot::GameLeast();
        if (std::isfinite(least) && least < 1.0f && raw <= least + 0.02f) scale = least;
    }
    g_ownScale = known ? scale : NAN;
    const bool was = g_slow.slow();
    // What the time scale does, to check the read: each change of more than 0.05, at most
    // 4 times a second, and once if it can not be read.
    static float logged = 1.0f;
    static ULONGLONG loggedTick = 0;
    static bool unreadLogged = false;
    if (!known && !unreadLogged) {
        unreadLogged = true;
        Log("slow motion: the game's time scale can not be read");
    } else if (known && std::isfinite(scale) && std::fabs(scale - logged) > 0.05f &&
               now - loggedTick >= 250) {
        Log("slow motion: the game's time scale is %.2f (LB or B %lld ms ago)", scale,
            input::LastGuardPress() ? static_cast<long long>(now - input::LastGuardPress())
                                    : -1LL);
        logged = scale;
        loggedTick = now;
    }
    g_scaleKnown = known;
    // A press of B (the player's dodge, or the mod's), once each: a dodge on the bus.
    static ULONGLONG dodgePress = 0;
    const ULONGLONG press = input::LastGuardPress();
    defense::Event e;
    bool publish = false;
    if (press && press != dodgePress && input::LastGuardWasDodge()) {
        dodgePress = press;
        e.kind = defense::Kind::Dodge;
        e.time = press;
        publish = true;
    }
    const bool windowOpened = g_slow.Update(known ? scale : NAN, now, input::LastGuardPress());
    if (windowOpened && !g_perfectSet.on) {  // with it on, only a deep one is a perfect's (StepPerfect)
        g_slowFromDodge = input::LastGuardWasDodge();
        Log("slow motion: the game's own, %llu ms after LB or B (a perfect parry or dodge): "
            "a swing is its counter",
            static_cast<unsigned long long>(g_slow.fromPress()));
        // The game's own perfect parry or dodge: the event its counters wait for. (A dodge
        // pressed in this same image is published first, below.)
        if (publish) {
            e.source = defense::Source::Game;
            e.weapon = HandWeapon(false);
            e.quality = defense::QualityOf(e.kind);
            e.timeScale = scale;
            defense::Global().Publish(e);
            publish = false;
        }
        e = defense::Event{};
        e.kind = g_slowFromDodge ? defense::Kind::PerfectDodge : defense::Kind::PerfectParry;
        e.time = now;
        e.gameWindow = true;
        publish = true;
        if (!g_slowFromDodge) {
            // The attack cooldown (BlockCooldown.h): its counter still plays (RealHit's Meet).
            NoteAttackStopped("the game's perfect parry (its slow motion)", 0);
        }
    }
    if (publish) {
        e.source = defense::Source::Game;
        e.weapon = HandWeapon(false);
        e.quality = defense::QualityOf(e.kind);
        e.timeScale = known ? scale : NAN;
        defense::Global().Publish(e);
    } else if (g_slow.slow() && !was) {
        Log("slow motion: the game's own, at %.2f%s", g_slow.scale(),
            windowOpened ? " (a perfect's is under 0.35)" : ", not after a press");
    }
    if (was && !g_slow.slow()) {
        Log("slow motion: over");
    }
    StepPerfect(now);
}

bool CounterWindow() {
    {
        std::lock_guard guard(g_slowLock);
        if (g_perfectSet.on) {
            return g_perfect.counter();
        }
        if (g_scaleKnown) {
            return g_slow.open();
        }
    }
    const ULONGLONG tick = g_perfectTick.load(std::memory_order_relaxed);
    return tick != 0 && GetTickCount64() - tick < kCounterMs;
}

void SetHandWeapon(bool second, defense::Weapon weapon) {
    const int was = g_handWeapon[second ? 1 : 0].exchange(static_cast<int>(weapon),
                                                           std::memory_order_relaxed);
    if (was != static_cast<int>(weapon) && weapon == defense::Weapon::Tanto) {
        static bool said = false;
        if (!said) {
            said = true;
            const defense::Rules& r = defense::kTanto;
            Log("parry: the tanto grades its parries by its own row (DefenseEvents.h): %.0f%% of "
                "the katana's swing, %.0f%% of its turn, angles %.0f%% wider, %.0f%% more "
                "distance between the blades",
                r.swingScale * 100.0f, r.turnScale * 100.0f, (r.angleScale - 1.0f) * 100.0f,
                (r.nearScale - 1.0f) * 100.0f);
        }
    }
}

defense::Weapon MainWeapon() { return HandWeapon(false); }

bool CounterIsDodge() {
    std::lock_guard guard(g_slowLock);
    return g_perfectSet.on ? g_perfect.kind() == perfectslow::Kind::Dodge : g_slowFromDodge;
}

bool SlowMotion() {
    std::lock_guard guard(g_slowLock);
    return g_perfect.on() || (g_scaleKnown && g_slow.slow());
}

float GameTimeScale() {
    float scale = NAN;
    return g_base && ReadValue(g_base + slowmotion::kTimeScale, &scale) ? scale : NAN;
}

void EndPerfect(const char* why) {
    const uint64_t now = GetTickCount64();
    std::lock_guard guard(g_slowLock);
    if (!g_perfect.on()) return;
    const bool game = g_perfect.by() == perfectslow::By::Game || g_perfect.joined();
    g_perfect.End(now);
    clockslot::WantPerfect(1.0f);
    gamesound::SlowMix(0u);
    if (game) clockslot::EndGameSlow();
    Log("%s: #%u ENDED after %.2f s by the counter: real time (%s)", perfectslow::kName, g_perfect.number(),
        static_cast<double>(now - g_perfect.openedAt()) / 1000.0, why);
}

void CounterUsed() {
    g_perfectTick.store(0, std::memory_order_relaxed);
    std::lock_guard guard(g_slowLock);
    g_slow.Use();
    g_perfect.Use();
}

swing::Guarding GuardingFor(uintptr_t target) {
    std::lock_guard lock(g_guardFoesLock);
    return g_guarding.For(target, GetTickCount64());
}

bool PressWasOnlyBlocks(unsigned long long press) {
    std::lock_guard lock(g_guardFoesLock);
    return g_guardFoes.OnlyBlocks(press);
}

swing::GuardFor GuardWasFor(uintptr_t target, unsigned long long press, uintptr_t* foe) {
    std::lock_guard lock(g_guardFoesLock);
    return g_guardFoes.For(target, press, foe);
}

void SetParrySwing(float soft, float perfect) {
    soft = std::isfinite(soft) ? std::fmin(std::fmax(soft, 0.0f), 10000.0f) : blade::kSoftSwing;
    perfect = std::isfinite(perfect) ? std::fmin(std::fmax(perfect, soft), 10000.0f)
                                     : blade::kPerfectSwing;
    const bool softChanged = g_swing[0].exchange(soft) != soft;
    const bool perfectChanged = g_swing[1].exchange(perfect) != perfect;
    if (softChanged || perfectChanged) {
        Log("parry: a soft parry needs a swing of %.0f cm/s, a perfect one %.0f", soft, perfect);
    }
}

void SetPoleParry(const blade::PoleParry& p) {
    bool changed = false;
    {
        std::lock_guard lock(g_poleLock);
        changed = !blade::SamePoleParry(g_pole, p);
        g_pole = p;
    }
    if (changed) {
        Log("parry: poles (pole_parry.txt): a still blade across the thrust's line %s (within %.0f "
            "deg), a perfect parry by a flick of %.0f cm/s and %.0f deg (within %.0f deg), a soft "
            "one by %.0f cm/s; a guard meets it up to %.0f deg, %.2f times further out; LB %.0f "
            "and %.0f ms before the point meets the blade",
            p.still ? "is a soft parry" : "is a block", p.across, p.perfectSwing, p.perfectTurn,
            p.perfectOff, p.softSwing, p.blockOff, p.reach, p.softLead * 1000.0f,
            p.perfectLead * 1000.0f);
    }
}

bool Striking(uintptr_t owner) {
    if (!owner) return false;
    const ULONGLONG now = GetTickCount64();
    for (const Weapon& w : g_weapons) {
        if (w.weapon && w.open && now - w.tick <= 1000 && OwnerOf(w.weapon) == owner) return true;
    }
    return false;
}

void WindowChanged(uintptr_t weapon, bool open) {
    if (!g_gameParry.load(std::memory_order_relaxed) || !g_on.load(std::memory_order_relaxed) ||
        !weapon) {
        return;
    }
    const uint32_t slot = g_pendingNext.fetch_add(1, std::memory_order_relaxed) % kPending;
    g_pending[slot].store((static_cast<uint64_t>(weapon) & ~1ull) | (open ? 1 : 0),
                          std::memory_order_release);
}

void NoteAttackComing(uintptr_t weapon) {
    if (!g_gameParry.load(std::memory_order_relaxed) || !g_on.load(std::memory_order_relaxed) ||
        !weapon) {
        return;
    }
    const uint32_t slot = g_comingNext.fetch_add(1, std::memory_order_relaxed) % kComingSlots;
    g_coming[slot].store(static_cast<uint64_t>(weapon), std::memory_order_release);
}

void NoteSwordLeft(const char* why) {
    g_swordLeftWhy.store(why ? why : "the sword left his hand", std::memory_order_relaxed);
    g_swordLeftTick.store(GetTickCount64(), std::memory_order_relaxed);
}

bool LastArmPerfect(ArmPerfect* out) {
    std::lock_guard lock(g_armPerfectLock);
    if (g_armPerfect.number == 0) {
        return false;
    }
    *out = g_armPerfect;
    return true;
}

bool LastShieldParry(ShieldParry* out) {
    std::lock_guard lock(g_shieldParryLock);
    if (g_shieldParry.number == 0) {
        return false;
    }
    *out = g_shieldParry;
    return true;
}

bool Last(Met* met, float* age) {
    std::lock_guard lock(g_metMutex);
    if (g_met.number == 0) {
        return false;
    }
    *met = g_met;
    *age = static_cast<float>(Now() - g_metTime);
    return true;
}

const char* Name(Source source) {
    switch (source) {
        case Source::GameParry:
            return "the game's guard";
        case Source::GameBlock:
            return "the game's block of a hit";
        case Source::Guarded:
            return "an enemy's guard";
        default:
            return "the blade";
    }
}

void NoteAttackStopped(const char* what, uintptr_t attacker) {
    std::lock_guard lock(g_stoppedLock);
    g_stopped.tick = GetTickCount64();
    g_stopped.what = what ? what : "a guard";
    g_stopped.attacker = attacker;
}

Stopped LastStopped() {
    std::lock_guard lock(g_stoppedLock);
    return g_stopped;
}

void Show(const Met& in) { ShowMet(in, 0.0f, nullptr); }

namespace {

// Show, with what the magnet made of it (MagneticBlock.h): the chip a held block let through
// (health) and the capture test, or null when the mod did not meet it at a hit.
void ShowMet(const Met& met, float chip, const magblock::Capture* capture) {
    Met in = met;
    const magblock::Settings mag = Mag();
    const bool magnet = MagnetOn();
    // The push on the drawn hand and blade, by the attack's weight and the grade (no blade is
    // pushed for a forearm's or a shield's guard); the pull the pose job shows now.
    const float mass = recoil::Mass(recoil::ClassOf(in.type, in.length));
    in.push = magnet && in.arm < 0 ? magblock::PushCm(mag.push, in.guard, mass) : 0.0f;
    in.pull = in.arm < 0 ? g_pulledNow.load(std::memory_order_relaxed) : 0.0f;
    // Sparks at every blade-on-blade contact: the mod's own, an enemy's guard, and with the magnet
    // the game's guards too (the owner: "And the sparks.").
    in.sparks = in.source == Source::Met || in.source == Source::Guarded || magnet;
    // What met it: a held shield has its own sound and weaker, wooden sparks (ShieldSound.h).
    in.shield = in.source != Source::Guarded && (in.arm == 0 || in.arm == 1) && g_arms.shield[in.arm];
    const float theirs = std::sqrt(in.move[0] * in.move[0] + in.move[1] * in.move[1] + in.move[2] * in.move[2]);
    if (in.shield) {
        shieldsound::GuardMet(in.arm, g_arms.shieldName[in.arm], in.owner, in.at, theirs,
                              in.guard != blade::Guard::Block,
                              in.source == Source::Met ? "the mod" : "the game's guard");
    } else if (in.source != Source::Guarded && in.arm < 0) {
        shieldsound::BladeMet();
    }
    // The attack cooldown (BlockCooldown.h): the mod met an attack, or the game's guard landed. A
    // block of the game's is noted at its hit on Jin (HitLog.cpp), an enemy's guard is none.
    if (in.source == Source::Met) {
        NoteAttackStopped(in.arm >= 0 ? (in.guard == blade::Guard::Block ? "a forearm's or shield's block"
                                                                         : "a forearm's or shield's parry")
                          : in.guard == blade::Guard::Block ? "the blade's block"
                                                            : "the blade's parry",
                          in.owner);
    } else if (in.source == Source::GameParry) {
        NoteAttackStopped("the game's guard landed", in.owner);
    }
    uint32_t number = 0;
    {
        std::lock_guard lock(g_metMutex);
        number = g_met.number + 1;
        g_met = in;
        g_met.number = number;
        g_metTime = Now();
    }
    // The worse the guard and the heavier the weapon, the harder it is felt (xr/Haptics.h), and a
    // thud as strong as the push on the hand.
    haptics::Attack attack = AttackOf(in.type, in.length, in.move);
    attack.push = in.push;
    xr::ClashFelt(FeelOf(in.guard, in.twoHands, in.off, in.along, in.swing), attack);
    // A perfect parry's shower: a second burst at once, with sparks.txt's contact sparks.
    if (in.sparks && in.guard == blade::Guard::Perfect && ContactSparks()) {
        sparks::Burst burst;
        for (int k = 0; k < 3; ++k) {
            burst.at[k] = in.at[k];
            burst.away[k] = (theirs > 1.0f ? -in.move[k] / theirs : 0.0f) + (k == 2 ? 0.9f : 0.0f);
        }
        constexpr int kSteel = 3, kWood = 7;  // SolidMetal, Wood (ContactSparks.h)
        const int surface = in.shield ? kWood : kSteel;
        burst.power = contactsparks::Strength(contactsparks::KindOf(surface));
        burst.seed = 0x85EBCA6Bu * number + 7u;
        burst.size = in.shield ? contactsparks::kSize : 1.0f;
        Contact(&burst, surface, false);
    }
    {
        std::lock_guard lock(g_magLock);
        g_magCounts.mostPush = std::fmax(g_magCounts.mostPush, in.push);
        g_magCounts.chip += chip;
    }
    char cap[96] = "";
    if (capture) {
        std::snprintf(cap, sizeof(cap), ", the magnet %s (within %.0f cm)", magblock::WhyName(capture->why),
                      capture->radius);
    }
    Log("magblock: contact %u: a %s by %s from %llX (%s, %.0f cm/s) %.0f%% along the blade: pulled %.1f cm, "
        "pushed %.1f cm, chip %.1f health, sparks %s%s",
        number, blade::Name(in.guard), Name(in.source), static_cast<unsigned long long>(in.owner),
        recoil::Name(recoil::ClassOf(in.type, in.length)),
        std::sqrt(in.move[0] * in.move[0] + in.move[1] * in.move[1] + in.move[2] * in.move[2]),
        in.along >= 0.0f ? in.along * 100.0f : -1.0f, in.pull, in.push, chip,
        !in.sparks                              ? "no"
        : in.shield                             ? "wood's, small"
        : in.guard == blade::Guard::Perfect     ? "a shower"
        : in.guard == blade::Guard::Soft        ? "big"
                                                : "yes",
        cap);
    JudgePerfect(in, number);
}

}  // namespace

void SetRecoil(bool on, float strength, float settle) {
    strength = recoil::ValidStrength(strength);
    settle = recoil::ValidSettle(settle);
    const bool was = g_recoil.exchange(on);
    const bool stronger = g_recoilStrength.exchange(strength) != strength;
    const bool slower = g_recoilSettle.exchange(settle) != settle;
    if (was != on || (on && (stronger || slower))) {
        if (on) {
            Log("recoil: ON: blocks and parries push the blade and the hand by the weapon, "
                "strength %.2f, back in %.2f s",
                strength, settle);
        } else {
            Log("recoil: off: only the blade turns, by the guard");
        }
    }
}

bool RecoilOn(float* strength, float* settle) {
    if (strength) {
        *strength = g_recoilStrength.load(std::memory_order_relaxed);
    }
    if (settle) {
        *settle = g_recoilSettle.load(std::memory_order_relaxed);
    }
    return g_recoil.load(std::memory_order_relaxed);
}

void BlockedOnJin(uintptr_t attacker) {
    if (!attacker || !g_recoil.load(std::memory_order_relaxed)) {
        return;
    }
    const uint32_t slot = g_blockedNext.fetch_add(1, std::memory_order_relaxed) % kBlocked;
    g_blocked[slot].store(attacker, std::memory_order_release);
}

bool Clashes(uintptr_t person) {
    if (!On() || !person) {
        return false;
    }
    const double now = Now();
    for (const Weapon& weapon : g_weapons) {
        if (!weapon.weapon || OwnerOf(weapon.weapon) != person) {
            continue;
        }
        uint8_t open = 0;
        if (weapon.cover.Clashes(now) ||
            (ReadValue(weapon.weapon + kWindow, &open) && open == 1 &&
             weapon.recent.Nearest(now).distance <= blade::kNear * ReachOf(weapon))) {
            return true;
        }
    }
    return false;
}

void SetGrips(bool firstReverse, bool secondReverse) {
    g_reverse[0].store(firstReverse, std::memory_order_relaxed);
    g_reverse[1].store(secondReverse, std::memory_order_relaxed);
}

void SetHeldGuard(const float* from, const float* to, bool blade) {
    const bool was = g_second, wasBlade = g_secondBlade;
    g_second = from && to && std::isfinite(from[0] + from[1] + from[2] + to[0] + to[1] + to[2]);
    g_secondBlade = g_second && blade;
    if (g_second) {
        std::memcpy(g_secondFrom, from, sizeof(g_secondFrom));
        std::memcpy(g_secondTo, to, sizeof(g_secondTo));
    }
    if (g_second != was || g_secondBlade != wasBlade) {
        Log("block: %s %s", g_secondBlade || wasBlade ? "a second blade in the other hand" : "a held scabbard",
            g_second ? (g_secondBlade ? "guards too, by its own swing (dual_wield.txt)"
                                      : "guards too (scabbard.txt)")
                     : "guards no more");
    }
}

bool ShieldShove(int side, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    if (side != 0 && side != 1) return false;
    std::lock_guard lock(g_braceLock);
    return g_braceShove[side].At(Now(), out);
}

void SetArmGuards(const ArmGuards& arms) {
    // Said when it changes, at most every 5 s (it is off while the game has his arms, too).
    static bool said = false;
    static ULONGLONG saidAt = 0;
    g_arms = arms;
    const ULONGLONG tick = GetTickCount64();
    if (g_arms.on != said && tick - saidAt >= 5000) {
        said = g_arms.on;
        saidAt = tick;
        Log("armguard: the forearms guard (hand_to_hand.txt): %s%s",
            g_arms.on ? "ON: in front of him or low (reaching forward or out to the side), within "
                        "the reach; LB only with the katana in a hand"
                      : "off",
            g_arms.on ? "" : g_arms.offWhy ? g_arms.offWhy : "");
    }
}

void Update(uintptr_t jin, const float* hilt, const float* tip, bool twoHands) {
    UpdateSlowMotion();
    g_thread.store(GetCurrentThreadId(), std::memory_order_relaxed);
    shieldsound::Tick(jin);
    hurtreact::Tick(jin);  // a real hit's sound and its `hit reaction:` line (HurtReactGame.h)
    if (jin != g_jin) {  // after a load, for example
        for (Weapon& weapon : g_weapons) {
            weapon = Weapon();
        }
        g_checkTick = 0;
        g_jin = jin;
    }
    // Downed or dead (JinDown.h): no guard of his. The mod's LB let go and kept up (the player's
    // too), its asked guard let go, no attack followed, no blade or forearm meets one, no parry.
    {
        static bool wasDown = false;
        const bool down = jin && realhit::JinIsDown();
        if (down) {
            input::LetGoOfLeftShoulder(kDownLetGoMs);
            const bool asked = directblock::Held().Holding(GetTickCount64());
            directblock::Held().End();
            if (!wasDown) {
                int followed = 0;
                for (Weapon& weapon : g_weapons) {
                    followed += weapon.weapon != 0;
                    weapon = Weapon();
                }
                Log("block: Jin is %s: the mod's guard stops until he is up (LB let go and kept up%s; "
                    "%d attack(s) no longer followed; no blade or forearm meets a hit, no parry, no "
                    "counter)",
                    realhit::JinIsDead() ? "dead" : "DOWNED",
                    asked ? ", the asked guard let go" : "", followed);
            }
            wasDown = true;
            g_bladeTick = 0;
            g_checkTick = 0;
            return;
        }
        if (wasDown) {
            Log("block: Jin is up again: the mod's guard follows attacks again");
        }
        wasDown = false;
    }
    if (!jin || !On()) {
        g_bladeTick = 0;
        return;
    }
    const ULONGLONG tick = GetTickCount64();
    if (g_checkTick != 0 && tick - g_checkTick >= 300) {
        const float health = Health();
        Log("block: 0.3 s later, health %.1f (it was %.1f), %d more requests left out", health,
            g_before, g_rest);
        g_checkTick = 0;
        CheckSlip("Jin lost health", g_before, health, false);
    }
    const ULONGLONG left = g_swordLeftTick.exchange(0, std::memory_order_relaxed);
    if (left != 0 && tick - left <= 200) {
        const float health = Health();
        CheckSlip(g_swordLeftWhy.load(std::memory_order_relaxed), health, health, true);
    }
    if (hilt && tip) {
        // blood.txt: the game's blood on the katana (BloodGame.h), by its model when known.
        blood::NoteBlade(hilt, tip, realhit::JinWeapon(), jin);
    }
    // No blade in the hand: a held scabbard is the stand-in (Scabbard.h).
    g_bladeIsSecond = (!hilt || !tip) && g_second;
    if (g_bladeIsSecond) {
        hilt = g_secondFrom;
        tip = g_secondTo;
    }
    if (!hilt || !tip) {
        if (g_bladeTick != 0) {
            for (Weapon& weapon : g_weapons) {
                weapon.recent.Clear();  // what it was before does not count when it is back
            }
        }
        g_bladeTick = 0;
        // The forearms alone (hand_to_hand.txt): the attacks are followed for them, and never
        // with LB (no blade in the hand: the katana is stored).
        const double now = Now();
        TrackArms(now);
        if (ArmsOn()) {
            TakeWindows(jin, now);
            for (Weapon& weapon : g_weapons) {
                if (!weapon.weapon) {
                    continue;
                }
                const uintptr_t owner = OwnerOf(weapon.weapon);
                if (tick - weapon.tick > kFollowMs || !owner || owner == jin ||
                    realhit::IsAlly(owner)) {
                    weapon = Weapon();
                } else {
                    Look(&weapon, now);
                }
            }
        }
        LogMagnetCounts(tick);
        return;
    }
    std::memcpy(g_hilt, hilt, sizeof(g_hilt));
    std::memcpy(g_tip, tip, sizeof(g_tip));
    g_bladeTick = tick;
    g_twoHands = twoHands;
    const double now = Now();
    AddTip(now, hilt, tip);
    TrackArms(now);
    if (g_secondBlade && !g_bladeIsSecond) {
        const UseTips tips(true);  // the second blade's own swing (dual_wield.txt)
        AddTip(now, g_secondFrom, g_secondTo);
    }
    TakeBlocked(now);  // before a closed window lets the same attack land again
    TakeWindows(jin, now);
    Weapon* pull = nullptr;  // the nearest attack the magnet pulls the blade to
    float pullAt[3] = {};
    float pullApart = 1.0e9f;
    for (Weapon& weapon : g_weapons) {
        if (!weapon.weapon) {
            continue;
        }
        const uintptr_t owner = OwnerOf(weapon.weapon);
        if (tick - weapon.tick > kFollowMs || !owner || owner == jin || realhit::IsAlly(owner)) {
            weapon = Weapon();
        } else {
            Look(&weapon, now);
            Press(&weapon, owner, now);
            HoldPerfect(&weapon, now);
            PressArm(&weapon, owner, now);  // hand_to_hand.txt: a forearm's LB, the katana drawn
            Land(&weapon, owner, now);
            float to[3];
            float apart = 0.0f;
            if (AimPull(&weapon, owner, now, to, &apart) && apart < pullApart) {
                pull = &weapon;
                pullApart = apart;
                std::memcpy(pullAt, to, sizeof(pullAt));
            }
        }
    }
    for (Weapon& weapon : g_weapons) {
        weapon.pulling = weapon.pulling && &weapon == pull;
    }
    {
        std::lock_guard lock(g_pullLock);
        std::memcpy(g_pullTarget, pullAt, sizeof(g_pullTarget));
        g_pullTick = pull ? tick : 0;
    }
    LogMagnetCounts(tick);
}

namespace {

// sparks.txt
std::atomic<bool> g_contactSparks{false};
std::mutex g_contactMutex;
sparks::Burst g_contactBurst[2];  // the newest first
double g_contactTime[2] = {-1.0, -1.0};
// What the blade met since the last log, and how many sparks: [0] the world, [1] people.
constexpr int kKinds = nativedrop::kSurfaceCount + 1;  // the last: not known
unsigned g_contactMet[2][kKinds] = {};
unsigned g_contactMade[2][kKinds] = {};
double g_contactLog = 0.0;

double Seconds() {
    static const double frequency = [] {
        LARGE_INTEGER f{};
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart);
    }();
    LARGE_INTEGER time{};
    QueryPerformanceCounter(&time);
    return static_cast<double>(time.QuadPart) / frequency;
}

}  // namespace

void SetContactSparks(bool on) {
    if (g_contactSparks.exchange(on) != on) {
        Log("sparks: where the blade meets solid things (sparks.txt): %s%s", on ? "ON" : "off",
            on ? "; the world only where the sword stops (physical_sword.txt)" : "");
    }
}

bool ContactSparks() { return g_contactSparks.load(std::memory_order_relaxed); }

namespace {
std::mutex g_sparksLookMutex;
sparks::Look g_sparksLook;
bool g_sparksLookLogged = false;
}  // namespace

void SetSparksLook(const sparks::Look& look) {
    bool changed = false;
    {
        std::lock_guard lock(g_sparksLookMutex);
        changed = !g_sparksLookLogged || g_sparksLook != look;
        g_sparksLook = look;
        g_sparksLookLogged = true;
    }
    if (changed) {
        Log("sparks: %s", sparks::LookText(look).c_str());
    }
}

sparks::Look SparksLook() {
    std::lock_guard lock(g_sparksLookMutex);
    return g_sparksLook;
}

void Contact(const sparks::Burst* burst, int surface, bool person) {
    const int kind = surface >= 0 && surface < nativedrop::kSurfaceCount
                         ? surface
                         : nativedrop::kSurfaceCount;
    std::lock_guard lock(g_contactMutex);
    ++g_contactMet[person ? 1 : 0][kind];
    if (!burst) {
        return;
    }
    ++g_contactMade[person ? 1 : 0][kind];
    g_contactBurst[1] = g_contactBurst[0];
    g_contactTime[1] = g_contactTime[0];
    g_contactBurst[0] = *burst;
    g_contactTime[0] = Seconds();
}

int ContactBursts(sparks::Burst out[2], float age[2]) {
    std::lock_guard lock(g_contactMutex);
    const double now = Seconds();
    int count = 0;
    for (int i = 0; i < 2; ++i) {
        out[i] = sparks::Burst();
        age[i] = -1.0f;
        if (g_contactTime[i] >= 0.0) {
            out[i] = g_contactBurst[i];
            age[i] = static_cast<float>(now - g_contactTime[i]);
            ++count;
        }
    }
    return count;
}

void LogSparks() {
    char text[2][512] = {};
    unsigned made[2] = {}, met[2] = {};
    {
        std::lock_guard lock(g_contactMutex);
        const double now = Seconds();
        if (now - g_contactLog < 1.0) {
            return;
        }
        g_contactLog = now;
        for (int side = 0; side < 2; ++side) {
            size_t used = 0;
            for (int i = 0; i < kKinds && used + 60 < sizeof(text[side]); ++i) {
                if (g_contactMet[side][i] == 0) {
                    continue;
                }
                const int surface = i < nativedrop::kSurfaceCount ? i : -1;
                used += std::snprintf(text[side] + used, sizeof(text[side]) - used,
                                      "%s%s (%s) %u of %u", used ? ", " : "",
                                      nativedrop::SurfaceName(surface),
                                      side == 1 ? (contactsparks::Armour(surface) ? "armour"
                                                                                  : "no sparks")
                                                : contactsparks::KindName(
                                                      contactsparks::KindOf(surface)),
                                      g_contactMade[side][i], g_contactMet[side][i]);
                made[side] += g_contactMade[side][i];
                met[side] += g_contactMet[side][i];
            }
        }
        std::memset(g_contactMet, 0, sizeof(g_contactMet));
        std::memset(g_contactMade, 0, sizeof(g_contactMade));
    }
    if (met[0] + met[1] == 0) {
        return;
    }
    Log("sparks: %u bursts in the last second%s; the world (sparks of images touching): %s; "
        "people (sparks of cuts and touches): %s",
        made[0] + made[1], ContactSparks() ? "" : " (sparks.txt is off, only counted)",
        met[0] ? text[0] : "nothing", met[1] ? text[1] : "nothing");
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "blockhit"; }
    bool Install(const feature::InstallCtx& c) override {
        blockhit::Install(c.base);
        return true;
    }
    void Remove() override {
        blockhit::Remove();
    }
    // The image's body block (P5): the sparks' log line.
    void OnBody(const feature::BodyCtx&) override {
        blockhit::LogSparks();
    }
    // The control thread's reads of this feature's files (P7), at its points (Features.cpp
    // `.reads`), moved from the hub as they were.
    void ReadSwitch(const feature::SwitchView& v) override {
        switch (v.Point()) {
            case feature::SwitchPoint::AfterBlockEffects: {
                // sparks.txt: sparks wherever the blade meets something solid (ContactSparks.h).
                // Its words (glow, bright, flash, embers, size) are how all sparks look.
                bool sparksOn = false;
                const std::string sparksText = switches::SwitchText(v.Dir(), L"sparks.txt", &sparksOn);
                blockhit::SetContactSparks(sparksOn);
                blockhit::SetSparksLook(sparks::ParseLook(sparksText));
                // shield_sounds.txt: a held shield sounds like one, not like the katana (ShieldSound.h).
                bool shieldThere = false;
                const std::string shieldText = switches::SwitchText(v.Dir(), L"shield_sounds.txt", &shieldThere);
                shieldsound::SetFile(shieldThere, shieldText);
                break;
            }
            case feature::SwitchPoint::AfterHaptics: {
                // physical_blocks.txt makes the real blade block. Its words: parries only by
                // default, plain blocks back with guard (ParriesOnly.h).
                bool blocksOn = false;
                const std::string blocksText = switches::SwitchText(v.Dir(), L"physical_blocks.txt", &blocksOn);
                blockhit::SetOn(blocksOn);
                blockhit::SetParriesOnly(blade::ParseParriesOnly(blocksText));
                // Its magnet words (MagneticBlock.h): magnet_radius, magnet_strength, push_cm,
                // hold_blocks, chip.
                blockhit::SetMagnet(magblock::Parse(blocksText));
                break;
            }
            case feature::SwitchPoint::AfterHorde: {
                // parry_timing.txt: <perfect> <soft> <block> seconds before the blades meet.
                {
                    float lead[3] = {0.10f, 0.25f, 1.20f};
                    switches::Stream file(v.Dir(), L"parry_timing.txt");
                    float in[3];
                    if (file >> in[0] >> in[1] >> in[2]) {
                        std::memcpy(lead, in, sizeof(lead));
                    }
                    blockhit::SetParryLeads(lead[0], lead[1], lead[2]);
                }
                break;
            }
            case feature::SwitchPoint::AfterFirstPersonCameras: {
                // parry_swing.txt: <soft> <perfect> swing speeds, cm/s.
                {
                    float in[2] = {blade::kSoftSwing, blade::kPerfectSwing};
                    switches::Stream file(v.Dir(), L"parry_swing.txt");
                    float read[2];
                    if (file >> read[0] >> read[1]) {
                        in[0] = read[0];
                        in[1] = read[1];
                    }
                    blockhit::SetParrySwing(in[0], in[1]);
                }
                // pole_parry.txt: how a pole's thrust is parried, "name value" lines (PoleParry.h);
                // the defaults without it.
                {
                    switches::Stream file(v.Dir(), L"pole_parry.txt");
                    std::string text;
                    if (file) {
                        text.assign(std::istreambuf_iterator<char>(file), {});
                    }
                    blockhit::SetPoleParry(blade::ParsePoleParry(text));
                }
                break;
            }
            case feature::SwitchPoint::AfterTantoImpale: {
                // recoil.txt: "<strength> <return seconds>" (1 and 0.3 without them). Blocks and
                // parries push the blade and the hand by the weapon, its speed and the guard.
                {
                    const bool on = switches::SwitchOn(v.Dir(), L"recoil.txt");
                    float strength = 1.0f, settle = recoil::kSettle;
                    if (on) {
                        switches::Stream file(v.Dir(), L"recoil.txt");
                        float read = 0.0f;
                        if (file >> read) {
                            strength = read;
                            if (file >> read) {
                                settle = read;
                            }
                        }
                    }
                    blockhit::SetRecoil(on, strength, settle);
                    hitlog::WatchBlocks(on);
                }
                break;
            }
            case feature::SwitchPoint::AfterArrowDeflect: {
                // game_parry.txt: the blade presses LB, and the game makes its own parry.
                blockhit::SetGameParry(switches::SwitchOn(v.Dir(), L"game_parry.txt"));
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

}  // namespace tsv::blockhit
