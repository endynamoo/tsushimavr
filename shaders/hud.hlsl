// The game's HUD in VR (xr/HudLayer.cpp, xr/HudLayout.h): the game's image drawn into the
// HUD's own image, kept only where the HUD is. Premultiplied: the runtime blends with alpha.
//
// layout = 0 (the band): a band along each side of the image, fading towards the middle
// (HudLayout.h BandAlpha). layout = 1 (the parts): the five rectangles of HudLayout.h
// Parts(), each with a soft rim (PartAlpha); the runtime shows each on a quad of its own.
//
// Straight code for the NVIDIA driver (render/ShaderSet.h): no loops, no indexing, no
// branches and no discard. Selects are made with lerp and step, which never branch.

cbuffer Hud : register(b0) {
    float4 info;  // band, opacity, key (0: off), layout (0 band, 1 parts)
};
Texture2D<float4> source : register(t0);
SamplerState linearSampler : register(s0);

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

// HudLayout.h PartAlpha with kPartFeather (0.012).
float PartAlpha(float2 uv, float4 rect) {
    float2 inside = min(uv - rect.xy, rect.zw - uv);
    return smoothstep(0.0, 0.012, min(inside.x, inside.y));
}

float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float band = info.x;
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float feather = band * 0.25;
    float bandAlpha = 1.0 - smoothstep(band - feather, band, edge);

    // HudLayout.h Parts(): bottom left, bottom right, top left, top right, the subtitles.
    float parts = PartAlpha(uv, float4(0.00, 0.70, 0.32, 1.00));
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.70, 1.00, 1.00)));
    parts = max(parts, PartAlpha(uv, float4(0.00, 0.00, 0.32, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.68, 0.00, 1.00, 0.25)));
    parts = max(parts, PartAlpha(uv, float4(0.32, 0.80, 0.68, 1.00)));

    float a = lerp(bandAlpha, parts, saturate(info.w));
    float3 color = source.Sample(linearSampler, uv).rgb;
    // The key: drop darker pixels, keep the bright HUD. With key 0 it keeps everything.
    float key = info.z;
    float bright = max(color.r, max(color.g, color.b));
    float keyed = smoothstep(key, min(key + 0.1, 1.0), bright);
    a *= lerp(1.0, keyed, step(0.0001, key));
    a *= info.y;
    return float4(color * a, a);
}
