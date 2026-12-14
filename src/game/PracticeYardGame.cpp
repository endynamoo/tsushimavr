#include "game/PracticeYardGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "common/Log.h"
#include "game/AnimalKind.h"
#include "game/InstructionHook.h"
#include "game/IntroHorde.h"
#include "game/JinBuffsGame.h"
#include "game/MoreEnemies.h"
#include "game/PracticeYard.h"
#include "game/RoomMove.h"
#include "game/SpawnSystem.h"
#include "game/TrainingYard.h"
#include "game/TrainingYardGame.h"
#include "game/VrMainMenuGame.h"

// The training yard (PracticeYard.h): the dummies made, led to their posts and held passive, and
// the yard's safety rules while it runs.
namespace tsv::practiceyard {
namespace {

// The hold's hook is InstructionHook.h's (one owner, put in at the mod's start): its filter here.
// A person's melee brain (+0x699BD0 returns [person+0xA58]); its holders' list +0x190 (the
// first is the one the waves tell), +0x198 how many; a holder's instruction +0x50.
constexpr uintptr_t kPersonBrain = 0xA58, kBrainHolders = 0x190, kBrainHolderCount = 0x198,
                    kInstruction = 0x50;
constexpr uint64_t kSummaryMs = 10000, kWaitSayMs = 10000;
// The lethal guard's refill: your health back to full after this long without a hit.
constexpr uint64_t kRefillMs = 5000;
constexpr float kLeastHealth = 1.0f;

std::atomic<uint64_t> g_armAsk{0};
std::atomic<uint64_t> g_hereAsk{0};
std::atomic<bool> g_leaveAsk{false}, g_resetAsk{false};
std::atomic<bool> g_sparToggle{false};   // the page's Sparring row
std::atomic<bool> g_sparNow{false};      // the toggle or a lesson's ask, this tick
std::atomic<bool> g_running{false}, g_active{false};
std::atomic<int> g_up{0};
std::atomic<uintptr_t> g_brains[kPosts] = {};
std::atomic<uintptr_t> g_persons[kPosts] = {};
std::atomic<uint64_t> g_held{0};        // instructions turned to "hold back", dummies
std::atomic<uint64_t> g_heldOthers{0};  // and the real enemies near
std::atomic<uint64_t> g_spared{0};      // killing hits on you made to leave 1 health
std::atomic<uint64_t> g_lastHitAt{0};   // the last hit on you while the yard runs

// The game's thread's own.
Yard g_yard;
uint64_t g_lastSummary = 0, g_lastWaitSay = 0;
uint64_t g_heldSaid = 0, g_othersSaid = 0;
bool g_attackSaid[kPosts] = {};
bool g_guardIn = false, g_guardTried = false;
float g_farHealth = -1.0f;  // the far dummy's health last tick (an arrow's hit: it went down)
uint32_t g_refills = 0;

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
    T value{};
    return Read(address, &value, sizeof(T)) ? value : fallback;
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// InstructionHook's filter (inside SetInstruction, the game's threads): while the yard runs, an
// attack or close-in order becomes hold back for every melee attacker (HoldThis), except the
// sparring partner's while sparring is on.
int32_t YardFilter(uintptr_t brain, int32_t told) {
    if (told != kAttackNow && told != kCloseIn) return told;
    if (!g_running.load(std::memory_order_relaxed)) return told;
    int post = -1;
    for (int i = 0; i < kPosts; ++i) {
        if (g_brains[i].load(std::memory_order_relaxed) == brain) post = i;
    }
    if (!HoldThis(true, post == kSparPost, g_sparNow.load(std::memory_order_relaxed))) return told;
    (post >= 0 ? g_held : g_heldOthers).fetch_add(1, std::memory_order_relaxed);
    return Held(told);
}

// jinbuffs' lethal guard (the damage step, the game's thread): while the yard runs, a hit leaves
// you 1 health at least. Every hit is noted for the refill.
float YardGuard(uintptr_t jin, float damage) {
    if (!g_running.load(std::memory_order_relaxed)) return damage;
    g_lastHitAt.store(GetTickCount64(), std::memory_order_relaxed);
    const float health = Get<float>(jin + horde::kHealth, NAN);
    if (!std::isfinite(health) || !std::isfinite(damage) || !(damage > 0.0f)) return damage;
    if (health - damage >= kLeastHealth) return damage;
    g_spared.fetch_add(1, std::memory_order_relaxed);
    return health > kLeastHealth ? health - kLeastHealth : 0.0f;
}

bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile float*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The safety rules, once each start: the lethal guard in jinbuffs' chain (its hook goes in the
// first time), the hold's filter.
void SafetyOn() {
    instrhook::SetFilter(&YardFilter);
    if (!g_guardTried) {
        g_guardTried = true;
        g_guardIn = jinbuffs::SetLethalGuard(&YardGuard);
    }
    Log("%s: the rules ON: no final death (a hit leaves you 1 health at least%s; full again after %.0f s "
        "without a hit); every melee attacker near is held (attack and close-in orders become hold back%s) "
        "except the sparring partner while sparring; the challenge gesture refused; arrows, darts, kunai and "
        "bombs not used up",
        kName, g_guardIn ? "" : ": NOT in, the damage step could not be hooked", kRefillMs / 1000.0,
        instrhook::Hooked() ? "" : ": NOT in, no hook at SetInstruction");
}

void SafetyOff(const char* why) {
    Log("%s: the rules off (%s): final death, the enemies' attacks, the challenge and ammo as before (%llu "
        "killing hit(s) on you spared, %u refill(s))",
        kName, why, static_cast<unsigned long long>(g_spared.load(std::memory_order_relaxed)), g_refills);
}

// Your health back to full after kRefillMs without a hit.
void Refill(uint64_t now, uintptr_t jin) {
    if (!jin || now - g_lastHitAt.load(std::memory_order_relaxed) < kRefillMs) return;
    const float health = Get<float>(jin + horde::kHealth, NAN), most = Get<float>(jin + horde::kMostHealth, NAN);
    if (!std::isfinite(health) || !std::isfinite(most) || !(health > 0.0f) || !(most > 0.0f) || health >= most) {
        return;
    }
    if (!WriteFloat(jin + horde::kHealth, most)) return;
    ++g_refills;
    Log("%s: your health back to full (%.0f -> %.0f): %.0f s without a hit", kName, health, most,
        kRefillMs / 1000.0);
}

void ClearDummies() {
    g_farHealth = -1.0f;
    for (int i = 0; i < kPosts; ++i) {
        g_brains[i].store(0, std::memory_order_relaxed);
        g_persons[i].store(0, std::memory_order_relaxed);
        g_attackSaid[i] = false;
    }
}

// The spawn system's notes of the yard's members.
void TakeNotes(uint64_t now) {
    spawnsys::Note notes[spawnsys::Inbox::kSize];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Yard, notes, spawnsys::Inbox::kSize);
    for (int k = 0; k < n; ++k) {
        const spawnsys::Note& e = notes[k];
        const int post = g_yard.PostOf(e.member);
        if (post < 0) continue;
        switch (e.event) {
            case spawnsys::Event::Appeared: {
                g_yard.Appeared(e.member, e.person, now);
                const int32_t a = Get<int32_t>(e.person + animal::kArchetype, -1);
                const float* to = g_yard.post(post);
                Log("%s: dummy %d (%s %llX) appeared at (%.0f, %.0f), %.1f m from its post: led there",
                    kName, post + 1, animal::Name(a), static_cast<unsigned long long>(e.person), e.at[0],
                    e.at[1], std::hypot(e.at[0] - to[0], e.at[1] - to[1]) / 100.0);
                break;
            }
            case spawnsys::Event::Died: {
                g_yard.Died(e.member, now);
                const bool spar = post == kSparPost && g_sparNow.load(std::memory_order_relaxed);
                Log("%s: dummy %d fell (%u fallen so far)%s: it comes back in %.0f s", kName, post + 1,
                    g_yard.falls(), spar ? ", the sparring partner beaten" : "", kRespawnMs / 1000.0);
                if (spar) training::Note(training::Skill::SparWin, true);
                if (post == kFarPost) g_farHealth = -1.0f;
                break;
            }
            case spawnsys::Event::RosterGone:
            case spawnsys::Event::NeverAppeared:
                g_yard.Lost(e.member, now);
                Log("%s: dummy %d %s: asked again in %.0f s", kName, post + 1, spawnsys::EventName(e.event),
                    kRetryMs / 1000.0);
                break;
            default:
                break;
        }
    }
}

// Each living dummy: its brain for the hook, led to its post; one that attacks anyway is logged.
void Keep() {
    int up = 0;
    for (int i = 0; i < kPosts; ++i) {
        const Slot& s = g_yard.slot(i);
        if (s.life != Life::Alive || !s.person) {
            g_brains[i].store(0, std::memory_order_relaxed);
            g_persons[i].store(0, std::memory_order_relaxed);
            continue;
        }
        const uintptr_t brain = Get<uintptr_t>(s.person + kPersonBrain, 0);
        if (brain) g_brains[i].store(brain, std::memory_order_relaxed);
        g_persons[i].store(s.person, std::memory_order_relaxed);
        ++up;
        roommove::Lead(s.person, g_yard.post(i));
        // The far dummy (the bow lesson's, 15 m off: no blade reaches it): its health going down is
        // an arrow's hit.
        if (i == kFarPost) {
            const float health = Get<float>(s.person + horde::kHealth, NAN);
            if (std::isfinite(health)) {
                if (g_farHealth >= 0.0f && health < g_farHealth - 0.01f) {
                    Log("%s: the far dummy hit (%.1f -> %.1f health): an arrow", kName, g_farHealth, health);
                    training::Note(training::Skill::ArrowHit, true);
                }
                g_farHealth = health;
            }
        }
        if (!brain || g_attackSaid[i]) continue;
        const int32_t holders = Get<int32_t>(brain + kBrainHolderCount, 0);
        const uintptr_t list = Get<uintptr_t>(brain + kBrainHolders, 0);
        const uintptr_t holder = holders > 0 && list ? Get<uintptr_t>(list, 0) : 0;
        const int32_t told = holder ? Get<int32_t>(holder + kInstruction, -9) : -9;
        if (told == kAttacking) {
            g_attackSaid[i] = true;
            Log("%s: dummy %d (%llX) ATTACKED %s(its instruction is 4%s; said once per dummy)", kName, i + 1,
                static_cast<unsigned long long>(s.person),
                i == kSparPost && g_sparNow.load(std::memory_order_relaxed) ? "as the sparring partner " : "anyway ",
                i == kSparPost && g_sparNow.load(std::memory_order_relaxed) ? ""
                                                                              : " without the waves' 3: an attack of its own");
        }
    }
    g_up.store(up, std::memory_order_relaxed);
}

void Release(const char* why) {
    for (int i = 0; i < kPosts; ++i) {
        const Slot& s = g_yard.slot(i);
        if (!s.member) continue;
        const char* done = spawnsys::Release(s.member, "yard");
        Log("%s: dummy %d let go (%s): %s", kName, i + 1, why, done ? done : "?");
    }
}

void Summary(uint64_t now) {
    if (now - g_lastSummary < kSummaryMs) return;
    g_lastSummary = now;
    char line[256];
    int n = 0;
    for (int i = 0; i < kPosts; ++i) {
        const Slot& s = g_yard.slot(i);
        static const char* const kLife[] = {"empty", "waiting to appear", "up", "down"};
        n += std::snprintf(line + n, sizeof(line) - n, "%s%d %s (%u made)", i ? ", " : "", i + 1,
                           kLife[static_cast<int>(s.life)], s.made);
        if (n >= static_cast<int>(sizeof(line))) break;
    }
    const uint64_t held = g_held.load(std::memory_order_relaxed);
    const uint64_t others = g_heldOthers.load(std::memory_order_relaxed);
    Log("%s: running %.0f s: %s; %u fallen; attack or close-in orders turned to hold back: %llu for the "
        "dummies (%llu new), %llu for other enemies (%llu new); sparring %s; %u refusal(s); %llu killing "
        "hit(s) on you spared",
        kName, (now - g_yard.startedAt()) / 1000.0, line, g_yard.falls(), static_cast<unsigned long long>(held),
        static_cast<unsigned long long>(held - g_heldSaid), static_cast<unsigned long long>(others),
        static_cast<unsigned long long>(others - g_othersSaid), g_sparNow.load(std::memory_order_relaxed) ? "on" : "off",
        g_yard.refusals(), static_cast<unsigned long long>(g_spared.load(std::memory_order_relaxed)));
    g_heldSaid = held;
    g_othersSaid = others;
}

void Spawn(int post, const float jinAt[3], uint64_t now) {
    const char* why = "";
    int32_t donor = -1;
    const uintptr_t member = enemies::MakeCopyNear(jinAt, kHostNearCm, spawnsys::Caller::Yard,
                                                   spawnsys::Faction::Mongol, &DummyArchetype, &why, &donor);
    if (!member) {
        g_yard.Refused(post, now);
        if (now - g_lastWaitSay >= kWaitSayMs) {
            g_lastWaitSay = now;
            Log("%s: dummy %d not made: %s (the yard needs a living melee enemy of the game's within %.0f m "
                "of you; asked again every %.0f s)",
                kName, post + 1, why && *why ? why : "?", kHostNearCm / 100.0, kRetryMs / 1000.0);
        }
        return;
    }
    g_yard.Made(post, member, now);
    Log("%s: dummy %d asked through the spawn system: member %llX, a copy of a %s's entry (it appears "
        "where the game spawns it and is led to its post)",
        kName, post + 1, static_cast<unsigned long long>(member), animal::Name(donor));
}

}  // namespace

