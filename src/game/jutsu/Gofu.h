#pragma once

// Gofu 護符, the ward (docs/JUTSU-TREE.md 2.3: the Spirit school's shield, tier 0). The owner,
// 2026-12-16: "We need the basics like shield, health, damage ..." and "Let's start building the
// jutsu skill tree"; "Jutsus should always get sounds so it's more immersive."
//
// "Three talismans circle you. Each one takes a blow meant for you." The cast raises kTalismans
// paper talismans (ofuda, [public: Ofuda]) that circle the onryō's chest for kUpMs. Each hit that
// would do health damage does none and burns one; a hit over kHeavyShare of the most health burns
// two. Recast while up: refreshed to full (the cost again). The last one burned breaks the ward;
// the time running out fades it.
//
// One hit, many steps: the game's damage step (JinBuffs.h, +0x854533) runs again every frame while
// one hit's request stands. The log of 2026-12-15 (15:44:12.892 to 13.520): 20 steps of the same
// 62.5, about 33 ms apart, and the health dropping by one hit only ("block: 0.3 s later, health
// 115.4 (it was 150.0)" in the log of 2026-12-16 09:54:20.997, after 20 steps of 37.5). So steps at
// most kStepGapMs apart, for up to kChainMostMs, are one hit (one talisman); every step of a hit the
// ward took is taken too, even after its last talisman burned.
//
// Two hands: 5 talismans (power 5/3).
// II "Kaeshi" (rank 2): an absorbed blow staggers its striker (the game's Stun; Step.stagger).
// III "Kekkai" (rank 3): while it stands, arrows that would reach the onryō within kKekkaiCm are
// turned away. A STUB: TurnsArrows says so; ArrowDeflect.h is to ask it (not wired yet).
// The rank comes from gofu.txt's `rank` until the skill tree (wave B, SkillTree.h) sets it.
//
// The look (the overlays after frame generation, both eyes the same: render/FlameMath.h's painter,
// held over made frames by render/FgOverlayHold.h): each talisman a small cream-white tongue of
// light circling the chest at kRingCm, turning slowly; a burned one flares, rises and fades to
// embers (and a burst of sparks). A white flash at the rim toward the striker (xr/PeripheralCues.h
// Warded) instead of the blood.
//
// gofu.txt (the game folder; shipped empty: the defaults), words on any line, `#` a comment:
//   off               the ward is never cast (its sign is refused)
//   talismans <n>     how many one cast raises, 1 to 5 (3; two hands x5/3, at most 5)
//   seconds <s>       how long it stands, 5 to 120 (20)
//   heavy <share>     a hit over this share of the most health burns two, 0.1 to 1 (0.4)
//   cost <Ki>         0 to 10 (1; two hands x1.25)
//   rank <n>          its upgrades, 1 to 3 (1; 2 Kaeshi, 3 Kekkai) until the skill tree
//   look none         no talismans drawn
//   sounds none       none of its own sounds (the signs' chimes stay)
//
// Pure: no game or Windows code (tests/gofu_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

#include "render/FlameMath.h"
#include "render/SparkMath.h"

