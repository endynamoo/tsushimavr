#pragma once

// Hitodama 人魂, the soul flame (docs/JUTSU-TREE.md 2.3: the Spirit school's heal, tier 0). The
// owner, 2026-12-16: "We need the basics like shield, health, damage ..."; "Jutsus should always get
// sounds so it's more immersive."
//
// "The souls around you come to the onryō, and its wounds close." Hitodama are the floating flames
// said to be souls leaving the body [public: Hitodama]. The cast heals kShare of the most health
// over kHealMs (refused at full health: nothing spent). The game's own heal (Resolve) is untouched
// and separate; the onryō can still be hit while it fills.
//
// Two hands: x1.5 (37.5%).
// II "Shiryō" (rank 2): the souls of the slain: kSlainShare more for every enemy killed within
// kSlainCm in the last kSlainMs, at most kSlainMost (Chi-Homura's life steal lives on here). The
// kills come from RealHit's Ki for a kill (NoteSlain).
// III "Nagori" (rank 3): after the heal, kAfterShare of the most health a second for kAfterMs.
// The rank comes from hitodama.txt's `rank` until the skill tree (wave B, SkillTree.h) sets it.
//
// The look (the overlays after frame generation, both eyes the same: render/FlameMath.h's painter
// in its "spirit" colours, held over made frames by render/FgOverlayHold.h): 6 small blue-white
// flames (9 with two hands) drifting in from 2 to 4 m and into the chest over the heal; with II, one
// more from each fallen body.
//
// hitodama.txt (the game folder; shipped empty: the defaults), words on any line, `#` a comment:
//   off             the heal is never cast (its sign is refused)
//   share <s>       of the most health, 0.05 to 1 (0.25; two hands x1.5)
//   seconds <s>     over how long, 0.3 to 5 (1.5)
//   rank <n>        its upgrades, 1 to 3 (1; 2 Shiryō, 3 Nagori) until the skill tree
//   look souls|none
//   from <n> <f>    the souls come from this near to this far, cm, 50 to 1000 (200 400)
//   size <x>        theirs, 0.3 to 3 (1)
//   bright <x>      0.2 to 2 (0.95)
//   sounds <x>      its own sounds' loudness, 0 to 1 (1); `none` is 0 (the signs' sounds stay)
// Its cost is ki.txt's `cost hitodama` (1; two hands x1.25). Read again once a second.
//
// Pure: no game or Windows code (tests/hitodama_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "render/FlameMath.h"

