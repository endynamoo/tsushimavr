#pragma once

// The air assassination with the tanto (2026-12-17; docs/TANTO.md "From the air"). Pure logic, no
// game or Windows code, tested in tests/air_assassin_selftest.cpp.
//
// The owner, bout 369: "I should be able to jump off with my tanto and perform an air
// assassination."
//
// The game's own. Jin's hidden tanto (the carried thing of type 5) lists 37 abilities (`stab anim:
// probe` lines, 08:47:26). Their keys are the game's name hash (+0x4E0870, h = h * 101 + c, 64
// bits), which can be undone for a name of 9 letters or fewer (one spelling fits) [arithmetic]:
//   0F2E52D49C0F3A98 dfg_light   0F2E52D4830016D5 dfg_heavy   the stealth kills asked so far
//   0F2E4D09AEDED8E2 dfa_light   0F2E4D0995CFB51F dfa_heavy   <- these
//   FB18AC3F2E06A654 dfa_super_light  FB18AC3F14F78291 dfa_super_heavy
//   D315A920799DE33A dfg_super_light  001AAE9B0BD360BB tackle_from_horse  FD44C65464CB7FBB dfb_ladder
// `dfg` is the kill the game played from the ground every time it was asked, so `dfa` read as
// "death from above" is the air assassination [a reading of the name: no log has one asked yet].
// What the game wants for a yes (the height, an unaware enemy, a skill) is not known; its stealth
// check is told to skip its awareness test for him, as for the other asks (RealHit.cpp
// AskBackstab). A no: the mod's own killing hit, the lethal tanto's.
//
// The rule, each image with the tanto in the hand, off the horse and off the ground, falling:
//   - the target: the living enemy whose feet are nearest the point where the samurai would land at
//     his height, within `air pull` cm; never a boss (a duel is not won by a jump);
//   - the pull: the fall's own forward speed is bent toward him, at most `air accel` cm/s each
//     second (BigJumpGame.cpp OnAir: the jump skill's flight only). One light buzz as it starts.
//     No turn of the camera;
//   - from `air early` cm over him the game is asked, at most kMostAsks times, kAskEveryMs apart;
//   - the contact: within `air reach` cm on the flat, his feet at most `air above` cm under the
//     samurai's (or just landed there): the last ask, then the mod's killing hit. Only after a fall
//     of `air drop` cm or more from the top of the flight to his feet's height, once a flight;
//   - a stab that meets him in the air is the same kill at once, with no trigger held.
// tanto.txt words (read live; on with no word): `air on|off`, `air stab on|off`, `air land
// on|off`, `air pull <cm>` (0 to 600), `air reach <cm>` (30 to 250), `air above <cm>` (50 to 400),
// `air early <cm>` (0 to 1000), `air drop <cm>` (20 to 1000), `air accel <cm/s2>` (0 to 5000),
// `air keys <hex> ...` (the game's abilities asked, in order, up to 4), `air dash ...` (the dash with the
// right trigger held, AirDash.h: while it runs, and for the rest of its flight, none of the above).

#include <atomic>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "game/AirDash.h"

