cbuffer Constants : register(b0) {
    float4 streak[8];
    float4 look[4];
    float4 flash;
    float4 info;
    float4 box;
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 place : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    o.place = float2((id & 1) ? box.z : box.x, (id & 2) ? box.w : box.y);
    o.position = float4(o.place.x / info.x, o.place.y, 0.0, 1.0);
    return o;
}
// 70% steel (a cool grey) and 30% white.
static const float3 kGlow = float3(0.88, 0.91, 0.96);  // almost white, a hint of steel

float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = i.place;
    float3 light = 0.0;
    for (int k = 0; k < 8; ++k) {
        float2 size = (k & 1) ? look[k / 2].zw : look[k / 2].xy;
        if (size.y > 0.0) {
            float2 ab = streak[k].zw - streak[k].xy;
            float t = saturate(dot(p - streak[k].xy, ab) / max(dot(ab, ab), 1e-8));
            float2 off = p - (streak[k].xy + ab * t);
            float radius = max(size.x, info.y);
            float d = dot(off, off) / (radius * radius);
            // A wide white-hot middle, an almost white glow round it, and weaker at the
            // tail.
            float3 color = float3(1.0, 1.0, 1.0) * exp(-0.6 * d) +
                           kGlow * (0.45 * exp(-d / 9.0));
            light += color * (size.y * lerp(0.2, 1.0, t));
        }
    }
    if (flash.w > 0.0) {
        float2 off = (p - flash.xy) / max(flash.z, 1e-5);
        float d = dot(off, off);
        light += flash.w * (float3(1.0, 1.0, 1.0) * exp(-12.0 * d) +
                            kGlow * (0.5 * exp(-3.0 * d)));
    }
    // Blinding, but not more than full white: what is over it fades to white, not past it.
    light = 1.0 - exp(-1.6 * light);
    return float4(light, 0.0);
}