namespace tsv::hitodama {

inline constexpr const char* kName = "hitodama";

inline constexpr float kShare = 0.25f;
inline constexpr float kTwoHandPower = 1.5f;  // Jutsu.h kSpellTable's `power`
inline constexpr uint64_t kHealMs = 1500;
inline constexpr float kFullSlack = 0.5f;  // health points: at most less than this is full
// II Shiryō.
inline constexpr float kSlainShare = 0.08f;
inline constexpr float kSlainMost = 0.32f;
inline constexpr float kSlainCm = 1500.0f;
inline constexpr uint64_t kSlainMs = 30000;
inline constexpr int kSlainKept = 16;
// III Nagori.
inline constexpr float kAfterShare = 0.01f;  // of the most health a second
inline constexpr uint64_t kAfterMs = 15000;
inline constexpr int kMostRank = 3;

// The look (cm, world, Z up).
inline constexpr int kSouls = 6;
inline constexpr int kMostSouls = 9;          // two hands
inline constexpr int kMostBodies = 4;         // II: one from each fallen body, at most
inline constexpr int kMostTongues = kMostSouls + kMostBodies;
static_assert(kMostTongues <= flame::kTongues, "one scene of the flame painter");
inline constexpr float kNearCm = 200.0f, kFarCm = 400.0f;
inline constexpr float kLowCm = -60.0f, kHighCm = 140.0f;  // from the chest
inline constexpr float kChestBelowEyeCm = 40.0f;
inline constexpr float kSoulRadiusCm = 3.5f;
inline constexpr float kSoulHeightCm = 7.0f;
inline constexpr float kSoulBright = 0.95f;
inline constexpr float kArcCm = 35.0f;        // the path bends this far aside at its middle
inline constexpr uint64_t kDelayMs = 60;      // each soul a little after the one before
inline constexpr uint64_t kFadeInMs = 200;
inline constexpr float kBodyLiftCm = 100.0f;  // a fallen body's soul rises from its chest

// The look's numbers (live, from hitodama.txt).
struct Look {
    float nearCm = kNearCm, farCm = kFarCm;
    float size = 1.0f;
    float bright = kSoulBright;
};

struct Settings {
    bool on = true;
    float share = kShare;
    uint64_t healMs = kHealMs;
    int rank = 1;
    bool look = true;
    Look souls;
    float sounds = 1.0f;  // their loudness, 0 none
    int badLines = 0;
    std::string firstBad;
};

inline bool Number(const std::string& word, double lo, double hi, double* out) {
    char* end = nullptr;
    const double v = std::strtod(word.c_str(), &end);
    if (end == word.c_str() || *end != '\0' || !(v >= lo) || !(v <= hi)) return false;
    *out = v;
    return true;
}

// hitodama.txt's text. `exists` false: no file (the heal is not cast: the switch is the file).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    std::vector<std::string> w;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        w.clear();
        size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r')) ++i;
            const size_t start = i;
            while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r') ++i;
            if (i > start) w.push_back(line.substr(start, i - start));
        }
        if (w.empty()) continue;
        bool ok = false;
        double v = 0.0;
        if (w.size() == 1 && w[0] == "off") {
            s.on = false;
            ok = true;
        } else if (w.size() == 2 && w[0] == "share" && Number(w[1], 0.05, 1.0, &v)) {
            s.share = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "seconds" && Number(w[1], 0.3, 5.0, &v)) {
            s.healMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            ok = true;
        } else if (w.size() == 2 && w[0] == "rank" && Number(w[1], 1, kMostRank, &v) && v == std::floor(v)) {
            s.rank = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "look" && (w[1] == "none" || w[1] == "souls")) {
            s.look = w[1] != "none";
            ok = true;
        } else if (w.size() == 2 && w[0] == "sounds" && (w[1] == "none" || w[1] == "all")) {
            s.sounds = w[1] == "none" ? 0.0f : 1.0f;
            ok = true;
        } else if (w.size() == 2 && w[0] == "sounds" && Number(w[1], 0, 1, &v)) {
            s.sounds = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "size" && Number(w[1], 0.3, 3, &v)) {
            s.souls.size = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "bright" && Number(w[1], 0.2, 2, &v)) {
            s.souls.bright = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 3 && w[0] == "from") {
            double f = 0.0;
            ok = Number(w[1], 50, 1000, &v) && Number(w[2], 50, 1000, &f) && v <= f;
            if (ok) {
                s.souls.nearCm = static_cast<float>(v);
                s.souls.farCm = static_cast<float>(f);
            }
        }
        if (!ok && s.badLines++ == 0) s.firstBad = line;
    }
    return s;
}

// Full health: nothing to heal (the cast is refused, nothing spent).
inline bool Full(float health, float most) {
    return std::isfinite(health) && std::isfinite(most) && most > 0.0f && health >= most - kFullSlack;
}

// --- II: the slain near the onryō ----------------------------------------------------------------

// The last kSlainKept deaths (RealHit's Ki for a kill): where and when.
class Slain {
public:
    void Note(const float at[3], uint64_t now) {
        if (!at || !std::isfinite(at[0]) || !std::isfinite(at[1]) || !std::isfinite(at[2])) return;
        Death& d = deaths_[next_];
        for (int k = 0; k < 3; ++k) d.at[k] = at[k];
        d.when = now ? now : 1;
        next_ = (next_ + 1) % kSlainKept;
    }
    // How many within `cm` (flat) of `at` in the last `ms`; their places into `places` (up to `most`).
    int Near(const float at[3], uint64_t now, float cm, uint64_t ms, float (*places)[3] = nullptr,
             int most = 0) const {
        int n = 0, kept = 0;
        for (const Death& d : deaths_) {
            if (!d.when || d.when > now || now - d.when > ms) continue;
            const float dx = d.at[0] - at[0], dy = d.at[1] - at[1];
            if (dx * dx + dy * dy > cm * cm) continue;
            if (places && kept < most) {
                for (int k = 0; k < 3; ++k) places[kept][k] = d.at[k];
                ++kept;
            }
            ++n;
        }
        return n;
    }
    void Clear() {
        for (Death& d : deaths_) d = Death();
        next_ = 0;
    }

private:
    struct Death {
        float at[3] = {};
        uint64_t when = 0;
    };
    Death deaths_[kSlainKept];
    int next_ = 0;
};

// --- The heal -----------------------------------------------------------------------------------