namespace tsv::gofu {

inline constexpr const char* kName = "gofu";

inline constexpr int kTalismans = 3;
inline constexpr int kMostTalismans = 5;
inline constexpr float kTwoHandPower = 5.0f / 3.0f;  // 3 -> 5
inline constexpr uint64_t kUpMs = 20000;
inline constexpr float kHeavyShare = 0.40f;
inline constexpr float kCost = 1.0f;
inline constexpr uint64_t kStepGapMs = 200;    // the steps of one hit come every frame (~33 ms)
inline constexpr uint64_t kChainMostMs = 1500; // one hit's steps last about 0.6 to 1 s
inline constexpr float kKekkaiCm = 200.0f;     // III: arrows turned away this near

// The look (cm, world, Z up).
inline constexpr float kRingCm = 45.0f;          // from the chest
inline constexpr float kChestBelowEyeCm = 40.0f; // the chest under the eyes
inline constexpr float kTurnRadS = 0.6f;         // the ring's turn (one round in 10 s)
inline constexpr float kBobCm = 2.5f;            // each one's float up and down, 0.2 Hz
inline constexpr float kRadiusCm = 2.2f;
inline constexpr float kHeightCm = 13.0f;
inline constexpr float kBright = 0.9f;
inline constexpr uint64_t kFadeInMs = 250;
inline constexpr uint64_t kFadeOutMs = 600;      // the unburned ones, when it fades or is dropped
inline constexpr uint64_t kFlareMs = 120;        // a burned one: a flare,
inline constexpr uint64_t kCurlMs = 480;         // then it shrinks away,
inline constexpr uint64_t kAshMs = 900;          // its embers gone by here
inline constexpr float kAshRiseCm = 12.0f;       // rising a little as it burns
// The paper's light: cream at the edge, a warm white heart (FlameMath.h Ramp's order: the heart,
// the middle, the edge).
inline constexpr float kColor[3][3] = {{0.45f, 0.45f, 0.40f}, {0.40f, 0.36f, 0.22f}, {0.95f, 0.85f, 0.55f}};

inline constexpr int kMostRank = 3;

struct Settings {
    bool on = true;
    int talismans = kTalismans;
    uint64_t upMs = kUpMs;
    float heavyShare = kHeavyShare;
    float cost = kCost;
    int rank = 1;
    bool look = true;
    bool sounds = true;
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

// gofu.txt's text. `exists` false: no file (the ward is not cast: the switch is the file).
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
        } else if (w.size() == 2 && w[0] == "talismans" && Number(w[1], 1, kMostTalismans, &v) && v == std::floor(v)) {
            s.talismans = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "seconds" && Number(w[1], 5, 120, &v)) {
            s.upMs = static_cast<uint64_t>(v * 1000.0 + 0.5);
            ok = true;
        } else if (w.size() == 2 && w[0] == "heavy" && Number(w[1], 0.1, 1.0, &v)) {
            s.heavyShare = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "cost" && Number(w[1], 0, 10, &v)) {
            s.cost = static_cast<float>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "rank" && Number(w[1], 1, kMostRank, &v) && v == std::floor(v)) {
            s.rank = static_cast<int>(v);
            ok = true;
        } else if (w.size() == 2 && w[0] == "look" && (w[1] == "none" || w[1] == "talismans")) {
            s.look = w[1] != "none";
            ok = true;
        } else if (w.size() == 2 && w[0] == "sounds" && (w[1] == "none" || w[1] == "all")) {
            s.sounds = w[1] != "none";
            ok = true;
        }
        if (!ok && s.badLines++ == 0) s.firstBad = line;
    }
    return s;
}

// How many talismans a cast raises: the file's, times the power (two hands 5/3), 1 to 5.
inline int TalismansFor(int base, float power) {
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    int n = static_cast<int>(std::lround(static_cast<float>(base) * power));
    return n < 1 ? 1 : n > kMostTalismans ? kMostTalismans : n;
}

// --- The ward ---------------------------------------------------------------------------------

enum class Took : uint8_t { Pass, NewHit, SameHit };

// What one damage step did.
struct Step {
    Took took = Took::Pass;
    int burned = 0;        // talismans this step burned
    int left = 0;          // after it
    bool broke = false;    // this step burned the last one
    bool heavy = false;    // over the heavy share: two burned
    bool stagger = false;  // II Kaeshi: its striker is to be staggered
};

enum class End : uint8_t { None, Broke, Faded, Dropped };

inline const char* EndName(End e) {
    switch (e) {
        case End::Broke: return "broke (its last talisman burned)";
        case End::Faded: return "faded (its time)";
        case End::Dropped: return "dropped";
        default: return "standing";
    }
}

class Ward {
public:
    // Raised (or refreshed to full) with `count` talismans for `upMs`. Returns how many it had (0:
    // a new ward). A hit being taken now goes on being taken.
    int Raise(uint64_t now, int count, uint64_t upMs) {
        const int had = left_;
        count_ = count < 1 ? 1 : count > kMostTalismans ? kMostTalismans : count;
        left_ = count_;
        raisedAt_ = now;
        endsAt_ = now + upMs;
        end_ = End::None;
        downAt_ = 0;
        for (uint64_t& b : burnAt_) b = 0;
        return had;
    }

