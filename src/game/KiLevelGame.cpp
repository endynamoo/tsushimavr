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

void RefreshMine(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kMineMs) return;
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
    std::lock_guard lock(g_mutex);
    const Onryo was = g_onryo;
    g_onryo = OnryoLevel(g_config, have ? &inv : nullptr, hara);
    g_held.swap(held);
    g_mine.store(g_onryo.level, std::memory_order_relaxed);
    static bool said = false;
    if (!said || was.level != g_onryo.level || was.pieces != g_onryo.pieces) {
        said = true;
        Log("%s: yours is Ki %d: your gear's weighted average %.1f (%d of %d places worn%s, an empty one Ki %.0f), "
            "Hara %d (+%.0f)%s; %zu Mongol-held places known",
            kName, g_onryo.level, g_onryo.gearAverage, g_onryo.pieces, kWeighted,
            have ? "" : ": gear.txt off or not read yet", g_config.bare, hara, g_onryo.haraKi,
            g_onryo.capped ? ", held to the cap" : "", g_held.size());
    }
}

void Scan(uint64_t now) {
    static uint64_t last = 0;
    if (now - last < kScanMs) return;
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
    const bool active = mode == SenseMode::Always || (mode == SenseMode::Focus && hand >= 0);
    strength += (active ? 1.0f : -1.0f) * dt * 6.0f;  // about 0.17 s in and out
    strength = strength < 0.0f ? 0.0f : strength > 1.0f ? 1.0f : strength;
    if (strength > 0.0f) {
        std::lock_guard lock(g_mutex);
        const int mine = g_mine.load(std::memory_order_relaxed);
        for (int i = 0; i < g_metCount; ++i) {
            const Met& m = g_met[i];
            if (now - m.seen > kMarkFreshMs || m.distCm > radiusCm) continue;
            Pick p{m.who, m.level.level - mine, m.distCm};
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
    for (int i = 0; i < picked; ++i) {
        float at[3] = {};
        bool down = false;
        if (!debugtools::PersonNow(pick[i].who, at, &down) || down) continue;  // where he is this image
        kisense::Mark& m = marks[n++];
        for (int k = 0; k < 3; ++k) m.feet[k] = at[k];
        m.sense = SenseOf(c, pick[i].delta);
        m.strength = strength;
        ups += m.sense == kilevel::Sense::Up;
        downs += m.sense == kilevel::Sense::Down;
        evens += m.sense == kilevel::Sense::Even;
    }
    {
        std::lock_guard lock(g_markMutex);
        for (int i = 0; i < n; ++i) g_marks[i] = marks[i];
        g_markCount = n;
    }
    g_markShown.store(n > 0, std::memory_order_relaxed);
    if (active != wasActive) {
        wasActive = active;
        if (active) {
            Log("%s: Ki sense on (%s): %d enem%s within %.0f m: %d up, %d even, %d down (yours Ki %d)", kName,
                mode == SenseMode::Always ? "always" : hand == 0 ? "the focused hearing, the left hand" : "the focused hearing, the right hand",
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

}  // namespace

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
    RefreshMine(now);
    Scan(now);
    Openings(now);
    ShowSense(now);
    Summary(now);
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

int Marks(kisense::Mark* out, int most) {
    if (!g_on.load(std::memory_order_relaxed)) return 0;
    std::lock_guard lock(g_markMutex);
    int n = g_markCount < most ? g_markCount : most;
    for (int i = 0; i < n; ++i) out[i] = g_marks[i];
    return n;
}

}  // namespace tsv::kilevel
