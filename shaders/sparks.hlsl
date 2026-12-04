// The sparks of a block: 8 streaks and a flash for each draw (Sparks.cpp), light that is added.
//
// One block of straight code, for the same reason as highlight.hlsl: each streak is read from
// a fixed place (no loop over dynamically indexed root constants), and selects instead of
// branches. A streak or a flash that is not shown adds nothing, whatever its numbers are.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 streak[8];
    float4 look[4];
    float4 flash;
    float4 info;
    float4 box;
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
// 70% steel (a cool grey) and 30% white.
static const float3 kGlow = float3(0.88, 0.91, 0.96);  // almost white, a hint of steel

// One streak from seg.xy (its tail) to seg.zw (its head); size is its radius and brightness.
float3 Streak(float2 p, float4 seg, float2 size) {
    float2 ab = seg.zw - seg.xy;
    float t = saturate(dot(p - seg.xy, ab) / max(dot(ab, ab), 1e-8));
    float2 off = p - (seg.xy + ab * t);
    float radius = max(size.x, info.y);
    float d = dot(off, off) / (radius * radius);
    // A wide white-hot middle, an almost white glow round it, and weaker at the tail.
    float3 color = float3(1.0, 1.0, 1.0) * exp(-0.6 * d) + kGlow * (0.45 * exp(-d / 9.0));
    float3 lit = color * (size.y * lerp(0.2, 1.0, t));
    return PICK(size.y > 0.0, lit, float3(0.0, 0.0, 0.0));
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float3 light = Streak(p, streak[0], look[0].xy) + Streak(p, streak[1], look[0].zw) +
                   Streak(p, streak[2], look[1].xy) + Streak(p, streak[3], look[1].zw) +
                   Streak(p, streak[4], look[2].xy) + Streak(p, streak[5], look[2].zw) +
                   Streak(p, streak[6], look[3].xy) + Streak(p, streak[7], look[3].zw);
    float2 off = (p - flash.xy) / max(flash.z, 1e-5);
    float d = dot(off, off);
    float3 flashLight = flash.w * (float3(1.0, 1.0, 1.0) * exp(-12.0 * d) +
                                   kGlow * (0.5 * exp(-3.0 * d)));
    light += PICK(flash.w > 0.0, flashLight, float3(0.0, 0.0, 0.0));
    // Blinding, but not more than full white: what is over it fades to white, not past it.
    light = 1.0 - exp(-1.6 * light);
    return float4(light, 0.0);
}
