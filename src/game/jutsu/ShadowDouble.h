#pragma once

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "render/FlameMath.h"

// Bunshin (分身, "the divided body"), the shadow double: Ghost Host reworked (the owner, 2026-12-18:
// "Ghost host needs to be reworked it doesn't make sense and is too powerful. It can be completely
// reworked into something more concrete"; of four concepts the owner picked "Shadow double: one ghost
// onryō steps out beside you for 8 s and copies your next 3 strikes onto the nearest other enemy. You
// see each echo land, then it fades"). Its id stays `ghost_host`, so the loadouts, saves, signs and Ki
// keys (ki.txt `cost ghost_host`) keep working.
//
// The rule:
//   The cast (2 Ki; two hands x1.25 and one echo more) calls one ghost double of the onryō out beside
//   the player for `seconds` (8). Each of the player's next `echoes` (3) strikes that lands (a real hit
//   of the blade or of a fist on a person; one a swing, however many it cuts) is echoed: the double
//   flies to the nearest OTHER living enemy within `reach` (6 m) of the onryō (never one that swing
//   hit; never an ally, a horse or an animal: the list holds hostile people only) and strikes him: the
//   game's own hit request for `strikes` (1) of his hits-to-kill floor (RealHit.h SpellHit), shown as
//   the double's lunge and a flash at the hit. A strike with no other enemy in reach, or whose hit the
//   game did not take, spends no echo. After the last echo lands (and the double is back), or when its
//   time is out, it fades. Casting it again while it is up does nothing new: refused, nothing spent
//   (a stray sign never wastes it).
//   II "Kasane" (重ね, rank 2): 4 echoes and 10 s.
//   III "Kage-uchi" (影打ち, rank 3): each echo also staggers him (the game's own Stun reaction, as
//   Urami's burst does); a boss or a duelist takes the echo but is never stunned.
//   The rank is the skill tree's and the cast's level (JutsuArts.h RankNow).
//
// ghost_host.txt (the game folder; shipped empty: the defaults; no file: the defaults too). One word a
// line, a number after it:
//   off             the double is not called (the cast is refused, nothing spent)
//   echoes <n>      the echoes, 1 to 8 (0 or none: by the rank, 3 or 4)
//   seconds <s>     its time, 2 to 30 (0 or none: by the rank, 8 or 10)
//   reach <m>       how far from the onryō an enemy may be for an echo, 2 to 15 (6)
//   strikes <x>     each echo's hit, in strikes of his hits-to-kill floor, 0.25 to 3 (1)
//   rank 1|2|3      a test's rank (the tree's or the cast's when higher)
// Ghost Host's old words (visible, dry, echo, time, range, most, cost, per, speed, anchor, strike,
// smoke, attack, resolve) are read and ignored (counted in the log once): an old file does no harm.
//
// Pure: tests/shadow_double_selftest.cpp. ShadowDoubleGame.cpp ties it to the game.
namespace tsv::shadowdouble {

inline constexpr const char* kName = "Bunshin";
inline constexpr const char* kKanji = "\xE5\x88\x86\xE8\xBA\xAB";  // 分身

// --- ghost_host.txt ---------------------------------------------------------------------------------

inline constexpr int kMostEchoes = 8;
inline constexpr float kLeastSeconds = 2.0f, kMostSeconds = 30.0f;
inline constexpr float kReachDefaultCm = 600.0f, kReachLeastCm = 200.0f, kReachMostCm = 1500.0f;
inline constexpr float kStrikesDefault = 1.0f, kStrikesLeast = 0.25f, kStrikesMost = 3.0f;

struct Settings {
    bool on = true;
    int echoes = 0;        // 0: by the rank
    float seconds = 0.0f;  // 0: by the rank
    float reachCm = kReachDefaultCm;
    float strikes = kStrikesDefault;
    int rank = 1;          // a test's (the tree's or the cast's when higher)
    int badLines = 0;
    int oldWords = 0;      // Ghost Host's words, ignored
    std::string firstBad;
};

inline bool operator==(const Settings& a, const Settings& b) {
    return a.on == b.on && a.echoes == b.echoes && a.seconds == b.seconds && a.reachCm == b.reachCm &&
           a.strikes == b.strikes && a.rank == b.rank && a.badLines == b.badLines && a.oldWords == b.oldWords;
}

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
inline bool OldWord(const char* w) {
    static constexpr const char* kOld[] = {"visible", "dry",    "echo",  "time",   "range",  "most",  "cost",
                                           "per",     "speed",  "anchor", "strike", "smoke", "attack", "resolve"};
    for (const char* o : kOld) {
        if (!std::strcmp(w, o)) return true;
    }
    return false;
}
}  // namespace detail

