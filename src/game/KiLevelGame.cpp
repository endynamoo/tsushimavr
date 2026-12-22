#include "game/KiLevelGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <vector>

#include "common/Log.h"
#include "debug/DebugTools.h"
#include "game/AnimalKind.h"
#include "game/DefenseEvents.h"
#include "game/GearGame.h"
#include "game/JinBuffsGame.h"
#include "game/Jutsu.h"
#include "game/JutsuArts.h"
#include "game/JutsuGame.h"
#include "game/KiGame.h"
#include "game/KiLevel.h"
#include "game/SkillTreeGame.h"
#include "game/Territory.h"
#include "xr/HeadTracking.h"

// Ki levels' game side (KiLevelGame.h; the model KiLevel.h; docs/KI-LEVELS.md). SHIPPED OFF.
namespace tsv::kilevel {
namespace {

constexpr int kMostMet = 64;
constexpr float kMeetRadiusCm = 6000.0f;   // enemies met (and levelled) within 60 m
constexpr uint64_t kScanMs = 500;
constexpr uint64_t kMineMs = 1000;
constexpr uint64_t kForgetMs = 30000;      // a met enemy not seen this long is forgotten
constexpr uint64_t kMarkFreshMs = 1500;    // a mark only over one seen this lately
constexpr uint64_t kSummaryMs = 10000;
constexpr int kMostOpenings = 8;
constexpr int kOrder = -200;               // the lethal guards' order: before Gofu's ward (-100)
constexpr int kMostTakenLines = 200;
constexpr uint64_t kCloseLineMs = 2000;    // Ki sense's close-enemy log line: at most one this often
constexpr uint64_t kCostMs = 60000;        // the cost line (fix/ki-marks)
constexpr int kMostMetLines = 24;          // "met" lines a minute at most; the rest counted in the cost line

struct Met {
    uintptr_t who = 0;
    int32_t archetype = -1;
    hitskill::Kind kind = hitskill::Kind::Normal;
    Enemy level;
    float feet[3] = {};
    float distCm = 0.0f;
    uint64_t seen = 0;
};

struct Opening {
    uintptr_t who = 0;  // 0: any (the bus did not know whose attack)
    uint64_t until = 0;
};

std::atomic<bool> g_on{false};
std::atomic<bool> g_scale{false};
std::atomic<int> g_mine{kLeast};
std::atomic<bool> g_guardIn{false};
std::atomic<bool> g_markShown{false};  // Ki sense's marks are up (cleared once when the word goes)
std::atomic<int> g_gearSlots{0};        // the Ki slots the worn gear adds, as last given to Ki
// Ki sense as a jutsu (stage 2): the marks until this tick (ms), within this (cm).
std::atomic<uint64_t> g_castUntil{0};
std::atomic<float> g_castRadiusCm{0.0f};

std::mutex g_mutex;  // all below
Config g_config;
Onryo g_onryo;
std::vector<Held> g_held;
Met g_met[kMostMet];
int g_metCount = 0;
Opening g_openings[kMostOpenings];

std::mutex g_markMutex;
kisense::Mark g_marks[kisense::kMostMarks];
int g_markCount = 0;

// The 10 s summary.
std::atomic<int> g_strikes{0}, g_taken{0}, g_takenLines{0};

// What Update costs the game's thread (fix/ki-marks, 2026-12-18: "the more that pop up kill
// performance in spikes"): each part's total and longest, once a minute. The game's thread only.
struct Cost {
    uint64_t since = 0;
    uint32_t updates = 0, scans = 0, mines = 0;
    double totalMs = 0.0, mostMs = 0.0;
    double scanMs = 0.0, scanMost = 0.0, mineMs = 0.0, mineMost = 0.0, senseMs = 0.0, senseMost = 0.0;
    uint32_t marks = 0, marksMost = 0, numbered = 0;  // marks placed (a sum over updates), most at once, with Ki
};
Cost g_cost;
// "met" lines written this minute, and not written (over kMostMetLines): AddLocked runs under g_mutex
// on the game's thread and from a strike's scale.
std::atomic<uint32_t> g_metLines{0}, g_metQuiet{0};

double MsSince(const LARGE_INTEGER& start) {
    static const double perMs = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return static_cast<double>(f.QuadPart) / 1000.0;
    }();
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    return static_cast<double>(now.QuadPart - start.QuadPart) / perMs;
}

std::string ReadAll(const std::wstring& path, bool* present) {
    std::ifstream file(path, std::ios::binary);
    *present = static_cast<bool>(file);
    if (!file) return {};
    return std::string((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
}

Met* FindLocked(uintptr_t who) {
    for (int i = 0; i < g_metCount; ++i) {
        if (g_met[i].who == who) return &g_met[i];
    }
    return nullptr;
}

// A new enemy's level (g_mutex held): logged once.
Met* AddLocked(uintptr_t who, int32_t archetype, const float feet[3], float distCm, uint64_t now) {
    Met* m = nullptr;
    if (g_metCount < kMostMet) {
        m = &g_met[g_metCount++];
    } else {  // full: the one seen longest ago
        m = &g_met[0];
        for (int i = 1; i < kMostMet; ++i) {
            if (g_met[i].seen < m->seen) m = &g_met[i];
        }
    }
    *m = Met{};
    m->who = who;
    m->archetype = archetype;
    m->kind = hitskill::KindOf(animal::Flags(archetype), archetype);
    m->level = EnemyLevel(g_config, m->kind, feet[0], feet[1], g_held.data(), static_cast<int>(g_held.size()),
                          static_cast<uint64_t>(who));
    for (int k = 0; k < 3; ++k) m->feet[k] = feet[k];
    m->distCm = distCm;
    m->seen = now;
    const int mine = g_mine.load(std::memory_order_relaxed);
    const int delta = m->level.level - mine;
    if (g_metLines.fetch_add(1, std::memory_order_relaxed) >= kMostMetLines) {  // a camp at once: counted
        g_metQuiet.fetch_add(1, std::memory_order_relaxed);
        return m;
    }
    char parts[160];
    Describe(m->level, parts, sizeof(parts));
    char how[40] = "struck before the scan met him";
    if (distCm >= 0.0f) std::snprintf(how, sizeof(how), "%.0f m away", distCm / 100.0f);
    Log("%s: met %llX (%s, %s), %s, at (%.0f, %.0f) m: %s; yours %d, the delta %+d: your plain strikes x%.2f, "
        "his hits on you x%.2f%s; Ki sense %s",
        kName, static_cast<unsigned long long>(who), animal::Name(archetype), hitskill::Name(m->kind), how,
        feet[0] / 100.0f, feet[1] / 100.0f, parts, mine, delta, DealtScale(g_config, delta),
        TakenScale(g_config, delta), g_config.scale ? "" : " (scale off: not applied)",
        SenseName(SenseOf(g_config, delta)));
    return m;
}

// True when it ran (once each kMineMs).
bool RefreshMine(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kMineMs) return false;
    last = now;
    gear::Inventory inv;
    const bool have = gear::MenuInventory(&inv);
    const int hara = skills::Rank("hara");
    std::vector<Held> held;
    for (const territory::Place& p : territory::Global().Snapshot()) {
        if (p.kind != territory::Kind::Camp && p.kind != territory::Kind::Fortress) continue;
        if (p.state == territory::State::Freed) continue;
        Held h;
        h.x = p.x;
        h.y = p.y;
        h.fort = p.fort;
        h.fortress = p.kind == territory::Kind::Fortress;
        held.push_back(h);
    }
    // Stage 2: the Ki slots the worn gear adds (the Ki-slot perk), given to the Ki pool when they change.
    const int slots = have ? GearKiSlots(inv) : 0;
    if (g_gearSlots.exchange(slots, std::memory_order_relaxed) != slots) ki::SetGearSlots(slots, "the worn gear");
    int bannerWas = -1, bannerNow = -1;
    {
        std::lock_guard lock(g_mutex);
        const Onryo was = g_onryo;
        g_onryo = OnryoLevel(g_config, have ? &inv : nullptr, hara);
        g_held.swap(held);
        g_mine.store(g_onryo.level, std::memory_order_relaxed);
        static bool said = false;
        if (!said || was.level != g_onryo.level || was.pieces != g_onryo.pieces) {
            // The banner only for a change after the first (not the session's start).
            if (said && was.level != g_onryo.level) {
                bannerWas = was.level;
                bannerNow = g_onryo.level;
            }
            said = true;
            Log("%s: yours is Ki %d: your gear's weighted average %.1f (%d of %d places worn%s, an empty one Ki %.0f), "
                "Hara %d (+%.0f)%s; %zu Mongol-held places known; the gear's Ki slots +%d",
                kName, g_onryo.level, g_onryo.gearAverage, g_onryo.pieces, kWeighted,
                have ? "" : ": gear.txt off or not read yet", g_config.bare, hara, g_onryo.haraKi,
                g_onryo.capped ? ", held to the cap" : "", g_held.size(), slots);
        }
    }
    if (bannerNow >= 0) {
        const std::string line = ChangeLine(bannerWas, bannerNow);
        ki::Announce(line.c_str());
        Log("%s: the banner: \"%s\"", kName, line.c_str());
    }
    return true;
}

// True when it ran (once each kScanMs).
bool Scan(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kScanMs) return false;
    last = now;
    static debugtools::NearFoe foes[48];
    const int n = debugtools::AllFoesNear(foes, 48, kMeetRadiusCm, nullptr);
    struct Seen {
        uintptr_t who;
        int32_t archetype;
        float feet[3];
        float dist;
    };
    Seen seen[48];
    int count = 0;
    for (int i = 0; i < n; ++i) {
        float at[3] = {};
        bool down = false;
        if (!foes[i].who || !debugtools::PersonNow(foes[i].who, at, &down) || down) continue;
        Seen& s = seen[count++];
        s.who = foes[i].who;
        s.archetype = foes[i].archetype;
        for (int k = 0; k < 3; ++k) s.feet[k] = at[k];
        s.dist = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
    }
    std::lock_guard lock(g_mutex);
    for (int i = 0; i < count; ++i) {
        Met* m = FindLocked(seen[i].who);
        if (m && m->archetype != seen[i].archetype) m = nullptr;  // the same object, another person (a swap)
        if (!m) {
            AddLocked(seen[i].who, seen[i].archetype, seen[i].feet, seen[i].dist, now);
            continue;
        }
        for (int k = 0; k < 3; ++k) m->feet[k] = seen[i].feet[k];
        m->distCm = seen[i].dist;
        m->seen = now;
    }
    for (int i = 0; i < g_metCount;) {
        if (now - g_met[i].seen > kForgetMs) {
            g_met[i] = g_met[--g_metCount];
        } else {
            ++i;
        }
    }
    return true;
}

// The perfect parries and dodges: an opening on the attacker (or anyone, when not known).
void Openings(uint64_t now) {
    static defense::Cursor cursor = defense::Global().Subscribe(defense::kPerfects);
    defense::Event e;
    while (defense::Global().Next(cursor, &e)) {
        float seconds = 0.0f;
        {
            std::lock_guard lock(g_mutex);
            seconds = g_config.openingS;
            if (!(seconds > 0.0f)) continue;
            Opening* slot = &g_openings[0];
            for (Opening& o : g_openings) {
                if (o.who == e.attacker) {
                    slot = &o;
                    break;
                }
                if (o.until < slot->until) slot = &o;
            }
            slot->who = e.attacker;
            slot->until = now + static_cast<uint64_t>(seconds * 1000.0f);
        }
        if (e.attacker) {
            Log("%s: a %s of %llX's attack: his Ki ignored by your strikes for %.1f s", kName,
                defense::KindName(e.kind), static_cast<unsigned long long>(e.attacker), seconds);
        } else {
            Log("%s: a %s (whose attack not known): every enemy's Ki ignored by your strikes for %.1f s", kName,
                defense::KindName(e.kind), seconds);
        }
    }
}

bool InOpeningLocked(uintptr_t who, uint64_t now) {
    for (const Opening& o : g_openings) {
        if (o.until > now && (o.who == who || o.who == 0)) return true;
    }
    return false;
}

void ShowSense(uint64_t now) {
    static uint64_t lastNow = 0;
    static float strength = 0.0f;
    static bool wasActive = false;
    const float dt = lastNow ? static_cast<float>(now - lastNow) / 1000.0f : 0.0f;
    lastNow = now;
    SenseMode mode;
    float radiusCm;
    struct Pick {
        uintptr_t who;
        int delta;
        int ki;
        float dist;
    };
    Pick pick[kisense::kMostMarks];
    int picked = 0;
    int ups = 0, downs = 0, evens = 0;
    {
        std::lock_guard lock(g_mutex);
        mode = g_config.sense;
        radiusCm = g_config.senseRadiusM * 100.0f;
    }
    const int hand = xr::FocusGripHand();
    // Stage 2: Ki sense as a jutsu (Reigan's signs) shows the marks while it lasts, whatever `sense` says.
    const uint64_t castUntil = g_castUntil.load(std::memory_order_relaxed);
    const bool cast = castUntil > now;
    if (cast) {
        const float castCm = g_castRadiusCm.load(std::memory_order_relaxed);
        radiusCm = castCm > radiusCm ? castCm : radiusCm;
    } else if (uint64_t expected = castUntil; castUntil != 0 && g_castUntil.compare_exchange_strong(expected, 0)) {
        Log("%s: Ki sense's jutsu ended (its time)", kName);
    }
    const bool active = SenseShown(mode, cast, hand);  // `sense focus` (the default): the grip at the right ear
    strength += (active ? 1.0f : -1.0f) * dt * 6.0f;  // about 0.17 s in and out
    strength = strength < 0.0f ? 0.0f : strength > 1.0f ? 1.0f : strength;
    if (strength > 0.0f) {
        std::lock_guard lock(g_mutex);
        const int mine = g_mine.load(std::memory_order_relaxed);
        for (int i = 0; i < g_metCount; ++i) {
            const Met& m = g_met[i];
            if (now - m.seen > kMarkFreshMs || m.distCm > radiusCm) continue;
            Pick p{m.who, m.level.level - mine, m.level.level, m.distCm};
            if (picked < kisense::kMostMarks) {
                pick[picked++] = p;
            } else {  // the nearest kept
                int farthest = 0;
                for (int j = 1; j < picked; ++j) {
                    if (pick[j].dist > pick[farthest].dist) farthest = j;
                }
                if (p.dist < pick[farthest].dist) pick[farthest] = p;
            }
        }
    }
    kisense::Mark marks[kisense::kMostMarks];
    int n = 0;
    Config c;
    {
        std::lock_guard lock(g_mutex);
        c = g_config;
    }
    // A marked enemy close by: its Ki written over its mark (KiSense.h ProjectDigits; fix/ki-marks: it was
    // the banner, a new strip drawn and sent on the XR thread every 2 s in a fight). The nearest close one
    // is logged once each time it changes (at most one line each kCloseLineMs).
    static uintptr_t closeWho = 0;
    static uint64_t closeAt = 0;
    const float closeCm = active && c.senseCloseM > 0.0f ? c.senseCloseM * 100.0f : -1.0f;
    int closest = -1;
    for (int i = 0; i < picked; ++i) {
        if (pick[i].dist <= closeCm && (closest < 0 || pick[i].dist < pick[closest].dist)) closest = i;
    }
    if (closest < 0) {
        closeWho = 0;
    } else if (pick[closest].who != closeWho && now - closeAt >= kCloseLineMs) {
        closeWho = pick[closest].who;
        closeAt = now;
        const int mine = g_mine.load(std::memory_order_relaxed);
        Log("%s: Ki sense: %llX close (%.1f m): \"%s\" written over its mark (no banner)", kName,
            static_cast<unsigned long long>(closeWho), pick[closest].dist / 100.0f,
            CloseLine(c, pick[closest].ki, mine).c_str());
    }
    // Each enemy keeps its place in the list while it stays marked (KiSense.h Places): a made frame
    // holds each mark halfway between its own two images (render/FgOverlayHold.h).
    static uint64_t held[kisense::kMostMarks] = {};
    static uint64_t freed[kisense::kMostMarks] = {};
    uint64_t whos[kisense::kMostMarks] = {};
    int place[kisense::kMostMarks] = {};
    for (int i = 0; i < picked; ++i) whos[i] = static_cast<uint64_t>(pick[i].who);
    const int used = kisense::Places(held, freed, whos, picked, now, place);
    int numbered = 0;
    for (int i = 0; i < picked; ++i) {
        float at[3] = {};
        bool down = false;
        if (!debugtools::PersonNow(pick[i].who, at, &down) || down) continue;  // where it is this image
        kisense::Mark& m = marks[place[i]];
        for (int k = 0; k < 3; ++k) m.feet[k] = at[k];
        m.sense = SenseOf(c, pick[i].delta);
        m.strength = strength;
        m.ki = pick[i].dist <= closeCm ? pick[i].ki : -1;
        numbered += m.ki >= 0;
        ++n;
        ups += m.sense == kilevel::Sense::Up;
        downs += m.sense == kilevel::Sense::Down;
        evens += m.sense == kilevel::Sense::Even;
    }
    {
        std::lock_guard lock(g_markMutex);
        for (int i = 0; i < used; ++i) g_marks[i] = marks[i];
        g_markCount = used;
    }
    g_cost.marks += static_cast<uint32_t>(n);
    g_cost.marksMost = static_cast<uint32_t>(n) > g_cost.marksMost ? static_cast<uint32_t>(n) : g_cost.marksMost;
    g_cost.numbered += static_cast<uint32_t>(numbered);
    g_markShown.store(n > 0, std::memory_order_relaxed);
    if (active != wasActive) {
        wasActive = active;
        if (active) {
            Log("%s: Ki sense on (%s): %d enem%s within %.0f m: %d up, %d even, %d down (yours Ki %d)", kName,
                cast                         ? "the jutsu"
                : mode == SenseMode::Always ? "always"
                : hand == 0                  ? "the focused hearing, the left hand"
                                             : "the focused hearing, the right hand",
                n, n == 1 ? "y" : "ies", radiusCm / 100.0f, ups, evens, downs, g_mine.load(std::memory_order_relaxed));
        } else {
            Log("%s: Ki sense off", kName);
        }
    }
}

void Summary(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kSummaryMs) return;
    last = now;
    int count = 0, low = kMost, high = 0;
    {
        std::lock_guard lock(g_mutex);
        for (int i = 0; i < g_metCount; ++i) {
            if (now - g_met[i].seen > kMarkFreshMs) continue;
            ++count;
            low = g_met[i].level.level < low ? g_met[i].level.level : low;
            high = g_met[i].level.level > high ? g_met[i].level.level : high;
        }
    }
    const int strikes = g_strikes.exchange(0), taken = g_taken.exchange(0);
    if (count == 0 && strikes == 0 && taken == 0) return;
    Log("%s: the last 10 s: yours Ki %d; %d enem%s within %.0f m (Ki %d..%d); %d strike%s and %d hit%s on you scaled%s",
        kName, g_mine.load(std::memory_order_relaxed), count, count == 1 ? "y" : "ies", kMeetRadiusCm / 100.0f,
        count ? low : 0, count ? high : 0, strikes, strikes == 1 ? "" : "s", taken, taken == 1 ? "" : "s",
        g_scale.load(std::memory_order_relaxed) ? "" : " (scale off)");
}

