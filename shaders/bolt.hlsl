// Ikazuchi's lightning (render/BoltMath.h): 6 segments of a jagged bolt for each draw (Bolt.cpp),
// light that is added.
//
// One block of straight code, as sparks.hlsl: each segment is read from a fixed place (no loop over
// dynamically indexed root constants), and selects instead of branches. A segment that is not
// shown adds nothing, whatever its numbers are.
//
// The look: a white-hot core (whiter still in the stroke's first 60 ms: `flash`), a pale blue-white
// glow close round it, and a violet-blue halo that reaches about 12 radiuses. The aim's line
// (colour 1) is a thin pale cyan. The light is the bolt's own: nothing over the rest of the view.
// The Iai Flash's steel (colour 2, game/IaiFx.h): a white core in a cold silver glow, a faint pale
// blue halo, none of the bolt's violet.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 seg[6];   // from X, Y, to X, Y
    float4 look[6];  // radius, brightness, colour (0 the bolt, 1 the aim, 2 the steel), the core's flash
    float4 info;     // the aspect, the thinnest a segment can be, nothing, nothing
    float4 box;      // what to draw: left, bottom, right, top
};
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
static const float3 kGlow = float3(0.80, 0.88, 1.0);   // close round the core
static const float3 kHalo = float3(0.42, 0.40, 1.0);   // violet-blue, wide and faint
static const float3 kAim = float3(0.45, 0.85, 1.0);    // the aim's pale cyan
static const float3 kSteel = float3(0.88, 0.93, 1.0);  // the Iai Flash's glow, cold silver
static const float3 kSteelHalo = float3(0.50, 0.62, 0.90);

float3 Segment(float2 p, float4 s, float4 lk) {
    float2 ab = s.zw - s.xy;
    float t = saturate(dot(p - s.xy, ab) / max(dot(ab, ab), 1e-10));
    float2 off = p - (s.xy + ab * t);
    float radius = max(lk.x, info.y);
    float d = dot(off, off) / (radius * radius);
    float aim = saturate(lk.z);
    float flash = saturate(lk.w);
    float3 core = lerp(lerp(kGlow, kWhite, 0.6 + 0.4 * flash), kAim, aim);
    float3 near = lerp(kGlow, kAim, aim);
    float3 halo = lerp(kHalo, kAim * 0.6, aim);
    // The steel (colour 2): over the aim's, as 1 + its share.
    float steel = saturate(lk.z - 1.0);
    core = lerp(core, kWhite, steel);
    near = lerp(near, kSteel, steel);
    halo = lerp(halo, kSteelHalo, steel);
    float3 lit = core * ((1.4 + 1.6 * flash) * exp(-0.9 * d)) + near * (0.5 * exp(-d / 6.0)) +
                 halo * ((0.18 + 0.12 * flash) * exp(-d / 30.0) * (1.0 - 0.6 * aim + 0.3 * steel));
    return PICK(lk.y > 0.0, lit * lk.y, float3(0.0, 0.0, 0.0));
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float3 light = Segment(p, seg[0], look[0]) + Segment(p, seg[1], look[1]) + Segment(p, seg[2], look[2]) +
                   Segment(p, seg[3], look[3]) + Segment(p, seg[4], look[4]) + Segment(p, seg[5], look[5]);
    // Bright, but never past full white: what is over it fades to white.
    light = 1.0 - exp(-1.5 * light);
    return float4(light, 0.0);
}
