#include "game/JutsuGame.h"
#include "game/TrainingYardGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/CameraProbe.h"
#include "game/ChiHomuraGame.h"
#include "game/ClassesGame.h"
#include "game/GenjutsuGame.h"
#include "game/GhostClones.h"
#include "game/InfiniteResolveGame.h"
#include "game/KanashibariGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuLoadoutGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/GadgetKiGame.h"
#include "game/MoreEnemies.h"
#include "game/MushinGame.h"
#include "game/RealHit.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/SpawnSystem.h"
#include "game/SpiritDog.h"
#include "game/SumigakureGame.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

namespace tsv::jutsu {
namespace {

constexpr const char* kName = "jutsu";

std::atomic<uintptr_t> g_base{0};
std::mutex g_lock;  // g_config, g_book
Config g_config;
Book g_book;

std::atomic<uint32_t> g_said{0};    // Say's calls (Ask: did this cast say why it did not go)
constexpr uint64_t kSayMs = 2500;

// Kemuri's smoke, asked by a cast (the XR thread) and made on the game's thread (GameStep).
std::atomic<uint64_t> g_kemuriAsk{0};  // when, 0 none
std::atomic<uint8_t> g_kemuriPay{0};    // Pay
std::atomic<float> g_kemuriResolve{0.0f};
std::atomic<float> g_kemuriPower{1.0f};  // Jutsu.h PowerOf: that many smoke bombs
constexpr uint64_t kKemuriFreshMs = 1000;
constexpr uintptr_t kPlace = 0x180;  // a person's feet, the world (cm)

// The Spirit Dog (SpiritDog.h), asked by a cast (the XR thread), made and kept on the game's
// thread (DogStep).
std::atomic<uint64_t> g_dogAsk{0};
std::atomic<bool> g_dogSpend{false};
std::atomic<float> g_dogResolve{0.0f};
std::atomic<float> g_dogPower{1.0f};  // Jutsu.h PowerOf: out that much longer
std::atomic<uintptr_t> g_dogPerson{0};  // IsSpiritDog
spiritdog::Life g_dogLife;               // the game's thread
uintptr_t g_dogMember = 0;
int32_t g_dogArchetype = -1;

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

// What a cast may cost, read now (the XR thread): Ki while on (KiGame.h), else Jin's Resolve.
Situation Read(uint64_t now) {
    Situation in;
    in.now = now;
    in.free = ki::Free();
    const uintptr_t base = g_base.load(std::memory_order_relaxed);
    float resolve = 0.0f;
    in.resolveKnown = !in.free && ki::Read(base, &resolve);
    in.resolve = resolve;
    // While Ki pays for the gadgets (GadgetKi.h) Kemuri is paid as the other arts, not with a bomb.
    in.smokeBombs = gadgetki::Active() ? 0 : base ? camera::SmokeBombCount() : -1;
    return in;
}

// --- The arts this file registers (JutsuArts.h) ----------------------------------------------
//
// The mod's own arts kept (Genjutsu, the secret, the guide) start through their own code (Ghost
// Host's place is Bunshin's now, jutsu/ShadowDoubleGame.cpp); the four arts that replaced the
// Legends copies (docs/JUTSU-TREE.md 5.1) start the old effect as a STAND-IN (interim) until the
// art's own code registers: Urami lights Chi-Homura's fire blade, Sumigakure sets off Kemuri's
// smoke, Ikazuchi runs Hachiman's dash-cut chain, Tsukumo calls the Spirit Dog.

bool CastGenjutsu(const CastIn& in) {
    // Armed now; the cost is taken on the camera update (genjutsu::GameStep).
    return genjutsu::Arm(in.pay == Pay::Resolve, in.ki, in.power);
}
void EndGenjutsu(const char* why) { genjutsu::Cancel(why); }

bool CastKanashibari(const CastIn&) {
    // Nothing spent to open: the camera update finds its enemies (or refunds), and each kill
    // inside pays its own Ki (KanashibariGame.cpp).
    return kanashibari::AskOpen();
}
void EndKanashibari(const char*) { kanashibari::AskClose(); }

bool CastGuide(const CastIn&) { return true; }  // the caller opens the VR menu

bool CastUramiStandIn(const CastIn& in) {
    return chihomura::CastFromSign(in.power);  // the pose job lights it, its own gate decides
}
void EndUramiStandIn(const char*) { chihomura::CastFromSign(); }  // burning: its cast puts it out

bool CastSumigakureStandIn(const CastIn& in) {
    g_kemuriPower.store(in.power, std::memory_order_relaxed);
    g_kemuriPay.store(static_cast<uint8_t>(in.pay), std::memory_order_relaxed);
    g_kemuriResolve.store(in.ki, std::memory_order_relaxed);
    g_kemuriAsk.store(GetTickCount64(), std::memory_order_relaxed);
    return true;
}

bool CastIkazuchiStandIn(const CastIn& in) {
    // The camera update plans the chain and pays (RealHit.cpp HachimanStep).
    realhit::CastHachiman(in.pay == Pay::Resolve, in.ki, in.power);
    return true;
}

bool CastTsukumoStandIn(const CastIn& in) {
    g_dogPower.store(in.power, std::memory_order_relaxed);
    g_dogSpend.store(in.pay == Pay::Resolve, std::memory_order_relaxed);
    g_dogResolve.store(in.ki, std::memory_order_relaxed);
    g_dogAsk.store(GetTickCount64(), std::memory_order_relaxed);
    return true;
}

void KemuriStep(uintptr_t jin, bool dead, uint64_t now);
void DogStep(uintptr_t jin, bool dead, uint64_t now);

// Registered at load (JutsuArts.h: safe from a static initialiser; Install logs them).
const bool g_registered = [] {
    Register({.id = "genjutsu", .cast = CastGenjutsu, .running = genjutsu::Armed, .end = EndGenjutsu,
              .gameStep = genjutsu::GameStep});
    Register({.id = "kanashibari", .cast = CastKanashibari, .running = kanashibari::Open, .end = EndKanashibari,
              .gameStep = kanashibari::GameStep});
    Register({.id = "guide", .cast = CastGuide});
    Register({.id = "urami", .cast = CastUramiStandIn, .running = chihomura::Active, .end = EndUramiStandIn,
              .interim = true, .what = "Chi-Homura's fire blade"});
    Register({.id = "sumigakure", .cast = CastSumigakureStandIn, .gameStep = KemuriStep, .interim = true,
              .what = "Kemuri's smoke"});
    Register({.id = "ikazuchi", .cast = CastIkazuchiStandIn, .interim = true, .what = "Hachiman's dash-cut chain"});
    Register({.id = "tsukumo", .cast = CastTsukumoStandIn, .gameStep = DogStep, .interim = true,
              .what = "the Spirit Dog"});
    return true;
}();

// A cast: the kind, then one member made through the spawn system on Jin's side.
void MakeDog(uintptr_t jin, bool dead, uint64_t now, uint64_t ask) {
    namespace sd = spiritdog;
    if (now > ask && now - ask > sd::kAskFreshMs) {
        Refund(Spell::SpiritDog, "its ask went stale (the camera update did not run)");
        return;
    }
    if (g_dogLife.state() != sd::State::Idle) {
        Refund(Spell::SpiritDog, "a spirit dog is already out");
        xr::CuePulse(0.2f, 40);
        return;
    }
    float at[3] = {};
    if (!jin || dead || !ReadValue(jin + kPlace, &at)) {
        Refund(Spell::SpiritDog, !jin ? "Jin is not found" : dead ? "Jin is dead" : "Jin's place not read");
        xr::CuePulse(0.2f, 40);
        return;
    }
    // The kinds the rosters have shown, read only; a dog's the spawn manager may spawn now.
    static enemies::RosterKind kinds[128];
    static sd::Candidate candidates[128];
    const int n = enemies::RosterKinds(kinds, 128);
    int seen = 0;
    for (int i = 0; i < n; ++i) {
        candidates[i].kind = kinds[i].kind;
        candidates[i].archetype = kinds[i].archetype;
        bool may = false;
        candidates[i].maySpawn = sd::Rank(kinds[i].archetype) >= 0 &&
                                 enemies::MaySpawnKind(kinds[i].kind, &may) && may;
        if (sd::Rank(kinds[i].archetype) >= 0) ++seen;
    }
    const int pick = sd::Pick(candidates, n);
    if (pick < 0) {
        Log("%s: no dog, wolf or Oni dog kind the spawn manager may spawn (%d roster kinds seen, "
            "%d of them dogs or wolves): the Spirit Dog is refused", sd::kName, n, seen);
        Refund(Spell::SpiritDog, "no dog kind is resident");
        xr::CuePulse(0.2f, 40);
        return;
    }
    const char* why = "";
    const uintptr_t member =
        enemies::MakeAllyOfKind(candidates[pick].kind, at, sd::kHostNearCm, &why);
    if (!member) {
        Log("%s: the %s kind %016llX was not made: %s", sd::kName,
            sd::ArchetypeName(candidates[pick].archetype),
            static_cast<unsigned long long>(candidates[pick].kind), why ? why : "?");
        Refund(Spell::SpiritDog, "the spawn system made no dog");
        xr::CuePulse(0.2f, 40);
        return;
    }
    g_dogMember = member;
    g_dogArchetype = candidates[pick].archetype;
    const float power = g_dogPower.exchange(1.0f, std::memory_order_relaxed);
    g_dogLife.Made(now, static_cast<uint64_t>(static_cast<double>(sd::kOutMs) * (power > 1.0f ? power : 1.0f)));
    Log("%s: a %s (kind %016llX) asked through the spawn system as an ally: member %llX; it is "
        "turned to Jin's side when it appears",
        sd::kName, sd::ArchetypeName(g_dogArchetype),
        static_cast<unsigned long long>(candidates[pick].kind), static_cast<unsigned long long>(member));
}

void DogStep(uintptr_t jin, bool dead, uint64_t now) {
    namespace sd = spiritdog;
    if (const uint64_t ask = g_dogAsk.exchange(0, std::memory_order_relaxed)) {
        MakeDog(jin, dead, now, ask);
    }
    if (g_dogLife.state() == sd::State::Idle) return;
    sd::In in;
    in.now = now;
    in.jinDown = dead;
    spawnsys::Note notes[16];
    const int n = spawnsys::TakeNotes(spawnsys::Caller::Spirit, notes, 16);
    uintptr_t person = 0;
    for (int i = 0; i < n; ++i) {
        if (notes[i].member != g_dogMember) continue;
        if (notes[i].event == spawnsys::Event::Appeared) {
            in.appeared = true;
            person = notes[i].person;
        }
        if (notes[i].event == spawnsys::Event::Died || notes[i].event == spawnsys::Event::RosterGone) {
            in.died = true;
        }
        if (notes[i].event == spawnsys::Event::NeverAppeared) in.never = true;
    }
    switch (g_dogLife.Step(in)) {
        case sd::Do::Turn: {
            char said[192] = "";
            const bool turned = ghostclones::TurnToJin(person, said, sizeof(said));
            g_dogPerson.store(person, std::memory_order_relaxed);
            char paid[96] = "free";
            if (g_dogSpend.load(std::memory_order_relaxed)) {
                const float resolve = g_dogResolve.load(std::memory_order_relaxed);
                const uintptr_t base = g_base.load(std::memory_order_relaxed);
                const bool spent = ki::Pay(base, ki::Ability::SpiritDog, resolve);
                std::snprintf(paid, sizeof(paid), "%.1f %s%s", resolve, ki::Unit(),
                              spent ? " spent" : " NOT spent (the spend failed)");
            }
            xr::CuePulse(0.8f, 200);
            Log("%s: CAST: the %s %llX appeared and is turned%s: %s; out for %.0f s; the cost: %s",
                sd::kName, sd::ArchetypeName(g_dogArchetype), static_cast<unsigned long long>(person),
                turned ? "" : " (the turn FAILED: it may fight Jin)", said, g_dogLife.outMs() / 1000.0, paid);
            break;
        }
        case sd::Do::Release: {
            const char* done = spawnsys::Release(g_dogMember, "spirit dog");
            Log("%s: let go (%s) after %.1f s: %s", sd::kName, dead ? "Jin is down" : "its time",
                g_dogLife.outAt() ? (now - g_dogLife.outAt()) / 1000.0 : 0.0, done ? done : "?");
            g_dogPerson.store(0, std::memory_order_relaxed);
            g_dogMember = 0;
            break;
        }
        case sd::Do::Gone:
            Log("%s: it fell after %.1f s", sd::kName, (now - g_dogLife.outAt()) / 1000.0);
            g_dogPerson.store(0, std::memory_order_relaxed);
            g_dogMember = 0;
            break;
        case sd::Do::Refund:
            Log("%s: it never appeared (or fell first): nothing paid", sd::kName);
            Refund(Spell::SpiritDog, "the dog never appeared");
            g_dogMember = 0;
            break;
        default:
            break;
    }
}

// Sumigakure's stand-in: Kemuri's smoke, asked by a cast (the XR thread), made here (the game's
// thread).
void KemuriStep(uintptr_t jin, bool dead, uint64_t now) {
    const uint64_t ask = g_kemuriAsk.exchange(0, std::memory_order_relaxed);
    if (!ask) return;
    const Pay pay = static_cast<Pay>(g_kemuriPay.load(std::memory_order_relaxed));
    const float resolve = g_kemuriResolve.load(std::memory_order_relaxed);
    if (now > ask && now - ask > kKemuriFreshMs) {
        Refund(Spell::Kemuri, "its ask went stale (the camera update did not run)");
        return;
    }
    float feet[3] = {};
    if (!jin || dead || !ReadValue(jin + kPlace, &feet)) {
        Refund(Spell::Kemuri, !jin ? "Jin is not found" : dead ? "Jin is dead" : "Jin's place not read");
        xr::CuePulse(0.2f, 40);
        return;
    }
    bool fused = false;
    if (!smokeatpoint::Ready(&fused) || !fused) {
        Refund(Spell::Kemuri, "the game's smoke bomb code was not found (SmokeAtPoint)");
        xr::CuePulse(0.2f, 40);
        return;
    }
    // The game's own smoke bomb made at his feet and set off at once (Kage-Kubi's way).
    if (!smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, feet, smokeatpoint::kLiftDefault, 0.0f,
                             "kemuri at Jin's feet")) {
        Refund(Spell::Kemuri, "the game made no smoke bomb");
        xr::CuePulse(0.2f, 40);
        return;
    }
    // Empowered (two hands, Jutsu.h PowerOf): two more, kKemuriSpreadCm to either side (a wall of
    // smoke, docs/JUTSU-TREE.md: Sumigakure's "three smoke bombs").
    const int bombs = g_kemuriPower.exchange(1.0f, std::memory_order_relaxed) > 1.0f ? 3 : 1;
    int more = 0;
    for (int i = 1; i < bombs; ++i) {
        float at[3] = {feet[0] + (i == 1 ? kKemuriSpreadCm : -kKemuriSpreadCm), feet[1], feet[2]};
        if (smokeatpoint::Spawn(smokeatpoint::kAmmoSmoke, at, smokeatpoint::kLiftDefault, 0.0f,
                                "kemuri, empowered, beside Jin")) {
            ++more;
        }
    }
    if (bombs > 1) {
        Log("%s: KEMURI EMPOWERED (two hands): %d more smoke bomb(s) of %d, %.0f cm to either side",
            kName, more, bombs - 1, kKemuriSpreadCm);
    }
    char paid[128] = "";
    if (pay == Pay::SmokeBomb) {
        int left = -1;
        const int had = camera::SmokeBombCount();
        const bool spent = camera::SpendSmokeBomb(&left);
        std::snprintf(paid, sizeof(paid), "one smoke bomb: %d -> %d%s", had, left,
                      spent ? "" : " (the spend FAILED: free)");
    } else if (pay == Pay::Resolve) {
        const uintptr_t base = g_base.load(std::memory_order_relaxed);
        float before = 0.0f;
        const bool known = ki::Read(base, &before);
        const bool spent = ki::Pay(base, ki::Ability::Kemuri, resolve);
        std::snprintf(paid, sizeof(paid), "no smoke bomb: %.1f %s%s (%.2f before)", resolve, ki::Unit(),
                      spent ? " spent" : " NOT spent (the spend failed)", known ? before : -1.0f);
    } else {
        std::snprintf(paid, sizeof(paid), "%s", PayName(pay));
    }
    xr::CuePulse(0.45f, 350);  // a low long pulse on both hands
    Log("%s: KEMURI: the game's smoke bomb set off at Jin's feet (%.0f, %.0f, %.0f) %.2f s after "
        "the sign; the cost: %s",
        kName, feet[0], feet[1], feet[2], (now > ask ? now - ask : 0) / 1000.0, paid);
}

}  // namespace

