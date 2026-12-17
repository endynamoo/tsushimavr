#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "render/RealmMath.h"

// Sumigakure (墨隠れ, "hiding in ink"), the onryō's ink smoke (docs/JUTSU-TREE.md 2.3, wave A5 of 6.1).
// It replaces Kemuri:
//
//   "The onryō dissolves into ink. Those who have not seen you will not; those who have, lose you in
//   the smoke."
//
//   The game's own smoke bomb goes off at the onryō's feet (Kemuri's: it breaks the sight of the
//   enemies already in the fight, as in the story; three of them with two hands), and for `time`
//   seconds (8; 12 with two hands) every enemy's awareness of the onryō fills at `notice` of the
//   game's rate (0.05), but within `near` m (2), where they see it as always. The ink ends early when
//   the onryō strikes an enemy, casts another art or sprints. In the ink the tanto's assassination is
//   armed standing too (the ink is cover; on an unaware enemy only, as always).
//   II "Sumi-nagare" (rank 2): 14 s, and a sprint does not end it.
//   III "Sumi-uchi" (rank 3): the first strike from the ink an assassination on an aware enemy too.
//   NOT built: the game's stealth kill on an enemy in a fight is Genjutsu's own path.
//   The look (InkLook, drawn by the realm's painter, render/Realm.cpp): the view's edges bleed into
//   black ink at `edge` (0.35; never the middle), the onryō's own hands and blade go to ink (dimmed,
//   a black rim), and wisps of black ink smoke turn round its feet.
//
// sumigakure.txt (shipped empty: Sumigakure; no file: the old Kemuri, its smoke alone). One word a
// line, a number after it where it takes one:
//   off               the smoke alone (as with no file)
//   time <s>          how long, with one hand, 1 to 60 (8)
//   notice <x>        the enemies' noticing, of the game's, 0 to 1 (0.05)
//   near <m>          within this they see you as always, 0 to 10 (2)
//   sprint 0|1        a sprint ends it (1)
//   strike 0|1        a strike ends it (1)
//   edge <x>          the ink at the view's edges, 0 to 1 (0.35)
//   hands 0|1         the hands and the blade in ink (1)
//   wisps <n>         the ink smoke round the feet, 0 to 24 (16)
//   rank 1|2|3        the upgrades (the skill tree's, later; 1)
//
// Pure: no game or Windows code (tests/sumigakure_selftest.cpp). SumigakureGame.cpp ties it to the
// game.
namespace tsv::sumigakure {

inline constexpr const char* kName = "Sumigakure";
inline constexpr const char* kFile = "sumigakure.txt";

// --- sumigakure.txt -------------------------------------------------------------------------------

inline constexpr float kTimeDefaultS = 8.0f, kTimeLeastS = 1.0f, kTimeMostS = 60.0f;
inline constexpr float kTimeRank2S = 14.0f;
inline constexpr float kNoticeDefault = 0.05f;
inline constexpr float kNearDefaultCm = 200.0f, kNearMostCm = 1000.0f;
inline constexpr float kEdgeDefault = 0.35f;
inline constexpr int kWispsDefault = 16, kWispsMost = 24;
static_assert(kWispsMost <= realm::kMostParticles);

struct Settings {
    bool on = false;  // sumigakure.txt there and no `off`
    float timeS = kTimeDefaultS;
    float notice = kNoticeDefault;
    float nearCm = kNearDefaultCm;
    bool sprintEnds = true;
    bool strikeEnds = true;
    float edge = kEdgeDefault;
    bool hands = true;
    int wisps = kWispsDefault;
    int rank = 1;
    int badLines = 0;
    std::string firstBad;
};

namespace detail {
inline bool Number(const char* text, float lo, float hi, float* out) {
    char* end = nullptr;
    const float v = std::strtof(text, &end);
    if (end == text || *end != '\0' || !std::isfinite(v) || v < lo || v > hi) return false;
    *out = v;
    return true;
}
inline bool Whole(const char* text, int lo, int hi, int* out) {
    float v = 0.0f;
    if (!Number(text, static_cast<float>(lo), static_cast<float>(hi), &v) || v != std::floor(v)) return false;
    *out = static_cast<int>(v);
    return true;
}
inline bool Flag(const char* text, bool* out) {
    int v = 0;
    if (!Whole(text, 0, 1, &v)) return false;
    *out = v != 0;
    return true;
}
}  // namespace detail

// `exists`: sumigakure.txt is there (an empty file is Sumigakure with its defaults).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    s.on = exists;
    if (!exists) return s;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find_first_of("#;");
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) {
            if (c == '\t' || c == '\r' || c == '=' || c == ':') c = ' ';
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        }
        char word[32] = {}, value[32] = {};
        const int n = std::sscanf(line.c_str(), "%31s %31s", word, value);
        if (n <= 0) continue;
        bool ok = false;
        if (n == 1 && !std::strcmp(word, "off")) {
            s.on = false;
            ok = true;
        } else if (n == 1 && !std::strcmp(word, "on")) {
            ok = true;
        } else if (n == 2) {
            float v = 0.0f;
            if (!std::strcmp(word, "time")) ok = detail::Number(value, kTimeLeastS, kTimeMostS, &s.timeS);
            if (!std::strcmp(word, "notice")) ok = detail::Number(value, 0.0f, 1.0f, &s.notice);
            if (!std::strcmp(word, "near") && detail::Number(value, 0.0f, kNearMostCm / 100.0f, &v)) {
                s.nearCm = v * 100.0f;
                ok = true;
            }
            if (!std::strcmp(word, "sprint")) ok = detail::Flag(value, &s.sprintEnds);
            if (!std::strcmp(word, "strike")) ok = detail::Flag(value, &s.strikeEnds);
            if (!std::strcmp(word, "edge")) ok = detail::Number(value, 0.0f, 1.0f, &s.edge);
            if (!std::strcmp(word, "hands")) ok = detail::Flag(value, &s.hands);
            if (!std::strcmp(word, "wisps")) ok = detail::Whole(value, 0, kWispsMost, &s.wisps);
            if (!std::strcmp(word, "rank")) ok = detail::Whole(value, 1, 3, &s.rank);
        }
        if (!ok && s.badLines++ == 0) s.firstBad = line;
    }
    return s;
}