// The lethal guard's chain (JinBuffsGame.h): every hit on the onryō, with its striker. Game thread.
float TakenGuard(uintptr_t, float damage) {
    if (!g_on.load(std::memory_order_relaxed) || !g_scale.load(std::memory_order_relaxed) || !(damage > 0.0f) ||
        !std::isfinite(damage)) {
        return damage;
    }
    const jinbuffs::DamageStep& step = jinbuffs::StepNow();
    if (!step.striker) return damage;  // a fall, fire: no one's Ki
    int his = -1;
    int32_t archetype = -1;
    float scale = 1.0f;
    const int mine = g_mine.load(std::memory_order_relaxed);
    {
        std::lock_guard lock(g_mutex);
        if (const Met* m = FindLocked(step.striker)) {
            his = m->level.level;
            archetype = m->archetype;
            scale = TakenScale(g_config, his - mine);
        }
    }
    if (his < 0 || scale == 1.0f) return damage;
    // The game's estimates of a blow still coming are scaled alike (so an estimate matches its
    // blow), but only the blows are counted and logged.
    if (step.kind == jinbuffs::StepKind::Estimate) return damage * scale;
    g_taken.fetch_add(1, std::memory_order_relaxed);
    if (g_takenLines.fetch_add(1, std::memory_order_relaxed) < kMostTakenLines) {
        Log("%s: %s by %llX (%s, Ki %d; yours %d, %+d): %.1f damage on you, not %.1f (x%.2f)", kName,
            jinbuffs::StepKindName(step.kind), static_cast<unsigned long long>(step.striker), animal::Name(archetype),
            his, mine, his - mine, damage * scale, damage, scale);
    }
    return damage * scale;
}