void Arm() {
    g_armAsk.store(GetTickCount64(), std::memory_order_relaxed);
    g_active.store(true, std::memory_order_relaxed);
    Log("%s: armed by the VR main menu: the dummies come once Jin has been in the world for %.0f s", kName,
        kSettleMs / 1000.0);
}

void StartHere() {
    g_hereAsk.store(GetTickCount64(), std::memory_order_relaxed);
    g_active.store(true, std::memory_order_relaxed);
    Log("%s: Start from the in-game menu: the yard where you stand, in %.0f s of play", kName,
        kHereSettleMs / 1000.0);
}

void Leave() {
    g_leaveAsk.store(true, std::memory_order_relaxed);
    Log("%s: Leave from the in-game menu", kName);
}

void ResetDummies() {
    g_resetAsk.store(true, std::memory_order_relaxed);
    Log("%s: Reset dummies from the in-game menu", kName);
}

void SetSparring(bool on) {
    if (g_sparToggle.exchange(on, std::memory_order_relaxed) != on) {
        Log("%s: sparring %s from the in-game menu (the middle dummy %s)", kName, on ? "ON" : "off",
            on ? "fights back" : "is held as the others");
    }
}

bool Sparring() { return g_sparToggle.load(std::memory_order_relaxed); }

bool Running() { return g_running.load(std::memory_order_relaxed); }