// `exists`: ghost_host.txt is there (with no file the defaults: the art ships on).
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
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
        char word[32] = {}, value[32] = {}, more[32] = {};
        const int n = std::sscanf(line.c_str(), "%31s %31s %31s", word, value, more);
        if (n <= 0) continue;
        bool ok = false;
        if (n == 1 && !std::strcmp(word, "off")) {
            s.on = false;
            ok = true;
        } else if (n == 1 && !std::strcmp(word, "on")) {
            ok = true;
        } else if (n == 2) {
            float v = 0.0f;
            if (!std::strcmp(word, "echoes")) {
                ok = detail::Whole(value, 0, kMostEchoes, &s.echoes);
            } else if (!std::strcmp(word, "seconds")) {
                ok = detail::Number(value, 0.0f, kMostSeconds, &v) && (v == 0.0f || v >= kLeastSeconds);
                if (ok) s.seconds = v;
            } else if (!std::strcmp(word, "reach")) {
                ok = detail::Number(value, kReachLeastCm / 100.0f, kReachMostCm / 100.0f, &v);
                if (ok) s.reachCm = v * 100.0f;
            } else if (!std::strcmp(word, "strikes")) {
                ok = detail::Number(value, kStrikesLeast, kStrikesMost, &s.strikes);
            } else if (!std::strcmp(word, "rank")) {
                ok = detail::Whole(value, 1, 3, &s.rank);
            }
        }
        if (!ok && detail::OldWord(word)) {
            ++s.oldWords;
            continue;
        }
        if (!ok) {
            if (s.badLines++ == 0) s.firstBad = line;
        }
    }
    return s;
}

// --- The ranks -------------------------------------------------------------------------------------

struct Plan {
    int rank = 1;
    int echoes = 3;
    float seconds = 8.0f;
    bool stagger = false;  // III: each echo stuns (never a boss)
    float reachCm = kReachDefaultCm;
    float strikes = kStrikesDefault;
};

inline const char* RankName(int rank) {
    return rank >= 3 ? "III Kage-uchi" : rank == 2 ? "II Kasane" : "I";
}

// What a cast at `rank` gives. `power`: Jutsu.h PowerOf (4/3 with two hands: 3 echoes -> 4, 4 -> 5).
inline Plan PlanFor(const Settings& s, int rank, float power) {
    Plan p;
    p.rank = rank < 1 ? 1 : rank > 3 ? 3 : rank;
    p.echoes = p.rank >= 2 ? 4 : 3;
    p.seconds = p.rank >= 2 ? 10.0f : 8.0f;
    p.stagger = p.rank >= 3;
    if (s.echoes > 0) p.echoes = s.echoes;
    if (s.seconds > 0.0f) p.seconds = s.seconds;
    if (!(power > 0.0f) || !std::isfinite(power)) power = 1.0f;
    int n = static_cast<int>(std::lround(static_cast<float>(p.echoes) * power));
    p.echoes = n < 1 ? 1 : n > kMostEchoes ? kMostEchoes : n;
    p.reachCm = s.reachCm;
    p.strikes = s.strikes;
    return p;
}

// --- The other enemy -------------------------------------------------------------------------------

// A hostile person near the onryō: `dx`, `dy` from it on the flat (cm).
struct Foe {
    uintptr_t who = 0;
    float dx = 0.0f, dy = 0.0f;
};

// The nearest of `foes` within `reachCm` of the onryō that is none of `struck` (the swing's own), or -1.
inline int PickOther(const Foe* foes, int n, const uintptr_t* struck, int struckCount, float reachCm) {
    int best = -1;
    float bestD = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].who) continue;
        bool hit = false;
        for (int k = 0; k < struckCount; ++k) hit = hit || struck[k] == foes[i].who;
        if (hit) continue;
        const float d = std::sqrt(foes[i].dx * foes[i].dx + foes[i].dy * foes[i].dy);
        if (!std::isfinite(d) || d > reachCm) continue;
        if (best < 0 || d < bestD) {
            best = i;
            bestD = d;
        }
    }
    return best;
}

// --- The double's life -----------------------------------------------------------------------------

inline constexpr uint64_t kLungeMs = 160;   // the double flies to him; the echo lands as it arrives
inline constexpr uint64_t kHoldMs = 140;    // it stays at him
inline constexpr uint64_t kReturnMs = 260;  // and goes back beside the onryō
inline constexpr uint64_t kAppearMs = 350;  // it fades in
inline constexpr uint64_t kFadeMs = 900;    // and out, after its end
inline constexpr uint64_t kFlashMs = 420;   // the echo's flash at the hit
inline constexpr int kMostStruck = 4;       // the enemies of one swing kept out of its echo