// --- Ki sense as a jutsu (stage 2, docs/KI-LEVELS.md 5) ----------------------------------------
// A stand-in for Reigan (霊眼, the spirit eye: "every enemy near, through wood and stone"; its own
// art is not built, docs/JUTSU-TREE.md): its signs, its Ki row and its loadout place show Ki
// sense's marks for `sense_jutsu` s within its m, x the row's power with two hands. Registered
// `interim`, so Reigan's own code replaces it; `available` only while ki_levels.txt is on, so
// without the word Reigan stays "coming later" exactly as before. The XR thread (the gate's cast).
constexpr float kMostCastM = kMeetRadiusCm / 100.0f;  // the marks need the enemies met (60 m)

bool CastSense(const jutsu::CastIn& in) {
    if (!g_on.load(std::memory_order_relaxed)) {  // not reached: `available` hides it while off
        Log("%s: Ki sense's jutsu refused: ki_levels.txt off", kName);
        return false;
    }
    Config c;
    {
        std::lock_guard lock(g_mutex);
        c = g_config;
    }
    if (in.pay == jutsu::Pay::Resolve && !ki::Pay(jutsu::Base(), ki::Ability::Reigan, in.ki)) {
        Log("%s: Ki sense's jutsu not paid (%.2f %s, its line above): no marks", kName, in.ki, ki::Unit());
        return false;
    }
    const float power = in.power > 0.0f && std::isfinite(in.power) ? in.power : 1.0f;
    const float seconds = c.senseJutsuS * power;
    float meters = c.senseJutsuM * power;
    if (meters > kMostCastM) meters = kMostCastM;
    g_castRadiusCm.store(meters * 100.0f, std::memory_order_relaxed);
    g_castUntil.store(in.now + static_cast<uint64_t>(seconds * 1000.0f), std::memory_order_relaxed);
    Log("%s: Ki sense CAST (standing in for Reigan; %s, x%.2f): the marks for %.0f s within %.0f m, whatever `sense` "
        "says (yours Ki %d)",
        kName, in.empowered ? "two hands" : "one hand", power, seconds, meters, g_mine.load(std::memory_order_relaxed));
    return true;
}

