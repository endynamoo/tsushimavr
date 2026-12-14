// The VR UI window (xr/UiWindowLayer.cpp, xr/UiWindow.h): a part of the game's UI into a region of
// the window's swapchain image, premultiplied, for an OpenXR quad or cylinder layer. Straight code
// (render/ShaderSet.h: no branches, no loops, no discard): the matte, the decode, the holes and the
// test card are all lerps by constants.
//
// The UI comes from the capture (render/UiWindowShared.h) as two textures, the UI drawn over
// transparent black (t0) and over white (t1): t0's colour is the premultiplied colour, and
// 1 - mean(t1 - t0) the alpha (the capture's UiPremultiplied). Or as one texture in t0 (t1 the
// same), premultiplied or straight.

cbuffer Window : register(b0) {
    float4 source;  // the part of the UI texture: u0, v0, u1, v1
    float4 hole0;   // left out (alpha 0): the eyes' middle; u0, v0, u1, v1 (2,2,2,2: none)
    float4 hole1;   // left out: the subtitles' band, on their own strip
    float4 flags;   // x: the test card (1), y: multiply by alpha (1: straight alpha in),
                    // z: opacity, w: decode display-coded colour for an sRGB target (1)
    float4 more;    // x: matte from the two textures (1)
};
Texture2D<float4> black : register(t0);
Texture2D<float4> white : register(t1);
SamplerState linearClamp : register(s0);

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut output;
    output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

float Inside(float2 p, float4 r) {
    float2 a = step(r.xy, p) * step(p, r.zw);
    return a.x * a.y;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 p = lerp(source.xy, source.zw, input.uv);
    float4 b = black.SampleLevel(linearClamp, p, 0.0);
    float3 w = white.SampleLevel(linearClamp, p, 0.0).rgb;
    // The matte (premultiplied; the colour held to the alpha, as the capture's Unmatte).
    float matteAlpha = saturate(1.0 - dot(saturate(w - b.rgb), float3(1.0, 1.0, 1.0) / 3.0));
    float4 matted = float4(min(saturate(b.rgb), matteAlpha), matteAlpha);
    float4 c = lerp(b, matted, more.x);
    // Premultiplied from here (a straight-alpha single texture is multiplied).
    c.rgb *= lerp(1.0, c.a, flags.y);
    // The decode: unpremultiplied, display-coded to linear, premultiplied again.
    float3 straight = c.rgb / max(c.a, 1.0 / 1024.0);
    float3 decoded = pow(saturate(straight), 2.2) * c.a;
    c.rgb = lerp(c.rgb, decoded, flags.w);

    // The test card: a dark see-through panel, a white grid of eighths of the image, a white
    // border round this region, red at the image's top left (which way up it is).
    float2 cell = abs(frac(p * 8.0 + 0.5) - 0.5);
    float grid = 1.0 - step(0.012, min(cell.x, cell.y));
    float2 edge = min(input.uv, 1.0 - input.uv);
    float border = 1.0 - step(0.008, min(edge.x, edge.y));
    float corner = step(p.x, 0.1) * step(p.y, 0.1);
    float4 card = float4(0.03, 0.03, 0.05, 0.55);
    card = lerp(card, float4(0.85, 0.85, 0.85, 0.9), grid);
    card = lerp(card, float4(1.0, 1.0, 1.0, 1.0), border);
    card = lerp(card, float4(0.9, 0.1, 0.1, 1.0), corner);
    card.rgb *= card.a;
    c = lerp(c, card, flags.x);

    float keep = (1.0 - Inside(p, hole0)) * (1.0 - Inside(p, hole1));
    return saturate(c) * (keep * flags.z);
}