enum class Kind : uint8_t { Blade, Fist };

inline const char* KindName(Kind k) { return k == Kind::Fist ? "a fist" : "the blade"; }

// What became of a strike of the player's.
enum class Noted : uint8_t {
    Counted,    // it starts an echo
    SameSwing,  // the swing that started the echo on its way hit him too: kept out of it
    Again,      // that swing's echo was made already: one echo a swing
    Busy,       // another swing's echo is still on its way
    NotUp,      // no double
    Spent,      // all its echoes are made (it is going back to fade)
};

inline const char* NotedName(Noted n) {
    switch (n) {
        case Noted::Counted: return "counted";
        case Noted::SameSwing: return "the same swing (kept out of its echo)";
        case Noted::Again: return "the same swing as the last echo";
        case Noted::Busy: return "another echo is on its way";
        case Noted::NotUp: return "no double";
        case Noted::Spent: return "every echo made";
    }
    return "?";
}

enum class End : uint8_t { None, Time, Spent, Down, Load, Off };

inline const char* EndName(End e) {
    switch (e) {
        case End::Time: return "its time is out";
        case End::Spent: return "every echo made";
        case End::Down: return "the onryo is down";
        case End::Load: return "a load (a new onryo)";
        case End::Off: return "ghost_host.txt says off";
        default: return "";
    }
}

// The echo on its way: the strike that started it, the enemy it goes to once aimed.
struct Pending {
    bool on = false;
    uint64_t at = 0;  // the strike's time: the lunge's start
    Kind kind = Kind::Blade;
    uint32_t swing = 0;
    uintptr_t struck[kMostStruck] = {};
    int struckCount = 0;
    uintptr_t target = 0;  // 0: not aimed yet (the game step picks him)
    float to[3] = {};      // where the double strikes from (in front of him)
    float hit[3] = {};     // his chest: the flash
};

class Double {
public:
    void Begin(uint64_t now, const Plan& plan) {
        *this = Double();
        up_ = true;
        plan_ = plan;
        begun_ = now ? now : 1;
    }

    // A strike of the player's landed on `target` (`swing`: that weapon's swing number).
    Noted Strike(uintptr_t target, Kind kind, uint32_t swing, uint64_t now) {
        if (!up_) return Noted::NotUp;
        if (pending_.on && pending_.kind == kind && pending_.swing == swing) {
            if (pending_.struckCount < kMostStruck) pending_.struck[pending_.struckCount++] = target;
            return Noted::SameSwing;
        }
        if (lastSwingKnown_ && lastKind_ == kind && lastSwing_ == swing) return Noted::Again;
        if (used_ >= plan_.echoes) return Noted::Spent;
        if (pending_.on) return Noted::Busy;
        pending_ = Pending();
        pending_.on = true;
        pending_.at = now;
        pending_.kind = kind;
        pending_.swing = swing;
        pending_.struck[0] = target;
        pending_.struckCount = 1;
        return Noted::Counted;
    }

    // The game step's: the enemy the pending echo goes to, and where. False: none to aim at.
    bool NeedsAim() const { return pending_.on && !pending_.target; }
    void Aim(uintptr_t who, const float to[3], const float hit[3]) {
        if (!pending_.on) return;
        pending_.target = who;
        std::memcpy(pending_.to, to, sizeof(pending_.to));
        std::memcpy(pending_.hit, hit, sizeof(pending_.hit));
    }
    // The aimed echo lands now (its lunge arrived).
    bool Due(uint64_t now) const { return pending_.on && pending_.target && now >= pending_.at + kLungeMs; }
    const Pending& pending() const { return pending_; }

    // The pending echo is over: `made` the game's hit was made (an echo spent, the flash shown), else
    // it is kept for the next strike.
    void Resolve(bool made, uint64_t now) {
        if (!pending_.on) return;
        lastSwing_ = pending_.swing;
        lastKind_ = pending_.kind;
        lastSwingKnown_ = made;  // a kept echo lets the same swing's next hit try again
        if (made) {
            ++used_;
            landed_ = now ? now : 1;
            std::memcpy(from_, pending_.to, sizeof(from_));
            Flash& f = flash_[nextFlash_++ % kFlashes];
            f.at = landed_;
            std::memcpy(f.where, pending_.hit, sizeof(f.where));
        }
        pending_ = Pending();
    }

