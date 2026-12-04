cbuffer PanelRay : register(b0) { float4x4 invViewProj; };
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

float4 PSMain(VSOut input) : SV_Target {
    const float4 background = float4(0.02, 0.02, 0.03, 1.0);
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    float4 nearPoint = mul(float4(ndc, 0.0, 1.0), invViewProj);
    float4 farPoint = mul(float4(ndc, 1.0, 1.0), invViewProj);
    if (abs(nearPoint.w) < 1e-6 || abs(farPoint.w) < 1e-6) return background;
    nearPoint /= nearPoint.w;
    farPoint /= farPoint.w;
    float3 direction = normalize(farPoint.xyz - nearPoint.xyz);
    if (abs(direction.z) < 1e-5) return background;
    float t = (-2.0 - nearPoint.z) / direction.z;
    if (t <= 0.0) return background;
    float3 hit = nearPoint.xyz + direction * t;
    float2 panelUv = float2(hit.x / 1.6 + 0.5, 0.5 - hit.y / 0.9);
    if (panelUv.x < 0.0 || panelUv.x > 1.0 || panelUv.y < 0.0 || panelUv.y > 1.0) {
        return background;
    }
    return source.Sample(linearSampler, panelUv);
}
