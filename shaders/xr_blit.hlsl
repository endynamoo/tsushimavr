cbuffer Overlay : register(b1) {
    float4 hand;
    float4 sword;
    float4 arms[4];
    float4 target;
    float4 training;
    float4 cameraPosition;
    float4 cameraOrientation;
    float4 tanFov;
    float panelMode;
};
cbuffer Body : register(b2) {
    float4 body[4];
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

float3 RotateByQuat(float3 v, float4 q) {
    float3 t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

float4 PSMain(VSOut input) : SV_Target {
    if (panelMode > 0.5) {
        const float4 background = float4(0.02, 0.02, 0.03, 1.0);
        float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
        float tanX = lerp(tanFov.x, tanFov.y, (ndc.x + 1.0) * 0.5);
        float tanY = lerp(tanFov.z, tanFov.w, (ndc.y + 1.0) * 0.5);
        float3 direction = RotateByQuat(normalize(float3(tanX, tanY, -1.0)),
                                        cameraOrientation);
        if (abs(direction.z) < 1e-5) return background;
        float t = (-2.0 - cameraPosition.z) / direction.z;
        if (t <= 0.0) return background;
        float3 hit = cameraPosition.xyz + direction * t;
        float2 panelUv = float2(hit.x / 1.6 + 0.5, 0.5 - hit.y / 0.9);
        if (panelUv.x < 0.0 || panelUv.x > 1.0 || panelUv.y < 0.0 || panelUv.y > 1.0) {
            return background;
        }
        return source.Sample(linearSampler, panelUv);
    }

    float4 color = source.Sample(linearSampler, input.uv);
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    for (int arm = 0; arm < 4; ++arm) {
        if (arms[arm].x > -1.5) {
            float2 ab = arms[arm].zw - arms[arm].xy;
            float len2 = max(dot(ab, ab), 1e-6);
            float t = saturate(dot(ndc - arms[arm].xy, ab) / len2);
            float d = length(ndc - (arms[arm].xy + ab * t));
            if (d < 0.009) {
                color = float4(0.2, 0.8, 1.0, 1.0);
            }
        }
    }
    if (training.x > 0.5) {
        for (int i = 0; i < 3; ++i) {
            float2 origin = float2(0.02 + i * 0.035, 0.02);
            if (input.uv.x > origin.x && input.uv.x < origin.x + 0.03 &&
                input.uv.y > origin.y && input.uv.y < origin.y + 0.03) {
                float value = i == 0 ? training.y : (i == 1 ? training.z : training.w);
                color = value > 0.5 ? float4(0.2, 1.0, 0.3, 1.0)
                                    : float4(0.15, 0.15, 0.18, 1.0);
            }
        }
    }
    for (int limb = 0; limb < 4; ++limb) {
        if (body[limb].x > -1.5) {
            float2 ab = body[limb].zw - body[limb].xy;
            float len2 = max(dot(ab, ab), 1e-6);
            float t = saturate(dot(ndc - body[limb].xy, ab) / len2);
            float d = length(ndc - (body[limb].xy + ab * t));
            if (d < 0.009) {
                color = float4(0.4, 1.0, 0.5, 1.0);
            }
        }
    }
    if (target.x > -1.5) {
        float2 ab = target.zw - target.xy;
        float len2 = max(dot(ab, ab), 1e-6);
        float t = saturate(dot(ndc - target.xy, ab) / len2);
        float d = length(ndc - (target.xy + ab * t));
        if (d < 0.012) {
            color = float4(1.0, 0.2, 0.6, 1.0);
        }
    }
    if (hand.z > 0.5) {
        if (distance(ndc, hand.xy) < 0.035) {
            color = float4(0.15, 1.0, 0.35, 1.0);
        }
    }
    if (sword.x > -1.5) {
        float2 ab = sword.zw - sword.xy;
        float len2 = max(dot(ab, ab), 1e-6);
        float t = saturate(dot(ndc - sword.xy, ab) / len2);
        float d = length(ndc - (sword.xy + ab * t));
        if (d < 0.012) {
            color = float4(0.75, 0.9, 1.0, 1.0);
        }
    }
    return color;
}
