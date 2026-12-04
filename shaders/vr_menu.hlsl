// The VR menu's panel (render/VrMenuPanel.cpp, game/VrMenu.h, docs/VR-MENU.md): a
// world-fixed quad drawn over each eye's image. White text from a coverage mask
// (render/VrMenuImage.h: 1024 wide, one page under the other, bytes in a raw buffer) on a dark
// panel, and the chosen tab filled with an amber accent.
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
    float4 info;     // alpha, page, page height (px), unused
    float4 tab;      // the chosen tab's box: u0, u1, v0, v1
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

// One byte of the mask, 0 to 1. x in 0..1023, y a row of the whole image.
float Texel(int x, int y) {
    uint index = (uint)(y * 1024 + x);
    uint word = mask.Load((index >> 2u) << 2u);
    return (float)((word >> ((index & 3u) * 8u)) & 255u) / 255.0;
}

float4 PSMain(VSOut input) : SV_Target {
    float2 uv = input.uv;
    float rows = max(info.z, 1.0);
    float page0 = floor(info.y + 0.5) * rows;

    // The mask, bilinear, inside this page only.
    float2 p = float2(uv.x * 1024.0 - 0.5, uv.y * rows - 0.5);
    float2 base = floor(p);
    float2 f = p - base;
    int x0 = (int)clamp(base.x, 0.0, 1023.0);
    int x1 = (int)clamp(base.x + 1.0, 0.0, 1023.0);
    int y0 = (int)(clamp(base.y, 0.0, rows - 1.0) + page0);
    int y1 = (int)(clamp(base.y + 1.0, 0.0, rows - 1.0) + page0);
    float top = lerp(Texel(x0, y0), Texel(x1, y0), f.x);
    float bottom = lerp(Texel(x0, y1), Texel(x1, y1), f.x);
    float text = lerp(top, bottom, f.y);

    // The panel: dark, with a soft rim.
    float edge = min(min(uv.x, 1.0 - uv.x), min(uv.y, 1.0 - uv.y));
    float panel = smoothstep(0.0, 0.010, edge);

    // The chosen tab, with rounded-off corners (a little inset at each corner).
    float inX = step(tab.x, uv.x) * step(uv.x, tab.y);
    float inY = step(tab.z, uv.y) * step(uv.y, tab.w);
    float cornerX = min(uv.x - tab.x, tab.y - uv.x) * 1024.0;
    float cornerY = min(uv.y - tab.z, tab.w - uv.y) * rows;
    float rounded = step(3.0, cornerX + cornerY);
    float chosen = inX * inY * rounded;

    float3 color = float3(0.05, 0.06, 0.08);
    color = lerp(color, float3(0.78, 0.47, 0.12), chosen);  // amber, as the launcher's marks
    color = lerp(color, float3(1.0, 1.0, 1.0), text);
    float alpha = lerp(0.90, 1.0, max(text, chosen)) * panel * saturate(info.x);
    return float4(color, alpha);
}
