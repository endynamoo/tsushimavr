// The Shura realm's look (render/Realm.cpp, render/RealmMath.h): the world in black ink, the bound
// enemies red, the onryo's own hands and blade dimmed, and the realm's red crows, leaves and smoke.
// One shader, five modes (info.x), each its own pipeline's stencil and blend:
//   0 a capsule into the stencil (its number: the stencil reference); no colour
//   1 the ink, the whole image, where the stencil is 0
//   2 an enemy's mark (its box), where the stencil is his number: pushed to red where the game's depth
//     is his (out = image * (target0 + target1): a gain of up to 2, a blend factor being at most 1)
//   3 the onryo's own (its box): dimmed where the depth is near the eye
//   4 a sprite: a crow, a leaf or a wisp of smoke, where the stencil is 0
//   5 an enemy's mark again: its red glow added
// A sprite of kind 3 is the black sun: a black disc with a thin red corona, over the sky only.
// Modes 1, 3 and 5 blend with two outputs (out = target0 + image * target1), so nothing reads the image.
//
// Straight code, as sparks.hlsl, flame.hlsl and highlight.hlsl: no loops, no dynamic indexing, no
// discard (a tester's NVIDIA driver overflowed its compiler's stack on those); every mode's numbers
// are worked out and the mode picks.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 info;   // mode, the aspect, the realm's strength, the time (s)
    float4 shape;  // 0: the capsule from X, Y, to X, Y; 2, 3: its box left, bottom, right, top;
                   // 4: the sprite's X, Y, half size, turn (rad)
    float4 look;   // 0: radius; 2, 3: nearest cm, furthest cm, weight; 4: kind, flap, alpha, cm
    float4 red;    // the enemies' red (as seen), its added light
    float4 ink;    // how dark the world goes, the edges' bleed, the onryo's own kept at, depth known (1)
    float4 depth;  // render/GameDepth.h Params: cm = x / (d * y + z)
    float4 extra;  // the target's power (2.2 sRGB, else 1), the red's push, the onryo's own as ink (0 .. 1), -
    float4 grade;  // the ink's red-grey tint
};
Texture2D<float> gameDepth : register(t0);
SamplerState pointClamp : register(s0);

static const float kPi = 3.14159265;

struct VSOut {
    float4 position : SV_POSITION;
    float2 place : TEXCOORD0;  // in the image: X in Y's units, up +1 at the top
    float2 local : TEXCOORD1;  // a sprite's own -1 .. 1 (X its heading)
};

