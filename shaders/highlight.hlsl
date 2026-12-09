// The scabbard's orange highlight over the whole image: each pixel finds its nearest place
// on the line of 9 points.
//
// Written for the simplest code a driver can get, as one block of straight code: the loop is
// unrolled, so each constant is read from a fixed place (no dynamic indexing of the root
// constants); selects instead of branches; and no discard (alpha 0 leaves the image as it
// was, with the blending in Highlight.cpp). A tester's NVIDIA driver (617.42, RTX 5070 Ti)
// overflowed its shader compiler's stack while the mod made its pipelines (2026-12-03); the
// old form had a loop over dynamically indexed constants, branches and a discard.
//
// dxc (HLSL 2021) has select() and and(), which never branch; the DXBC compiler at run time
// (render/ShaderSet.h) has neither, and its ?: and && do not branch.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#define BOTH(a, b) and(a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#define BOTH(a, b) ((a) && (b))
#endif

cbuffer Constants : register(b0) {
    float4 points[9];
    float4 info;
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 ndc : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.ndc = uv * 2.0 - 1.0;
    o.position = float4(o.ndc, 0.0, 1.0);
    return o;
}
float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = float2(i.ndc.x * info.y, i.ndc.y);
    float best = 1000.0;  // in radiuses: below 1 is on the scabbard
    float bright = 0.0;
    [unroll]
    for (int k = 0; k < 8; ++k) {
        float4 a = points[k];
        float4 b = points[k + 1];
        float2 ab = b.xy - a.xy;
        float t = saturate(dot(p - a.xy, ab) / max(dot(ab, ab), 1e-8));
        float radius = max(lerp(a.z, b.z, t), 1e-5);
        float d = length(p - (a.xy + ab * t)) / radius;
        float lit = lerp(a.w, b.w, t);
        // A part whose two points are both shown, and nearer than the ones before.
        bool nearer = BOTH(min(a.w, b.w) > 0.0, d < best);
        best = PICK(nearer, d, best);
        bright = PICK(nearer, lit, bright);
    }
    // Like light on something round: faint in the middle and stronger toward its sides,
    // with a soft edge that is gone at 1.5 radiuses.
    float side = saturate(best);
    float round = 0.14 + 0.30 * side * side * side;
    float soft = 1.0 - smoothstep(0.85, 1.5, best);
    // info.z, the fill (game/WeaponFinder.h's marker): a glowing dot instead, strong all over
    // and hotter in its middle. 0 is the highlight exactly as before.
    float filled = 0.95 - 0.45 * side * side;
    float core = info.z * (1.0 - side) * (1.0 - side);
    float alpha = lerp(round, filled, info.z) * soft * bright * info.x;
    // info.w, the hue: 0 the orange exactly as before; 1 to 5 a gear pickup's rarity (Common grey,
    // Uncommon green, Rare blue, Epic purple, Legendary gold; game/GearLook.h RarityHue), hotter
    // toward white in a marker's middle. Steps and lerps: no branch, no select of vectors.
    float3 orange = float3(1.0, 0.42 + 0.43 * core, 0.04 + 0.3 * core);
    float h = info.w;
    float3 rare = float3(0.80, 0.80, 0.80);
    rare = lerp(rare, float3(0.35, 1.00, 0.35), step(1.5, h));
    rare = lerp(rare, float3(0.30, 0.60, 1.00), step(2.5, h));
    rare = lerp(rare, float3(0.80, 0.35, 1.00), step(3.5, h));
    rare = lerp(rare, float3(1.00, 0.78, 0.20), step(4.5, h));
    rare = lerp(rare, float3(1.0, 1.0, 1.0), 0.5 * core);
    float3 colour = lerp(orange, rare, step(0.5, h));
    return float4(colour, PICK(alpha > 0.002, alpha, 0.0));
}