bool IsSpiritDog(uintptr_t person) {
    return person && person == g_dogPerson.load(std::memory_order_relaxed);
}

void Install(uintptr_t base) {
    g_base.store(base, std::memory_order_relaxed);
    // The arts' registration (JutsuArts.h), said once: each one's answer, then the arts with code,
    // the ones with none yet, and the sound rule.
    const Registry& arts = Arts();
    for (int i = 0; i < arts.Notes(); ++i) {
        const Registry::Note& n = arts.NoteAt(i);
        if (n.added != Added::New) Log("%s: arts: %s: %s", kName, n.id, AddedName(n.added));
    }
    std::string missing;
    const std::string have = Describe(arts, &missing);
    Log("%s: arts: %d of %d spells have their code: %s; not built yet (their signs refuse): %s", kName,
        arts.Count(), kSpells, have.c_str(), missing.empty() ? "none" : missing.c_str());
    const Spell mute = FirstWithoutSound(arts);
    if (mute == Spell::Count) {
        std::string sounds;
        for (int i = 0; i < kSpells; ++i) {
            const Spell s = static_cast<Spell>(i);
            sounds += (i ? ", " : "") + std::string(SpellId(s)) + " " + jutsusynth::Name(arts.SoundFor(s));
        }
        Log("%s: arts: every spell has its cast sound (%s)", kName, sounds.c_str());
    } else {
        Log("%s: arts: %s has NO cast sound (JutsuSynth.h CastLike): it casts silently", kName, SpellId(mute));
    }
}

