// The comfort vignette (docs/COMFORT.md, src/xr/Comfort.h): the edges of the view darken
// while the sticks move or turn Jin. Drawn over the game's image in the headset, before the
// HUD's quads; black with alpha, blended over the image (render/Vignette.cpp).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing
// of constants, no branches and no discard. Where nothing is dark the alpha is 0, which leaves
// the image as it was.
//
// The ring is round in the view, not in the image: each pixel's tangents from straight ahead
// come from the frustum the image is shown with (an asymmetric one per eye), so the clear
// middle is centred on where the eye looks and is the same size in both eyes.
//
// The combat sting (docs/COMBAT-ENTRY-FX.md, src/xr/CombatFx.h) is a ring of its own over that,
// toward a colour (dark with a slight red) instead of black; at 0 it changes nothing.
//
// The peripheral cues (docs/HUD-PERIPHERAL-CUES.md, src/xr/PeripheralCues.h) over both: four
// lobes on their own ring, each toward its source's side (seen, targeted, hit), the blood ones
// patchy; and the low-health band, all round. PeripheralCues.h Draw is this on the CPU.
cbuffer Constants : register(b0) {
    float4 frustum;  // the tangents of the image's left, right, up and down edges (left, down < 0)
    float4 shape;    // the clear middle's tangent, the dark edge's, the whole view's fade, unused
    float4 sting;    // the sting's clear middle's tangent, its edge's, its amount, unused
    float4 tint;     // the sting's colour (rgb), unused
    float4 cueRing;  // the cues' clear middle's tangent, their edge's, the low band's amount, unused
    float4 lowRing;  // the low band's inner and outer tangents, unused, unused
    // Each lobe: A its direction on the rim (x right, y up), the cosine of its half width, its
    // alpha; B its colour, the blood's seed (0: none).
    float4 lobeA0;
    float4 lobeB0;
    float4 lobeA1;
    float4 lobeB1;
    float4 lobeA2;
    float4 lobeB2;
    float4 lobeA3;
    float4 lobeB3;
    float4 inset;    // each lobe's ring moved inward (tangent): the blood's creep
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut o;
    o.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.uv = uv;
    return o;
}
// The splatter's noise, 0 to 1: whole multiples of the angle, so no seam.
float Noise(float2 d, float r, float seed) {
    float a = atan2(d.y, d.x);
    float n1 = sin(a * 7.0 + seed * 1.7) * sin(r * 9.0 + a * 3.0 + seed * 2.3);
    float n2 = sin(a * 19.0 + r * 17.0 + seed * 3.1) * sin(r * 23.0 - a * 5.0 + seed * 0.7);
    return saturate(0.5 + 0.35 * n1 + 0.15 * n2);
}
// One lobe's alpha at the pixel, and its colour.
float Lobe(float2 d, float r, float4 a, float4 b, float ins, out float3 colour) {
    float ring = smoothstep(cueRing.x - ins, max(cueRing.y - ins, cueRing.x - ins + 1e-4), r);
    float along = smoothstep(a.z, 1.0, dot(d, a.xy));
    float n = Noise(d, r, b.w);
    float blood = step(0.001, b.w);
    float patch = lerp(1.0, 0.15 + 0.85 * smoothstep(0.4, 0.6, n), blood);
    colour = b.rgb * lerp(1.0, 0.55 + 0.45 * n, blood);
    return saturate(ring * along * a.w * patch);
}
float4 PSMain(VSOut i) : SV_TARGET {
    float2 t = float2(lerp(frustum.x, frustum.y, i.uv.x), lerp(frustum.z, frustum.w, i.uv.y));
    float r = length(t);
    float ring = smoothstep(shape.x, max(shape.y, shape.x + 1e-4), r);
    float dark = saturate(max(ring, shape.z));
    // Black by `dark`, over the sting's colour by `s`.
    float s = saturate(smoothstep(sting.x, max(sting.y, sting.x + 1e-4), r) * sting.z);
    float alpha0 = 1.0 - (1.0 - dark) * (1.0 - s);
    float3 premult0 = tint.rgb * (s * (1.0 - dark));
    // The cues over them.
    float2 d = t / max(r, 1e-4);
    float3 c0, c1, c2, c3;
    float a0 = Lobe(d, r, lobeA0, lobeB0, inset.x, c0);
    float a1 = Lobe(d, r, lobeA1, lobeB1, inset.y, c1);
    float a2 = Lobe(d, r, lobeA2, lobeB2, inset.z, c2);
    float a3 = Lobe(d, r, lobeA3, lobeB3, inset.w, c3);
    float low = smoothstep(lowRing.x, max(lowRing.y, lowRing.x + 1e-4), r) * cueRing.z;
    float3 lowColour = float3(0.35, 0.0, 0.0);
    float sum = a0 + a1 + a2 + a3 + low;
    float cueAlpha = 1.0 - (1.0 - a0) * (1.0 - a1) * (1.0 - a2) * (1.0 - a3) * (1.0 - low);
    float3 cue = (c0 * a0 + c1 * a1 + c2 * a2 + c3 * a3 + lowColour * low) / max(sum, 1e-4);
    float alpha = 1.0 - (1.0 - alpha0) * (1.0 - cueAlpha);
    float3 colour = (premult0 * (1.0 - cueAlpha) + cue * cueAlpha) / max(alpha, 1e-4);
    return float4(colour, alpha);
}
