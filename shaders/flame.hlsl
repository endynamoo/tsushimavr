// The mod's fire (render/Flame.cpp, render/FlameMath.h): Chi-Homura's blade and aura, Onibi's ghost
// fire, the Spirit school's soul flames (Hitodama, Gofu's lights, Tsukumo, Urami, the shadow double).
// Up to 2 tongues of flame and the blade's own glow for each draw, light that is added. Each tongue
// rises from its foot to its top (both already in the image), its width, sway, flicker and embers
// worked out here from one time shared by both eyes, with value noise for the turbulence.
//
// Straight code, as sparks.hlsl and highlight.hlsl: no loops, no dynamic indexing, no discard
// (a tester's NVIDIA driver overflowed its compiler's stack on those); a tongue that is not shown
// adds nothing, whatever its numbers are.
//
// Depth and beauty (docs/JUTSU-FX.md):
// - The turbulence is noise in the tongue's own frame (across it in its radiuses, up it in its
//   length), two octaves, the finer warped by the first: it rises through the body, and both
//   eyes see the same pattern on the same tongue, so it sits at the tongue's depth, not on the screen.
// - Its body is lit as a round volume (brighter through its middle, where there is more fire to see
//   through) and is a volume in the world: each tongue has its distance from the eye at its foot and
//   its top, and its front surface is hidden behind the game's nearer surfaces softly (the hand that
//   holds the burning blade, an enemy in front of the fire); its glow wraps round them over more.
// - Its light falls on the game's surfaces round it (a pool of firelight on the ground under the
//   aura, the hand lit by Onibi's ball), with their 3D distance from the tongue's heart: added as a
//   pool of its colour (a decal; blend factors are clamped to 1 on 8-bit images, so the image's
//   colour can not scale it). A dark core (black-red) still hides the world behind it (alpha).
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 tongue[2];  // foot X, Y, top X, Y
    float4 look[2];    // radius, brightness (its body), seed, its embers' light
    float4 ends;       // cm ahead of the eye: the first's foot and top, the second's foot and top
    float4 core;       // the blade's line: from X, Y, to X, Y
    float4 coreLook;   // radius, brightness, cm ahead at from, at to
    float4 info;       // the aspect, the thinnest, the time (s), the intensity
    float4 box;        // what to draw: left, bottom, right, top
    float4 heart;      // the colour ramp (FlameMath.h Ramp): heart * h^4 + middle * h^2 + edge * h;
    float4 middle;     // heart.w how much of the world the hot core hides (black-red's black),
    float4 edge;       // edge.w the rim's extra light round it, middle.w tan of the half-height
    float4 depth;      // render/FxDepth.h: the game's depth is x / (d * y + z) cm; w 1 when there
    float4 target;     // 1 / width, 1 / height, the depth read this many pixels back (a made frame)
};
Texture2D<float> gameDepth : register(t0);
SamplerState pointClamp : register(s0);

static const float kLightReach = 6.0;   // FlameMath.h kLightReach: its light's reach, in radiuses
static const float kCoreReach = 7.0;   // FlameMath.h kCoreReach: the blade's glow's box, in its radiuses
static const float kOnScene = 0.55;     // how much of its light a surface near it shows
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

// A hash without sin (steady over the whole of the shader's time).
float Hash(float2 p) {
    float3 p3 = frac(float3(p.x, p.y, p.x) * 0.1031);
    p3 += dot(p3, p3.yzx + 33.33);
    return frac((p3.x + p3.y) * p3.z);
}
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

// The colours (chi_homura.txt `fx color`): crimson's is a white-gold heart, orange, then
// crimson at the edges. A heart below 0 darkens the middle (black-red).
float3 Fire(float heat) {
    float h = saturate(heat);
    return edge.rgb * h + middle.rgb * (h * h) + heart.rgb * (h * h * h * h);
}
// Its light on the world: the ramp's glowing middle, never below 0 (black-red lights red).
float3 FireLight() { return max(edge.rgb * 0.7 + middle.rgb * 0.6 + heart.rgb * 0.15, 0.0); }

// The light at a surface `scene` (cm: right, up, ahead) from a point of fire at image place `at`,
// `cm` ahead, of radius `rcm` (cm): falls off with their 3D distance, 0 at kLightReach radiuses.
float LightAt(float3 scene, float2 at, float cm, float rcm, float reach) {
    float3 apart = scene - float3(at * (cm * middle.w), cm);
    float dist2 = dot(apart, apart);
    float r = 2.5 * rcm;
    float fall = saturate(1.0 - dist2 / (reach * reach * rcm * rcm));
    return (r * r / (r * r + dist2)) * fall * fall;
}

