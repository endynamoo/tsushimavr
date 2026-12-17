#pragma once

// The Shura realm's look (Shuradō: Kanashibari, game/Kanashibari.h): while the realm is open the
// whole world goes to black ink and only the bound enemies stay, glowing red, with red crows
// circling, red leaves falling and red smoke drifting round them. The owner, 2026-12-16 (headset):
// "the entire world should go BLACK except the enemies stay RED, and we can add effects as we go to
// make it look like a realm from which the onryō came" ... "Red leaves and crows swarm around the
// realm you made, to really show that it took everybody somewhere else. And red smoke to give it
// contrast against the black."
//
// How it is drawn (render/Realm.cpp, shaders/realm.hlsl), in the headset over each eye's image
// (real or made: FgOverlayHold.h holds it as the other overlays) and in the window:
//   1. Each bound enemy is marked in a stencil of the eye's size by capsules round his limbs (his
//      joints, found by the names of Jin's own: BodyCaps), each enemy his own number; the
//      onryō's own forearms and blade are marked too (the dims).
//   2. The rest (stencil 0) is graded toward a deep red-black: the image times (1 - dark) and a
//      red-grey tint (`grade`), darker at the edges where the ink bleeds in (`edge`), drifting
//      slowly. The owner, 2026-12-16 11:45: "The world is too black - maybe just make the SUN black
//      instead": dark 0.55 (was 0.92), and the sun an eclipse (6).
//   6. The sun (or the moon, at night) a black disc with a thin red corona, where the game's sun is
//      (its direction, CameraProbe.cpp SunToward), only over the sky when the game's depth is known.
//   3. Each enemy's mark: where the game's depth there is the enemy's own (within his capsules'
//      depth), the image is pushed to red and a little red light added; elsewhere in the mark
//      (the ground seen past his arm) inked as the rest. Without the game's depth the whole mark
//      is red.
//   4. The onryō's own hands and blade are dimmed, not inked (comfort: one's own body stays seen).
//   5. The crows, leaves and smoke: small sprites drawn where no enemy is marked (they are behind
//      the ring of bound enemies), red, alpha blended.
// A dual-source blend (out = add + image * mul) does 2 to 4 without reading the image: so it is the
// same over a real or a made frame, a reprojected or a sharpened one.
//
// Comfort: it fades in over 200 ms and out over 400 ms (smoothed), nothing flashes, the glow
// breathes slowly (a 0.25 Hz swell of a tenth), the edge ink drifts slowly, and it is fixed in the
// world (the sprites, the marks) or to the view (the ink), never swimming between the two.
//
// Hooks for more realm effects later (the owner: "we can add effects as we go"): Kind (a new
// sprite kind is a new case in realm.hlsl's Shape and a spawner here), Scene::edge (the ink bleed),
// and the realm's sound (a low drone: not made yet).
//
// Sumigakure's ink cloak (game/Sumigakure.h, 2026-12-16) draws with this painter too: only the
// onryō's own (step 4) with Look::inkEdge's black rim and mottle, the ink at the view's edges
// (`dark` 0, `edge`; with `edge` 0 too Realm.cpp skips step 2) and wisps of black smoke.
//
// Pure: no Windows or D3D12 code (tests/kanashibari_selftest.cpp).

#include <cmath>
#include <cstdint>
#include <cstring>

#include "render/SparkMath.h"

