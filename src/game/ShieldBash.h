#pragma once

// The shield bash (2026-12-16, the owner in the headset: "Add shield bash so that it works like
// a weapon: you can swing into sword strikes to counter them, but you can also swing into the
// enemy to bump them, basically a shield bash, and send them flying if you want to. If you swing
// normally it just hits them. If you swing super hard, it hits them and sends them flying.")
//
// A shield taken from a dead enemy and held in a hand (ForeignWeapon.h MakeShield, HoldShield)
// only guarded (ShieldGuard.h). Now it is a weapon too, three ways:
//   COUNTER  Swung INTO an enemy's strike it parries, as before (BlockHit.cpp MeetArms: its guard
//            meets the attack moving into it at hand_to_hand.txt's soft speed or more, soft or
//            perfect; blade::Against). Now the attacker RECOILS too (RealHit.cpp ShieldCounter):
//            the game's Stumble away from the player (a boss: a stagger), as a blade's parry
//            makes him recoil. Held still it blocks, as before, and nobody recoils. The counter is
//            the block itself: the attack cooldown after a block (BlockCooldown.h) never holds it
//            (CounterWhyNot asks nothing of it).
//   BUMP     Its face driven into an enemy's body at `hit` cm/s or more (the push: its speed
//            toward him, against the player's root, plus `run` x the body's own speed on the
//            ground: a run into him with the shield forward bashes too; RUN below): a HIT.
//            `damage` of the katana's hit, his guard worn by kHitWear of its points (a bump that
//            leaves too little breaks it, the game's guard break), and the game's Stumble along
//            the push (a boss: a stagger).
//   LAUNCH   At `launch` cm/s or more: a HIT that SENDS HIM FLYING, by his rank as the parry kick
//            (ParryKick.h EffectFor): a normal enemy the game's knock-down (a Throw along the
//            push; his Stun if the game refuses it) and the mod's launch along the shield's
//            motion (RoomMove.h Launch); an elite his guard broken, his Break and half the
//            launch; a boss a stagger. How far: the push's impulse, the push times the shield's
//            mass (the tall shield 2.2, the round 1.3, the buckler 0.6; ForeignWeapon.h) against
//            the tall shield's at kImpulseRef cm/s (Impulse; 2026-12-18: no longer at `launch`, so
//            a low `launch` sends far no more than a high one), times `force`. ragdoll.txt `live` adds a
//            moment of the mod's ragdoll over it, as a head punch's (LiveRagdoll.h).
// Only the face drives a bash (FaceInto): its motion within kConeDeg of its outer face (its -Y;
// its +Y is the handle's side), and what it met not behind it. A rim or the back leading is none.
// A bash within block_cooldown ms after a block is held (RealHit.cpp BluntTarget, as a fist's):
// no damage, no bump, and nobody more in that stroke (Stroke); the next stroke lands.
//
// enemy_weapons.txt's words (read live; EnemyWeaponProbe.h ParseSwitch), with its `take`:
//   shield_bash_hit <cm/s>      the slowest push that bumps (150; 20 to 2000)
//   shield_bash_launch <cm/s>   the slowest that sends flying (200; 20 to 3000; at or below
//                               shield_bash_hit every bash sends flying)
//   shield_bash_run <x>         how much of the body's own speed counts (1; 0 to 3; 0: the
//                               hand's motion alone, as before 2026-12-18)
//   shield_bash_force <x>       how hard it sends them (1; 0 to 5; 0: a hard hit, no flight)
//   shield_bash_damage <x>      its damage, of the katana's hit (0.1; 0 to 3)
//   noshield_bash               the shield guards only: no recoil, no bash
//   shield_brace_push <cm>      how far an enemy's bash met by the held shield's face shoves the
//                               player back (40; 0 to 150; ShieldBrace.h)
//   noshield_brace              a held shield's face does not brace against enemies' bashes
//
// RUN (2026-12-18, the owner: "Hard shield bash should happen easily when running to send enemies
// flying and the threshold to launch an enemy is too high we need to lower it to make it easy and
// then tune it up"): the live log of 09:32 had three bashes at 227, 376 and 535 cm/s that only
// bumped (launch then 700), and the push left the player's own run out. Now the body's motion on
// the ground (the root's: the stick, room-scale steps, the arm-swing sprint; the game's run is 270 to
// 550 cm/s) counts `run` times, so a run with the shield forward launches at the default 200.
// No game or Windows code here (shield_bash_selftest).

