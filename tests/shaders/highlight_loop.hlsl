// The scabbard's highlight in the form it had until 2026-12-03 (a loop over dynamically
// indexed constants, branches and a discard), which the owner saw in the headset. Only for
// tests/highlight_selftest.cpp: shaders/highlight.hlsl, the straight form the mod draws with
// now, has to draw the same pixels as this one, on the same constants.
cbuffer Constants : register(b0) {
    float4 points[9];
    float4 info;
};
struct VSOut {
    float4 position : SV_POSITION;
    float2 ndc : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    VSOut o;
    float2 uv = float2((id << 1) & 2, id & 2);
    o.ndc = uv * 2.0 - 1.0;
    o.position = float4(o.ndc, 0.0, 1.0);
    return o;
}
float4 PSMain(VSOut i) : SV_TARGET {
    float2 p = float2(i.ndc.x * info.y, i.ndc.y);
    float best = 1000.0;  // in radiuses: below 1 is on the scabbard
    float bright = 0.0;
    for (int k = 0; k < 8; ++k) {
        float4 a = points[k];
        float4 b = points[k + 1];
        if (a.w > 0.0 && b.w > 0.0) {
            float2 ab = b.xy - a.xy;
            float t = saturate(dot(p - a.xy, ab) / max(dot(ab, ab), 1e-8));
            float radius = max(lerp(a.z, b.z, t), 1e-5);
            float d = length(p - (a.xy + ab * t)) / radius;
            if (d < best) {
                best = d;
                bright = lerp(a.w, b.w, t);
            }
        }
    }
    float side = saturate(best);
    float round = 0.14 + 0.30 * side * side * side;
    float soft = 1.0 - smoothstep(0.85, 1.5, best);
    float alpha = round * soft * bright * info.x;
    if (alpha <= 0.002) {
        discard;
    }
    return float4(1.0, 0.42, 0.04, alpha);
}
