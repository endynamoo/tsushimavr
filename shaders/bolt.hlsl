// Ikazuchi's lightning (render/BoltMath.h) and the Iai Flash's steel (game/IaiFx.h): 3 segments of a
// jagged bolt for each draw (Bolt.cpp), light that is added, in the world of the game's own depth
// (render/FxDepth.h, docs/JUTSU-FX.md).
//
// One block of straight code, as sparks.hlsl: each segment is read from a fixed place (no loop over
// dynamically indexed root constants), and selects instead of branches, no discard (a tester's NVIDIA
// driver overflowed its compiler's stack on those). A segment that is not shown adds nothing,
// whatever its numbers are.
//
// The look: a thin white-hot core (whiter still in the stroke's first 60 ms: `flash`), a pale
// blue-white glow close round it, and a wide electric-blue halo that falls off as a lens's bloom
// does (1 / (1 + d)^2, held to the box at kReach radiuses). The channel wanders across itself
// between its pinned ends (the crackle, a new walk with each jag: its seed) and is beaded, brighter
// and dimmer along its length. The aim's line (colour 1) is a thin steady pale cyan; the Iai Flash's
// steel (colour 2) a white core in a cold silver glow.
//
// In 3D (the gadget meshes' treatment): each segment has its distance from the eye at both ends.
// Its core, a tube of its radius, is hidden behind the game's nearer surfaces softly over about a
// radius (its front surface against the game's depth: the hand that holds it, an enemy it goes
// into); its glow wraps round what it strikes over a wider fade. Its light falls on the game's
// surfaces near it, with their 3D distance from it (the struck enemy, the ground under the strike):
// added as a pool of its colour on them (a decal, not a pass of its own; the image's colour can not
// scale it: blend factors are clamped to 1 on the headset's 8-bit images).
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 seg[3];   // from X, Y, to X, Y
    float4 look[3];  // radius, brightness, colour (0 the bolt, 1 the aim, 2 the steel), the core's flash
    float4 ends[3];  // cm ahead of the eye at from, at to; the crackle's seed (0..1); the core's radius (cm)
    float4 info;     // the aspect, the thinnest a segment can be, tan of the half-height, nothing
    float4 box;      // what to draw: left, bottom, right, top
    float4 depth;    // render/FxDepth.h: the game's depth is x / (d * y + z) cm; w 1 when it is there
    float4 target;   // 1 / width, 1 / height, the depth read this many pixels back (a made frame)
};
Texture2D<float> gameDepth : register(t0);
SamplerState pointClamp : register(s0);

struct VSOut {
    float4 position : SV_POSITION;
    float2 place : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    o.place = float2((id & 1) ? box.z : box.x, (id & 2) ? box.w : box.y);
    o.position = float4(o.place.x / info.x, o.place.y, 0.0, 1.0);
    return o;
}

static const float3 kWhite = float3(1.0, 1.0, 1.0);
static const float3 kGlow = float3(0.74, 0.86, 1.0);   // close round the core
static const float3 kHalo = float3(0.30, 0.42, 1.0);   // electric blue, wide and faint
static const float3 kLit = float3(0.42, 0.58, 1.0);    // its light on the world
static const float3 kAim = float3(0.45, 0.85, 1.0);    // the aim's pale cyan
static const float3 kSteel = float3(0.88, 0.93, 1.0);  // the Iai Flash's glow, cold silver
static const float3 kSteelHalo = float3(0.50, 0.62, 0.90);
static const float kReach = 14.0;      // BoltMath.h kLightReach: the box's reach, in radiuses
static const float kLightCm = 4.0;     // its light's falloff, in core radiuses (cm)
static const float kOnScene = 0.13;    // how much of its light a surface near it shows

float Hash1(float p) {
    p = frac(p * 0.1031);
    p *= p + 33.33;
    p *= p + p;
    return frac(p);
}
float Noise1(float x) {
    float i = floor(x);
    float f = frac(x);
    f = f * f * (3.0 - 2.0 * f);
    return lerp(Hash1(i), Hash1(i + 1.0), f);
}

// The distance (cm) `t` of the way along a line in the image, from its ends' distances. Along the
// image 1/distance runs straight, not the distance: a straight blend put the middle of a line that
// points away too far off (45 -> 80 cm: 62.5 instead of 57.6), and what the game draws there hid it.
float AlongCm(float nearEnd, float farEnd, float t) {
    return nearEnd * farEnd / max(lerp(farEnd, nearEnd, t), 1e-3);
}