void SetSettings(bool exists, const std::string& text) {
    const Config c = Parse(exists ? text : std::string());
    {
        std::lock_guard lock(g_lock);
        g_config = c;
    }
    genjutsu::SetSky(c.sky);
    std::string rules;
    for (int i = 0; i < kSpells; ++i) {
        const Rule& r = c.rules[i];
        char one[128];
        std::snprintf(one, sizeof(one), "%s%s %.1f Resolve%s, %.0f s", i ? "; " : "",
                      SpellId(static_cast<Spell>(i)), r.cost,
                      r.smokeFirst ? " (or one smoke bomb first)" : r.selfPays ? " (its own)" : "",
                      r.cooldownS);
        rules += one;
    }
    Log("%s: %s%s: %s", kName, exists ? "jutsu.txt" : "no jutsu.txt (the defaults)",
        c.on ? "" : ", OFF (no costs, no cooldowns here)", rules.c_str());
    if (c.flurryKey) {
        Log("%s: Hachiman's Fury asks the game's flurry %016llX first when Jin's katana has it",
            kName, static_cast<unsigned long long>(c.flurryKey));
    }
    if (c.badLines > 0) {
        Log("%s: %d line(s) of jutsu.txt not understood, the first: \"%s\"", kName, c.badLines,
            c.firstBad.c_str());
    }
}