#include <cmath>
#include <cstdint>
#include <cstdio>

namespace tsv::shieldbash {

inline constexpr float kHitDefault = 150.0f;     // cm/s, the owner's "normal swing"
// cm/s, the owner's "super hard": 700 from 2026-12-17 (bout 369's swings met people at 213 to 989),
// 200 from 2026-12-18 (the owner: "lower it to make it easy and then tune it up"; with the run
// counted, a run into him launches).
inline constexpr float kLaunchDefault = 200.0f;
inline constexpr float kRunDefault = 1.0f;       // of the body's speed on the ground
inline constexpr float kMostRun = 3.0f;
// cm/s: a body faster than this on the ground is no run (a teleport, a load, a horse, a dash's
// pull): its speed does not count.
inline constexpr float kMostBody = 1000.0f;
inline constexpr float kForceDefault = 1.0f;
inline constexpr float kDamageDefault = 0.1f;    // of the katana's hit
inline constexpr float kSlowest = 20.0f;         // cm/s: the least either word takes
inline constexpr float kMostHit = 2000.0f;
inline constexpr float kMostLaunch = 3000.0f;
inline constexpr float kMostForce = 5.0f;
inline constexpr float kMostDamage = 3.0f;

struct Config {
    bool on = true;                 // noshield_bash: false
    float hit = kHitDefault;        // shield_bash_hit
    float launch = kLaunchDefault;  // shield_bash_launch
    float force = kForceDefault;    // shield_bash_force
    float damage = kDamageDefault;  // shield_bash_damage
    float run = kRunDefault;        // shield_bash_run
    bool brace = true;              // noshield_brace: false (ShieldBrace.h)
    float bracePush = 40.0f;        // shield_brace_push, cm (ShieldBrace.h kPushDefault)
    bool operator==(const Config&) const = default;
};

inline float Clamp(float v, float low, float high, float fallback) {
    if (!std::isfinite(v)) return fallback;
    return v < low ? low : (v > high ? high : v);
}

// Its numbers within their ranges; a launch speed below the bump's is the bump's (every bash
// sends flying).
inline Config Valid(const Config& c) {
    Config v = c;
    v.hit = Clamp(c.hit, kSlowest, kMostHit, kHitDefault);
    v.launch = Clamp(c.launch, kSlowest, kMostLaunch, kLaunchDefault);
    if (v.launch < v.hit) v.launch = v.hit;
    v.force = Clamp(c.force, 0.0f, kMostForce, kForceDefault);
    v.damage = Clamp(c.damage, 0.0f, kMostDamage, kDamageDefault);
    v.run = Clamp(c.run, 0.0f, kMostRun, kRunDefault);
    v.bracePush = Clamp(c.bracePush, 0.0f, 150.0f, 40.0f);
    return v;
}

// The body's share of a bash's motion (cm/s, world): its motion on the ground (`body`, the root's;
// its height left out, so a fall or a jump is no bash) times `run`, or nothing when it is faster
// than kMostBody or not a number. Returns the share's speed.
inline float BodyShare(const float body[3], float run, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    if (!body) return 0.0f;
    const float flat = std::sqrt(body[0] * body[0] + body[1] * body[1]);
    const float r = Clamp(run, 0.0f, kMostRun, kRunDefault);
    if (!(std::isfinite(flat) && flat <= kMostBody) || !(r > 0.0f)) return 0.0f;
    out[0] = body[0] * r;
    out[1] = body[1] * r;
    return flat * r;
}

// One line for the log.
inline int Describe(const Config& c, char* out, size_t size) {
    if (!c.on) {
        return std::snprintf(out, size, "noshield_bash: a held shield guards only (no recoil, no bash)");
    }
    const Config v = Valid(c);
    char brace[128];
    if (v.brace) {
        std::snprintf(brace, sizeof(brace),
                      "; its face toward an enemy's bash or kick blocks it, the player shoved back %.0f cm "
                      "(shield_brace_push)",
                      v.bracePush);
    } else {
        std::snprintf(brace, sizeof(brace), "; noshield_brace: enemies' bashes are not braced");
    }
    return std::snprintf(out, size,
                         "a held shield bashes: its face driven into an enemy at %.0f cm/s bumps him "
                         "(shield_bash_hit), at %.0f sends him flying (shield_bash_launch, force x%.2f), "
                         "the body's own run counted x%.2f (shield_bash_run), x%.2f of the katana's hit "
                         "(shield_bash_damage); swung into a strike it counters (he recoils)%s",
                         v.hit, v.launch, v.force, v.run, v.damage, brace);
}

// --- The grade ---------------------------------------------------------------------------------

enum class Grade : uint8_t { None, Hit, Launch };

inline const char* GradeName(Grade g) {
    switch (g) {
        case Grade::None: return "none";
        case Grade::Hit: return "a BUMP";
        case Grade::Launch: return "a LAUNCH";
    }
    return "?";
}

// What a push of the face (cm/s along it) does: below `hit` nothing, from `launch` it sends him
// flying, between them a bump.
inline Grade GradeOf(float push, const Config& c) {
    if (!c.on || !std::isfinite(push)) return Grade::None;
    const Config v = Valid(c);
    if (push < v.hit) return Grade::None;
    return push >= v.launch ? Grade::Launch : Grade::Hit;
}

// --- Its face ----------------------------------------------------------------------------------

// Its face in its own frame (cm, CollisionLayer.h ShieldFace): along its long axis (Z) from `low`
// to `high`, its middle at `mid`, `across` each way of it along its X.
struct Face {
    float low = 0.0f;
    float high = 0.0f;
    float mid = 0.0f;
    float across = 0.0f;
};

inline constexpr int kFacePoints = 5;

// Its points in its own frame: its middle, its rims across at the middle (-X, then +X), its low
// end and its high end. Rays follow each (RealHit.cpp ShieldBashUpdate).
inline void FaceLocal(const Face& f, float out[kFacePoints][3]) {
    const float p[kFacePoints][3] = {{0.0f, 0.0f, f.mid},   {-f.across, 0.0f, f.mid}, {f.across, 0.0f, f.mid},
                                     {0.0f, 0.0f, f.low},   {0.0f, 0.0f, f.high}};
    for (int i = 0; i < kFacePoints; ++i) {
        for (int k = 0; k < 3; ++k) out[i][k] = p[i][k];
    }
}

// A point of its own frame in the world, `frame` its world matrix (rows X, Y, Z, then its place;
// as NativeDraw.h ToModel).
inline void ToWorld(const float local[3], const float frame[16], float out[3]) {
    for (int k = 0; k < 3; ++k) {
        out[k] = frame[12 + k] + local[0] * frame[k] + local[1] * frame[4 + k] + local[2] * frame[8 + k];
    }
}

// Its outer face's way in the world (unit): its -Y (ForeignWeapon.h: its +Y is its inner side,
// the handle's). False when the frame gives none.
inline bool OuterFace(const float frame[16], float out[3]) {
    const float y[3] = {frame[4], frame[5], frame[6]};
    const float len = std::sqrt(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    if (!(std::isfinite(len) && len > 0.5f)) return false;
    for (int k = 0; k < 3; ++k) out[k] = -y[k] / len;
    return true;
}

// --- The face-toward-target test ---------------------------------------------------------------

inline constexpr float kConeDeg = 60.0f;  // its motion within this of its outer face
inline constexpr float kBehind = 8.0f;    // cm: a point met this far behind its face still counts
                                          // (its rim is 3 cm thick, CollisionLayer.h kShieldRim)
inline constexpr float kStill = 1.0f;     // cm/s: slower is not moving

struct Facing {
    bool ok = false;
    float speed = 0.0f;   // cm/s, the point's
    float push = 0.0f;    // cm/s along its outer face (below 0: the back leads)
    float off = 180.0f;   // degrees between its motion and its outer face
    float ahead = 0.0f;   // cm the point met is in front of its face (below 0: behind it)
    const char* why = "";  // when not ok, a literal
};

// Whether its face drives into what a ray met at `at` (null: not asked): `normal` its outer face
// (OuterFace), `velocity` the point's motion (cm/s, with the body's share: BodyShare), `centre` its
// middle now.
inline Facing FaceInto(const float normal[3], const float velocity[3], const float centre[3], const float* at,
                       float coneDeg = kConeDeg) {
    Facing f;
    const float nl = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
    if (!(std::isfinite(nl) && nl > 0.5f)) {
        f.why = "its face is not known";
        return f;
    }
    const float n[3] = {normal[0] / nl, normal[1] / nl, normal[2] / nl};
    f.speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
    if (!(std::isfinite(f.speed) && f.speed > kStill)) {
        f.speed = std::isfinite(f.speed) ? f.speed : 0.0f;
        f.why = "it is not moving";
        return f;
    }
    f.push = velocity[0] * n[0] + velocity[1] * n[1] + velocity[2] * n[2];
    const float c = Clamp(f.push / f.speed, -1.0f, 1.0f, 0.0f);
    f.off = std::acos(c) * 57.2957795f;
    if (at) {
        f.ahead = (at[0] - centre[0]) * n[0] + (at[1] - centre[1]) * n[1] + (at[2] - centre[2]) * n[2];
        if (!std::isfinite(f.ahead)) f.ahead = 0.0f;
    }
    const float cone = Clamp(coneDeg, 0.0f, 180.0f, kConeDeg);
    if (!(f.off <= cone)) {
        f.why = f.off > 90.0f ? "its back leads, not its face" : "its rim leads, not its face";
        return f;
    }
    if (f.ahead < -kBehind) {
        f.why = "what it met is behind its face";
        return f;
    }
    f.ok = true;
    return f;
}

// The same for any part of the shield, by the person it meets (2026-12-17, the owner: "Shield bash
// threshold too high"; bout 369: eight meetings at 213 to 989 cm/s, seven of them refused because
// the held shield's face, as tuned to the hand, did not lead): what counts is the push toward him.
// `toward` from the player to the point met; only the ground's two axes, so a lift is no bash.
inline constexpr float kTowardConeDeg = 70.0f;
inline Facing PushToward(const float velocity[3], const float toward[3]) {
    Facing f;
    f.speed = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
    const float d = std::sqrt(toward[0] * toward[0] + toward[1] * toward[1]);
    if (!(std::isfinite(f.speed) && f.speed > kStill) || !(std::isfinite(d) && d > 1.0f)) {
        f.speed = std::isfinite(f.speed) ? f.speed : 0.0f;
        f.why = "it is not moving, or where he is is not known";
        return f;
    }
    f.push = (velocity[0] * toward[0] + velocity[1] * toward[1]) / d;
    f.off = std::acos(Clamp(f.push / f.speed, -1.0f, 1.0f, 0.0f)) * 57.2957795f;
    f.ok = f.off <= kTowardConeDeg;
    if (!f.ok) f.why = f.off > 90.0f ? "it was moving away from him" : "it only brushed past him";
    return f;
}

// --- A stroke ----------------------------------------------------------------------------------

// One drive of the face: it starts when the push reaches `hit` and ends once it falls below half
// of it. Each stroke has its own number and peak, and hits each person once (up to kMost). The
// people it hit stay hit until the next stroke starts, so a ray cast on the game's threads an
// image later (RayBatch.h) still sees them.
class Stroke {
public:
    static constexpr int kMost = 4;

    // `push`: the fastest push of its points this image (cm/s).
    void Update(float push, float hit) {
        const bool finite = std::isfinite(push) && std::isfinite(hit) && hit > 0.0f;
        fast_ = finite && push >= hit;
        if (fast_ && !live_) {
            live_ = true;
            ++number_;
            count_ = 0;
            peak_ = 0.0f;
            spent_ = false;
        }
        if (live_ && !(finite && push >= 0.5f * hit)) {
            live_ = false;
        }
        if (live_ && push > peak_) {
            peak_ = push;
        }
    }
    bool fast() const { return fast_; }
    bool live() const { return live_; }
    uint32_t number() const { return number_; }
    float peak() const { return peak_; }
    int hits() const { return count_; }
    bool spent() const { return spent_; }
    // Whether it may hit `target` (not yet in this stroke, and the stroke not spent).
    bool May(uint64_t target) const {
        if (target == 0 || spent_) return false;
        for (int i = 0; i < count_; ++i) {
            if (hit_[i] == target) return false;
        }
        return count_ < kMost;
    }
    // He was hit: it does not hit him again in this stroke.
    void Hit(uint64_t target) {
        if (target != 0 && count_ < kMost && May(target)) hit_[count_++] = target;
    }
    // It touched someone just after a block (the block cooldown held it): it hits nobody more
    // until the next stroke (as a blade's held stroke, Swing.h Spend).
    void Spend() { spent_ = true; }

private:
    bool fast_ = false;
    bool live_ = false;
    bool spent_ = false;
    uint32_t number_ = 0;
    float peak_ = 0.0f;
    int count_ = 0;
    uint64_t hit_[kMost] = {};
};

// --- What a launch does --------------------------------------------------------------------------

inline constexpr float kRefMass = 2.2f;          // the tall shield's (ForeignWeapon.h kClasses)
// cm/s: the push of impulse 1 with the tall shield (the launch's old 450; 2026-12-18: fixed, not
// shield_bash_launch, so the flight stays bounded however low the launch is set).
inline constexpr float kImpulseRef = 450.0f;
inline constexpr float kLeastImpulse = 0.5f;     // 2 m: a launch is always a clear flight
inline constexpr float kMostImpulse = 2.0f;      // 8 m at force 1
inline constexpr float kLaunchCm = 400.0f;       // at impulse 1: the parry kick's 4 m (ParryKick.h)
inline constexpr float kMostLaunchCm = 1000.0f;
inline constexpr float kLaunchSeconds = 0.5f;    // the parry kick's launch_time
inline constexpr float kThrowAtRef = 600.0f;     // cm/s of the game's Throw at impulse 1
inline constexpr float kThrowLeast = 300.0f;     // the game's lightest tagged throw (KnockDown.h)
inline constexpr float kThrowMost = 1500.0f;     // its explosions'
inline constexpr float kThrowLiftLeast = 200.0f;
inline constexpr float kThrowLiftMost = 300.0f;
inline constexpr float kHitWear = 0.25f;         // a bump wears this share of his guard's points

// The push's impulse against the tall shield's at kImpulseRef (1): the push times the shield's
// mass. Held between kLeastImpulse and kMostImpulse; a mass not known is the tall shield's.
inline float Impulse(float push, float mass, const Config&) {
    const float m = std::isfinite(mass) && mass > 0.0f ? mass : kRefMass;
    const float p = std::isfinite(push) && push > 0.0f ? push : 0.0f;
    return Clamp(p * m / (kImpulseRef * kRefMass), kLeastImpulse, kMostImpulse, 1.0f);
}

// How far the mod's launch pushes him (cm): kLaunchCm at impulse 1, times `force`.
inline float LaunchDistance(float impulse, const Config& c) {
    const Config v = Valid(c);
    return Clamp(kLaunchCm * v.force * impulse, 0.0f, kMostLaunchCm, 0.0f);
}

// The game's Throw (the knock-down) along the push: its speed (cm/s; 0 with force 0: no throw)
// and its lift (cm/s up).
inline float ThrowSpeed(float impulse, const Config& c) {
    const Config v = Valid(c);
    if (!(v.force > 0.0f)) return 0.0f;
    return Clamp(kThrowAtRef * v.force * impulse, kThrowLeast, kThrowMost, kThrowLeast);
}
inline float ThrowLift(float impulse) {
    return Clamp(kThrowLiftLeast + (kThrowLiftMost - kThrowLiftLeast) * (impulse - 1.0f), kThrowLiftLeast,
                 kThrowLiftMost, kThrowLiftLeast);
}

inline constexpr float kFlatShare = 0.3f;  // of its motion on the ground, for its own way

// The way he is sent (unit, on the ground): the shield's motion, when at least kFlatShare of it is
// on the ground; else (a bash straight up or down) from the player to him. False if neither.
inline bool LaunchWay(const float velocity[3], const float fromPlayer[2], float out[2]) {
    const auto unit = [&](float x, float y) {
        const float len = std::sqrt(x * x + y * y);
        if (!(std::isfinite(len) && len > 1e-3f)) return false;
        out[0] = x / len;
        out[1] = y / len;
        return true;
    };
    if (velocity) {
        const float all = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1] + velocity[2] * velocity[2]);
        const float flat = std::sqrt(velocity[0] * velocity[0] + velocity[1] * velocity[1]);
        if (std::isfinite(all) && all > kStill && flat >= kFlatShare * all && unit(velocity[0], velocity[1])) {
            return true;
        }
    }
    return fromPlayer && unit(fromPlayer[0], fromPlayer[1]);
}

