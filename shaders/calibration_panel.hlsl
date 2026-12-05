// The calibration prompt's panel (render/CalibrationPanel.cpp, game/CalibrationPrompt.h): a
// world-fixed quad drawn over each eye's image, white text and a T-pose figure from a coverage
// mask (render/CalibrationPromptImage.h, 1024 x 1024 bytes in a raw buffer: the prompt in the
// top half, "Done" in the bottom), on a dark panel, with the hold's progress as a bar.
//
// The four corners come in clip space from the CPU (CalibrationPrompt.h Corners), so no matrix
// is needed here; a corner behind the eye is clipped by the GPU.
//
// Straight code for the NVIDIA driver (render/ShaderSet.h): no loops, no indexing of
// constants, no branches and no discard. Selects are made with lerp and step.

cbuffer Panel : register(b0) {
    float4 corner0;  // top left (clip space)
    float4 corner1;  // top right
    float4 corner2;  // bottom left
    float4 corner3;  // bottom right
    float4 info;     // alpha, done (0 or 1), progress (0 to 1), unused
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

// One byte of the mask, 0 to 1. x in 0..1023, y in 0..1023.
float Texel(int x, int y) {
    uint index = (uint)(y * 1024 + x);
    uint word = mask.Load((index >> 2u) << 2u);
    return (float)((word >> ((index & 3u) * 8u)) & 255u) / 255.0;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float done = saturate(info.y);

    // The mask, bilinear, inside this half only.
    float half0 = done * 512.0;
    float2 p = float2(uv.x * 1024.0 - 0.5, uv.y * 512.0 - 0.5);
    float2 base = floor(p);
    float2 f = p - base;
    int x0 = (int)clamp(base.x, 0.0, 1023.0);
    int x1 = (int)clamp(base.x + 1.0, 0.0, 1023.0);
    int y0 = (int)(clamp(base.y, 0.0, 511.0) + half0);
    int y1 = (int)(clamp(base.y + 1.0, 0.0, 511.0) + half0);
    float top = lerp(Texel(x0, y0), Texel(x1, y0), f.x);
    float bottom = lerp(Texel(x0, y1), Texel(x1, y1), f.x);
    float text = lerp(top, bottom, f.y);

    // The panel: dark, with a soft rim.
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y) * 2.0);
    float panel = smoothstep(0.0, 0.012, edge);

    // The bar: rows 214 to 228 of 256, across 6% to 94%.
    float inBarX = step(0.06, uv.x) * step(uv.x, 0.94);
    float inBarY = step(214.0 / 256.0, uv.y) * step(uv.y, 228.0 / 256.0);
    float inBar = inBarX * inBarY;
    float filled = inBar * step(uv.x, 0.06 + 0.88 * saturate(info.z));

    float3 color = float3(0.06, 0.07, 0.09);
    color = lerp(color, float3(0.22, 0.24, 0.27), inBar);
    color = lerp(color, float3(0.30, 0.82, 0.42), filled);
    color = lerp(color, float3(1.0, 1.0, 1.0), text);
    float alpha = lerp(0.86, 1.0, max(text, inBar)) * panel * saturate(info.x);
    return float4(color, alpha);
}