// The rules with the costs Ask asks (g_lock held). Ki (KiGame.h): the spells' costs are Ki's keys
// while it is on (the cooldowns stay jutsu.txt's). Chi-Homura and Ghost Host still pay their own;
// the gate asks the same.
Config CostsLocked() {
    Config costs = g_config;
    if (ki::On()) {
        for (int i = 0; i < kSpells; ++i) {
            const ki::Ability a = AbilityOf(static_cast<Spell>(i));
            if (a != ki::Ability::Count) costs.rules[i].cost = ki::Cost(a, costs.rules[i].cost);
        }
    }
    return costs;
}

bool Ask(const std::string& effect, bool empowered, int hand, int level) {
    Spell spell = Spell::Count;
    bool old = false;
    if (!SpellOfId(effect, &spell, &old)) {
        Log("%s: %s is no spell the mod knows: nothing happens (refused)", kName, effect.c_str());
        jutsusound::Fizzle();
        return false;
    }
    if (old) {
        Log("%s: %s is an old id: read as %s, the art that took its place (docs/JUTSU-TREE.md 5.2)", kName,
            effect.c_str(), SpellId(spell));
    }
    training::Note(training::Skill::Jutsu);  // the sign made (cast, ended or refused for its cost)
    const Art* art = Arts().Of(spell);
    const char* shown = ShownOf(Arts(), spell).name;  // the old spell's name while it stands in
    // A toggle or a lasting art that is up (the owner, 2026-12-11: "more like a toggle"; Ghost
    // Host, Urami, Genjutsu, the secret's realm): its sign while it is up ends it, whatever Ki is
    // left (no cost, no refusal, nothing given back).
    if (art && art->running && art->end && art->running()) {
        art->end("its sign again");
        jutsusound::Play(jutsusynth::Sound::Tick1, hand, nullptr);
        Log("%s: %s is up: this sign ends it", kName, shown);
        return true;
    }
    // An art with no code yet (docs/JUTSU-TREE.md 6: built in waves): refused, never silent. Before
    // the loadout: it cannot be equipped either.
    if (!art) {
        Log("%s: %s REFUSED: not built yet (no code registered for it; JutsuArts.h): nothing spent", kName,
            SpellName(spell));
        Say(spell, "coming later");
        jutsusound::Fizzle();
        return false;
    }
    // The secret has only the two-hand form: the gate asks its own cost, not x1.25. (Shijima, two
    // hands only too, is always empowered: Ki 1.25, docs/JUTSU-TREE.md.)
    if (spell == Spell::Kanashibari) empowered = false;
    // The jutsu loadout (JutsuLoadout.h): a jutsu not equipped does nothing (the caller buzzes the
    // refusal). After the toggles above, so a running spell taken off can still be ended.
    const char* notMine = "";
    const loadout::Gate gate = loadout::Ask(spell, &notMine);
    if (gate == loadout::Gate::Refused) {
        Say(spell, notMine);
        jutsusound::Fizzle();
        return false;
    }
    const uint64_t now = GetTickCount64();
    const Situation in = Read(now);
    Decision d;
    {
        std::lock_guard lock(g_lock);
        d = g_book.Decide(spell, CostsLocked(), in, empowered);
        if (d.refusal == Refusal::None) g_book.Commit(spell, g_config, now);
    }
    char have[96];
    std::snprintf(have, sizeof(have), "%s %s%.2f, smoke bombs %d%s", ki::Unit(),
                  in.resolveKnown ? "" : "not known ", in.resolve, in.smokeBombs,
                  !in.free ? "" : ki::On() ? ", ki.txt free" : ", infinite_resolve.txt");
    if (d.refusal == Refusal::Cooldown || d.refusal == Refusal::Resolve) {
        // Never silent (Ki.h): two short pulses and the banner for the cost, one long soft one
        // for a cooldown; the fizzle's sound.
        const ki::Ability a = AbilityOf(spell);
        const char* name = StandsFor(Arts(), spell) ? shown
                           : a != ki::Ability::Count ? ki::AbilityName(a)
                                                     : SpellName(spell);
        if (d.refusal == Refusal::Resolve) {
            ki::Refuse(name, ki::Refusal::NotEnough, in.resolve, d.need);
        } else {
            ki::Refuse(name, ki::Refusal::Cooldown, in.resolve, 0.0f,
                       static_cast<uint64_t>(d.leftS * 1000.0f + 0.5f));
        }
        jutsusound::Fizzle();
    }
    if (d.refusal == Refusal::Cooldown) {
        Log("%s: %s REFUSED: %s (%.1f s left; %s)", kName, shown, RefusalName(d.refusal),
            d.leftS, have);
        return false;
    }
    if (d.refusal == Refusal::Resolve) {
        Log("%s: %s REFUSED: %s (it needs %.1f; %s)", kName, shown, RefusalName(d.refusal),
            d.need, have);
        return false;
    }
    const float power = PowerNow(Arts(), spell, empowered);
    CastIn cast;
    cast.spell = spell;
    cast.power = power;
    cast.empowered = empowered;
    cast.classPower = classes::PowerFor(spell);  // the class's school (Classes.h): x1.25, else 1
    if (cast.classPower != 1.0f) {
        Log("%s: %s: the class %s's school: power x%.2f", kName, shown, classes::NameOf(classes::Now()),
            static_cast<double>(cast.classPower));
    }
    cast.hand = hand;
    cast.pay = d.pay;
    cast.ki = d.resolve;
    cast.now = now;
    const uint32_t saidBefore = g_said.load(std::memory_order_relaxed);
    // The level it plays at (docs/JUTSU-SIGNS.md): the art reads it through RankNow from now on.
    const int levelWas = CastLevel(spell).exchange(level < 0 ? 0 : level, std::memory_order_relaxed);
    if (!art->cast(cast)) {
        CastLevel(spell).store(levelWas, std::memory_order_relaxed);
        {
            std::lock_guard lock(g_lock);
            g_book.Refund(spell);
        }
        Log("%s: %s did not go (its own code refused it, its line above): nothing spent", kName, shown);
        if (g_said.load(std::memory_order_relaxed) == saidBefore) Say(spell, WhyFor(""));
        jutsusound::Fizzle();
        return false;
    }
    sumigakure::NoteCast(spell == Spell::Sumigakure);  // another art ends the ink (SumigakureGame.h)
    // The cast's own sound (the owner, 2026-12-16: "Jutsus should always get sounds so it's more
    // immersive"): the art's, else its row's (JutsuArts.h SoundFor).
    const jutsusynth::Sound sound = Arts().SoundFor(spell);
    jutsusound::Play(sound, hand, nullptr);
    float cooldown = 0.0f;
    {
        std::lock_guard lock(g_lock);
        cooldown = g_book.LeftS(spell, now);
    }
    Log("%s: %s CAST %s x%.2f%s%s%s: the cost %s%s%s (%s); again in %.0f s; sound %s", kName, shown,
        PowerWord(empowered), power, art->interim ? " (standing in for " : "", art->interim ? SpellId(spell) : "",
        art->interim ? ")" : "", PayName(d.pay),
        d.pay == Pay::Resolve ? " (spent when it goes)" : "", empowered ? " (x1.25 for two hands)" : "", have,
        cooldown, jutsusynth::Name(sound));
    if (gate == loadout::Gate::Discover) loadout::Found(spell);  // a secret's first cast: found
    return true;
}

