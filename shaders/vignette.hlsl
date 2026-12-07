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
cbuffer Constants : register(b0) {
    float4 frustum;  // the tangents of the image's left, right, up and down edges (left, down < 0)
    float4 shape;    // the clear middle's tangent, the dark edge's, the whole view's fade, unused
    float4 sting;    // the sting's clear middle's tangent, its edge's, its amount, unused
    float4 tint;     // the sting's colour (rgb), unused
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
float4 PSMain(VSOut i) : SV_TARGET {
    float2 t = float2(lerp(frustum.x, frustum.y, i.uv.x), lerp(frustum.z, frustum.w, i.uv.y));
    float r = length(t);
    float ring = smoothstep(shape.x, max(shape.y, shape.x + 1e-4), r);
    float dark = saturate(max(ring, shape.z));
    // Black by `dark`, over the sting's colour by `s`: blended over the image by the alpha.
    float s = saturate(smoothstep(sting.x, max(sting.y, sting.x + 1e-4), r) * sting.z);
    float alpha = 1.0 - (1.0 - dark) * (1.0 - s);
    float3 colour = tint.rgb * (s * (1.0 - dark) / max(alpha, 1e-4));
    return float4(colour, alpha);
}