// --- The counter ---------------------------------------------------------------------------------

inline constexpr uint64_t kCounterAgeMs = 250;  // the shield's parry is answered within this

// Whether the shield's parry (blockhit::LastShieldParry: the mod met an attack with a held shield
// swung into it, soft or perfect) makes the attacker recoil now. Null if it does, else why not (a
// literal). `on`: the bash's config; `busy`: Jin down or in a game's move; `ageMs` since the
// parry. The block cooldown is not asked: the counter is that block.
inline const char* CounterWhyNot(bool on, bool busy, bool parry, uint64_t ageMs) {
    if (!on) return "noshield_bash";
    if (!parry) return "a block held still (no counter)";
    if (busy) return "Jin is down or in a game's move";
    if (ageMs > kCounterAgeMs) return "too long ago";
    return nullptr;
}

// --- The line every 10 s ---------------------------------------------------------------------------

inline constexpr uint64_t kEveryMs = 10000;

class Tally {
public:
    int bumps = 0;
    int launches = 0;
    int counters = 0;
    int held = 0;  // held by the block cooldown
    int edge = 0;  // a person met with its rim or back, not its face
    int Total() const { return bumps + launches + counters + held + edge; }
    // Due at `now` (ms): kEveryMs since the last line, and something to say. The first call starts
    // the clock.
    bool Due(uint64_t now) {
        if (!started_) {
            started_ = true;
            since_ = now;
            return false;
        }
        return Total() > 0 && now >= since_ && now - since_ >= kEveryMs;
    }
    void Clear(uint64_t now) {
        bumps = launches = counters = held = edge = 0;
        since_ = now;
    }

private:
    bool started_ = false;
    uint64_t since_ = 0;
};

}  // namespace tsv::shieldbash
