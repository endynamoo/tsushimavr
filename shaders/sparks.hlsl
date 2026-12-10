// The sparks of a block: 6 streaks and a flash for each draw (Sparks.cpp), light that is added.
//
// One block of straight code, for the same reason as highlight.hlsl: each streak is read from
// a fixed place (no loop over dynamically indexed root constants), and selects instead of
// branches. A streak or a flash that is not shown adds nothing, whatever its numbers are.
//
// The look (sparks.txt, render/SparkLook.h; the owner, 2026-12-10: "some bloom? or a bit
// brighter glow"): no full-screen bloom, which is too dear in VR; each spark fakes its own. A
// white-hot core (`bright`) that turns gold and then orange as the spark ages, a near-white glow
// round it, and a wide, faint gold halo (`glow`) as the flame's tongues have. Embers are orange
// drops that cool to red. Where the blades met: the flash, and for its first few ms a white pop
// with a four-pointed star.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 streak[6];  // tail X, Y, head X, Y
    float4 look[6];    // radius, brightness, heat (0 new, 1 at its end), ember (1) or not (0)
    float4 flash;      // X, Y, radius, brightness
    float4 info;       // the aspect, the thinnest a streak can be, glow, bright
    float4 box;        // what to draw: left, bottom, right, top
    float4 pop;        // the pop's light, and nothing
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
static const float3 kGlow = float3(0.97, 0.94, 0.88);    // the glow close round a hot core
static const float3 kGold = float3(1.0, 0.78, 0.45);
static const float3 kOrange = float3(1.0, 0.48, 0.12);
static const float3 kRed = float3(0.8, 0.07, 0.02);

// One streak from seg.xy (its tail) to seg.zw (its head), with its look (see the cbuffer).
float3 Streak(float2 p, float4 seg, float4 lk) {
    float2 ab = seg.zw - seg.xy;
    float t = saturate(dot(p - seg.xy, ab) / max(dot(ab, ab), 1e-8));
    float2 off = p - (seg.xy + ab * t);
    float radius = max(lk.x, info.y);
    float d = dot(off, off) / (radius * radius);
    float h = saturate(lk.z);
    float e = saturate(lk.w);
    // A spark: white-hot, then gold, then orange at its end. An ember: gold-orange to red.
    float3 hot = lerp(lerp(kWhite, kGold, saturate(h * 2.0)), kOrange, saturate(h * 2.0 - 0.9));
    float3 cooling = lerp(lerp(kGold, kOrange, saturate(h * 2.5)), kRed, saturate(h * 1.6 - 0.4));
    float3 core = lerp(hot, cooling, e);
    float3 near = lerp(kGlow, core, saturate(h + e));
    float3 halo = lerp(lerp(kGold, kOrange, h), lerp(kOrange, kRed, h), e);
    // Brightest at its head; the halo dims less towards the tail, so it reads as a soft trail.
    float3 lit = (core * (info.w * exp(-0.6 * d)) + near * (0.45 * exp(-d / 9.0))) *
                     lerp(0.2, 1.0, t) +
                 halo * (info.z * 0.3 * exp(-d / 40.0) * lerp(0.5, 1.0, t));
    return PICK(lk.y > 0.0, lit * lk.y, float3(0.0, 0.0, 0.0));
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float3 light = Streak(p, streak[0], look[0]) + Streak(p, streak[1], look[1]) +
                   Streak(p, streak[2], look[2]) + Streak(p, streak[3], look[3]) +
                   Streak(p, streak[4], look[4]) + Streak(p, streak[5], look[5]);
    float2 off = (p - flash.xy) / max(flash.z, 1e-5);
    float d = dot(off, off);
    float3 flashLight = flash.w * (kWhite * (info.w * exp(-12.0 * d)) +
                                   kGold * ((0.25 + 0.35 * info.z) * exp(-3.0 * d)));
    // The pop: a small white sun and a four-pointed star, for the first few ms.
    float star = exp(-3.0 * abs(off.x) - 600.0 * off.y * off.y) +
                 exp(-3.0 * abs(off.y) - 600.0 * off.x * off.x);
    flashLight += kWhite * (pop.x * (2.0 * exp(-60.0 * d) + 1.2 * star));
    light += PICK(flash.w > 0.0, flashLight, float3(0.0, 0.0, 0.0));
    // Blinding, but not more than full white: what is over it fades to white, not past it.
    light = 1.0 - exp(-1.6 * light);
    return float4(light, 0.0);
}
