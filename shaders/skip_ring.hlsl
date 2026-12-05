// The cutscene skip's ring (render/SkipRing.cpp, game/CutsceneSkip.h, docs/CUTSCENE-SKIP.md):
// a 4:1 quad with a dark pill, a ring on its left that fills clockwise from the top as A is
// held, and "Skipping cutscene" with "Hold A" under it on its right, from a coverage mask
// (render/SkipRingImage.h, 1024 x 256 bytes in a raw buffer). With mode 1 the same pipeline
// dims the whole image instead (while the skip runs).
//
// The four corners come in clip space from the CPU, so no matrix is needed here; a corner
// behind the eye is clipped by the GPU.
//
// Straight code for the NVIDIA driver (render/ShaderSet.h): no loops, no indexing of
// constants, no branches and no discard. Selects are made with lerp and step.

cbuffer Ring : register(b0) {
    float4 corner0;  // top left (clip space)
    float4 corner1;  // top right
    float4 corner2;  // bottom left
    float4 corner3;  // bottom right
    float4 info;     // alpha, fill (0 to 1), skipping (0 or 1), mode (0 the ring, 1 the dim)
};
ByteAddressBuffer mask : register(t0);

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
};

// A triangle strip of 4: 0 top left, 1 top right, 2 bottom left, 3 bottom right.
VSOut VSMain(uint id : SV_VertexID) {
    float a = (float)(id & 1u);
    float b = (float)((id >> 1u) & 1u);
    VSOut output;
    output.position = corner0 * ((1.0 - a) * (1.0 - b)) + corner1 * (a * (1.0 - b)) +
                      corner2 * ((1.0 - a) * b) + corner3 * (a * b);
    output.uv = float2(a, b);
    return output;
}

// One byte of the mask, 0 to 1. x in 0..1023, y in 0..255.
float Texel(int x, int y) {
    uint index = (uint)(y * 1024 + x);
    uint word = mask.Load((index >> 2u) << 2u);
    return (float)((word >> ((index & 3u) * 8u)) & 255u) / 255.0;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float alpha = saturate(info.x);
    float fill = saturate(info.y);
    float skipping = saturate(info.z);
    float dim = saturate(info.w);

    // The label, bilinear.
    float2 p = float2(uv.x * 1024.0 - 0.5, uv.y * 256.0 - 0.5);
    float2 base = floor(p);
    float2 f = p - base;
    int x0 = (int)clamp(base.x, 0.0, 1023.0);
    int x1 = (int)clamp(base.x + 1.0, 0.0, 1023.0);
    int y0 = (int)clamp(base.y, 0.0, 255.0);
    int y1 = (int)clamp(base.y + 1.0, 0.0, 255.0);
    float top = lerp(Texel(x0, y0), Texel(x1, y0), f.x);
    float bottom = lerp(Texel(x0, y1), Texel(x1, y1), f.x);
    float text = lerp(top, bottom, f.y);
    // Row 1 always; row 2 (y 120 to 178) while A is held; row 3 (y 180 on) once the skip runs.
    float row2 = step(120.0 / 256.0, uv.y) * step(uv.y, 178.0 / 256.0);
    float row3 = step(180.0 / 256.0, uv.y);
    text = text * (1.0 - row2 * skipping) * (1.0 - row3 * (1.0 - skipping));

    // The ring: centre (128, 128) of the mask's pixels, radii 78 to 100.
    float2 q = float2(uv.x * 1024.0, uv.y * 256.0) - float2(128.0, 128.0);
    float r = length(q);
    float band = smoothstep(76.0, 79.0, r) * (1.0 - smoothstep(99.0, 102.0, r));
    // Clockwise from the top: 0 at 12 o'clock, 0.25 at 3.
    float turn = frac(atan2(q.x, -q.y) / 6.28318530718 + 1.0);
    float filled = band * step(turn, fill) * step(0.001, fill);

    // The pill: rounded ends (radius = half the height), a soft rim.
    float2 s = float2(uv.x * 4.0, uv.y);  // in units of the height
    float cx = clamp(s.x, 0.5, 3.5);
    float pill = 1.0 - smoothstep(0.47, 0.5, length(s - float2(cx, 0.5)));

    float3 color = float3(0.05, 0.06, 0.08);
    color = lerp(color, float3(0.30, 0.32, 0.36), band);
    color = lerp(color, float3(1.0, 1.0, 1.0), filled);
    color = lerp(color, float3(1.0, 1.0, 1.0), text);
    float shown = lerp(0.82, 1.0, max(text, band)) * pill * alpha;

    // Mode 1: the whole image black while the skip runs (the owner: "blink through the cutscene").
    color = lerp(color, float3(0.0, 0.0, 0.0), dim);
    shown = lerp(shown, alpha, dim);
    return float4(color, shown);
}