bool SenseUp() { return g_castUntil.load(std::memory_order_relaxed) > GetTickCount64(); }

void EndSense(const char* why) {
    if (g_castUntil.exchange(0, std::memory_order_relaxed) != 0) {
        Log("%s: Ki sense's jutsu ended (%s)", kName, why ? why : "?");
    }
}

bool SenseAvailable() { return g_on.load(std::memory_order_relaxed); }

const bool g_senseRegistered = jutsu::Register({.id = "reigan",
                                                .cast = CastSense,
                                                .running = SenseUp,
                                                .end = EndSense,
                                                .interim = true,
                                                .what = "Ki sense's marks",
                                                .available = SenseAvailable});

}  // namespace

Config ConfigNow() {
    std::lock_guard lock(g_mutex);
    return g_config;
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = ReadAll(dir + L"ki_levels.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text == lastText && present == lastPresent) return;
    lastText = text;
    lastPresent = present;
    const Config c = Parse(text, present);
    {
        std::lock_guard lock(g_mutex);
        g_config = c;
        g_metCount = 0;  // met again with the new numbers (and logged again)
    }
    g_on.store(c.on, std::memory_order_relaxed);
    g_scale.store(c.on && c.scale, std::memory_order_relaxed);
    if (!present || !c.on) {
        Log("%s: ki_levels.txt %s: off (no levels, no Ki sense, today's damage)", kName, present ? "read" : "not there");
        // Stage 2: the gear's Ki slots go (SetGearSlots says nothing when there were none) and the
        // jutsu's marks end; Reigan is "coming later" again (CastSense's `available`).
        if (g_gearSlots.exchange(0, std::memory_order_relaxed) != 0) ki::SetGearSlots(0, "ki_levels.txt off");
        EndSense("ki_levels.txt off");
        return;
    }
    Log("%s: ki_levels.txt read: ON; damage %s; Ki sense %s within %.0f m; yours from the gear (an empty place Ki "
        "%.0f, Hara +%.0f a rank, cap %.0f); bands Izuhara %.0f-%.0f, Toyotama %.0f-%.0f, Kamiagata %.0f-%.0f (borders "
        "%.0f and %.0f m north); class +%.0f/%.0f/%.0f/%.0f/%.0f/%.0f (normal brute oni oni_brute elite boss); fort "
        "+%.0f a level, fortress +%.0f within %.0f m; %s; jitter %.0f; even within %.0f; dealt x%.2f per 10 above "
        "(least %.2f), x%.2f below (most %.2f); taken x%.2f above (most %.2f), x%.2f below (least %.2f); opening %.1f s",
        kName, c.scale ? "scaled by the delta" : "NOT scaled (scale off)",
        c.sense == SenseMode::Always ? "always" : c.sense == SenseMode::Off ? "off" : "with the focused hearing",
        c.senseRadiusM, c.bare, c.hara, c.cap, c.band[0][0], c.band[0][1], c.band[1][0], c.band[1][1], c.band[2][0],
        c.band[2][1], c.borderM[0], c.borderM[1], c.cls[0], c.cls[1], c.cls[2], c.cls[3], c.cls[4], c.cls[5], c.fort,
        c.fortress, c.fortRadiusM, c.khan ? "the Khan's ring set" : "no Khan's ring", c.jitter, c.even, c.dealt,
        c.dealtLeast, c.dealtDown, c.dealtMost, c.taken, c.takenMost, c.takenDown, c.takenLeast, c.openingS);
    Log("%s: stage 2: drops %s; the Ki-slot perk on an Epic %.0f%%, a Legendary %.0f%% (a charm or a chest piece; +%d "
        "at most from gear); Ki sense as a jutsu (Reigan's signs: %s) %.0f s within %.0f m; a marked enemy within %.0f m "
        "on the banner",
        kName, c.drops ? "at the enemy's Ki (a rarity step, at most the cap + 5)" : "at Gear.h's levels (drops off)",
        c.slotEpic * 100.0f, c.slotLegendary * 100.0f, kMostGearSlots,
        g_senseRegistered ? "registered" : "NOT registered (Reigan's own art took its place)", c.senseJutsuS,
        c.senseJutsuM, c.senseCloseM);
    if (c.scale && !g_guardIn.load()) {
        const bool in = jinbuffs::SetLethalGuard(&TakenGuard, kOrder);
        g_guardIn.store(in);
        Log("%s: the hits on you: %s", kName,
            in ? "scaled by the striker's Ki (a guard in the damage step's chain)"
               : "NOT scaled (the damage step's chain could not take a guard: safe mode, the code not found, or full)");
    }
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void Update(uint64_t now) {
    if (!g_on.load(std::memory_order_relaxed)) {
        if (g_markShown.exchange(false, std::memory_order_relaxed)) {
            std::lock_guard lock(g_markMutex);
            g_markCount = 0;
        }
        return;
    }
    LARGE_INTEGER start, part;
    QueryPerformanceCounter(&start);
    Cost& k = g_cost;
    if (!k.since) k.since = now;
    part = start;
    if (RefreshMine(now)) {
        const double ms = MsSince(part);
        ++k.mines;
        k.mineMs += ms;
        k.mineMost = ms > k.mineMost ? ms : k.mineMost;
    }
    QueryPerformanceCounter(&part);
    if (Scan(now)) {
        const double ms = MsSince(part);
        ++k.scans;
        k.scanMs += ms;
        k.scanMost = ms > k.scanMost ? ms : k.scanMost;
    }
    Openings(now);
    QueryPerformanceCounter(&part);
    ShowSense(now);
    const double senseMs = MsSince(part);
    k.senseMs += senseMs;
    k.senseMost = senseMs > k.senseMost ? senseMs : k.senseMost;
    Summary(now);
    const double ms = MsSince(start);
    ++k.updates;
    k.totalMs += ms;
    k.mostMs = ms > k.mostMs ? ms : k.mostMs;
    if (now - k.since >= kCostMs) {
        const double u = k.updates ? static_cast<double>(k.updates) : 1.0;
        const uint32_t metAll = g_metLines.exchange(0, std::memory_order_relaxed);
        const uint32_t metQuiet = g_metQuiet.exchange(0, std::memory_order_relaxed);
        Log("%s: the cost on the game's thread, the last %.0f s: %u updates, %.3f ms each on average (longest %.2f); "
            "the scans %u, %.3f ms each (longest %.2f); yours %u, %.3f ms each (longest %.2f); the marks %.3f ms an "
            "update (longest %.2f): %.1f marks on average, %u at most, %.1f with their Ki; \"met\" lines %u written, "
            "%u not (over %d a minute)",
            kName, static_cast<double>(now - k.since) / 1000.0, k.updates, k.totalMs / u, k.mostMs, k.scans,
            k.scans ? k.scanMs / k.scans : 0.0, k.scanMost, k.mines, k.mines ? k.mineMs / k.mines : 0.0, k.mineMost,
            k.senseMs / u, k.senseMost, k.marks / u, k.marksMost, k.numbered / u,
            metAll > metQuiet ? metAll - metQuiet : 0u, metQuiet, kMostMetLines);
        k = Cost{};
        k.since = now;
    }
}

float StrikeScale(uintptr_t target, int32_t archetype, uint32_t, hitskill::Kind kind) {
    if (!g_on.load(std::memory_order_relaxed) || !g_scale.load(std::memory_order_relaxed) || !target) return 1.0f;
    const uint64_t now = GetTickCount64();
    float feet[3] = {};
    bool down = false;
    bool placed = false;
    {
        std::lock_guard lock(g_mutex);
        placed = FindLocked(target) != nullptr;
    }
    const bool read = !placed && debugtools::PersonNow(target, feet, &down);
    if (!placed && !read) {
        Log("%s: a strike on %llX (%s): his place cannot be read: not scaled", kName,
            static_cast<unsigned long long>(target), animal::Name(archetype));
        return 1.0f;
    }
    const int mine = g_mine.load(std::memory_order_relaxed);
    int his = 0;
    bool opening = false;
    float scale = 1.0f;
    {
        std::lock_guard lock(g_mutex);
        Met* m = FindLocked(target);
        if (!m && !read) return 1.0f;  // forgotten between the two looks (30 s unseen): the next strike
        if (!m) m = AddLocked(target, archetype, feet, -1.0f, now);  // struck before the scan met him
        his = m->level.level;
        opening = InOpeningLocked(target, now);
        scale = DealtScale(g_config, his - mine, opening ? Strike::Opening : Strike::Plain);
    }
    g_strikes.fetch_add(scale != 1.0f ? 1 : 0, std::memory_order_relaxed);
    Log("%s: your %s on %llX (%s, %s, Ki %d; yours %d, %+d): x%.2f", kName,
        opening ? "strike in a perfect parry's or dodge's opening" : "plain strike",
        static_cast<unsigned long long>(target), animal::Name(archetype), hitskill::Name(kind), his, mine, his - mine,
        scale);
    return scale;
}

bool OnDrop(uintptr_t who, int32_t archetype, const float at[3], float levelUnit, float slotUnit, gear::Item* item) {
    if (!g_on.load(std::memory_order_relaxed) || !item || !item->Valid() || !at) return false;
    Config c;
    Enemy e;
    bool met = false;
    {
        std::lock_guard lock(g_mutex);
        c = g_config;
        const Met* m = FindLocked(who);
        if (m && m->archetype == archetype) {
            e = m->level;
            met = true;
        } else {  // never met (killed from afar): his level from where he fell
            const hitskill::Kind kind = hitskill::KindOf(animal::Flags(archetype), archetype);
            e = EnemyLevel(c, kind, at[0], at[1], g_held.data(), static_cast<int>(g_held.size()), static_cast<uint64_t>(who));
        }
    }
    const int was = item->level;
    if (c.drops) item->level = DropLevel(e.level, item->rarity, levelUnit, c.cap);
    const bool slot = RollKiSlot(c, *item, slotUnit);
    if (slot) item->kiSlots = 1;
    Log("%s: %llX's drop (%s %s), his Ki %d%s: the piece's Ki %d%s%s", kName, static_cast<unsigned long long>(who),
        gear::RarityName(item->rarity), gear::KindName(item->kind), e.level, met ? "" : " (not met: from where he fell)",
        item->level, c.drops ? (was == item->level ? " (as rolled)" : "") : " (drops off: as rolled)",
        slot                         ? ", with the Ki-slot perk (+1 Ki slot)"
        : gear::KiSlotFits(*item)    ? ", no Ki-slot perk (the roll)"
                                     : "");
    if (c.drops && was != item->level) {
        Log("%s: (that piece's Ki by Gear.h's class table would have been %d)", kName, was);
    }
    return true;
}

std::string MenuText() {
    if (!g_on.load(std::memory_order_relaxed)) return "";
    Onryo o;
    {
        std::lock_guard lock(g_mutex);
        o = g_onryo;
    }
    return MenuLine(o, g_gearSlots.load(std::memory_order_relaxed));
}

int Marks(kisense::Mark* out, int most) {
    if (!g_on.load(std::memory_order_relaxed)) return 0;
    std::lock_guard lock(g_markMutex);
    int n = g_markCount < most ? g_markCount : most;
    for (int i = 0; i < n; ++i) out[i] = g_marks[i];
    return n;
}

}  // namespace tsv::kilevel