Rule CostNow(Spell spell) {
    if (spell == Spell::Count) return Rule{};
    Rule r;
    {
        std::lock_guard lock(g_lock);
        r = CostsLocked().rule(spell);
    }
    if (gadgetki::Active()) r.smokeFirst = false;  // Ki pays, not a smoke bomb (Read above)
    return r;
}

uint64_t FlurryKey() {
    std::lock_guard lock(g_lock);
    return g_config.flurryKey;
}

uintptr_t Base() { return g_base.load(std::memory_order_relaxed); }

void Refund(Spell spell, const char* why) {
    {
        std::lock_guard lock(g_lock);
        g_book.Refund(spell);
    }
    Log("%s: %s did not go (%s): its cooldown is cleared", kName, SpellName(spell), why);
    // The secret's realm has its own banner for every reason (KanashibariGame.cpp).
    if (spell != Spell::Kanashibari) Say(spell, WhyFor(why));
}

void Say(Spell spell, const char* text) {
    g_said.fetch_add(1, std::memory_order_relaxed);
    if (!text || !*text) return;
    const std::string line = std::string(ShownOf(Arts(), spell).name) + ": " + text;
    xr::debugpanellayer::ShowBanner(line, kSayMs, ki::kYawDeg, ki::kPitchDeg);
    Log("%s: told the player: \"%s\"", kName, line.c_str());
}

void GameStep(uintptr_t jin, bool dead, uint64_t now) {
    // Each registered art that lives on the game's thread (JutsuArts.h Art::gameStep).
    const Registry& arts = Arts();
    for (int i = 0; i < kSpells; ++i) {
        const Art* art = arts.Of(static_cast<Spell>(i));
        if (art && art->gameStep) art->gameStep(jin, dead, now);
    }
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "jutsu"; }
    // The hand-sign spells.
    bool Install(const feature::InstallCtx& c) override {
        jutsu::Install(c.base);
        return true;
    }
    // Genjutsu's black sky (GenjutsuSky.h): after Mushin's storm and legends_world's red, so it
    // wins over them while the illusion is armed.
    void OnBlend(const feature::BlendCtx& c) override {
        genjutsu::OnBlend(c.set, c.cutscene);
        // Shuradō: Kanashibari's red (Kanashibari.h ShuraLook), after the black sky: it wins.
        kanashibari::OnBlend(c.set, c.cutscene);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::jutsu