namespace tsv::airassassin {

inline constexpr const char* kName = "air assassination";
inline constexpr int kMostKeys = 4;
inline constexpr uint64_t kDfaLight = 0x0F2E4D09AEDED8E2ull;  // dfa_light
inline constexpr uint64_t kDfaHeavy = 0x0F2E4D0995CFB51Full;  // dfa_heavy

inline constexpr float kGravity = 1500.0f;      // cm/s2: the jump skill's ("jump: ... gravity 1500")
inline constexpr float kFalling = -100.0f;      // cm/s: slower than this down is no fall (a climb)
inline constexpr float kStickCm = 60.0f;        // another enemy must be this much nearer to take over
inline constexpr float kStabOver = 30.0f;       // cm: a stab in the air, the feet this far over his
inline constexpr int kMostAsks = 4;             // a flight, the contact's included
inline constexpr uint64_t kAskEveryMs = 120;
inline constexpr uint64_t kLandedMs = 250;      // just landed: still the flight's contact
inline constexpr uint64_t kSafeMs = 3000;       // no fall damage this long after the kill
inline constexpr uint64_t kSteerFreshMs = 100;

struct Settings {
    bool on = true;
    bool stab = true;
    bool land = true;
    float pull = 250.0f;
    float reach = 100.0f;
    float above = 200.0f;
    float early = 350.0f;
    float drop = 180.0f;  // an ordinary hop (1 m) never kills; a leap off the horse or a roof does
    float accel = 900.0f;
    uint64_t keys[kMostKeys] = {kDfaLight, kDfaHeavy, 0, 0};
    airdash::Settings dash;  // `air dash ...`, with either blade
    bool operator==(const Settings& o) const {
        bool same = on == o.on && stab == o.stab && land == o.land && pull == o.pull && reach == o.reach &&
                    above == o.above && early == o.early && drop == o.drop && accel == o.accel &&
                    dash == o.dash;
        for (int k = 0; k < kMostKeys; ++k) same = same && keys[k] == o.keys[k];
        return same;
    }
    bool operator!=(const Settings& o) const { return !(*this == o); }
};

inline int KeysFor(const Settings& s, uint64_t out[kMostKeys]) {
    int n = 0;
    for (const uint64_t k : s.keys) {
        if (k) out[n++] = k;
    }
    return n;
}

// The words, from tanto.txt's list (Tanto.h Parse): at words[i] == "air". How many after it were used.
inline int ParseWords(const std::string* words, int count, int i, Settings* s) {
    if (i + 1 >= count) return 0;
    const std::string& w = words[i + 1];
    if (w == "on" || w == "off") {
        s->on = w == "on";
        return 1;
    }
    if (w == "dash") return 1 + airdash::ParseWords(words, count, i + 1, &s->dash);
    if (w == "keys") {
        uint64_t got[kMostKeys] = {};
        int n = 0;
        for (int j = i + 2; j < count && n < kMostKeys; ++j) {
            char* end = nullptr;
            const uint64_t key = std::strtoull(words[j].c_str(), &end, 16);
            if (!key || !end || *end || words[j].size() < 9 || words[j].size() > 18) break;
            got[n++] = key;
        }
        if (n > 0) {
            for (int k = 0; k < kMostKeys; ++k) s->keys[k] = got[k];
        }
        return 1 + n;
    }
    if (i + 2 >= count) return 0;
    const std::string& v = words[i + 2];
    if (w == "stab" || w == "land") {
        if (v != "on" && v != "off") return 0;
        (w == "stab" ? s->stab : s->land) = v == "on";
        return 2;
    }
    struct Number {
        const char* word;
        float* to;
        float low, high;
    };
    const Number numbers[] = {
        {"pull", &s->pull, 0.0f, 600.0f},     {"reach", &s->reach, 30.0f, 250.0f},
        {"above", &s->above, 50.0f, 400.0f},  {"early", &s->early, 0.0f, 1000.0f},
        {"drop", &s->drop, 20.0f, 1000.0f},   {"accel", &s->accel, 0.0f, 5000.0f},
    };
    for (const Number& n : numbers) {
        if (w != n.word) continue;
        char* end = nullptr;
        const float x = std::strtof(v.c_str(), &end);
        if (end && *end == '\0' && x >= n.low && x <= n.high) *n.to = x;
        return 2;
    }
    return 0;
}

// --- The fall ------------------------------------------------------------------------------------
// Seconds until the feet, at height `z` going `vz` up, are down at `to` (0: there or under it).
inline float TimeToFall(float z, float vz, float to, float g = kGravity) {
    if (!std::isfinite(z) || !std::isfinite(vz) || !std::isfinite(to) || !(g > 1.0f) || z <= to) {
        return 0.0f;
    }
    return (vz + std::sqrt(vz * vz + 2.0f * g * (z - to))) / g;
}

// cm on the flat from his feet to where the samurai would come down at their height.
inline float MissOf(const float at[3], const float vel[3], const float feet[3], float g = kGravity) {
    const float t = TimeToFall(at[2], vel[2], feet[2], g);
    return std::hypot(at[0] + vel[0] * t - feet[0], at[1] + vel[1] * t - feet[1]);
}

// The forward speed bent toward coming down on `feet`, by at most `accel` x `dt`. False: as it is.
inline bool SteerVelocity(const float at[3], const float vel[3], const float feet[3], float accel,
                          float dt, float out[2], float g = kGravity) {
    const float t = TimeToFall(at[2], vel[2], feet[2], g);
    if (!(t > 0.05f) || !(accel > 0.0f) || !(dt > 0.0f)) return false;
    float dx = (feet[0] - at[0]) / t - vel[0];
    float dy = (feet[1] - at[1]) / t - vel[1];
    const float size = std::hypot(dx, dy);
    if (!std::isfinite(size) || size < 1.0f) return false;
    const float most = accel * std::fmin(dt, 0.05f);
    if (size > most) {
        dx *= most / size;
        dy *= most / size;
    }
    out[0] = vel[0] + dx;
    out[1] = vel[1] + dy;
    return true;
}

// --- Who ------------------------------------------------------------------------------------------
struct Foe {
    uint64_t id = 0;
    float feet[3] = {};
    bool boss = false;
};

// The enemy under the landing: the smallest miss within `pull`, the last one kept unless another
// is kStickCm nearer. Under the feet, or at most 60 cm over them once down among them. -1 none.
inline int PickTarget(const Settings& s, const float at[3], const float vel[3], const Foe* foes,
                      int n, uint64_t last, float* miss) {
    int best = -1, held = -1;
    float bestMiss = 0.0f, heldMiss = 0.0f;
    for (int i = 0; i < n; ++i) {
        if (!foes[i].id || foes[i].boss || foes[i].feet[2] > at[2] + 60.0f) continue;
        const float m = MissOf(at, vel, foes[i].feet);
        if (!(m <= s.pull)) continue;
        if (foes[i].id == last) {
            held = i;
            heldMiss = m;
        }
        if (best < 0 || m < bestMiss) {
            best = i;
            bestMiss = m;
        }
    }
    if (held >= 0 && heldMiss <= bestMiss + kStickCm) {
        best = held;
        bestMiss = heldMiss;
    }
    if (miss) *miss = bestMiss;
    return best;
}

// --- The flight ----------------------------------------------------------------------------------
struct Image {
    uint64_t now = 0;
    float dt = 0.0f;         // s since the last image
    bool airborne = false;   // off the ground, and not on the horse
    bool armed = false;      // the tanto in the hand, alive, no move of the game's
    float at[3] = {};        // the feet, world
};

enum class Act : uint8_t {
    None,
    Follow,  // a target under the landing: pull toward him
    Ask,     // and the game is asked (a no changes nothing yet)
    Strike,  // the contact: the last ask, then the mod's killing hit
};

struct Decision {
    Act act = Act::None;
    int foe = -1;           // index into the foes given
    bool first = false;     // this target is new (a buzz)
    float miss = 0.0f;      // cm, MissOf
    float flat = 0.0f;      // cm on the flat now
    float over = 0.0f;      // cm the feet are over his
    float fallen = 0.0f;    // cm from the top of the flight to his feet's height
    const char* why = "";   // why not (None)
};

class Flight {
public:
    Decision Update(const Settings& s, const Image& in, const Foe* foes, int n) {
        Track(in);
        Decision d;
        if (!s.on || !s.land) return Not(d, "off");
        if (!Flying(in.now)) return Not(d, "on the ground");
        if (!in.armed) return Not(d, "the tanto is not in the hand, or a game move or Mushin has the body");
        if (spent_) return Not(d, "one kill a flight");
        // Going up, or hanging: not yet. Just landed counts: that fall is over.
        if (in.airborne && !(vel_[2] <= kFalling)) return Not(d, "not falling");
        d.foe = PickTarget(s, in.at, vel_, foes, n, target_, &d.miss);
        if (d.foe < 0) return Not(d, "no enemy under the landing");
        const Foe& f = foes[d.foe];
        d.first = target_ != f.id;
        target_ = f.id;
        d.flat = std::hypot(in.at[0] - f.feet[0], in.at[1] - f.feet[1]);
        d.over = in.at[2] - f.feet[2];
        d.fallen = top_ - f.feet[2];
        const bool fell = d.fallen >= s.drop;
        if (fell && d.flat <= s.reach && d.over <= s.above) {
            d.act = Act::Strike;
        } else if (!in.airborne) {
            return Not(d, fell ? "landed beside him" : "no drop onto him");
        } else if (fell && d.over <= s.early && d.miss <= s.reach && asks_ + 1 < kMostAsks &&
                   (askedAt_ == 0 || in.now - askedAt_ >= kAskEveryMs)) {
            d.act = Act::Ask;
        } else {
            d.act = Act::Follow;
        }
        return d;
    }

