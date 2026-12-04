// The controller overlay (controller_overlay.txt, docs/CONTROLLER-OVERLAY.md): two Touch
// controllers drawn in the game's window, for recordings, with the parts the player presses
// filled. Never in the headset: it is drawn after the window's image was copied for the eyes
// (render/FrameCapture.cpp).
//
// One draw per shape (render/ControllerOverlay.h Shape): a quad around a rounded box, rotated,
// with an outline and a fill, the fill rising from the bottom by `level` (the triggers and grips).
// Everything in pixels. Straight code, as every one of the mod's shaders (render/ShaderSet.h):
// no loops, no indexing of constants, no branches and no discard. The CPU copy of the pixel's
// colour is controlleroverlay::Shade; controller_overlay_selftest compares the two.
cbuffer Constants : register(b0) {
    float4 geo;    // centre x, y; half width, half height (the radius included)
    float4 geo2;   // corner radius, cos and sin of the angle, outline width
    float4 fill;   // its colour and alpha (not premultiplied)
    float4 stroke; // the outline's
    float4 extra;  // fill level 0 to 1 from the bottom, 2 / target width, 2 / target height, unused
};
struct VSOut {
    float4 position : SV_POSITION;
};
VSOut VSMain(uint id : SV_VertexID) {
    float2 corner = float2(float(id & 1u) * 2.0 - 1.0, float((id >> 1u) & 1u) * 2.0 - 1.0);
    float reach = length(geo.zw) + geo2.w + 2.0;
    float2 pixel = geo.xy + corner * reach;
    VSOut o;
    o.position = float4(pixel.x * extra.y - 1.0, 1.0 - pixel.y * extra.z, 0.0, 1.0);
    return o;
}
float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.position.xy - geo.xy;
    float2 l = float2(geo2.y * p.x + geo2.z * p.y, -geo2.z * p.x + geo2.y * p.y);
    float2 q = abs(l) - (geo.zw - geo2.xx);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - geo2.x;
    float inside = saturate(0.5 - d);
    float edge = saturate(geo2.w * 0.5 + 0.5 - abs(d));
    float rise = saturate(l.y - (geo.w - 2.0 * geo.w * extra.x) + 0.5) * saturate(extra.x * 1000.0);
    float fa = inside * rise * fill.a;
    float sa = edge * stroke.a;
    float3 rgb = stroke.rgb * sa + fill.rgb * fa * (1.0 - sa);
    return float4(rgb, sa + fa * (1.0 - sa));
}