// --- The cloak --------------------------------------------------------------------------------------

// How long a cast of `power` (Jutsu.h PowerOf: 1.5 with two hands) lasts. Rank 2 and over: at least
// 14 s with one hand.
inline uint64_t DurationMs(const Settings& s, float power) {
    float t = s.timeS;
    if (s.rank >= 2 && t < kTimeRank2S) t = kTimeRank2S;
    if (power > 1.0f && std::isfinite(power)) t *= power;
    return static_cast<uint64_t>(t * 1000.0f);
}

enum class End : uint8_t { None, Time, Struck, Cast, Sprint, Dead, Scene, Off };

inline const char* EndName(End e) {
    switch (e) {
        case End::None: return "none";
        case End::Time: return "its time is over";
        case End::Struck: return "the onryo struck";
        case End::Cast: return "another art was cast";
        case End::Sprint: return "a sprint";
        case End::Dead: return "the onryo fell";
        case End::Scene: return "a cutscene";
        case End::Off: return "sumigakure.txt is gone";
    }
    return "?";
}

// A strike this soon after the cast is not the onryō leaving the ink (the last swing's hit, the bomb's).
inline constexpr uint64_t kGraceMs = 400;
// A sprint must last this long (a blink, a push or a step of the dodge does not count).
inline constexpr float kSprintCmS = 500.0f;  // Sneak.h kSprintSpeed
inline constexpr uint64_t kSprintMs = 350;

class Cloak {
public:
    struct In {
        uint64_t now = 0;
        bool on = true;        // sumigakure.txt still there
        bool struck = false;   // a damaging hit of the onryō's since the last update
        bool cast = false;     // another art cast since the last update
        float speed = -1.0f;   // the onryō's own on the ground (cm/s), below 0 not known
        bool dead = false;
        bool scene = false;    // a cutscene
    };

    // A cast (again while it is up: its time starts over).
    void Begin(uint64_t now, uint64_t lastsMs) {
        if (!up_) openAt_ = now ? now : 1;
        up_ = true;
        closeAt_ = 0;
        cut_ = false;
        castAt_ = now;
        until_ = now + lastsMs;
        sprintSince_ = 0;
    }

    // Each update while it is up: why it ends now (None: it goes on).
    End Update(const In& in, const Settings& s) {
        if (!up_) return End::None;
        End e = End::None;
        const bool fast = in.speed >= kSprintCmS;
        if (!fast) sprintSince_ = 0;
        else if (!sprintSince_) sprintSince_ = in.now ? in.now : 1;
        const bool grace = in.now - castAt_ < kGraceMs;
        if (in.dead) e = End::Dead;
        else if (in.scene) e = End::Scene;
        else if (!in.on) e = End::Off;
        else if (in.struck && s.strikeEnds && !grace) e = End::Struck;
        else if (in.cast && !grace) e = End::Cast;
        else if (s.sprintEnds && s.rank < 2 && sprintSince_ && in.now - sprintSince_ >= kSprintMs) e = End::Sprint;
        else if (in.now >= until_) e = End::Time;
        if (e != End::None) {
            up_ = false;
            closeAt_ = in.now ? in.now : 1;
            cut_ = e == End::Scene || e == End::Dead;
        }
        return e;
    }