struct Plan {
    float share = 0.0f;   // the cast's share (times the power)
    float bonus = 0.0f;   // II: the slain's
    int slain = 0;        // II: how many counted
    float points = 0.0f;  // the health it gives, in all
};

inline Plan PlanFor(float most, float power, float share, int rank, int slain) {
    Plan p;
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    p.share = share * power;
    if (p.share > 1.0f) p.share = 1.0f;
    if (rank >= 2 && slain > 0) {
        p.slain = slain;
        p.bonus = kSlainShare * static_cast<float>(slain);
        if (p.bonus > kSlainMost) p.bonus = kSlainMost;
    }
    p.points = std::isfinite(most) && most > 0.0f ? (p.share + p.bonus) * most : 0.0f;
    return p;
}

// Smooth in and out (0 .. 1).
inline float Ease(float t) {
    t = flame::Clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// The heal over its time: each frame, what to add to the health now (so a hit taken while it fills
// is not undone, and never past the most). III: then the slow mend.
class Flow {
public:
    void Start(uint64_t now, float points, uint64_t healMs, bool after) {
        start_ = now ? now : 1;
        points_ = points > 0.0f && std::isfinite(points) ? points : 0.0f;
        healMs_ = healMs > 0 ? healMs : 1;
        given_ = 0.0f;
        afterOn_ = after;
        afterAt_ = 0;
        afterGiven_ = 0.0f;
        healed_ = 0.0f;
    }
    void Stop() { start_ = 0, afterAt_ = 0, afterOn_ = false; }

    // The health to write at `now` (`health` read now; no more than `most`). `*done` once, when the
    // main heal has given all of it.
    float Step(uint64_t now, float health, float most, bool* done) {
        if (done) *done = false;
        if (!std::isfinite(health) || !std::isfinite(most) || !(most > 0.0f)) return health;
        float add = 0.0f;
        if (start_) {
            const float t = now > start_ ? static_cast<float>(now - start_) / static_cast<float>(healMs_) : 0.0f;
            const float want = points_ * Ease(t);
            if (want > given_) {
                add += want - given_;
                given_ = want;
            }
            if (t >= 1.0f) {
                start_ = 0;
                if (done) *done = true;
                if (afterOn_) afterAt_ = now ? now : 1;
            }
        } else if (afterAt_) {
            const float s = now > afterAt_ ? static_cast<float>(now - afterAt_) / 1000.0f : 0.0f;
            const float limit = kAfterShare * most * static_cast<float>(kAfterMs) / 1000.0f;
            float want = kAfterShare * most * s;
            if (want > limit) want = limit;
            if (want > afterGiven_) {
                add += want - afterGiven_;
                afterGiven_ = want;
            }
            if (now - afterAt_ >= kAfterMs) afterAt_ = 0;
        }
        if (!(add > 0.0f) || !(health > 0.0f)) return health;
        float to = health + add;
        if (to > most) to = most;
        if (to > health) healed_ += to - health;
        return to;
    }
    bool Flowing() const { return start_ != 0; }
    bool Mending() const { return afterAt_ != 0; }
    bool Busy() const { return Flowing() || Mending(); }
    uint64_t start() const { return start_; }
    uint64_t healMs() const { return healMs_; }
    float points() const { return points_; }
    float healed() const { return healed_; }  // what was written in all (capped at the most)

private:
    uint64_t start_ = 0;
    uint64_t healMs_ = kHealMs;
    float points_ = 0.0f;
    float given_ = 0.0f;
    bool afterOn_ = false;
    uint64_t afterAt_ = 0;
    float afterGiven_ = 0.0f;
    float healed_ = 0.0f;
};

// --- The look: the soul flames ---------------------------------------------------------------------

struct Soul {
    float off[3] = {};    // from the chest (cm), when not from a body
    bool body = false;    // II: from a fallen body at `at`
    float at[3] = {};
    uint64_t delay = 0;   // after the cast
};

// `n` souls round the chest (2 to 4 m out, golden-angle steps turned by `seed`, low to high), then
// one from each of `bodies` (II). Returns how many (at most kMostTongues).
inline int MakeSouls(int n, float seed, const float (*bodies)[3], int bodyCount, Soul* out,
                     const Look& look = Look()) {
    n = n < 1 ? 1 : n > kMostSouls ? kMostSouls : n;
    bodyCount = bodyCount < 0 ? 0 : bodyCount > kMostBodies ? kMostBodies : bodyCount;
    int made = 0;
    for (int i = 0; i < n; ++i) {
        Soul& s = out[made++];
        s = Soul();
        const float a = seed + 2.39996323f * static_cast<float>(i);  // the golden angle
        const float r = look.nearCm + (look.farCm - look.nearCm) * (0.5f + 0.5f * std::sin(1.7f * static_cast<float>(i) + seed));
        const float h = kLowCm + (kHighCm - kLowCm) * (0.5f + 0.5f * std::sin(2.3f * static_cast<float>(i) + 0.5f));
        s.off[0] = r * std::cos(a);
        s.off[1] = r * std::sin(a);
        s.off[2] = h;
        s.delay = kDelayMs * static_cast<uint64_t>(i);
    }
    for (int b = 0; b < bodyCount && bodies; ++b) {
        Soul& s = out[made++];
        s = Soul();
        s.body = true;
        for (int k = 0; k < 3; ++k) s.at[k] = bodies[b][k];
        s.at[2] += kBodyLiftCm;
        s.delay = kDelayMs * static_cast<uint64_t>(n + b);
    }
    return made;
}

// The souls as tongues of the flame painter, `start` the cast, flying into `chest` (world cm) over
// `healMs`. Returns how many are showing.
inline int SoulTongues(const Soul* souls, int count, uint64_t start, uint64_t healMs, uint64_t now,
                       const float chest[3], flame::Tongue* out, const Look& look = Look()) {
    if (!start || now < start || !souls) return 0;
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(chest[k])) return 0;
    }
    int n = 0;
    for (int i = 0; i < count && n < flame::kTongues; ++i) {
        const Soul& s = souls[i];
        const uint64_t begin = start + s.delay;
        const uint64_t span = healMs > s.delay + 200 ? healMs - s.delay : 200;
        if (now < begin) continue;
        const float u = static_cast<float>(now - begin) / static_cast<float>(span);
        if (u >= 1.0f) continue;
        float from[3];
        for (int k = 0; k < 3; ++k) from[k] = s.body ? s.at[k] : chest[k] + s.off[k];
        const float e = Ease(u);
        flame::Tongue& g = out[n];
        g = flame::Tongue();
        for (int k = 0; k < 3; ++k) g.at[k] = from[k] + (chest[k] - from[k]) * e;
        // The path bends aside (across the line to the chest, level), most at its middle.
        const float dx = chest[0] - from[0], dy = chest[1] - from[1];
        const float flat = std::sqrt(dx * dx + dy * dy);
        if (flat > 1.0f) {
            const float bend = kArcCm * std::sin(3.14159265f * e) * ((i & 1) ? 1.0f : -1.0f);
            g.at[0] += -dy / flat * bend;
            g.at[1] += dx / flat * bend;
        }
        const float in = flame::Clamp(static_cast<float>(now - begin) / static_cast<float>(kFadeInMs), 0.0f, 1.0f);
        const float out01 = u < 0.85f ? 1.0f : flame::Clamp((1.0f - u) / 0.15f, 0.0f, 1.0f);
        g.radius = kSoulRadiusCm * look.size * (1.0f - 0.45f * u);
        g.height = kSoulHeightCm * look.size * (1.0f - 0.35f * u);
        g.at[2] -= g.height * 0.5f;  // a ball round its place, not a tongue on it
        g.bright = look.bright * in * out01;
        g.ember = 0.0f;
        g.seed = 0.17f + 0.618034f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = 0.0f;
        ++n;
    }
    return n;
}

// The scene for the painter: the souls into the chest under the camera's eye (`camera`: rows
// forward, left, up, position). False: nothing to draw.
inline bool Scene(const Soul* souls, int count, uint64_t start, uint64_t healMs, uint64_t now,
                  const float camera[16], flame::Scene* out, const Look& look = Look()) {
    *out = flame::Scene();
    const float chest[3] = {camera[12], camera[13], camera[14] - kChestBelowEyeCm};
    out->count = SoulTongues(souls, count, start, healMs, now, chest, out->tongue, look);
    if (out->count <= 0) return false;
    out->strength = 1.0f;
    out->intensity = 1.0f;
    const int spirit = flame::RampIndex("spirit");
    if (spirit >= 0) {
        const flame::Ramp& r = flame::kRamps[spirit];
        for (int c = 0; c < 3; ++c) {
            for (int k = 0; k < 3; ++k) out->color[c][k] = r.color[c][k];
        }
        out->dark = r.dark;
        out->rim = r.rim;
    }
    return true;
}

}  // namespace tsv::hitodama