    // A damage step on the onryō: `damage` the health damage, `most` its most health.
    Step OnDamage(float damage, float most, uint64_t now, float heavyShare, int rank) {
        Step s;
        s.left = left_;
        if (!(damage > 0.0f) || !std::isfinite(damage)) return s;
        if (InChain(now)) {
            lastStep_ = now;
            s.took = Took::SameHit;
            return s;
        }
        if (!Up()) return s;
        chainAt_ = lastStep_ = now;
        s.took = Took::NewHit;
        s.heavy = most > 0.0f && std::isfinite(most) && damage > heavyShare * most;
        int burn = s.heavy ? 2 : 1;
        if (burn > left_) burn = left_;
        for (int k = 0; k < burn; ++k) {
            --left_;
            burnAt_[left_] = now;  // the highest slot first
        }
        s.burned = burn;
        s.left = left_;
        s.broke = left_ == 0;
        s.stagger = rank >= 2;
        if (s.broke) {
            end_ = End::Broke;
            downAt_ = now;
        }
        return s;
    }

    // Once a frame: true once when its time ran out with talismans left.
    bool Expire(uint64_t now) {
        if (!Up() || now < endsAt_) return false;
        left_ = 0;
        end_ = End::Faded;
        downAt_ = now;
        return true;
    }

    // Ended another way (the onryō down, a load): true if it stood. A hit being taken is let go.
    bool Drop(uint64_t now) {
        chainAt_ = lastStep_ = 0;
        if (!Up()) return false;
        left_ = 0;
        end_ = End::Dropped;
        downAt_ = now;
        return true;
    }

    bool Up() const { return left_ > 0; }
    // It takes the next damage step: up, or a hit it took still running.
    bool Absorbing(uint64_t now) const { return Up() || InChain(now); }
    bool InChain(uint64_t now) const {
        return chainAt_ != 0 && now >= lastStep_ && now - lastStep_ <= kStepGapMs && now - chainAt_ <= kChainMostMs;
    }
    int left() const { return left_; }
    int count() const { return count_; }
    uint64_t raisedAt() const { return raisedAt_; }
    uint64_t endsAt() const { return endsAt_; }
    uint64_t downAt() const { return downAt_; }
    End end() const { return end_; }
    uint64_t burnAt(int i) const { return i >= 0 && i < kMostTalismans ? burnAt_[i] : 0; }
    float LeftS(uint64_t now) const { return Up() && endsAt_ > now ? static_cast<float>(endsAt_ - now) / 1000.0f : 0.0f; }

private:
    int count_ = 0;
    int left_ = 0;
    uint64_t raisedAt_ = 0, endsAt_ = 0, downAt_ = 0;
    uint64_t chainAt_ = 0, lastStep_ = 0;
    End end_ = End::None;
    uint64_t burnAt_[kMostTalismans] = {};
};

// III Kekkai (a stub): arrows are turned away while the ward stands, at rank 3.
inline bool TurnsArrows(const Ward& w, int rank) { return rank >= 3 && w.Up(); }

// --- The look --------------------------------------------------------------------------------

// The ring's angle of talisman `i` at `t` (ms).
inline float AngleOf(const Ward& w, int i, uint64_t t) {
    const int n = w.count() > 0 ? w.count() : 1;
    const float since = t > w.raisedAt() ? static_cast<float>(t - w.raisedAt()) / 1000.0f : 0.0f;
    return std::fmod(kTurnRadS * since, 6.2831853f) + 6.2831853f * static_cast<float>(i) / static_cast<float>(n);
}

// Where talisman `i` is at `t` round `chest` (its foot, world cm).
inline void PlaceOf(const Ward& w, int i, uint64_t t, const float chest[3], float out[3]) {
    const float a = AngleOf(w, i, t);
    const float since = t > w.raisedAt() ? static_cast<float>(t - w.raisedAt()) / 1000.0f : 0.0f;
    out[0] = chest[0] + kRingCm * std::cos(a);
    out[1] = chest[1] + kRingCm * std::sin(a);
    out[2] = chest[2] + kBobCm * std::sin(1.3f * since + 1.7f * static_cast<float>(i));
}

// Anything to draw at `now`: standing, or a burn or a fade still showing.
inline bool Showing(const Ward& w, uint64_t now) {
    if (w.count() <= 0) return false;
    if (w.Up()) return true;
    for (int i = 0; i < w.count(); ++i) {
        if (w.burnAt(i) && now >= w.burnAt(i) && now - w.burnAt(i) < kAshMs) return true;
    }
    return w.downAt() && now >= w.downAt() && now - w.downAt() < kFadeOutMs;
}