namespace tsv::realm {

inline constexpr float kPi = 3.14159265f;
inline constexpr int kMostBodies = 16;    // bound enemies drawn (kanashibari's kMostBound)
inline constexpr int kBodyCaps = 11;      // capsules round one body
inline constexpr int kMostDims = 6;       // the onryō's own: two forearms, two hands, two blades
inline constexpr int kMostCaps = kMostBodies * kBodyCaps + kMostDims;
inline constexpr int kDimBody = kMostBodies;  // the dims' body number
inline constexpr int kMostCrows = 32;
inline constexpr int kMostLeaves = 96;
inline constexpr int kSmokePuffs = 24;
inline constexpr int kMostParticles = kMostCrows + kMostLeaves + kSmokePuffs;
inline constexpr uint32_t kInMs = 200;    // the fade in
inline constexpr uint32_t kOutMs = 400;   // and out
inline constexpr uint32_t kDyingMs = 700; // a killed enemy's red fades over this
inline constexpr float kDepthSlackCm = 45.0f;  // an enemy's own depth: his capsules' +- this
inline constexpr float kDimFarCm = 160.0f;     // the onryō's own: nearer than this
inline constexpr float kTimeWrap = 600.0f;     // s: the shader's time wraps (its sines' precision)
inline constexpr float kSunDeg = 3.0f;         // the black sun's radius (the real one's is 0.27 deg)
inline constexpr float kSunQuad = 2.6f;        // its sprite's half size, in its radii (the corona)

// --- The fade -----------------------------------------------------------------------------------

inline float Clamp01(float v) { return v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }
inline float Smooth(float t) {
    t = Clamp01(t);
    return t * t * (3.0f - 2.0f * t);
}

// The realm's weight at `now` (0 .. 1, smoothed): in over `inMs` from `openAt`; from `closeAt`
// (0: still open) out over `outMs` from wherever it had got to; at once after a hard close (`cut`:
// a load, a cutscene, a menu). `openAt` 0: never opened.
inline float Weight(uint64_t openAt, uint64_t closeAt, bool cut, uint64_t now, uint32_t inMs = kInMs,
                    uint32_t outMs = kOutMs) {
    if (!openAt || now < openAt) return 0.0f;
    const auto in = [&](uint64_t t) {
        return inMs ? Clamp01(static_cast<float>(t - openAt) / static_cast<float>(inMs)) : 1.0f;
    };
    if (!closeAt || closeAt < openAt) return Smooth(in(now));
    if (cut) return 0.0f;
    const float from = in(closeAt);
    if (now <= closeAt) return Smooth(from);
    const float out = outMs ? Clamp01(1.0f - static_cast<float>(now - closeAt) / static_cast<float>(outMs)) : 0.0f;
    return Smooth(from * out);
}

// A killed enemy's red, `sinceMs` after his death: it fades out over kDyingMs.
inline float DyingWeight(uint64_t sinceMs) {
    return Smooth(1.0f - static_cast<float>(sinceMs) / static_cast<float>(kDyingMs));
}

// --- The bodies ---------------------------------------------------------------------------------

// A body's joints by role, found in any rig by the names of Jin's own (BONE-MAP.md): hips 3, neck
// 12, head 18; the arms 499 -> 505 -> 513 and 546 -> 553 -> 561 (upper arm, forearm at the elbow,
// wrist); the legs 595 -> 596 -> 597 and 616 -> 617 -> 618 (thigh at the hip, knee, ankle).
enum Joint : int {
    Hips, Neck, Head, LUpper, LElbow, LWrist, RUpper, RElbow, RWrist, LThigh, LKnee, LAnkle, RThigh, RKnee,
    RAnkle, kJoints
};
inline constexpr int kJinJoint[kJoints] = {3, 12, 18, 499, 505, 513, 546, 553, 561, 595, 596, 597, 616, 617, 618};

struct Body {
    float joint[kJoints][3] = {};
    bool known[kJoints] = {};
    float feet[3] = {};       // his place (the game's, cm)
    bool feetKnown = false;
    float weight = 1.0f;      // 1 bound; fading after his death
};

struct Cap {
    float a[3] = {};
    float b[3] = {};
    float r = 0.0f;  // cm; 0: none
    int body = 0;
};

// The capsule radii (cm) round an enemy's limbs: a little over the body, so armour and a helmet
// are in it (the game's depth cuts the mark to his own pixels: Realm.cpp).
inline constexpr float kTorsoR = 24.0f, kHeadR = 15.0f, kPelvisR = 17.0f, kUpperArmR = 10.0f,
                       kForearmR = 9.0f, kThighR = 12.0f, kShinR = 10.0f, kWholeR = 26.0f;

inline bool Finite3(const float v[3]) { return std::isfinite(v[0] + v[1] + v[2]); }

// `from` + (`to` - `from`) * `k`.
inline void Along(const float from[3], const float to[3], float k, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = from[i] + (to[i] - from[i]) * k;
}

// One body's capsules into `out` (room for kBodyCaps), numbered `body`; how many. Each limb only
// when both its joints are known; with no limbs at all, one capsule from his feet to his hips.
inline int BodyCaps(const Body& b, int body, Cap* out) {
    int n = 0;
    const auto put = [&](const float a[3], const float c[3], float r) {
        if (n >= kBodyCaps || !Finite3(a) || !Finite3(c)) return;
        Cap& k = out[n++];
        std::memcpy(k.a, a, sizeof(k.a));
        std::memcpy(k.b, c, sizeof(k.b));
        k.r = r;
        k.body = body;
    };
    const auto limb = [&](Joint a, Joint c, float r, float extend) {
        if (!b.known[a] || !b.known[c]) return false;
        float end[3];
        Along(b.joint[a], b.joint[c], 1.0f + extend, end);
        put(b.joint[a], end, r);
        return true;
    };
    if (!limb(Hips, Neck, kTorsoR, 0.0f)) return 0;
    if (!limb(Neck, Head, kHeadR, 0.9f)) {
        // No head joint: over the neck by a head's height.
        const float top[3] = {b.joint[Neck][0], b.joint[Neck][1], b.joint[Neck][2] + 25.0f};
        put(b.joint[Neck], top, kHeadR);
    }
    int limbs = 0;
    limbs += limb(LUpper, LElbow, kUpperArmR, 0.0f);
    limbs += limb(LElbow, LWrist, kForearmR, 0.45f);  // the hand past the wrist
    limbs += limb(RUpper, RElbow, kUpperArmR, 0.0f);
    limbs += limb(RElbow, RWrist, kForearmR, 0.45f);
    limbs += limb(LThigh, RThigh, kPelvisR, 0.0f);
    limbs += limb(LThigh, LKnee, kThighR, 0.0f);
    limbs += limb(LKnee, LAnkle, kShinR, 0.2f);       // the foot below the ankle
    limbs += limb(RThigh, RKnee, kThighR, 0.0f);
    limbs += limb(RKnee, RAnkle, kShinR, 0.2f);
    if (limbs == 0 && b.feetKnown) put(b.feet, b.joint[Hips], kWholeR);
    return n;
}

// --- The sprites --------------------------------------------------------------------------------

enum class Kind : int { Crow = 0, Leaf = 1, Smoke = 2 };

struct Particle {
    float at[3] = {};
    float dir[3] = {};   // which way it heads (a crow), or its face's turn (a leaf); world
    float size = 0.0f;   // cm: half its width
    Kind kind = Kind::Crow;
    float flap = 0.0f;   // a crow's wingbeat (0 .. 1), a leaf's tumble (0 .. 1)
    float alpha = 0.0f;  // 0: not shown
};

// A number in [0, 1) for `i` and `salt`, the same on every machine (an integer hash).
inline float Hash01(uint32_t i, uint32_t salt) {
    uint32_t h = i * 0x9E3779B1u ^ (salt + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h >> 8) / 16777216.0f;
}

// The sky (2026-12-16 16:00, the owner: "Kanashibari effects should be in the sky, and the small dome
// should be like 10 times bigger"): every distance of the sprites' realm is `scale` (kana_radius_scale,
// 10) times the first one's, the crows fly round `crowCm` up (kana_crow_height, 40 m), the leaves
// fall from `skyCm` (kana_sky_height, 30 m) and the smoke drifts up there as long wisps; only the
// smoke at the bound's feet stays on the ground. Far things are drawn larger (a crow 100 m off at
// its real size would be a pixel): sizes grow as scale^0.6, a leaf's with its distance out.
struct Sky {
    float scale = 10.0f;     // kana_radius_scale
    float skyCm = 3000.0f;   // kana_sky_height
    float crowCm = 4000.0f;  // kana_crow_height
};
inline float Grow(float scale) { return scale > 1.0f ? std::pow(scale, 0.6f) : 1.0f; }

// The crows: a loose swarm circling 5 to 15 m times `scale` from the realm's middle, round
// `crowCm` up (0.62 to 1.5 of it), most of them one way round, banking in and out and bobbing,
// each flapping at its own beat. As the realm closes they fly off outwards (`scatter` 0 .. 1).
inline constexpr float kCrowNearCm = 500.0f, kCrowFarCm = 1500.0f;
inline void Crow(int i, const float center[3], float t, float scatter, const Sky& sky, Particle* p) {
    const uint32_t k = static_cast<uint32_t>(i);
    const float scale = sky.scale > 0.1f ? sky.scale : 0.1f;
    const float r0 = (kCrowNearCm + (kCrowFarCm - kCrowNearCm) * Hash01(k, 1)) * scale;
    const float up = sky.crowCm * (0.62f + 0.88f * Hash01(k, 2));
    const float speed = (650.0f + 450.0f * Hash01(k, 3)) * std::pow(scale, 0.4f);  // cm/s
    const float way = Hash01(k, 4) < 0.8f ? 1.0f : -1.0f;
    const float w = way * speed / r0;                      // rad/s
    const float a = 2.0f * kPi * Hash01(k, 5) + w * t;
    const float wobble = 1.0f + 0.12f * std::sin(0.7f * t + 2.0f * kPi * Hash01(k, 6));
    const float r = r0 * wobble + scatter * scatter * 1800.0f * scale;
    p->at[0] = center[0] + r * std::cos(a);
    p->at[1] = center[1] + r * std::sin(a);
    p->at[2] = center[2] + up + 80.0f * Grow(scale) * std::sin(1.3f * t + 2.0f * kPi * Hash01(k, 7)) +
               scatter * 500.0f * scale;
    p->dir[0] = -std::sin(a) * way + scatter * std::cos(a);
    p->dir[1] = std::cos(a) * way + scatter * std::sin(a);
    p->dir[2] = 0.1f * std::cos(1.3f * t + 2.0f * kPi * Hash01(k, 7));
    p->size = (40.0f + 20.0f * Hash01(k, 8)) * Grow(scale);
    p->kind = Kind::Crow;
    const float beat = 2.6f + 1.4f * Hash01(k, 9);       // wingbeats a second
    const float f = beat * t + Hash01(k, 10);
    p->flap = f - std::floor(f);
    p->alpha = 1.0f;
}

// The leaves: falling and spiralling through a disc 12 m times `scale` round the middle, from
// `skyCm` up, each at its own pace (12 to 24 s down), tumbling as they go; seen fading in high up
// and out at the ground.
inline constexpr float kLeafDiscCm = 1200.0f;
inline void Leaf(int i, const float center[3], float t, const Sky& sky, Particle* p) {
    const uint32_t k = static_cast<uint32_t>(i) + 1000u;
    const float scale = sky.scale > 0.1f ? sky.scale : 0.1f;
    const float disc = kLeafDiscCm * scale;
    const float top = sky.skyCm > 100.0f ? sky.skyCm : 100.0f;
    const float out = std::sqrt(Hash01(k, 1));  // 0 .. 1 of the disc
    const float d = disc * out;
    const float a = 2.0f * kPi * Hash01(k, 2);
    const float fall = top / (12.0f + 12.0f * Hash01(k, 3));  // cm/s
    const float h = std::fmod(t * fall + Hash01(k, 4) * top, top);
    const float swirl = 2.0f * kPi * Hash01(k, 5);
    const float spin = (1.5f + 2.5f * Hash01(k, 6)) * t + 2.0f * kPi * Hash01(k, 7);
    const float sway = 70.0f * std::sqrt(scale);
    p->at[0] = center[0] + d * std::cos(a) + sway * std::sin(0.9f * t + swirl);
    p->at[1] = center[1] + d * std::sin(a) + sway * std::cos(1.1f * t + swirl);
    p->at[2] = center[2] + 20.0f + top - h;
    p->dir[0] = std::cos(spin);
    p->dir[1] = std::sin(spin);
    p->dir[2] = 0.35f * std::sin(1.7f * spin);
    p->size = (9.0f + 6.0f * Hash01(k, 8)) * (1.0f + (Grow(scale) - 1.0f) * out);
    p->kind = Kind::Leaf;
    p->flap = 0.5f + 0.5f * std::sin(2.3f * spin);
    const float life = h / top;  // 0 at the top, 1 at the ground
    p->alpha = Clamp01(life * 6.0f) * Clamp01((1.0f - life) * 8.0f);
}

// The smoke: half (the even ones, when there are bound enemies) low wisps round the bound enemies'
// feet, rising a little and growing as they live (4 to 6.5 s); the rest wisps in the sky, 0.7 to 1.3
// of `skyCm` up, 4.2 to 14 m times `scale` from the middle, drifting and swelling over 8 to 12 s.
// Faint (at most 0.3 low, 0.35 high).
inline constexpr float kSmokeRingFarCm = 1400.0f;
inline void Smoke(int i, const float center[3], const float (*feet)[3], int feetCount, float t, const Sky& sky,
                  Particle* p) {
    const uint32_t k = static_cast<uint32_t>(i) + 2000u;
    const float scale = sky.scale > 0.1f ? sky.scale : 0.1f;
    const bool atFeet = feetCount > 0 && (i & 1) == 0;
    const float life = atFeet ? 4.0f + 2.5f * Hash01(k, 1) : 8.0f + 4.0f * Hash01(k, 1);
    const float f = t / life + Hash01(k, 2);
    const float age = f - std::floor(f);
    const uint32_t cycle = static_cast<uint32_t>(std::floor(f));
    // Each cycle a new spot, so the wisps do not stand in one place.
    const float a = 2.0f * kPi * Hash01(k ^ (cycle * 7919u), 3);
    const float drift = 2.0f * kPi * Hash01(k, 5);
    p->kind = Kind::Smoke;
    p->flap = Hash01(k, 7);  // its own noise
    p->dir[0] = std::cos(drift);
    p->dir[1] = std::sin(drift);
    p->dir[2] = 0.0f;
    if (atFeet) {
        const float* at = feet[(i / 2) % feetCount];
        const float d = 40.0f + 90.0f * Hash01(k ^ (cycle * 7919u), 4);
        p->at[0] = at[0] + d * std::cos(a) + 60.0f * age * std::cos(drift);
        p->at[1] = at[1] + d * std::sin(a) + 60.0f * age * std::sin(drift);
        p->at[2] = at[2] + 15.0f + 110.0f * age;
        p->size = 35.0f + 60.0f * age + 20.0f * Hash01(k, 6);
        p->alpha = 0.3f * std::sin(kPi * age);
        return;
    }
    const float d = kSmokeRingFarCm * scale * (0.3f + 0.7f * Hash01(k ^ (cycle * 7919u), 4));
    const float up = (sky.skyCm > 100.0f ? sky.skyCm : 100.0f) * (0.7f + 0.6f * Hash01(k ^ (cycle * 7919u), 8));
    p->at[0] = center[0] + d * std::cos(a) + 60.0f * scale * age * std::cos(drift);
    p->at[1] = center[1] + d * std::sin(a) + 60.0f * scale * age * std::sin(drift);
    p->at[2] = center[2] + up + 20.0f * scale * age;
    p->size = (70.0f + 120.0f * age + 40.0f * Hash01(k, 6)) * Grow(scale);
    p->alpha = 0.35f * std::sin(kPi * age);
}

// --- The scene (the world, once a stereo pair) --------------------------------------------------

struct Look {
    float dark = 0.55f;                       // kana_realm_dark: how far the world goes to black
    float grade[3] = {1.0f, 0.7f, 0.68f};     // and toward red: the ink's tint
    float red[3] = {1.0f, 0.08f, 0.05f};      // kana_enemy_red
    float edge = 0.6f;                        // the ink bleed at the edges (0 none; 11:45: lighter)
    float dim = 0.8f;                         // the onryō's own hands and blade: kept at this
    // The onryō's own as ink (Sumigakure's cloak, game/Sumigakure.h; 0 for the realm): their rim
    // goes to black where the game's depth leaves them, and they are mottled like wet ink.
    float inkEdge = 0.0f;
    int crows = 24;                           // kana_crows
    int leaves = 64;                          // kana_leaves (the disc 10 times wider: more of them)
    bool smoke = true;                        // kana_smoke
    Sky sky;                                  // kana_radius_scale, kana_sky_height, kana_crow_height
};

struct Scene {
    float strength = 0.0f;  // the realm's weight (Weight); 0: nothing drawn
    float time = 0.0f;      // s (wrapped), the same for both eyes
    Look look;
    int capCount = 0;
    Cap cap[kMostCaps];
    float bodyWeight[kMostBodies + 1] = {};
    int particleCount = 0;
    Particle particle[kMostParticles];
    float sun[3] = {};      // toward the sun (or the moon), unit (SceneLight.h Toward)
    bool sunKnown = false;
    bool ink = false;       // Sumigakure's ink (the log's)
};

// The sprites for `scene` round `center` at `t` s (the realm's own time) into scene->particle:
// smoke first (furthest back), then the leaves, then the crows. `scatter` 0 .. 1 as it closes.
inline int Spawn(const Look& look, const float center[3], const float (*feet)[3], int feetCount, float t,
                 float scatter, Particle* out) {
    int n = 0;
    const int crows = look.crows < 0 ? 0 : look.crows > kMostCrows ? kMostCrows : look.crows;
    const int leaves = look.leaves < 0 ? 0 : look.leaves > kMostLeaves ? kMostLeaves : look.leaves;
    if (!Finite3(center) || !std::isfinite(t)) return 0;
    if (look.smoke) {
        for (int i = 0; i < kSmokePuffs; ++i) Smoke(i, center, feet, feetCount, t, look.sky, &out[n++]);
    }
    for (int i = 0; i < leaves; ++i) Leaf(i, center, t, look.sky, &out[n++]);
    for (int i = 0; i < crows; ++i) Crow(i, center, t, scatter, look.sky, &out[n++]);
    return n;
}

// --- In one image (as SparkMath.h's: X and Y 0 in the middle, up +1 at the top, X in Y's units) --

struct Shown {
    float strength = 0.0f;  // 0: nothing to draw
    float aspect = 1.0f;
    float time = 0.0f;
    float dark = 0.55f, edge = 0.6f, dim = 0.8f;
    float grade[3] = {1.0f, 0.7f, 0.68f};
    float inkEdge = 0.0f;  // Look::inkEdge
    bool ink = false;      // Scene::ink
    float red[3] = {1.0f, 0.08f, 0.05f};
    float sun[4] = {};  // the black sun: X, Y, radius (image units), 1 shown (0 not)
    int capCount = 0;
    float cap[kMostCaps][4] = {};      // from X, Y, to X, Y
    float capLook[kMostCaps][4] = {};  // radius (image units; 0: not shown), body, 0, 0
    // Each body's own depth (the stencil's number body + 1; the dims kDimBody + 1): nearest and
    // furthest cm from the eye (its capsules, with the slack), its weight, 0.
    float bodyRange[kMostBodies + 1][4] = {};
    int particleCount = 0;
    float particle[kMostParticles][4] = {};  // X, Y, half size (image units), turn (rad)
    float particleLook[kMostParticles][4] = {};  // kind, flap, alpha (0: not shown), cm from the eye
};

// `world` to the image with `camera` (SparkMath.h ToImage), and how far ahead of the eye (cm).
inline bool ToImage(const float world[3], const float camera[16], float tanV, float* x, float* y, float* scale,
                    float* aheadCm) {
    if (!sparks::ToImage(world, camera, tanV, x, y, scale)) return false;
    *aheadCm = 1.0f / (*scale * tanV);
    return std::isfinite(*aheadCm);
}

// The black sun in the image with `camera`: X, Y, its radius, and 1 when it is ahead of the eye.
inline void SunAt(const Scene& scene, const float camera[16], float tanV, float out[4]) {
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    if (!scene.sunKnown || !Finite3(scene.sun) || !(tanV > 0.01f)) return;
    float along[3] = {};
    for (int row = 0; row < 3; ++row) {
        for (int k = 0; k < 3; ++k) along[row] += scene.sun[k] * camera[row * 4 + k];
    }
    if (!(along[0] > 0.05f)) return;  // behind, or too far to the side
    out[0] = -along[1] / (along[0] * tanV);
    out[1] = along[2] / (along[0] * tanV);
    out[2] = std::tan(kSunDeg * kPi / 180.0f) / tanV;
    out[3] = std::isfinite(out[0] + out[1]) ? 1.0f : 0.0f;
}

// False when there is nothing to show.
inline bool Project(const Scene& scene, const float camera[16], float tanH, float tanV, Shown* out) {
    *out = Shown();
    if (!(scene.strength > 0.0f) || !(tanH > 0.01f) || !(tanV > 0.01f) || !std::isfinite(scene.strength)) {
        return false;
    }
    out->aspect = tanH / tanV;
    out->time = scene.time;
    out->dark = Clamp01(scene.look.dark);
    out->edge = Clamp01(scene.look.edge);
    out->dim = Clamp01(scene.look.dim);
    out->inkEdge = Clamp01(scene.look.inkEdge);
    out->ink = scene.ink;
    for (int k = 0; k < 3; ++k) out->red[k] = Clamp01(scene.look.red[k]);
    for (int k = 0; k < 3; ++k) out->grade[k] = Clamp01(scene.look.grade[k]);
    SunAt(scene, camera, tanV, out->sun);
    for (int b = 0; b <= kMostBodies; ++b) {
        out->bodyRange[b][0] = 1.0e9f;
        out->bodyRange[b][1] = 0.0f;
        out->bodyRange[b][2] = Clamp01(scene.bodyWeight[b]);
    }
    const int caps = scene.capCount < 0 ? 0 : scene.capCount > kMostCaps ? kMostCaps : scene.capCount;
    for (int i = 0; i < caps; ++i) {
        const Cap& c = scene.cap[i];
        if (!(c.r > 0.0f) || c.body < 0 || c.body > kMostBodies) continue;
        float ax, ay, as, ad, bx, by, bs, bd;
        if (!ToImage(c.a, camera, tanV, &ax, &ay, &as, &ad) || !ToImage(c.b, camera, tanV, &bx, &by, &bs, &bd)) {
            continue;
        }
        out->cap[i][0] = ax;
        out->cap[i][1] = ay;
        out->cap[i][2] = bx;
        out->cap[i][3] = by;
        out->capLook[i][0] = c.r * (as > bs ? as : bs);
        out->capLook[i][1] = static_cast<float>(c.body);
        float* range = out->bodyRange[c.body];
        const float nearest = (ad < bd ? ad : bd) - c.r - kDepthSlackCm;
        const float furthest = (ad > bd ? ad : bd) + c.r + kDepthSlackCm;
        if (nearest < range[0]) range[0] = nearest;
        if (furthest > range[1]) range[1] = furthest;
    }
    out->capCount = caps;
    for (int b = 0; b <= kMostBodies; ++b) {
        if (out->bodyRange[b][1] <= 0.0f) out->bodyRange[b][0] = out->bodyRange[b][1] = out->bodyRange[b][2] = 0.0f;
    }
    // The dims: only what is near the eye is the onryō's own.
    if (out->bodyRange[kDimBody][2] > 0.0f) {
        out->bodyRange[kDimBody][0] = 0.0f;
        if (out->bodyRange[kDimBody][1] > kDimFarCm) out->bodyRange[kDimBody][1] = kDimFarCm;
    }
    const int count = scene.particleCount < 0 ? 0
                      : scene.particleCount > kMostParticles ? kMostParticles
                                                             : scene.particleCount;
    for (int i = 0; i < count; ++i) {
        const Particle& p = scene.particle[i];
        if (!(p.alpha > 0.0f) || !(p.size > 0.0f)) continue;
        float x, y, s, d;
        if (!ToImage(p.at, camera, tanV, &x, &y, &s, &d)) continue;
        float turn = 0.0f;
        const float ahead[3] = {p.at[0] + p.dir[0] * 30.0f, p.at[1] + p.dir[1] * 30.0f, p.at[2] + p.dir[2] * 30.0f};
        float hx, hy, hs, hd;
        if (ToImage(ahead, camera, tanV, &hx, &hy, &hs, &hd) && (std::fabs(hx - x) + std::fabs(hy - y)) > 1.0e-6f) {
            turn = std::atan2(hy - y, hx - x);
        }
        out->particle[i][0] = x;
        out->particle[i][1] = y;
        out->particle[i][2] = p.size * s;
        out->particle[i][3] = turn;
        out->particleLook[i][0] = static_cast<float>(static_cast<int>(p.kind));
        out->particleLook[i][1] = p.flap;
        out->particleLook[i][2] = Clamp01(p.alpha) * scene.strength;
        out->particleLook[i][3] = d;
    }
    out->particleCount = count;
    out->strength = Clamp01(scene.strength);
    return true;
}

// A body's place on the image (left, bottom, right, top), from its shown capsules; false if none.
inline bool BodyBox(const Shown& s, int body, float out[4]) {
    out[0] = out[1] = 1.0e9f;
    out[2] = out[3] = -1.0e9f;
    bool any = false;
    const int caps = s.capCount < 0 ? 0 : s.capCount > kMostCaps ? kMostCaps : s.capCount;
    for (int i = 0; i < caps; ++i) {
        const float r = s.capLook[i][0];
        if (!(r > 0.0f) || static_cast<int>(s.capLook[i][1]) != body) continue;
        for (int e = 0; e < 2; ++e) {
            const float x = s.cap[i][e * 2], y = s.cap[i][e * 2 + 1];
            if (!std::isfinite(x + y + r)) continue;
            out[0] = std::fmin(out[0], x - r);
            out[1] = std::fmin(out[1], y - r);
            out[2] = std::fmax(out[2], x + r);
            out[3] = std::fmax(out[3], y + r);
            any = true;
        }
    }
    return any;
}

// The blend's numbers in the swapchain's space: the look is chosen as seen (sRGB), so with an sRGB
// target (blended in linear light) each factor is taken to linear.
inline float ToTarget(float seen, bool srgb) { return srgb ? std::pow(seen > 0.0f ? seen : 0.0f, 2.2f) : seen; }

// The shader's time for `ms`: s, wrapped.
inline float ShaderTime(uint64_t ms) {
    return static_cast<float>(ms % static_cast<uint64_t>(kTimeWrap * 1000.0f)) / 1000.0f;
}

// One scene for both images of a stereo pair (`pair` 0: none, a new one each image).
class ForPair {
public:
    // Whether the scene must be made for `pair` (then Keep it).
    bool Need(uint64_t pair) const { return pair == 0 || pair != pair_ || !made_; }
    Scene& Fill(uint64_t pair) {
        pair_ = pair;
        made_ = true;
        return scene_;
    }
    const Scene& scene() const { return scene_; }

private:
    uint64_t pair_ = 0;
    bool made_ = false;
    Scene scene_;
};

}  // namespace tsv::realm