// The distance (cm) `t` of the way along a line in the image, from its ends' distances. Along the
// image 1/distance runs straight, not the distance: a straight blend put the middle of a line that
// points away too far off (45 -> 80 cm: 62.5 instead of 57.6), and what the game draws there hid it.
float AlongCm(float nearEnd, float farEnd, float t) {
    return nearEnd * farEnd / max(lerp(farEnd, nearEnd, t), 1e-3);
}

// One tongue: its light at `p`, how much of the world it hides, and its light on the surface there.
void Tongue(float2 p, float3 scene, float sceneCm, float4 seg, float4 tl, float2 cms, float time, inout float3 light,
            inout float hide, inout float3 onScene) {
    float2 ab = seg.zw - seg.xy;
    float len = max(length(ab), 1e-5);
    float2 dir = ab / len;
    float2 side = float2(-dir.y, dir.x);
    float2 q = p - seg.xy;
    float r = max(tl.x, info.y);
    float s = tl.z * 6.2831853;
    // Its length flickers, its body sways more towards the top.
    float flick = 0.80 + 0.12 * sin(time * 13.0 + s) + 0.08 * sin(time * 23.0 + s * 2.3);
    float t = dot(q, dir) / (len * flick);
    float tc = saturate(t);
    float across = dot(q, side) / r;
    float sway = 0.85 * tc * (sin(tc * 6.5 - time * 8.5 + s) + 0.45 * sin(tc * 14.0 - time * 15.0 + s * 1.7));
    // The turbulence, rising through it: two octaves, the finer warped by the first.
    float2 nq = float2(across * 1.1 + tl.z * 37.0, t * 3.2 - time * 5.2);
    float n1 = Noise(nq);
    float n2 = Noise(nq * 2.3 + float2(n1 * 1.6, -time * 3.1));
    float n = 0.6 * n1 + 0.4 * n2;
    float x = across - sway - (n1 - 0.5) * 0.9 * tc;
    // A teardrop: round at the foot, widest a third of the way up, a point at the top.
    float width = max(pow(saturate(1.0 - tc), 0.55) * (0.75 + 0.75 * sqrt(saturate(tc * 3.0))) * (0.8 + 0.45 * n), 0.14);
    float u = x / width;
    // A round volume: more fire to see through in its middle (the chord), softened at its edge.
    float chord = sqrt(saturate(1.0 - u * u * 0.25));
    float body = exp(-1.1 * u * u) * (0.55 + 0.45 * chord);
    float below = exp(-3.0 * min(t, 0.0) * min(t, 0.0) * len * len / (r * r));
    float top = 1.0 - smoothstep(0.5, 1.05, t + 0.42 * (n2 - 0.5));
    // Licks: brighter strands where the fine noise runs up it.
    float strands = 0.75 + 0.5 * smoothstep(0.4, 0.8, n2);
    float heat = body * below * top * (0.6 + 0.6 * n) * strands;
    // The glow round it, so the tongues run together into one sheet of fire.
    float halo = exp(-0.20 * x * x) * below * (1.0 - smoothstep(0.2, 1.3, t)) * 0.35;
    float hh = saturate(heat * 1.3);
    // The rim: the edge's colour round the hot middle (strong for a dark core, against the sky).
    // A dark heart (heart.w, black-red): the body hides the world and gives no light of its own;
    // a rim of the edge's colour (edge.w) round its outline, and the halo outside it, so it reads
    // as fire even against a bright sky. Both 0 for the other colours: light only added.
    float darkMask = heart.w * smoothstep(0.12, 0.45, hh);
    float rim = edge.w * 2.5 * smoothstep(0.02, 0.15, hh) * (1.0 - smoothstep(0.2, 0.45, hh));
    float3 glow = (Fire(hh) * heat + edge.rgb * ((0.9 + edge.w) * halo)) * (1.0 - darkMask) + edge.rgb * rim;
    // Embers: three rising past its top, each a short streak upward.
    float e1 = frac(time * 0.8 + tl.z * 3.7);
    float e2 = frac(time * 0.8 + tl.z * 3.7 + 0.333);
    float e3 = frac(time * 0.8 + tl.z * 3.7 + 0.667);
    float2 at1 = seg.xy + ab * (0.35 + 1.9 * e1) + side * r * 1.4 * sin(e1 * 7.0 + s);
    float2 at2 = seg.xy + ab * (0.35 + 1.9 * e2) + side * r * 1.4 * sin(e2 * 7.0 + s * 1.3);
    float2 at3 = seg.xy + ab * (0.35 + 1.9 * e3) + side * r * 1.2 * sin(e3 * 9.0 - s);
    float er = r * 0.15;
    float2 k1 = p - at1, k2 = p - at2, k3 = p - at3;
    // Stretched along the tongue's rise: a spark's motion blur.
    float d1 = (dot(k1, side) * dot(k1, side) + 0.25 * dot(k1, dir) * dot(k1, dir)) / (er * er);
    float d2 = (dot(k2, side) * dot(k2, side) + 0.25 * dot(k2, dir) * dot(k2, dir)) / (er * er);
    float d3 = (dot(k3, side) * dot(k3, side) + 0.25 * dot(k3, dir) * dot(k3, dir)) / (er * er);
    float3 sparkle = saturate(edge.rgb * 0.7 + max(middle.rgb, 0.0) * 0.8 + 0.1) *
                     ((1.0 - e1) * (1.0 - e1) * exp(-d1) + (1.0 - e2) * (1.0 - e2) * exp(-d2) +
                      (1.0 - e3) * (1.0 - e3) * exp(-d3));

    // In the world: its front surface (cm) against the game's, softly over about its radius; the
    // glow and the embers over a wider fade.
    float cm = AlongCm(cms.x, cms.y, tc);
    float rcm = r * cm * middle.w;
    float front = cm - rcm * width * chord;
    float keepBody = saturate((sceneCm - front) / max(1.5 * rcm, 3.0) + 0.5);
    float keepGlow = saturate((sceneCm - cm) / (6.0 * rcm + 15.0) + 0.7);
    float shown = PICK(tl.y > 0.0 || tl.w > 0.0, 1.0, 0.0);
    float bodyLight = max(tl.y, 0.0);
    light += (Fire(hh) * heat * (1.0 - darkMask) * keepBody + (glow - Fire(hh) * heat * (1.0 - darkMask)) * keepGlow) *
                 bodyLight * shown +
             sparkle * (max(tl.w, 0.0) * keepGlow * shown);
    hide += darkMask * saturate(tl.y) * keepBody * shown;
    // Its light on the surface here, from its heart a third of the way up.
    float cmHeart = lerp(cms.x, cms.y, 0.35);
    float rHeart = r * cmHeart * middle.w;
    onScene += FireLight() * (bodyLight * shown * 0.9 * LightAt(scene, seg.xy + ab * 0.35, cmHeart, rHeart, kLightReach));
}