    void NoteAsk(uint64_t now) {
        ++asks_;
        askedAt_ = now;
    }
    bool MayAsk() const { return asks_ < kMostAsks; }
    // The kill was made (the game's move, the mod's hit, or a stab): nothing more this flight.
    void Spend() { spent_ = true; }

    // Off the ground now, for a stab: in the air, `over` cm above him.
    bool StabCounts(const Settings& s, float over) const {
        return s.on && s.stab && airborne_ && !spent_ && over >= kStabOver;
    }
    bool airborne() const { return airborne_; }
    bool spent() const { return spent_; }
    // Worth looking for enemies: in the air, or just down.
    bool Near(uint64_t now) const { return Flying(now); }
    const float* velocity() const { return vel_; }
    float top() const { return top_; }
    int asks() const { return asks_; }

private:
    bool Flying(uint64_t now) const {
        return airborne_ || (landedAt_ != 0 && now - landedAt_ <= kLandedMs);
    }
    void Track(const Image& in) {
        if (in.airborne && !airborne_) {
            *this = Flight{};
            top_ = in.at[2];
        } else if (!in.airborne && airborne_) {
            landedAt_ = in.now;
        }
        if (known_ && in.dt > 1.0e-4f && in.dt < 0.2f) {
            for (int k = 0; k < 3; ++k) {
                const float raw = (in.at[k] - was_[k]) / in.dt;
                vel_[k] = moving_ ? 0.5f * (vel_[k] + raw) : raw;
            }
            moving_ = true;
        }
        for (int k = 0; k < 3; ++k) was_[k] = in.at[k];
        known_ = true;
        airborne_ = in.airborne;
        if (in.airborne && in.at[2] > top_) top_ = in.at[2];
    }
    Decision Not(Decision d, const char* why) {
        d.act = Act::None;
        d.why = why;
        target_ = 0;
        return d;
    }