// One segment's light at `p` (into `light`) and its light on the game's surface there (`onScene`).
// `scene` the surface's place (cm: right, up, ahead), `sceneCm` how far ahead it is.
void Segment(float2 p, float3 scene, float sceneCm, float4 s, float4 lk, float4 e, inout float3 light,
             inout float3 onScene) {
    float2 ab = s.zw - s.xy;
    float len2 = max(dot(ab, ab), 1e-10);
    float len = sqrt(len2);
    float t = saturate(dot(p - s.xy, ab) / len2);
    float radius = max(lk.x, info.y);
    float aim = saturate(lk.z);
    float steel = saturate(lk.z - 1.0);
    float bolt = 1.0 - aim;
    float flash = saturate(lk.w);
    // The crackle: it wanders across its line, pinned at both ends, only the bolt's (not the aim's
    // line or the steel), in its own radiuses so both eyes see the same.
    float along = t * len / radius;
    float wander = (Noise1(along * 0.30 + e.z * 157.0) - 0.5) * 2.0 + (Noise1(along * 0.95 - e.z * 61.0) - 0.5) * 0.8;
    float pin = 4.0 * t * (1.0 - t) * saturate(len / (radius * 6.0));
    float2 across = float2(-ab.y, ab.x) / len;
    float2 centre = s.xy + ab * t;
    float2 off = p - centre - across * (wander * pin * radius * 1.6 * bolt);
    float d = dot(off, off) / (radius * radius);
    // Beads along it: brighter and dimmer stretches of the channel.
    float bead = lerp(1.0, 0.70 + 0.55 * Noise1(along * 0.22 + e.z * 17.0), bolt);

    float3 core = lerp(lerp(kGlow, kWhite, 0.6 + 0.4 * flash), kAim, aim);
    float3 near = lerp(kGlow, kAim, aim);
    float3 halo = lerp(kHalo, kAim * 0.6, aim);
    core = lerp(core, kWhite, steel);
    near = lerp(near, kSteel, steel);
    halo = lerp(halo, kSteelHalo, steel);
    float bloom = 1.0 / (1.0 + d / 9.0);
    float window = saturate(1.0 - d / (kReach * kReach));
    window *= window;
    float3 hot = core * ((1.5 + 1.8 * flash) * exp(-3.0 * d) + 0.55 * exp(-0.7 * d)) * bead;
    float3 glow = near * (0.45 * exp(-d / 6.0)) * bead +
                  halo * ((0.16 + 0.14 * flash) * bloom * bloom * window * (1.0 - 0.6 * aim + 0.3 * steel));

    // In the world: the tube's front surface against the game's (soft over its radius), its glow
    // over a wider fade, so it wraps round what it strikes.
    float cm = AlongCm(e.x, e.y, t);
    float rcm = max(e.w, 0.3);
    float front = cm - rcm * sqrt(saturate(1.0 - d));
    float keepCore = saturate((sceneCm - front) / max(2.0 * rcm, 3.0) + 0.5);
    float keepGlow = saturate((sceneCm - cm) / (12.0 * rcm + 20.0) + 0.75);
    float shown = PICK(lk.y > 0.0, lk.y, 0.0);
    light += (hot * keepCore + glow * keepGlow) * shown;

    // Its light on the surface here: 3D distance from the nearest point of the segment.
    float3 at = float3(centre * (cm * info.z), cm);
    float3 apart = scene - at;
    float dist2 = dot(apart, apart);
    float r = kLightCm * rcm;
    float far2 = (kReach * rcm) * (kReach * rcm);
    float fall = saturate(1.0 - dist2 / far2);
    float power = (0.5 + 2.5 * flash) * bolt + 0.12 * aim + 0.30 * steel;
    onScene += lerp(lerp(kLit, kAim, aim), kSteel, steel) * (shown * power * (r * r / (r * r + dist2)) * fall * fall);
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float2 uv = (i.position.xy - target.zw) * target.xy;
    float sceneCm = depth.x / max(gameDepth.SampleLevel(pointClamp, uv, 0.0) * depth.y + depth.z, 1.0e-6);
    float3 scene = float3(p * (sceneCm * info.z), sceneCm);
    float3 light = float3(0.0, 0.0, 0.0);
    float3 onScene = float3(0.0, 0.0, 0.0);
    Segment(p, scene, sceneCm, seg[0], look[0], ends[0], light, onScene);
    Segment(p, scene, sceneCm, seg[1], look[1], ends[1], light, onScene);
    Segment(p, scene, sceneCm, seg[2], look[2], ends[2], light, onScene);
    // Its light on the surfaces: a pool of its colour.
    light += onScene * kOnScene;
    // Bright, but never past full white: what is over it fades to white.
    return float4(1.0 - exp(-1.5 * light), 0.0);
}
