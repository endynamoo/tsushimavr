#pragma once

// The pure part of the debug probes (DebugTools.h): the miss marker's ring of swing images and
// its verdict, the enemy census's rows and counts, and the folder watch of the sync marks. No
// game or Windows code here, so it can be tested on its own (debug_tools_selftest).

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/EnemyAI.h"
#include "game/Swing.h"

namespace tsv::debugtools {

// --- The miss marker (miss_mark.txt) ---------------------------------------------------------

inline constexpr uint64_t kMissWindowMs = 1500;  // what L3 looks back over
inline constexpr uint64_t kMissEveryMs = 1000;   // at most one mark a second
inline constexpr int kMostMissLines = 24;        // image lines in one mark
inline constexpr float kNearCm = 150.0f;         // the tip this near an enemy's feet (flat): in reach

// One image of the drawn blade, as realhit::Update sees it (world cm, Jin's-space tip speed).
struct SwingSample {
    uint64_t ms = 0;  // GetTickCount64
    float hilt[3] = {};
    float tip[3] = {};
    float tipSpeed = 0.0f;  // cm/s at the tip, in Jin's space (what starts a swing)
    float run = 0.0f;       // Jin's own speed, cm/s
    uint32_t swing = 0;     // the swing's number (Swing.h), 0 before the first
    bool active = false;    // in a swing now
    bool spent = false;     // the swing has hit what it may
    int rays = -1;          // rays cast for this image; -1 none
    bool hit = false;       // one of them was a hit
    const char* why = nullptr;  // a hit refused in this image (a string literal), or null
    uintptr_t refused = 0;      // on whom
    // Filled when the mark is written: the nearest enemy then (flat, from the tip to his feet).
    float nearestCm = -1.0f;
    uintptr_t nearest = 0;
};

// The last images, oldest first when read. Not locked: DebugTools.cpp holds a lock around it.
class SwingRing {
public:
    static constexpr int kSize = 512;  // about 5 s at 90 images a second