// The talismans as tongues of the flame painter round `chest` (world cm, Z up), into `out` (room for
// kMostTalismans). Returns how many.
inline int Tongues(const Ward& w, uint64_t now, const float chest[3], flame::Tongue* out) {
    for (int k = 0; k < 3; ++k) {
        if (!std::isfinite(chest[k])) return 0;
    }
    if (!Showing(w, now)) return 0;
    int n = 0;
    const float in = w.raisedAt() && now > w.raisedAt()
                         ? flame::Clamp(static_cast<float>(now - w.raisedAt()) / static_cast<float>(kFadeInMs), 0.0f, 1.0f)
                         : 0.0f;
    for (int i = 0; i < w.count() && n < kMostTalismans; ++i) {
        flame::Tongue& g = out[n];
        g = flame::Tongue();
        g.radius = kRadiusCm;
        g.height = kHeightCm;
        g.seed = 0.31f + 0.618034f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
        g.along = 0.0f;
        const uint64_t burnt = w.burnAt(i);
        if (burnt && now >= burnt) {
            const uint64_t age = now - burnt;
            if (age >= kAshMs) continue;
            PlaceOf(w, i, burnt, chest, g.at);
            g.at[2] += kAshRiseCm * static_cast<float>(age) / 1000.0f;
            const float curl = age < kFlareMs ? 1.0f
                                              : flame::Clamp(1.0f - static_cast<float>(age - kFlareMs) / kCurlMs, 0.0f, 1.0f);
            g.height *= age < kFlareMs ? 1.4f : curl;
            g.bright = age < kFlareMs ? 2.0f * kBright : kBright * curl;
            g.ember = kBright * flame::Clamp(1.0f - static_cast<float>(age) / kAshMs, 0.0f, 1.0f);
        } else {
            float fade = in;
            if (!w.Up()) {
                if (!w.downAt() || now < w.downAt() || now - w.downAt() >= kFadeOutMs) continue;
                fade *= 1.0f - static_cast<float>(now - w.downAt()) / kFadeOutMs;
            }
            PlaceOf(w, i, now, chest, g.at);
            g.bright = kBright * fade;
            g.ember = g.bright;
            g.height *= 0.5f + 0.5f * fade;
        }
        ++n;
    }
    return n;
}

// The scene for the painter: the talismans round the chest under the camera's eye (`camera`: rows
// forward, left, up, position; the chest kChestBelowEyeCm straight down). False: nothing.
inline bool Scene(const Ward& w, uint64_t now, const float camera[16], flame::Scene* out) {
    *out = flame::Scene();
    const float chest[3] = {camera[12], camera[13], camera[14] - kChestBelowEyeCm};
    out->count = Tongues(w, now, chest, out->tongue);
    if (out->count <= 0) return false;
    out->strength = 1.0f;
    out->intensity = 1.0f;
    for (int c = 0; c < 3; ++c) {
        for (int k = 0; k < 3; ++k) out->color[c][k] = kColor[c][k];
    }
    out->dark = 0.0f;
    out->rim = 0.0f;
    return true;
}

// The newest burn as a burst of sparks (white-gold, small), while it lasts (SparkMath.h kLongest).
inline bool Burst(const Ward& w, uint64_t now, const float camera[16], sparks::Burst* out, float* age) {
    *out = sparks::Burst();
    *age = -1.0f;
    const float chest[3] = {camera[12], camera[13], camera[14] - kChestBelowEyeCm};
    int newest = -1;
    for (int i = 0; i < w.count(); ++i) {
        const uint64_t b = w.burnAt(i);
        if (!b || now < b || static_cast<float>(now - b) / 1000.0f >= sparks::kLongest) continue;
        if (newest < 0 || b > w.burnAt(newest)) newest = i;
    }
    if (newest < 0) return false;
    const uint64_t b = w.burnAt(newest);
    PlaceOf(w, newest, b, chest, out->at);
    out->at[2] += kHeightCm * 0.5f;
    for (int k = 0; k < 2; ++k) out->away[k] = out->at[k] - chest[k];
    out->away[2] = kRingCm * 0.8f;
    out->power = 0.6f;
    out->size = 0.6f;
    out->seed = static_cast<uint32_t>(b & 0xFFFFFu) * 7u + static_cast<uint32_t>(newest);
    *age = static_cast<float>(now - b) / 1000.0f;
    return true;
}

}  // namespace tsv::gofu
