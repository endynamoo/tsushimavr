// Chi-Homura's fire (render/Flame.cpp, render/FlameMath.h): up to 5 tongues of flame and the
// blade's own glow for each draw, light that is added. Each tongue rises from its foot to its top
// (both already in the image), its width, sway, flicker and embers worked out here from one time
// shared by both eyes, with a little value noise for the turbulence.
//
// Straight code, as sparks.hlsl and highlight.hlsl: no loops, no dynamic indexing, no discard
// (a tester's NVIDIA driver overflowed its compiler's stack on those); a tongue that is not shown
// adds nothing, whatever its numbers are.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 tongue[5];  // foot X, Y, top X, Y
    float4 look[5];    // radius, brightness, seed, 0
    float4 core;       // the blade's line: from X, Y, to X, Y
    float4 coreLook;   // radius, brightness
    float4 info;       // the aspect, the thinnest, the time (s), the intensity
    float4 box;        // what to draw: left, bottom, right, top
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

float Hash(float2 p) { return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
float Noise(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash(i);
    float b = Hash(i + float2(1.0, 0.0));
    float c = Hash(i + float2(0.0, 1.0));
    float d = Hash(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}

// The blood blaze's colours: a white-gold heart, orange, then crimson at the edges.
float3 Fire(float heat) {
    float h = saturate(heat);
    return float3(1.0, 0.10, 0.04) * h + float3(0.55, 0.42, 0.05) * (h * h) +
           float3(0.45, 0.55, 0.60) * (h * h * h * h);
}

// One tongue: its light at `p`.
float3 Tongue(float2 p, float4 seg, float4 tl, float time) {
    float2 ab = seg.zw - seg.xy;
    float len = max(length(ab), 1e-5);
    float2 dir = ab / len;
    float2 side = float2(-dir.y, dir.x);
    float2 q = p - seg.xy;
    float r = max(tl.x, info.y);
    float s = tl.z * 6.2831853;
    // Its length flickers, its body sways more towards the top.
    float flick = 0.78 + 0.14 * sin(time * 13.0 + s) + 0.08 * sin(time * 23.0 + s * 2.3);
    float t = dot(q, dir) / (len * flick);
    float tc = saturate(t);
    float sway = r * 0.85 * tc * (sin(tc * 6.5 - time * 8.5 + s) + 0.45 * sin(tc * 14.0 - time * 15.0 + s * 1.7));
    float n = Noise(float2(dot(q, side) / r * 1.2 + tl.z * 37.0, t * 3.5 - time * 5.5));
    float n2 = Noise(float2(dot(q, side) / r * 2.6 - tl.z * 11.0, t * 7.0 - time * 9.0));
    float x = (dot(q, side) - sway) / r;
    // A teardrop: round at the foot, widest a third of the way up, a point at the top.
    float width = pow(saturate(1.0 - tc), 0.55) * (0.75 + 0.75 * sqrt(saturate(tc * 3.0))) *
                  (0.8 + 0.45 * n);
    float body = exp(-1.1 * x * x / max(width * width, 0.02));
    float below = exp(-3.0 * min(t, 0.0) * min(t, 0.0) * len * len / (r * r));
    float top = 1.0 - smoothstep(0.5, 1.05, t + 0.3 * (n2 - 0.5));
    float heat = body * below * top * (0.7 + 0.5 * n2);
    // The glow round it, so the tongues run together into one sheet of fire.
    float halo = exp(-0.22 * x * x) * below * (1.0 - smoothstep(0.2, 1.3, t)) * 0.35;
    float3 light = Fire(heat * 1.3) * heat + float3(0.9, 0.12, 0.03) * halo;
    // Two embers rising past its top.
    float e1 = frac(time * 0.8 + tl.z * 3.7);
    float e2 = frac(time * 0.8 + tl.z * 3.7 + 0.5);
    float2 at1 = seg.xy + ab * (0.35 + 1.9 * e1) + side * r * 1.4 * sin(e1 * 7.0 + s);
    float2 at2 = seg.xy + ab * (0.35 + 1.9 * e2) + side * r * 1.4 * sin(e2 * 7.0 + s * 1.3);
    float er = r * 0.16;
    float d1 = dot(p - at1, p - at1) / (er * er);
    float d2 = dot(p - at2, p - at2) / (er * er);
    light += float3(1.0, 0.55, 0.15) * ((1.0 - e1) * (1.0 - e1) * exp(-d1) + (1.0 - e2) * (1.0 - e2) * exp(-d2));
    return PICK(tl.y > 0.0, light * tl.y, float3(0.0, 0.0, 0.0));
}

// The blade's own glow: red-hot steel along its line, pulsing.
float3 Core(float2 p, float time) {
    float2 ab = core.zw - core.xy;
    float t = saturate(dot(p - core.xy, ab) / max(dot(ab, ab), 1e-10));
    float2 off = p - (core.xy + ab * t);
    float r = max(coreLook.x, info.y);
    float d = dot(off, off) / (r * r);
    float pulse = 0.8 + 0.2 * sin(time * 9.0 - t * 12.0);
    float3 light = (float3(1.0, 0.75, 0.45) * exp(-1.5 * d) + float3(1.0, 0.12, 0.03) * (0.6 * exp(-d / 6.0))) * pulse;
    return PICK(coreLook.y > 0.0, light * coreLook.y, float3(0.0, 0.0, 0.0));
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float time = info.z;
    float3 light = Tongue(p, tongue[0], look[0], time) + Tongue(p, tongue[1], look[1], time) +
                   Tongue(p, tongue[2], look[2], time) + Tongue(p, tongue[3], look[3], time) +
                   Tongue(p, tongue[4], look[4], time) + Core(p, time);
    light *= info.w;
    // Bright, but not past white.
    light = 1.0 - exp(-1.5 * light);
    return float4(light, 0.0);
}