    void Push(const SwingSample& s) {
        items_[next_] = s;
        next_ = (next_ + 1) % kSize;
        if (count_ < kSize) ++count_;
    }
    // The newest, to add the rays and refusals of the same image; null if empty.
    SwingSample* Last() { return count_ ? &items_[(next_ + kSize - 1) % kSize] : nullptr; }
    int Count() const { return count_; }
    void Clear() { next_ = count_ = 0; }
    // The images from `from` to `to` (ms, both kept), oldest first, up to `most`.
    int Window(uint64_t from, uint64_t to, SwingSample* out, int most) const {
        int n = 0;
        for (int i = 0; i < count_ && n < most; ++i) {
            const SwingSample& s = items_[(next_ + kSize - count_ + i) % kSize];
            if (s.ms >= from && s.ms <= to) out[n++] = s;
        }
        return n;
    }

private:
    SwingSample items_[kSize];
    int next_ = 0;
    int count_ = 0;
};

inline float FlatCm(const float a[3], const float b[3]) {
    const float dx = a[0] - b[0], dy = a[1] - b[1];
    return std::sqrt(dx * dx + dy * dy);
}

struct MissSummary {
    int images = 0;
    int swings = 0;       // distinct swings active in the window
    int rayImages = 0;    // images that cast rays
    int hits = 0;
    float fastest = 0.0f;  // tip, cm/s
    uint64_t fastestMs = 0;
    float nearestCm = -1.0f;  // the nearest an enemy came, flat, from the tip
    uint64_t nearestMs = 0;
    uintptr_t nearest = 0;
    static constexpr int kMostWhys = 6;
    const char* whys[kMostWhys] = {};
    int whyCounts[kMostWhys] = {};
    int whyKinds = 0;
    uint32_t firstSwing = 0, lastSwing = 0;
};

inline MissSummary Summarize(const SwingSample* s, int n) {
    MissSummary m;
    m.images = n;
    uint32_t lastActive = 0;
    for (int i = 0; i < n; ++i) {
        const SwingSample& x = s[i];
        if (x.active && x.swing != lastActive) {
            ++m.swings;
            lastActive = x.swing;
            if (!m.firstSwing) m.firstSwing = x.swing;
            m.lastSwing = x.swing;
        }
        if (x.rays >= 0) ++m.rayImages;
        if (x.hit) ++m.hits;
        if (x.tipSpeed > m.fastest) {
            m.fastest = x.tipSpeed;
            m.fastestMs = x.ms;
        }
        if (x.nearestCm >= 0.0f && (m.nearestCm < 0.0f || x.nearestCm < m.nearestCm)) {
            m.nearestCm = x.nearestCm;
            m.nearestMs = x.ms;
            m.nearest = x.nearest;
        }
        if (x.why) {
            int k = 0;
            while (k < m.whyKinds && std::strcmp(m.whys[k], x.why) != 0) ++k;
            if (k == m.whyKinds && m.whyKinds < MissSummary::kMostWhys) {
                m.whys[m.whyKinds++] = x.why;
            }
            if (k < m.whyKinds) ++m.whyCounts[k];
        }
    }
    return m;
}

// Seconds from `ms` to the press, signed: an image just after L3 (the ring's window runs a
// little past it) is a small negative number, never 18446744073709552 (bouts 95 and 108).
inline double SecondsBefore(uint64_t pressMs, uint64_t ms) {
    return static_cast<double>(static_cast<int64_t>(pressMs - ms)) / 1000.0;
}

// Why the swing before L3 did not hit, in a sentence, from what the ring saw.
inline std::string Verdict(const MissSummary& m, uint64_t pressMs) {
    char text[256];
    if (m.images == 0) {
        return "no swing images: real_hits.txt is off, the katana was not in his hand, or "
               "RealHit.cpp does not feed the ring yet (docs/DEBUG-TOOLS.md)";
    }
    if (m.hits > 0) {
        return "a hit WAS made in this window (look for it in the log: it may have been blocked "
               "or done no damage)";
    }
    if (m.whyKinds > 0) {
        int best = 0;
        for (int k = 1; k < m.whyKinds; ++k) {
            if (m.whyCounts[k] > m.whyCounts[best]) best = k;
        }
        std::snprintf(text, sizeof(text), "a hit was REFUSED: %s (%d image(s))", m.whys[best],
                      m.whyCounts[best]);
        return text;
    }
    if (m.swings == 0) {
        std::snprintf(text, sizeof(text),
                      "no swing started: the tip was at most %.0f cm/s (a swing starts at %.0f)",
                      m.fastest, swing::kStart);
        return text;
    }
    if (m.rayImages == 0) {
        return "a swing started but cast no rays (it was spent, or the blade jumped)";
    }
    if (m.nearestCm < 0.0f) {
        return "rays were cast, but no enemy was known near Jin (none in the census or the world's list)";
    }
    if (m.nearestCm > kNearCm) {
        std::snprintf(text, sizeof(text),
                      "the blade never came near an enemy: the nearest was %.1f m from the tip "
                      "(flat, to his feet), %.2f s before L3",
                      m.nearestCm / 100.0f, SecondsBefore(pressMs, m.nearestMs));
        return text;
    }
    if (m.fastest < swing::kCutTouch) {
        std::snprintf(text, sizeof(text),
                      "the blade came within %.0f cm of an enemy, but the tip was at most %.0f cm/s "
                      "(a cut needs %.0f where it meets)",
                      m.nearestCm, m.fastest, swing::kCutTouch);
        return text;
    }
    std::snprintf(text, sizeof(text),
                  "the blade came within %.0f cm of an enemy %.2f s before L3 at up to %.0f cm/s, "
                  "and its rays met nothing: a ray or body-part miss",
                  m.nearestCm, SecondsBefore(pressMs, m.nearestMs), m.fastest);
    return text;
}

// Which images to write a line for: each swing's first image, every one with rays that hit or
// a refusal, the fastest and the nearest, and one in 150 ms of the rest; at most `most`.
inline int PickLines(const SwingSample* s, int n, const MissSummary& m, int* out, int most) {
    std::vector<bool> keep(static_cast<size_t>(n), false);
    uint32_t lastActive = 0;
    uint64_t lastKept = 0;
    for (int i = 0; i < n; ++i) {
        const SwingSample& x = s[i];
        bool k = (x.active && x.swing != lastActive) || x.hit || x.why ||
                 (m.fastestMs && x.ms == m.fastestMs) || (m.nearestMs && x.ms == m.nearestMs) ||
                 i == 0 || i == n - 1 || x.ms - lastKept >= 150;
        if (x.active) lastActive = x.swing;
        if (k) {
            keep[static_cast<size_t>(i)] = true;
            lastKept = x.ms;
        }
    }
    // Too many: keep the marked ones of most use (refusals, hits, swing starts, extremes).
    int count = 0;
    for (int i = 0; i < n; ++i) count += keep[static_cast<size_t>(i)] ? 1 : 0;
    for (int pass = 0; pass < 2 && count > most; ++pass) {
        for (int i = 0; i < n && count > most; ++i) {
            const SwingSample& x = s[i];
            const bool important = x.hit || x.why || x.ms == m.fastestMs || x.ms == m.nearestMs ||
                                   (pass == 0 && i == n - 1);
            if (keep[static_cast<size_t>(i)] && !important && (pass == 1 || i % 2 == 1)) {
                keep[static_cast<size_t>(i)] = false;
                --count;
            }
        }
    }
    int k = 0;
    for (int i = 0; i < n && k < most; ++i) {
        if (keep[static_cast<size_t>(i)]) out[k++] = i;
    }
    return k;
}

// --- The enemy census (enemy_census.txt) and Jin's states (jin_states.txt) ---------------------

// A person near Jin, as read. -9 is "not read".
struct Person {
    uintptr_t who = 0;
    int archetype = -1;
    const char* className = "unknown";
    float health = -1.0f, maxHealth = -1.0f;
    float block = -1.0f;  // guard (block) points
    int life = -9;        // 0 alive, 2 downed, 3 dead
    int move = -9;        // his move state (comp +0x500)
    int pair = -9;        // his pair state (comp +0x10B0), -1 none
    bool pairWithJin = false;  // his pair partner (comp +0x10B8) is Jin
    int role = -9;        // from a director: 0 attack, 2 wait, 3 shoot
    int order = -9;       // what the wave tells him: 3 attack, 4 attacking, 2 close in, 1 hold back
    float meters = -1.0f;  // flat, to Jin
    float height = 0.0f;   // his feet above Jin's, m
    bool incoming = false;  // in Jin's ring of incoming attacks
    bool waits = false;     // that entry waits
    bool target = false;    // Jin's attack target
};

inline bool Attacking(const Person& p) { return p.order == 3 || p.order == 4; }
inline bool Alive(const Person& p) { return p.life == 0 || (p.life == -9 && p.health > 0.0f); }

struct CensusCount {
    int people = 0;
    int near4 = 0;       // within 4 m
    int attacking = 0;   // told 3 or 4 by a wave
    int incoming = 0;    // entries in Jin's ring
    int waiting = 0;
    int pairs = 0;       // in a pair with Jin
    int downed = 0;
    int archers = 0;     // role 3: shooting now
    int bows = 0;        // archers by kind (EnemyAI.h), shooting or not
    float nearest = -1.0f;
};

inline CensusCount Count(const Person* p, int n) {
    CensusCount c;
    for (int i = 0; i < n; ++i) {
        const Person& x = p[i];
        if (x.life == 3) continue;  // the dead are not counted
        ++c.people;
        if (x.meters >= 0.0f && x.meters <= 4.0f) ++c.near4;
        if (Attacking(x)) ++c.attacking;
        if (x.incoming) ++c.incoming;
        if (x.incoming && x.waits) ++c.waiting;
        if (x.pairWithJin && x.pair != -1) ++c.pairs;
        if (x.life == 2) ++c.downed;
        if (x.role == 3) ++c.archers;
        if (enemyai::IsArcher(enemyai::Classify(x.archetype, animal::Class::Step))) ++c.bows;
        if (x.meters >= 0.0f && (c.nearest < 0.0f || x.meters < c.nearest)) c.nearest = x.meters;
    }
    return c;
}

inline std::string CountText(const CensusCount& c) {
    char text[256];
    std::snprintf(text, sizeof(text),
                  "%d enemies (nearest %.1f m, %d within 4 m), attacking %d (told 3/4), incoming at "
                  "Jin %d (%d waiting), in a pair with Jin %d, downed %d, archers %d shooting of %d",
                  c.people, c.nearest, c.near4, c.attacking, c.incoming, c.waiting, c.pairs,
                  c.downed, c.archers, c.bows);
    return text;
}

// One person's row. The distance is in half metres, so that a row is not new at every step.
inline std::string Row(const Person& p) {
    char text[320];
    const float half = std::round(p.meters * 2.0f) / 2.0f;
    std::snprintf(text, sizeof(text),
                  "%06llX %s [%s] hp %.0f/%.0f guard %.0f life %d move %d pair %d%s role %d order %d "
                  "%.1f m%s%s%s%s",
                  static_cast<unsigned long long>(p.who & 0xFFFFFF), p.className,
                  enemyai::KindName(enemyai::Classify(p.archetype, animal::Class::Step).kind), p.health,
                  p.maxHealth, p.block, p.life, p.move, p.pair, p.pairWithJin ? " WITH JIN" : "",
                  p.role, p.order, half, std::fabs(p.height) >= 1.0f ? " (other height)" : "",
                  p.incoming ? (p.waits ? " INCOMING(waits)" : " INCOMING") : "",
                  p.target ? " TARGET" : "", Attacking(p) ? " ATTACKING" : "");
    return text;
}

// Jin, for jin_states.txt.
struct JinState {
    int move = -9, pair = -9, life = -9;
    uintptr_t partner = 0;
    uintptr_t mount = 0;   // the horse he rides, or 0
    uintptr_t target = 0;  // his attack target
    uintptr_t heldBy = 0;  // an enemy whose pair holds him (pair state not -1, partner Jin)
    int heldPair = -9;
    float health = -1.0f, maxHealth = -1.0f;
    uint32_t action = 0;
    float speed = 0.0f;  // cm/s, flat
    int incoming = 0;
};

// What makes a new line: not his action, health, speed or target, which change all the time.
inline bool SameState(const JinState& a, const JinState& b) {
    return a.move == b.move && a.pair == b.pair && a.life == b.life && a.partner == b.partner &&
           (a.mount != 0) == (b.mount != 0) && a.heldBy == b.heldBy && a.heldPair == b.heldPair;
}

inline std::string JinText(const JinState& j, const char* heldClass) {
    char text[384];
    char held[96] = "no pair holds him";
    if (j.heldBy) {
        std::snprintf(held, sizeof(held), "HELD in the pair of %06llX (%s, pair state %d): the game moves him",
                      static_cast<unsigned long long>(j.heldBy & 0xFFFFFF), heldClass ? heldClass : "?",
                      j.heldPair);
    }
    std::snprintf(text, sizeof(text),
                  "move %d, pair %d (partner %06llX), life %d, hp %.0f/%.0f, action %u, %s, %s at "
                  "%.1f m/s, target %06llX, incoming %d; %s",
                  j.move, j.pair, static_cast<unsigned long long>(j.partner & 0xFFFFFF), j.life,
                  j.health, j.maxHealth, j.action, j.mount ? "ON THE HORSE" : "on foot",
                  j.mount ? "riding" : "moving", j.speed / 100.0f,
                  static_cast<unsigned long long>(j.target & 0xFFFFFF), j.incoming, held);
    return text;
}

// --- Sync marks (sync_marks.txt) ---------------------------------------------------------------

// The switch files that came and went between two sorted lists of names.
inline void Diff(const std::vector<std::wstring>& was, const std::vector<std::wstring>& now,
                 std::vector<std::wstring>* came, std::vector<std::wstring>* went) {
    size_t i = 0, k = 0;
    while (i < was.size() || k < now.size()) {
        if (k == now.size() || (i < was.size() && was[i] < now[k])) {
            went->push_back(was[i++]);
        } else if (i == was.size() || now[k] < was[i]) {
            came->push_back(now[k++]);
        } else {
            ++i;
            ++k;
        }
    }
}

// A switch-like file: name.txt, name.trigger or name.txt.off, and not one of the mod's own
// logs or outputs that change all the time.
inline bool WatchedName(const std::wstring& name) {
    const auto ends = [&](const wchar_t* tail) {
        const size_t n = std::wcslen(tail);
        return name.size() > n && name.compare(name.size() - n, n, tail) == 0;
    };
    if (name.rfind(L"tsushimavr", 0) == 0 || name.rfind(L"enemy_scan_", 0) == 0 ||
        name.rfind(L"scan_", 0) == 0) {
        return false;
    }
    return ends(L".txt") || ends(L".trigger") || ends(L".txt.off") || ends(L".stop");
}

}  // namespace tsv::debugtools