// The blade's own glow: red-hot steel along its line, pulsing.
void Core(float2 p, float3 scene, float sceneCm, float time, inout float3 light, inout float3 onScene) {
    float2 ab = core.zw - core.xy;
    float t = saturate(dot(p - core.xy, ab) / max(dot(ab, ab), 1e-10));
    float2 at = core.xy + ab * t;
    float2 off = p - at;
    float r = max(coreLook.x, info.y);
    float d = dot(off, off) / (r * r);
    float pulse = 0.8 + 0.2 * sin(time * 9.0 - t * 12.0);
    float3 hot = saturate(edge.rgb + max(middle.rgb, 0.0) + 0.5 * max(heart.rgb, 0.0));
    float cm = AlongCm(coreLook.z, coreLook.w, t);
    float rcm = r * cm * middle.w;
    float keep = saturate((sceneCm - (cm - rcm * sqrt(saturate(1.0 - d)))) / max(2.0 * rcm, 2.0) + 0.5);
    float keepGlow = saturate((sceneCm - cm) / (6.0 * rcm + 10.0) + 0.7);
    float3 lit = (hot * exp(-1.5 * d) * keep + edge.rgb * (0.6 * exp(-d / 6.0)) * keepGlow) * pulse;
    float shown = PICK(coreLook.y > 0.0, coreLook.y, 0.0);
    light += lit * shown;
    onScene += FireLight() * (shown * pulse * 0.6 * LightAt(scene, at, cm, rcm, kCoreReach));
}

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float time = info.z;
    float2 uv = (i.position.xy - target.zw) * target.xy;
    float sceneCm = depth.x / max(gameDepth.SampleLevel(pointClamp, uv, 0.0) * depth.y + depth.z, 1.0e-6);
    float3 scene = float3(p * (sceneCm * middle.w), sceneCm);
    float3 light = float3(0.0, 0.0, 0.0);
    float3 onScene = float3(0.0, 0.0, 0.0);
    float hide = 0.0;
    Tongue(p, scene, sceneCm, tongue[0], look[0], ends.xy, time, light, hide, onScene);
    Tongue(p, scene, sceneCm, tongue[1], look[1], ends.zw, time, light, hide, onScene);
    Core(p, scene, sceneCm, time, light, onScene);
    float strength = max(info.w, 0.0);
    onScene *= strength;
    // Its light on the surfaces: a pool of its colour.
    light = max(light, 0.0) * strength + onScene * kOnScene;
    // Bright, but not past white. The alpha dims the world behind (the blend: ONE, 1 - alpha).
    return float4(1.0 - exp(-1.5 * light), saturate(hide) * saturate(strength));
}