    bool up() const { return up_; }
    uint64_t openAt() const { return openAt_; }
    uint64_t closeAt() const { return closeAt_; }
    uint64_t until() const { return until_; }
    bool cut() const { return cut_; }

private:
    bool up_ = false;
    bool cut_ = false;
    uint64_t openAt_ = 0, closeAt_ = 0, castAt_ = 0, until_ = 0, sprintSince_ = 0;
};

// The noticing's multiplier (SneakNotice.cpp) for an onlooker `distanceCm` away: `scale`, what the
// posture gave, but past `nearCm` at most `notice`. A distance not read counts as far.
inline float NoticeIn(float scale, float notice, float distanceCm, float nearCm) {
    if (std::isfinite(distanceCm) && distanceCm <= nearCm) return scale;
    const float n = std::isfinite(notice) ? (notice < 0.0f ? 0.0f : notice > 1.0f ? 1.0f : notice) : 1.0f;
    return scale < n ? scale : n;
}

// --- The look ---------------------------------------------------------------------------------------

inline constexpr uint32_t kInkInMs = 350, kInkOutMs = 700;
inline constexpr float kHandDim = 0.5f;     // the hands and the blade kept at this
inline constexpr float kInkRgb[3] = {0.02f, 0.02f, 0.03f};

// How far the ink is in now, 0 to 1 (RealmMath.h Weight).
inline float InkWeight(uint64_t openAt, uint64_t closeAt, bool cut, uint64_t now) {
    return realm::Weight(openAt, closeAt, cut, now, kInkInMs, kInkOutMs);
}

// The realm painter's look for the ink: the world itself untouched (`dark` 0, no tint), its edges
// bleeding, the onryō's own inked, the sprites black.
inline realm::Look InkLook(const Settings& s) {
    realm::Look l;
    l.dark = 0.0f;
    for (float& g : l.grade) g = 1.0f;
    for (int k = 0; k < 3; ++k) l.red[k] = kInkRgb[k];
    l.edge = s.edge;
    l.dim = kHandDim;
    l.inkEdge = s.hands ? 1.0f : 0.0f;
    l.crows = l.leaves = 0;
    l.smoke = false;  // the realm's own; the ink's wisps are Wisps
    return l;
}

// The wisps of ink smoke round `feet` at `t` s since the cast: each in its own place and time (the same
// in both eyes: no chance in it), turning slowly as it rises from the ground to the waist, swelling and
// thinning out; thick in the first second (the burst), then a thin ring. Never near the eyes: none
// rises over kWispTopCm. Into `out`; how many.
inline constexpr float kWispRingCm = 55.0f, kWispRingMoreCm = 60.0f;
inline constexpr float kWispTopCm = 75.0f;
inline constexpr float kWispAlpha = 0.28f, kWispBurst = 0.3f;
inline int Wisps(const float feet[3], int count, float t, realm::Particle* out) {
    if (!realm::Finite3(feet) || !std::isfinite(t) || t < 0.0f) return 0;
    count = count < 0 ? 0 : count > kWispsMost ? kWispsMost : count;
    for (int i = 0; i < count; ++i) {
        const uint32_t k = static_cast<uint32_t>(i) + 5000u;
        const float life = 2.2f + 1.6f * realm::Hash01(k, 1);
        const float f = t / life + realm::Hash01(k, 2);
        const float age = f - std::floor(f);
        const uint32_t cycle = static_cast<uint32_t>(std::floor(f));
        const float a = 2.0f * realm::kPi * realm::Hash01(k ^ (cycle * 7919u), 3) + 0.5f * t;
        const float burst = std::exp(-t / 0.8f);
        const float r = kWispRingCm + kWispRingMoreCm * realm::Hash01(k, 4) + 25.0f * age;
        realm::Particle& p = out[i];
        p = realm::Particle();
        p.kind = realm::Kind::Smoke;
        p.at[0] = feet[0] + r * std::cos(a);
        p.at[1] = feet[1] + r * std::sin(a);
        p.at[2] = feet[2] + 8.0f + (kWispTopCm - 8.0f) * age;
        p.dir[0] = -std::sin(a);
        p.dir[1] = std::cos(a);
        p.size = 22.0f + 26.0f * age + 10.0f * realm::Hash01(k, 5);
        p.flap = realm::Hash01(k, 6);
        p.alpha = (kWispAlpha + kWispBurst * burst) * std::sin(realm::kPi * age);
    }
    return count;
}

}  // namespace tsv::sumigakure
