// The VR menu's panel (render/VrMenuPanel.cpp, game/VrMenu.h, docs/VR-MENU.md): a
// world-fixed quad drawn over each eye's image. Paper-white text from a coverage mask
// (render/VrMenuImage.h: 1024 wide, one page under the other, bytes in a raw buffer) on an ink
// panel with soft brushed edges, the chosen tab filled vermilion, the page's seal (its box filled
// vermilion under the kanji the mask holds) and the rule under the tabs in gold: the mod's other
// menus' ink look (game/MenuInk.h; the owner, 2026-12-16: "The entire VR menu needs the same
// makeover as our banners"). The pointers (either hand, game/VrMenu.h
// Aim): a dot where each ray meets the panel and the tab or button under it lit; and, drawn as
// a second quad with info.w = 1, a ray: a thin see-through strip from the fingertip to the dot.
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
    float4 info;     // alpha, page, page height (px), 1 for a pointer's ray
    float4 tab;      // the chosen tab's box: u0, u1, v0, v1
    float4 lit0;     // the box the left hand points at (off the panel: none)
    float4 lit1;     // the right hand's
    float4 dots;     // the left dot's u, v; the right dot's u, v (off the panel: none)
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

// 1 inside a box (u0, u1, v0, v1), with rounded-off corners.
float InBox(float2 uv, float4 box, float rows) {
    float inX = step(box.x, uv.x) * step(uv.x, box.y);
    float inY = step(box.z, uv.y) * step(uv.y, box.w);
    float cornerX = min(uv.x - box.x, box.y - uv.x) * 1024.0;
    float cornerY = min(uv.y - box.z, box.w - uv.y) * rows;
    return inX * inY * step(3.0, cornerX + cornerY);
}

// Smooth value noise in 0..1 along t (no loops: two hashes and a blend).
float Hash1(float i) { return frac(sin(i * 12.9898 + 78.233) * 43758.5453); }
float Noise1(float t) {
    float i = floor(t);
    float f = t - i;
    f = f * f * (3.0 - 2.0 * f);
    return lerp(Hash1(i), Hash1(i + 1.0), f);
}

// The seal's box (px of a page; tools/vr_menu_image.py SEAL_*) and the rule's rows (RULE_Y).
static const float4 kSeal = float4(40.0, 92.0, 22.0, 74.0);
static const float2 kRule = float2(150.0, 163.0);

// A pointer's dot: a white disc with a dark rim, about 7 px across (5 mm on the panel).
float2 Dot(float2 uv, float2 at, float rows) {
    float2 d = float2((uv.x - at.x) * 1024.0, (uv.y - at.y) * rows);
    float r = length(d);
    float disc = 1.0 - smoothstep(6.0, 7.5, r);
    float rim = 1.0 - smoothstep(8.5, 10.0, r);
    return float2(disc, rim);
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

    // The panel: ink with soft brushed edges (each edge's line wanders a few pixels), faint fibres.
    float px = uv.x * 1024.0;
    float py = uv.y * rows;
    float ex = min(px, 1024.0 - px) - 5.0 * Noise1(py / 22.0);
    float ey = min(py, rows - py) - 5.0 * Noise1(px / 24.0 + 7.0);
    float panel = smoothstep(1.0, 17.0, min(ex, ey)) * (0.92 + 0.08 * Noise1(py / 1.6 + 3.0));
    // The page's seal and the gold rule (full pages only: not the first opening's strip).
    float page = step(400.0, rows);
    float seal = page * step(kSeal.x, px) * step(px, kSeal.y) * step(kSeal.z, py) * step(py, kSeal.w);
    float rule = page * step(kRule.x, py) * step(py, kRule.y);

    // The chosen tab, with rounded-off corners (a little inset at each corner).
    float chosen = InBox(uv, tab, rows);
    // What a pointer is on: lit (grey on a dim tab or Close, brighter amber on the chosen one).
    float lit = max(InBox(uv, lit0, rows), InBox(uv, lit1, rows));

    // Ink, warmer toward the top left.
    float3 color = lerp(float3(0.105, 0.067, 0.055), float3(0.047, 0.031, 0.027), saturate(0.55 * uv.y + 0.45 * uv.x));
    color = lerp(color, float3(0.72, 0.20, 0.14), chosen);  // vermilion, as the menus' lit rows
    color = lerp(color, float3(0.33, 0.12, 0.09), lit * (1.0 - chosen));
    color = lerp(color, float3(0.86, 0.30, 0.20), lit * chosen);
    color = lerp(color, float3(0.70, 0.19, 0.13), seal);
    float3 ink = lerp(float3(0.96, 0.93, 0.86), float3(0.87, 0.68, 0.33), rule);  // paper; the rule gold
    color = lerp(color, ink, text);
    float alpha = lerp(0.93, 1.0, max(text, max(chosen, max(lit, seal)))) * panel;

    // The dots, over everything.
    float2 dot0 = Dot(uv, dots.xy, rows);
    float2 dot1 = Dot(uv, dots.zw, rows);
    float rim = max(dot0.y, dot1.y);
    float disc = max(dot0.x, dot1.x);
    color = lerp(color, float3(0.0, 0.0, 0.0), rim);
    color = lerp(color, float3(1.0, 0.92, 0.75), disc);
    alpha = max(alpha, rim);

    // A ray (info.w = 1): white, soft across, fading from the panel (top) to the hand.
    float across = 1.0 - abs(uv.x * 2.0 - 1.0);
    float rayAlpha = 0.55 * smoothstep(0.0, 0.6, across) * lerp(1.0, 0.15, uv.y);
    float ray = step(0.5, info.w);
    color = lerp(color, float3(1.0, 0.95, 0.85), ray);
    alpha = lerp(alpha, rayAlpha, ray) * saturate(info.x);
    return float4(color, alpha);
}