    // Why it ends now, or None. Time waits for an echo already aimed to land; every echo made waits
    // for the double to come back from the last.
    End EndNow(uint64_t now, bool down, bool load, bool off) const {
        if (!up_) return End::None;
        if (off) return End::Off;
        if (down) return End::Down;
        if (load) return End::Load;
        if (used_ >= plan_.echoes && !pending_.on && now >= landed_ + kHoldMs + kReturnMs) return End::Spent;
        const double ms = static_cast<double>(plan_.seconds) * 1000.0;
        if (now >= begun_ && static_cast<double>(now - begun_) >= ms && !(pending_.on && pending_.target)) {
            return End::Time;
        }
        return End::None;
    }
    void Finish(uint64_t now) {
        if (!up_) return;
        up_ = false;
        pending_ = Pending();
        ended_ = now ? now : 1;
    }

    bool up() const { return up_; }
    int used() const { return used_; }
    int left() const { return plan_.echoes - used_; }
    const Plan& plan() const { return plan_; }
    uint64_t begun() const { return begun_; }
    uint64_t ended() const { return ended_; }

    // --- The look (the render thread, from a copy) ---

    // How much of the double shows at `now`: in over kAppearMs, out over kFadeMs after its end.
    float Shown(uint64_t now) const {
        if (!begun_) return 0.0f;
        float in = now <= begun_ ? 0.0f : static_cast<float>(now - begun_) / static_cast<float>(kAppearMs);
        in = in > 1.0f ? 1.0f : in;
        if (up_) return in;
        if (!ended_ || now >= ended_ + kFadeMs) return 0.0f;
        const float out = 1.0f - static_cast<float>(now - ended_) / static_cast<float>(kFadeMs);
        return in < out ? in : out;
    }

    // Where its feet are at `now`, `home` beside the onryō: flying to the aimed enemy, at him a moment,
    // back. False: nothing to show.
    bool Place(uint64_t now, const float home[3], float out[3]) const {
        std::memcpy(out, home, 3 * sizeof(float));
        if (!(Shown(now) > 0.0f)) return false;
        if (pending_.on && pending_.target) {
            Lerp(home, pending_.to, Ease(static_cast<float>(now - pending_.at) / kLungeMs), out);
        } else if (landed_ && now < landed_ + kHoldMs) {
            std::memcpy(out, from_, sizeof(from_));
        } else if (landed_ && now < landed_ + kHoldMs + kReturnMs) {
            Lerp(from_, home, Ease(static_cast<float>(now - landed_ - kHoldMs) / kReturnMs), out);
        }
        return std::isfinite(out[0] + out[1] + out[2]);
    }

    struct Flash {
        uint64_t at = 0;
        float where[3] = {};
    };
    static constexpr int kFlashes = 2;
    const Flash& flash(int i) const { return flash_[i < 0 ? 0 : i % kFlashes]; }

private:
    static float Ease(float t) {
        t = !(t > 0.0f) ? 0.0f : t > 1.0f ? 1.0f : t;
        return t * t * (3.0f - 2.0f * t);
    }
    static void Lerp(const float a[3], const float b[3], float t, float out[3]) {
        for (int k = 0; k < 3; ++k) out[k] = a[k] + (b[k] - a[k]) * t;
    }

    bool up_ = false;
    Plan plan_;
    uint64_t begun_ = 0, ended_ = 0, landed_ = 0;
    int used_ = 0;
    Pending pending_;
    bool lastSwingKnown_ = false;
    Kind lastKind_ = Kind::Blade;
    uint32_t lastSwing_ = 0;
    float from_[3] = {};
    Flash flash_[kFlashes];
    int nextFlash_ = 0;
};

// --- Where it stands and strikes from --------------------------------------------------------------

inline constexpr float kSideCm = 85.0f;    // beside the onryō, to its left
inline constexpr float kBackCm = 25.0f;    // a little behind
inline constexpr float kFrontCm = 70.0f;   // it strikes from this far in front of him
inline constexpr float kChestCm = 118.0f;  // the flash, over his feet
inline constexpr float kFollowCmS = 700.0f;

// Its place beside the onryō, whose feet are `feet` and gaze `heading` (rad: forward is cos, sin).
inline void HomeOf(const float feet[3], float heading, float out[3]) {
    const float fx = std::cos(heading), fy = std::sin(heading);
    out[0] = feet[0] - fy * kSideCm - fx * kBackCm;
    out[1] = feet[1] + fx * kSideCm - fy * kBackCm;
    out[2] = feet[2];
}