bool Active() { return g_active.load(std::memory_order_relaxed); }

int DummiesUp() { return g_up.load(std::memory_order_relaxed); }

bool IsDummy(uintptr_t person) {
    if (!person) return false;
    for (const auto& p : g_persons) {
        if (p.load(std::memory_order_relaxed) == person) return true;
    }
    return false;
}

void Tick(const float eye[3], float yaw, bool playing) {
    (void)eye;
    const uint64_t now = GetTickCount64();
    const bool armAsk = g_armAsk.exchange(0, std::memory_order_relaxed) != 0;
    const bool hereAsk = g_hereAsk.exchange(0, std::memory_order_relaxed) != 0;
    if (armAsk || hereAsk) {
        if (g_yard.phase() == Phase::Running) {
            Release("the yard is started again");
            SafetyOff("started again");
            g_running.store(false, std::memory_order_relaxed);
        }
        ClearDummies();
        if (hereAsk) {
            g_yard.StartHere(now);
        } else {
            g_yard.Arm(now);
        }
    }
    // The sparring partner: the page's toggle, or a lesson that needs one (block and parry, spar).
    const bool spar = g_sparToggle.load(std::memory_order_relaxed) || training::WantsSparring();
    if (g_sparNow.exchange(spar, std::memory_order_relaxed) != spar && g_yard.phase() == Phase::Running) {
        g_attackSaid[kSparPost] = false;
        Log("%s: sparring %s (%s): dummy %d %s", kName, spar ? "ON" : "off",
            g_sparToggle.load(std::memory_order_relaxed) ? "the menu's row" : "the lesson",
            kSparPost + 1, spar ? "is not held: it fights you" : "is held again");
    }
    training::GameTick(g_yard.phase() == Phase::Running, playing);
    if (g_yard.phase() == Phase::Off) {
        g_leaveAsk.store(false, std::memory_order_relaxed);
        g_resetAsk.store(false, std::memory_order_relaxed);
        // Not active, unless a Start came in since this tick looked.
        g_active.store(g_hereAsk.load(std::memory_order_relaxed) || g_armAsk.load(std::memory_order_relaxed),
                       std::memory_order_relaxed);
        return;
    }
    if (g_leaveAsk.exchange(false, std::memory_order_relaxed)) {
        const bool wasRunning = g_yard.phase() == Phase::Running;
        const Out out = g_yard.Stop("Leave the yard (the in-game menu)");
        Log("%s: ENDED (%s) after %.0f s, %u fallen", kName, out.why,
            wasRunning ? (now - g_yard.startedAt()) / 1000.0 : 0.0, g_yard.falls());
        if (out.release) Release(out.why);
        if (wasRunning) SafetyOff(out.why);
        ClearDummies();
        g_running.store(false, std::memory_order_relaxed);
        g_active.store(false, std::memory_order_relaxed);
        return;
    }
    if (g_resetAsk.exchange(false, std::memory_order_relaxed) && g_yard.phase() == Phase::Running) {
        Release("Reset dummies");
        ClearDummies();
        g_yard.ClearSlots(now);
        Log("%s: Reset dummies: every dummy let go, made again from now (%u reset(s))", kName, g_yard.resets());
    }
    In in;
    in.now = now;
    in.on = vrmainmenu::YardSwitch();
    in.farWanted = training::WantsFarPost();
    in.playing = playing;
    in.menuUp = vrmainmenu::MenuUp();
    in.yaw = yaw;
    const uintptr_t base = Base();
    in.jin = base ? Get<uintptr_t>(base + horde::kLocalHero, 0) : 0;
    float at[3] = {};
    in.jinAtKnown = in.jin && Read(in.jin + horde::kPlace, at, sizeof(at)) && std::isfinite(at[0]) &&
                    std::isfinite(at[1]);
    in.jinAt[0] = at[0];
    in.jinAt[1] = at[1];
    const Phase before = g_yard.phase();
    if (before == Phase::Running) TakeNotes(now);
    const Out out = g_yard.Step(in);
    if (out.event == Event::Started) {
        const bool held = instrhook::Hooked();
        const float* c = g_yard.centre();
        Log("%s: STARTED (%s) at (%.0f, %.0f): %d posts %.0f m ahead, %.0f degrees apart, and a far post "
            "%.0f m ahead for the bow lesson; the dummies %s",
            kName, out.why, c[0], c[1], kDummies, kAheadCm / 100.0, kSpreadRad * 57.2958f, kFarCm / 100.0,
            held ? "are held passive (attack and close-in orders become hold back)"
                 : "are NOT held (no hook): they will fight");
        g_lastSummary = now;
        g_heldSaid = g_held.load(std::memory_order_relaxed);
        g_othersSaid = g_heldOthers.load(std::memory_order_relaxed);
        g_lastHitAt.store(now, std::memory_order_relaxed);
        g_running.store(true, std::memory_order_relaxed);
        SafetyOn();
        training::YardStarted();
    } else if (out.event == Event::Ended) {
        Log("%s: ENDED (%s) after %.0f s, %u fallen", kName, out.why,
            before == Phase::Running ? (now - g_yard.startedAt()) / 1000.0 : 0.0, g_yard.falls());
        if (out.release) Release(out.why);
        if (before == Phase::Running) SafetyOff(out.why);
        ClearDummies();
        g_running.store(false, std::memory_order_relaxed);
        g_active.store(false, std::memory_order_relaxed);
        return;
    }
    if (g_yard.phase() != Phase::Running) return;
    if (out.spawn >= 0) Spawn(out.spawn, at, now);
    Keep();
    Refill(now, in.jin);
    Summary(now);
}

}  // namespace tsv::practiceyard