VSOut VSMain(uint id : SV_VertexID) {
    float mode = info.x;
    float aspect = info.y;
    // 0: the capsule, a 12-sided outline as a strip (corners from both ends in turn).
    float2 a = shape.xy;
    float2 b = shape.zw;
    float2 ab = b - a;
    float len = length(ab);
    float2 dir = PICK(len > 1.0e-6, ab / max(len, 1.0e-6), float2(1.0, 0.0));
    float2 side = float2(-dir.y, dir.x);
    uint k = PICK((id & 1u) != 0u, 11u - (id >> 1), id >> 1);
    bool atA = k < 6u;
    float th = PICK(atA, 0.5 * kPi + kPi * float(k) / 5.0, -0.5 * kPi + kPi * float(k - 6u) / 5.0);
    float2 capsule = PICK(atA, a, b) + look.x * (cos(th) * dir + sin(th) * side);
    // 1: the whole image (one triangle).
    float2 clip = float2(PICK(id == 1u, 3.0, -1.0), PICK(id == 2u, 3.0, -1.0));
    float2 whole = clip * float2(aspect, 1.0);
    // 2, 3: the box.
    float2 corner = float2(PICK((id & 1u) != 0u, 1.0, 0.0), PICK((id & 2u) != 0u, 1.0, 0.0));
    float2 box = lerp(shape.xy, shape.zw, corner);
    // 4: the sprite, turned to its heading.
    float2 q = float2(PICK((id & 1u) != 0u, 1.0, -1.0), PICK((id & 2u) != 0u, 1.0, -1.0));
    float c = cos(shape.w);
    float s = sin(shape.w);
    float2 sprite = shape.xy + shape.z * (q.x * float2(c, s) + q.y * float2(-s, c));
    float2 place = PICK(mode < 0.5, capsule, PICK(mode < 1.5, whole, PICK(mode < 3.5 || mode > 4.5, box, sprite)));
    VSOut o;
    o.place = place;
    o.local = q;
    o.position = float4(place.x / max(aspect, 0.01), place.y, 0.0, 1.0);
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

// Distance from `p` to the segment a..b, and where along it (0 .. 1).
float2 Segment(float2 p, float2 a, float2 b) {
    float2 ab = b - a;
    float h = saturate(dot(p - a, ab) / max(dot(ab, ab), 1.0e-6));
    return float2(length(p - a - ab * h), h);
}

// A crow from below or the side, its heading +X: a body, a head, a fanned tail and two wings whose
// span and sweep follow the wingbeat (`flap` 0 .. 1).
float Crow(float2 q, float flap, float aa) {
    float beat = cos(flap * 2.0 * kPi);
    float span = 0.35 + 0.65 * abs(beat);
    float body = 1.0 - smoothstep(1.0 - aa * 4.0, 1.0, length(float2(q.x / 0.36, q.y / 0.1)));
    float head = 1.0 - smoothstep(0.09 - aa, 0.09, length(q - float2(0.4, 0.0)));
    float tailW = 0.04 + saturate(-0.28 - q.x) * 0.3;
    float tail = (1.0 - smoothstep(tailW - aa, tailW, abs(q.y))) * step(-0.62, q.x) * step(q.x, -0.2);
    float2 p = float2(q.x, abs(q.y));
    // Each wing: a broad inner part and a hand swept back from the wrist, its tip rising and falling.
    float2 wrist = float2(0.02 + 0.06 * beat, 0.5 * span);
    float2 inner = Segment(p, float2(0.12, 0.0), wrist);
    float2 outer = Segment(p, wrist, float2(-0.2 + 0.1 * beat, span));
    float wing = max(1.0 - smoothstep(0.2 - aa, 0.2, inner.x),
                     1.0 - smoothstep(lerp(0.17, 0.05, outer.y) - aa, lerp(0.17, 0.05, outer.y), outer.x));
    return saturate(max(max(body, head), max(tail, wing)));
}

// A leaf: a pointed oval with a darker middle vein, narrower as it tumbles edge-on (`flap` 0 .. 1).
float Leaf(float2 q, float flap, float aa) {
    float wide = 0.12 + 0.43 * flap;
    float halfW = wide * sqrt(saturate(1.0 - q.x * q.x)) + 1.0e-3;
    float leaf = 1.0 - smoothstep(halfW - aa, halfW + aa, abs(q.y));
    float vein = 1.0 - 0.35 * (1.0 - smoothstep(0.0, aa * 2.0 + 0.03, abs(q.y)));
    return saturate(leaf * vein);
}

// The black sun: its disc (1 inside) and its corona's light, `q` in the sprite's -1 .. 1 (the
// sprite is kSunQuad (2.6) radii across each way).
float2 Sun(float2 q, float aa, float time) {
    float r = length(q) * 2.6;
    float disc = 1.0 - smoothstep(1.0 - aa * 2.6, 1.0, r);
    float flicker = 0.85 + 0.15 * sin(time * 1.3 + atan2(q.y, q.x) * 5.0);
    float ring = exp(-max(r - 1.0, 0.0) * 9.0) * smoothstep(0.92, 1.0, r) * flicker;
    float glow = exp(-max(r - 1.0, 0.0) * 2.2) * 0.3 * smoothstep(0.95, 1.0, r);
    return float2(disc, saturate(ring + glow));
}

// A wisp of smoke: soft, round, broken up by slow noise (`seed` its own).
float Smoke(float2 q, float seed, float time) {
    float r = length(q);
    float n = Noise(q * 2.2 + float2(seed * 17.0 + time * 0.21, seed * 5.0 - time * 0.17));
    float n2 = Noise(q * 4.7 - float2(time * 0.33, seed * 9.0));
    float soft = pow(saturate(1.0 - r), 1.6);
    return saturate(soft * (0.45 + 0.4 * n + 0.25 * n2));
}

// 1 where the game's depth at `uv` is the mark's own (soft over 10 cm).
float OwnAt(float2 uv) {
    float d = gameDepth.SampleLevel(pointClamp, uv, 0.0);
    float cm = depth.x / max(d * depth.y + depth.z, 1.0e-6);
    return saturate((cm - look.x) / 10.0) * saturate((look.y - cm) / 10.0);
}

struct PSOut {
    float4 add : SV_Target0;
    float4 times : SV_Target1;
};

PSOut PSMain(VSOut i) {
    float mode = info.x;
    float aspect = max(info.y, 0.01);
    float strength = saturate(info.z);
    float time = info.w;
    float power = extra.x;
    // The game's depth here (cm from the eye), when it is known.
    float2 uv = float2(i.place.x / aspect * 0.5 + 0.5, 0.5 - i.place.y * 0.5);
    float d = gameDepth.SampleLevel(pointClamp, uv, 0.0);
    float cm = depth.x / max(d * depth.y + depth.z, 1.0e-6);
    float known = saturate(ink.w);
    // The ink, darker at the edges where it bleeds in (fixed to the view, drifting slowly).
    float2 v = float2(i.place.x / aspect, i.place.y);
    float n = Noise(v * 3.0 + float2(time * 0.07, -time * 0.05));
    float bleed = smoothstep(0.85, 1.4, length(v) + 0.35 * (n - 0.5)) * saturate(ink.y);
    float dark = lerp(saturate(ink.x), 1.0, bleed);
    float3 inked = lerp(float3(1.0, 1.0, 1.0), (1.0 - dark) * saturate(grade.rgb), strength);
    // Within the mark's own depth (soft over 10 cm), or the whole mark without the depth.
    float within = saturate((cm - look.x) / 10.0) * saturate((look.y - cm) / 10.0);
    float own = lerp(1.0, within, known);
    // 2: red, breathing slowly; the red pushed as much as `extra.y`.
    float weight = saturate(look.z);
    float3 push = red.rgb * extra.y + 0.1;
    float3 redTimes = lerp(float3(1.0, 1.0, 1.0), push, strength);
    float breathe = 1.0 + 0.1 * sin(time * 2.0 * kPi * 0.25);
    float body = own * weight;
    float3 bodyTimes = lerp(inked, redTimes, body);
    float3 bodyAdd = red.rgb * red.w * strength * breathe * body;
    // 3: the onryo's own, dimmed; as ink (extra.z, Sumigakure): a black rim where the depth leaves
    // them, and a mottle like wet ink, laid from the mark's own box so that it sits on the hands in
    // both eyes. The ink needs the depth (without it the capsules' shape would show): else nothing.
    float inkOwn = saturate(extra.z);
    float2 reach = float2(0.5 * 0.007 / aspect, 0.5 * 0.007);  // the rim: 0.35% of the image's height
    float around = min(min(OwnAt(uv + float2(reach.x, 0.0)), OwnAt(uv - float2(reach.x, 0.0))),
                       min(OwnAt(uv + float2(0.0, reach.y)), OwnAt(uv - float2(0.0, reach.y))));
    float rim = saturate(1.0 - around);
    float2 laid = i.place - 0.5 * (shape.xy + shape.zw);
    float wet = 0.72 + 0.28 * Noise(laid * 9.0 + float2(0.0, time * 0.15));
    float inkKept = saturate(ink.z) * wet * (1.0 - 0.9 * rim);
    float kept = lerp(saturate(ink.z), inkKept, inkOwn);
    float dimBody = body * lerp(1.0, known, step(0.001, inkOwn));
    float3 dimTimes = lerp(inked, lerp(1.0, kept, strength).xxx, dimBody);
    // 4: the sprite.
    float aa = max(fwidth(i.local.x), 0.02) * 1.5;
    float kind = look.x;
    float crow = Crow(i.local, look.y, aa);
    float leaf = Leaf(i.local, look.y, aa);
    float smoke = Smoke(i.local, look.y, time);
    float cover = PICK(kind < 0.5, crow, PICK(kind < 1.5, leaf, smoke));
    float3 tint = PICK(kind < 0.5, red.rgb * 0.85, PICK(kind < 1.5, red.rgb * 1.15, red.rgb * 0.6));
    float alpha = saturate(cover * look.z);
    float3 spriteColor = pow(saturate(tint), power) * alpha;
    // The sun: over the sky only (the game's depth far off), when the depth is known.
    float2 sun = Sun(i.local, aa, time);
    float sky = lerp(1.0, step(30000.0, cm), known);
    float sunAlpha = saturate(max(sun.x, sun.y * 0.9) * sky * strength);
    float3 sunColor = pow(saturate(red.rgb * 1.2), power) * sun.y * (1.0 - sun.x) * sky * strength;
    bool isSun = kind > 2.5;
    spriteColor = PICK(isSun, sunColor, spriteColor);
    alpha = PICK(isSun, sunAlpha, alpha);
    bool isBody = mode > 1.5 && mode < 2.5;
    bool isDim = mode > 2.5 && mode < 3.5;
    bool isSprite = mode > 3.5 && mode < 4.5;
    bool isGlow = mode > 4.5;
    // The body's gain in the target's light, split in two: at most 1, and the rest (its own blend).
    float3 gain = pow(max(bodyTimes, 0.0), power);
    float3 times = PICK(isBody, min(gain, 1.0), PICK(isDim, pow(max(dimTimes, 0.0), power),
                                                     PICK(isGlow, float3(1.0, 1.0, 1.0), pow(max(inked, 0.0), power))));
    float3 first = PICK(isBody, max(gain - 1.0, 0.0), PICK(isGlow, pow(max(bodyAdd, 0.0), power), float3(0.0, 0.0, 0.0)));
    PSOut o;
    o.add = PICK(isSprite, float4(spriteColor, alpha), float4(first, 0.0));
    o.times = float4(times, 1.0);
    return o;
}
