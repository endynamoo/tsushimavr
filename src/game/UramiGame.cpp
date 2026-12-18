#include "game/UramiGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/ChiHomuraGame.h"
#include "game/EnemyReactionGame.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/JutsuSound.h"
#include "game/KiGame.h"
#include "game/RealHit.h"
#include "xr/HeadTracking.h"

namespace tsv::urami {
namespace {

using jutsusynth::Sound;

constexpr uintptr_t kPlace = 0x180;        // a person's feet, the world (cm)
constexpr uintptr_t kHealth = 0x1974;
constexpr uintptr_t kHitFlags = 0x90, kHitAmount = 0x94;  // the damage function's hit
constexpr uint32_t kModHitFlag = 0x10000000;              // the mod's own (HitsToKillGame.cpp)
constexpr int kStun = 3;                   // EnemyReactionGame.h OnKicked's codes: 3 Stun
constexpr uint64_t kNoteMs = 1000;         // a noted cut is looked for this long (as HitsToKillGame.cpp)
constexpr uint64_t kFiresFreshMs = 250;    // the marks' places, from the last camera update
constexpr uint64_t kLogEveryMs = 10000;
constexpr float kHumLevel = 0.5f, kWhineLevel = 0.35f;  // of the volume, at their fullest
constexpr float kBladePan = 0.2f;          // the hum lightly toward the right hand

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

bool WriteFloat(uintptr_t address, float value) {
    if (address < 0x10000) return false;
    __try {
        std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

std::mutex g_settingsLock;
Settings g_settings;  // g_settingsLock
std::atomic<bool> g_on{false};

// A blade's cut on its way to the damage step.
struct Note {
    uintptr_t target = 0;
    bool raised = false;  // its damage already has the burst's (or the special cut's)
    uint64_t at = 0;
};
// A burst for the camera update: its Ki, the stun, II's passed mark.
struct Burst {
    uintptr_t target = 0;
    float ki = 0.0f;     // 0: free
    bool group = false;  // a spread burst: its strike is the camera update's (SpellHit), not the cut's
};
constexpr int kMostNotes = 8, kMostBursts = 8;

std::mutex g_lock;  // the marks, the notes, the bursts, the fires
Marks g_marks;
Note g_notes[kMostNotes];
int g_nextNote = 0;
Burst g_bursts[kMostBursts];
int g_burstCount = 0;
float g_owed = 0.0f;  // Ki of the bursts not paid yet

// The marks' fires, as the camera update last placed them.
struct Fire {
    uintptr_t who = 0;
    int marks = 0;
    uint64_t burstAt = 0;
    float at[3] = {};
};
Fire g_fires[kMarkFires];
uint64_t g_firesAt = 0;
int g_firesOf = kMarksDefault;  // the marks for a burst then

std::atomic<uint64_t> g_burstFlareAt{0}, g_markFlareAt{0};
std::atomic<uint32_t> g_markCount{0}, g_burstTotal{0};

Note* NoteOf(uintptr_t target, uint64_t now) {  // g_lock held
    for (Note& n : g_notes) {
        if (n.target == target && n.target && now - n.at <= kNoteMs) return &n;
    }
    return nullptr;
}

void PutNote(uintptr_t target, bool raised) {
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_lock);
    Note* n = NoteOf(target, now);
    if (!n) {
        n = &g_notes[g_nextNote];
        g_nextNote = (g_nextNote + 1) % kMostNotes;
    }
    *n = Note{target, raised, now};
}

bool Lit() { return g_on.load(std::memory_order_relaxed) && chihomura::Active(); }
int BurstNow(const Settings& s) { return BurstAt(s.marks, chihomura::BurnPower()); }
uint64_t LifeMs(const Settings& s) { return static_cast<uint64_t>(s.markLifeS * 1000.0f); }

// What a burst would pay now: Ki (or Resolve, ki.txt off) as read, less what is owed already.
BurstPay PayNow(const Settings& s) {
    float have = 0.0f;
    const bool free = ki::Free();
    const bool known = !free && ki::Read(jutsu::Base(), &have);
    float owed = 0.0f;
    {
        std::lock_guard lock(g_lock);
        owed = g_owed;
    }
    return DecideBurst(have - owed, known, free, s.burstKi);
}

// --- The camera update (the art's game step) -------------------------------------------------------

hitskill::Kind KindNow(uintptr_t person) {
    int32_t archetype = -1;
    ReadValue(person + animal::kArchetype, &archetype);
    return hitskill::KindOf(animal::Flags(archetype), archetype);
}

// II "Tatari": one mark to the nearest enemy of `from` (not him).
void PassMark(uintptr_t jin, uintptr_t from, const Settings& s, uint64_t now) {
    float jinAt[3] = {}, at[3] = {};
    if (!ReadValue(jin + kPlace, &jinAt) || !ReadValue(from + kPlace, &at)) return;
    static debugtools::NearFoe around[32];  // the camera update only
    const int n = debugtools::AllFoesNear(around, 32, 2000.0f, nullptr);
    Foe foes[32];
    for (int i = 0; i < n && i < 32; ++i) {
        foes[i].who = around[i].who;
        foes[i].at[0] = around[i].dx;
        foes[i].at[1] = around[i].dy;
    }
    const float middle[2] = {at[0] - jinAt[0], at[1] - jinAt[1]};
    const int pick = Nearest(middle, foes, n > 32 ? 32 : n, from, s.tatariCm);
    if (pick < 0) {
        Log("%s: II Tatari: nobody within %.1f m of %llX: no mark passed", kName, s.tatariCm / 100.0f,
            static_cast<unsigned long long>(from));
        return;
    }
    int marks = 0;
    {
        std::lock_guard lock(g_lock);
        marks = g_marks.Give(foes[pick].who, now, BurstNow(s), LifeMs(s));
    }
    g_markFlareAt.store(now, std::memory_order_relaxed);
    Log("%s: II Tatari: a mark passed to %llX (%d of %d)", kName, static_cast<unsigned long long>(foes[pick].who),
        marks, BurstNow(s));
}

void FinishBursts(uintptr_t jin, const Settings& s, uint64_t now) {
    Burst bursts[kMostBursts];
    int n = 0;
    {
        std::lock_guard lock(g_lock);
        n = g_burstCount;
        for (int i = 0; i < n; ++i) bursts[i] = g_bursts[i];
        g_burstCount = 0;
        g_owed = 0.0f;
    }
    for (int i = 0; i < n; ++i) {
        const Burst& b = bursts[i];
        char paid[64] = "free";
        if (b.ki > 0.0f) {
            const bool spent = ki::Spend(jutsu::Base(), ki::Ability::Urami, b.ki);
            std::snprintf(paid, sizeof(paid), "%.2f %s%s", b.ki, ki::Unit(), spent ? "" : " NOT spent (nothing left)");
        }
        float at[3] = {};
        bool down = true;
        const bool there = debugtools::PersonNow(b.target, at, &down);
        const char* stun = "no stun (urami.txt `stun 0`)";
        if (!there || down) {
            stun = "he is down or gone: no stun";
        } else if (s.stun && KindNow(b.target) == hitskill::Kind::Boss) {
            stun = "a boss or a duelist: no stun";
        } else if (s.stun) {
            stun = enemyreaction::OnAsked(b.target, jin, kStun, "Urami's burst")
                       ? "STUNNED"
                       : "the game's stun did NOT start (the `reaction:` line says why)";
        }
        char struck[160] = "";
        if (b.group && there && !down && s.burstStrikes > 0.0f) {
            realhit::SpellStrike r;
            realhit::SpellHit(jin, realhit::RayIgnore(), b.target, s.burstStrikes, "Urami's burst", &r);
            std::snprintf(struck, sizeof(struck), "; its strike %s%s",
                          r.made ? (r.killed ? "KILLS" : "lands") : "NOT made: ", r.made ? "" : (r.why ? r.why : "?"));
        }
        Log("%s: the burst on %llX: paid %s; %s%s", kName, static_cast<unsigned long long>(b.target), paid, stun, struck);
        if (s.rank >= 2 && (!b.group || i == 0)) PassMark(jin, b.target, s, now);  // a spread passes one
    }
}

// The fires' places: each marked enemy keeps his slot while he is marked (or his burst burns).
void PlaceFires(uintptr_t jin, const Settings& s, uint64_t now) {
    float jinAt[3] = {};
    const bool jinKnown = ReadValue(jin + kPlace, &jinAt);
    std::lock_guard lock(g_lock);
    uintptr_t who[kMostMarked] = {};
    int marks[kMostMarked] = {};
    int n = g_marks.List(now, LifeMs(s), who, marks, kMostMarked);
    if (s.spread) {
        for (int i = 0; i < n; ++i) marks[i] = n;  // the fires grow together as more are marked
    }
    for (Fire& f : g_fires) {
        if (!f.who) continue;
        f.marks = 0;
        for (int i = 0; i < n; ++i) {
            if (who[i] != f.who) continue;
            f.marks = marks[i];
            who[i] = 0;  // placed
        }
        const bool bursting = f.burstAt && now - f.burstAt < static_cast<uint64_t>(kBurstFireMs);
        if (f.marks <= 0 && !bursting) f = Fire();
    }
    for (int i = 0; i < n; ++i) {
        if (!who[i]) continue;
        for (Fire& f : g_fires) {
            if (f.who) continue;
            f = Fire();
            f.who = who[i];
            f.marks = marks[i];
            break;
        }
    }
    for (Fire& f : g_fires) {
        if (!f.who) continue;
        float feet[3] = {}, health = 0.0f;
        const bool read = ReadValue(f.who + kPlace, &feet) && std::isfinite(feet[0] + feet[1] + feet[2]) &&
                          ReadValue(f.who + kHealth, &health);
        const bool bursting = f.burstAt && now - f.burstAt < static_cast<uint64_t>(kBurstFireMs);
        if (!read || !(health > 0.0f)) {
            g_marks.Forget(f.who);  // dead or gone: his marks with him; a burst's fire burns out
            f.marks = 0;
            if (!read || !bursting) {
                f = Fire();
                continue;
            }
        }
        float out[2] = {};
        if (jinKnown) {
            const float dx = jinAt[0] - feet[0], dy = jinAt[1] - feet[1];
            const float d = std::sqrt(dx * dx + dy * dy);
            if (d > 1.0f) {
                out[0] = dx / d;
                out[1] = dy / d;
            }
        }
        f.at[0] = feet[0] + kChestOutCm * out[0];
        f.at[1] = feet[1] + kChestOutCm * out[1];
        f.at[2] = feet[2] + kChestUpCm;
    }
    g_firesOf = BurstNow(s);
    g_firesAt = now;
}

void Step(uintptr_t jin, bool, uint64_t now) {
    static bool was = false;
    static uint64_t lastLog = 0;
    const bool lit = Lit();
    const Settings s = Current();
    if (lit && !was) {
        g_markCount.store(0, std::memory_order_relaxed);
        g_burstTotal.store(0, std::memory_order_relaxed);
        lastLog = now;
        Log("%s: LIT x%.1f: every cut marks, %d %s burst (%.0f more strike(s), %.2f %s each); every enemy falls %d "
            "strike(s) sooner (elites and bosses not under %d); rank %d%s%s",
            kName, chihomura::BurnPower(), BurstNow(s), s.spread ? "marked enemies all" : "marks on one enemy", s.burstStrikes, s.burstKi, ki::Unit(), s.less, s.toughLeast,
            s.rank, s.rank >= 2 ? ", II Tatari" : "", s.rank >= 3 ? ", III Onryo-giri" : "");
    }
    if (jin) FinishBursts(jin, s, now);
    if (!lit) {
        if (was) {
            jutsusound::SetLoop(Sound::UramiHum, 0.0f, kBladePan);
            jutsusound::SetLoop(Sound::UramiWhine, 0.0f, kBladePan);
            std::lock_guard lock(g_lock);
            g_marks.Clear();
            for (Note& n : g_notes) n = Note();
            for (Fire& f : g_fires) f = Fire();
            Log("%s: OUT: %u cut(s) marked, %u burst(s); the marks are gone", kName,
                g_markCount.load(std::memory_order_relaxed), g_burstTotal.load(std::memory_order_relaxed));
        }
        was = false;
        return;
    }
    was = true;
    if (jin) PlaceFires(jin, s, now);
    if (now - lastLog >= kLogEveryMs) {
        lastLog = now;
        int carrying = 0;
        {
            std::lock_guard lock(g_lock);
            carrying = g_marks.Carrying(now, LifeMs(s));
        }
        Log("%s 10 s: lit; %u cut(s) marked and %u burst(s) since it was lit; %d enemies carry marks now", kName,
            g_markCount.load(std::memory_order_relaxed), g_burstTotal.load(std::memory_order_relaxed), carrying);
    }
}

// --- The cast (JutsuArts.h): Chi-Homura's own lighting and toggle -----------------------------------

bool Cast(const jutsu::CastIn& in) {
    return chihomura::CastFromSign(in.power);  // the pose job lights it, its own gate decides and pays
}
void End(const char*) { chihomura::CastFromSign(); }  // burning: its sign puts it out

const bool g_registered = jutsu::Register({.id = "urami", .cast = Cast, .running = chihomura::Active, .end = End,
                                           .gameStep = Step, .sound = Sound::UramiLight,
                                           .what = "the grudge on the blade"});

}  // namespace

void SetSettings(bool exists, const std::string& text) {
    const Settings s = Parse(exists, text);
    {
        std::lock_guard lock(g_settingsLock);
        g_settings = s;
    }
    g_on.store(s.on, std::memory_order_relaxed);
    if (!s.on) {
        Log("%s: urami.txt %s: the old Chi-Homura's fire (its hits heal, no marks)", kName,
            exists ? "says off" : "is not there");
    } else {
        Log("%s: urami.txt there: ON: %d marks burst (%.1f more strikes, %.2f Ki, stun %d), a mark fades after %.0f s; "
            "%d strike(s) fewer to fall (elites and bosses not under %d); hum %d, aura %d; rank %d: II Tatari %s (%.1f "
            "m), III Onryo-giri %s (an Iai Flash or a Mushin cut); Chi-Homura's life steal is not used",
            kName, s.marks, s.burstStrikes, s.burstKi, s.stun ? 1 : 0, s.markLifeS, s.less, s.toughLeast, s.hum ? 1 : 0,
            s.aura ? 1 : 0, s.rank, s.rank >= 2 ? "learned" : "not learned", s.tatariCm / 100.0f,
            s.rank >= 3 ? "learned" : "not learned");
    }
    if (s.badLines > 0) {
        Log("%s: %d line(s) of urami.txt not understood, the first: \"%s\"", kName, s.badLines, s.firstBad.c_str());
    }
}

Settings Current() {
    std::lock_guard lock(g_settingsLock);
    Settings s = g_settings;
    s.rank = jutsu::RankNow(jutsu::Spell::Urami, s.rank);
    return s;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

bool OnLit(bool fromSign) {
    if (!On()) return false;
    if (!fromSign) jutsusound::Post(Sound::UramiLight, 1.0f, kBladePan);
    return true;
}

void Blade(bool swordInHand, float handCmS) {
    if (!Lit()) return;  // Step quiets the loops as it goes out
    const Settings s = Current();
    const Hum h = HumFor(true, s.hum, swordInHand, handCmS);
    jutsusound::SetLoop(Sound::UramiHum, kHumLevel * h.hum, kBladePan);
    jutsusound::SetLoop(Sound::UramiWhine, kWhineLevel * h.whine, kBladePan);
}

float Flare(uint64_t now) {
    if (!On()) return 1.0f;
    return FlareAt(now, g_burstFlareAt.load(std::memory_order_relaxed), g_markFlareAt.load(std::memory_order_relaxed));
}

int MarkTongues(uint64_t now, flame::Tongue* out, int most) {
    for (int i = 0; i < most; ++i) out[i] = flame::Tongue();
    if (!On()) return 0;
    std::lock_guard lock(g_lock);
    if (g_firesAt == 0 || now - g_firesAt > kFiresFreshMs) return 0;
    int burning = 0;
    for (int i = 0; i < kMarkFires && i < most; ++i) {
        const Fire& f = g_fires[i];
        if (!f.who || !(f.at[0] != 0.0f || f.at[1] != 0.0f)) continue;  // none, or not placed yet
        const float since = f.burstAt && now >= f.burstAt ? static_cast<float>(now - f.burstAt) : -1.0f;
        const MarkFire m = MarkTongue(f.marks, g_firesOf, since);
        if (!(m.bright > 0.0f)) continue;
        flame::Tongue& t = out[i];
        std::memcpy(t.at, f.at, sizeof(t.at));
        t.at[2] -= 0.35f * m.height;  // its heart at the chest
        t.radius = m.radius;
        t.height = m.height;
        t.bright = m.bright;
        t.ember = m.bright;
        t.seed = 0.29f + 0.1618034f * static_cast<float>(i);
        ++burning;
    }
    return burning;
}

int Hits(int n, hitskill::Kind kind) {
    if (!Lit()) return n;
    const Settings s = Current();
    return HitsWhileLit(n, kind, s.less, s.toughLeast);
}

float StrikeTimes(uintptr_t target) {
    if (!target || !Lit()) return 1.0f;
    const Settings s = Current();
    if (s.spread) {
        PutNote(target, false);  // the cut marks; a spread burst strikes on its own (FinishBursts)
        return 1.0f;
    }
    int marks = 0;
    {
        std::lock_guard lock(g_lock);
        marks = g_marks.CountOf(target, GetTickCount64(), LifeMs(s));
    }
    const bool bursts = marks + 1 >= BurstNow(s) && PayNow(s).burst && s.burstStrikes > 0.0f;
    PutNote(target, bursts);
    return bursts ? 1.0f + s.burstStrikes : 1.0f;
}

bool SpecialReady(uintptr_t target) {
    if (!target || !Lit()) return false;
    const Settings s = Current();
    if (s.rank < 3) return false;
    std::lock_guard lock(g_lock);
    const uint64_t now = GetTickCount64();
    if (s.spread) {  // marked, and one more marked enemy would burst them all
        return g_marks.CountOf(target, now, LifeMs(s)) > 0 && g_marks.Carrying(now, LifeMs(s)) >= BurstNow(s) - 1;
    }
    return OnryogiriReady(g_marks.CountOf(target, now, LifeMs(s)), BurstNow(s));
}

void NoteSpecial(uintptr_t target) { PutNote(target, true); }

namespace {
// SPREAD: the cut marks `target` (once: more cuts on him only keep his mark fresh); once `burstAt` enemies
// carry the mark, they all burst at once, the Ki paid once (FinishBursts strikes and stuns each).
void SpreadCut(uintptr_t target, uint64_t now, const Settings& s, int burstAt, float cut, float health) {
    int carrying = 0;
    bool fresh = false;
    {
        std::lock_guard lock(g_lock);
        fresh = g_marks.CountOf(target, now, LifeMs(s)) == 0;
        g_marks.Land(target, now, kMarksMost + 100, LifeMs(s));  // never its own burst
        carrying = g_marks.Carrying(now, LifeMs(s));
    }
    g_markCount.fetch_add(1, std::memory_order_relaxed);
    if (carrying < burstAt) {
        if (fresh) {
            g_markFlareAt.store(now, std::memory_order_relaxed);
            jutsusound::Post(Sound::UramiMark, 0.85f);
            xr::TickPulse(0.45f);
        }
        Log("%s: %llX %s: %d of %d enemies marked (a cut of %.1f into %.1f health)", kName,
            static_cast<unsigned long long>(target), fresh ? "MARKED" : "marked again", carrying, burstAt, cut, health);
        return;
    }
    const BurstPay pay = PayNow(s);
    if (!pay.burst) {
        Log("%s: %d enemies marked would burst, but there is no %s for it (%.2f): it goes out", kName, carrying,
            ki::Unit(), s.burstKi);
        chihomura::Douse("no Ki left for a burst");
        return;
    }
    uintptr_t who[kMostMarked] = {};
    int count[kMostMarked] = {};
    int n = 0;
    {
        std::lock_guard lock(g_lock);
        n = g_marks.List(now, LifeMs(s), who, count, kMostMarked);
        const float cost = pay.pay ? s.burstKi : 0.0f;
        for (int i = 0; i < n && g_burstCount < kMostBursts; ++i) {
            g_bursts[g_burstCount++] = Burst{who[i], i == 0 ? cost : 0.0f, true};
            for (Fire& f : g_fires) {
                if (f.who == who[i]) f.burstAt = now;
            }
        }
        g_owed += cost;
        g_marks.Clear();  // spent: the next three start again
    }
    g_burstTotal.fetch_add(1, std::memory_order_relaxed);
    g_burstFlareAt.store(now, std::memory_order_relaxed);
    jutsusound::Post(Sound::UramiBurst, 1.0f);
    xr::CuePulse(0.8f, 140);
    Log("%s: BURST: %d marked enemies at once (the cut on %llX made it %d of %d); each takes %.1f strike(s) and the "
        "stun", kName, n, static_cast<unsigned long long>(target), carrying, burstAt, s.burstStrikes);
}
}  // namespace

void OnDamage(uintptr_t target, uintptr_t hit) {
    if (!target || !Lit()) return;
    uint32_t flags = 0;
    float amount = 0.0f, health = 0.0f;
    if (!ReadValue(hit + kHitFlags, &flags) || (flags & kModHitFlag) == 0 || !ReadValue(hit + kHitAmount, &amount) ||
        !(amount < 0.0f) || !ReadValue(target + kHealth, &health) || !(health > 0.0f)) {
        return;
    }
    const uint64_t now = GetTickCount64();
    Note note;
    {
        std::lock_guard lock(g_lock);
        Note* n = NoteOf(target, now);
        if (!n) return;  // a hit that is no blade's cut (a kick, a fist, a stagger)
        note = *n;
        *n = Note();
    }
    const Settings s = Current();
    const int burstAt = BurstNow(s);
    if (s.spread) {
        SpreadCut(target, now, s, burstAt, -amount, health);
        return;
    }
    CutOut cut;
    {
        std::lock_guard lock(g_lock);
        cut = g_marks.Land(target, now, burstAt, LifeMs(s));
    }
    if (cut.cut == Cut::Marked) {
        g_markCount.fetch_add(1, std::memory_order_relaxed);
        g_markFlareAt.store(now, std::memory_order_relaxed);
        jutsusound::Post(Sound::UramiMark, 0.85f);
        xr::TickPulse(0.45f);
        Log("%s: %llX marked %d of %d (a cut of %.1f into %.1f health)", kName, static_cast<unsigned long long>(target),
            cut.marks, burstAt, -amount, health);
        return;
    }
    if (cut.cut != Cut::Burst) return;
    const BurstPay pay = PayNow(s);
    if (!pay.burst) {
        Log("%s: the grudge on %llX would burst, but there is no %s for it (%.2f): it goes out", kName,
            static_cast<unsigned long long>(target), ki::Unit(), s.burstKi);
        chihomura::Douse("no Ki left for a burst");
        return;
    }
    const float raised = note.raised ? amount : BurstAmount(amount, s.burstStrikes);
    const bool wrote = raised != amount && WriteFloat(hit + kHitAmount, raised);
    {
        std::lock_guard lock(g_lock);
        const float cost = pay.pay ? s.burstKi : 0.0f;
        if (g_burstCount < kMostBursts) {
            g_bursts[g_burstCount++] = Burst{target, cost};
            g_owed += cost;
        }
        // His fire flares up (one made for him when he had none: a burst at the first mark).
        Fire* slot = nullptr;
        for (Fire& f : g_fires) {
            if (f.who == target) slot = &f;
        }
        for (int i = 0; i < kMarkFires && !slot; ++i) {
            if (g_fires[i].who) continue;
            slot = &g_fires[i];
            *slot = Fire();
            slot->who = target;
        }
        if (slot) slot->burstAt = now;
    }
    g_markCount.fetch_add(1, std::memory_order_relaxed);
    g_burstTotal.fetch_add(1, std::memory_order_relaxed);
    g_burstFlareAt.store(now, std::memory_order_relaxed);
    jutsusound::Post(Sound::UramiBurst, 1.0f);
    xr::CuePulse(0.8f, 140);
    Log("%s: BURST on %llX (mark %d of %d): the cut does %.1f into %.1f health (%s)%s", kName,
        static_cast<unsigned long long>(target), burstAt, burstAt, -(wrote ? raised : amount), health,
        note.raised ? "raised as it was made" : wrote ? "raised here" : "NOT raised",
        -(wrote ? raised : amount) >= health ? ": it kills" : "");
}

}  // namespace tsv::urami