// One step of `at` toward `to` over `dt` s (at most kFollowCmS a second; the whole way from 10 m).
inline void Follow(float at[3], const float to[3], float dt) {
    const float dx = to[0] - at[0], dy = to[1] - at[1], dz = to[2] - at[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!std::isfinite(d) || d < 0.5f) return;
    const float step = d > 1000.0f ? d : std::fmin(d, kFollowCmS * (dt > 0.1f ? 0.1f : dt < 0.0f ? 0.0f : dt));
    at[0] += dx / d * step;
    at[1] += dy / d * step;
    at[2] += dz / d * step;
}

// Where the double strikes him from (`to`, kFrontCm in front of his feet toward `from`) and the flash
// (`hit`, his chest).
inline void StrikePoints(const float from[3], const float feet[3], float to[3], float hit[3]) {
    float dx = from[0] - feet[0], dy = from[1] - feet[1];
    const float d = std::sqrt(dx * dx + dy * dy);
    if (d > 1.0f && std::isfinite(d)) {
        dx /= d;
        dy /= d;
    } else {
        dx = 1.0f;
        dy = 0.0f;
    }
    to[0] = feet[0] + dx * kFrontCm;
    to[1] = feet[1] + dy * kFrontCm;
    to[2] = feet[2];
    hit[0] = feet[0] + dx * 20.0f;
    hit[1] = feet[1] + dy * 20.0f;
    hit[2] = feet[2] + kChestCm;
}

// --- The look: a figure of the spirit's fire -------------------------------------------------------

inline constexpr int kFigureTongues = 7;
inline constexpr int kFlashTongues = 5;

// The double: a standing figure of pale flame at `feet`, facing `heading`, `shown` 0..1: two legs, a
// body, two arms and a head. Returns kFigureTongues (0 when not shown).
inline int Figure(const float feet[3], float heading, float shown, flame::Tongue* out) {
    if (!(shown > 0.0f) || !std::isfinite(feet[0] + feet[1] + feet[2] + heading)) return 0;
    const float sx = -std::sin(heading), sy = std::cos(heading);  // across
    struct Part {
        float across, up, height, radius, bright;
    };
    static constexpr Part kParts[kFigureTongues] = {
        {-9.0f, 0.0f, 80.0f, 6.5f, 0.55f},   // the legs
        {9.0f, 0.0f, 80.0f, 6.5f, 0.55f},
        {0.0f, 72.0f, 64.0f, 14.0f, 0.75f},  // the body
        {-24.0f, 82.0f, 58.0f, 4.5f, 0.5f},  // the arms
        {24.0f, 82.0f, 58.0f, 4.5f, 0.5f},
        {0.0f, 138.0f, 28.0f, 9.5f, 0.9f},   // the head
        {0.0f, 20.0f, 150.0f, 22.0f, 0.18f}, // its glow round it all
    };
    for (int i = 0; i < kFigureTongues; ++i) {
        const Part& p = kParts[i];
        flame::Tongue& g = out[i];
        g = flame::Tongue();
        g.at[0] = feet[0] + sx * p.across;
        g.at[1] = feet[1] + sy * p.across;
        g.at[2] = feet[2] + p.up;
        g.height = p.height * (0.85f + 0.15f * shown);
        g.radius = p.radius;
        g.bright = p.bright * shown;
        g.ember = 0.35f * shown;
        g.along = 0.5f;
        g.seed = 0.13f + 0.618034f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
    }
    return kFigureTongues;
}

// An echo's flash at `at` (his chest), `sinceMs` after it landed: five tongues flaring out and gone.
inline int EchoFlash(const float at[3], float sinceMs, flame::Tongue* out) {
    if (!(sinceMs >= 0.0f) || sinceMs >= static_cast<float>(kFlashMs) || !std::isfinite(at[0] + at[1] + at[2])) return 0;
    const float k = sinceMs / static_cast<float>(kFlashMs), life = 1.0f - k;
    for (int i = 0; i < kFlashTongues; ++i) {
        const float a = 6.2831853f * static_cast<float>(i) / static_cast<float>(kFlashTongues);
        flame::Tongue& g = out[i];
        g = flame::Tongue();
        g.at[0] = at[0] + (6.0f + 38.0f * k) * std::cos(a);
        g.at[1] = at[1] + (6.0f + 38.0f * k) * std::sin(a);
        g.at[2] = at[2] - 10.0f;
        g.height = 34.0f * life + 6.0f;
        g.radius = 4.5f;
        g.bright = 1.2f * life;
        g.ember = 0.7f * life;
        g.along = 0.5f;
        g.seed = 0.41f + 0.381966f * static_cast<float>(i);
        g.seed -= std::floor(g.seed);
    }
    return kFlashTongues;
}

}  // namespace tsv::shadowdouble