    bool airborne_ = false, known_ = false, moving_ = false, spent_ = false;
    uint64_t landedAt_ = 0, askedAt_ = 0, target_ = 0;
    int asks_ = 0;
    float top_ = 0.0f;
    float was_[3] = {}, vel_[3] = {};
};

// --- Between the camera update (decides) and the jump's flight (BigJumpGame.cpp OnAir) ------------
struct Shared {
    std::atomic<uint64_t> steerAt{0};  // GetTickCount64 of the last Follow, 0 none
    std::atomic<float> x{0.0f}, y{0.0f}, z{0.0f}, accel{0.0f};
    std::atomic<uint64_t> killAt{0};   // of the last kill from the air
};
inline Shared& Live() {
    static Shared s;
    return s;
}
// No fall damage now: a kill from the air was just made (whatever jump.txt says of falls).
inline bool LandsSafe(uint64_t now) {
    const uint64_t at = Live().killAt.load(std::memory_order_relaxed);
    return at != 0 && now - at <= kSafeMs;
}
inline bool Steering(uint64_t now, float feet[3], float* accel) {
    Shared& s = Live();
    const uint64_t at = s.steerAt.load(std::memory_order_acquire);
    if (at == 0 || now - at > kSteerFreshMs) return false;
    feet[0] = s.x.load(std::memory_order_relaxed);
    feet[1] = s.y.load(std::memory_order_relaxed);
    feet[2] = s.z.load(std::memory_order_relaxed);
    *accel = s.accel.load(std::memory_order_relaxed);
    return true;
}

}  // namespace tsv::airassassin
