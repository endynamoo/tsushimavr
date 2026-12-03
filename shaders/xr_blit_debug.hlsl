// The game's image in the headset with the debug lines over it (debug_overlay.txt): the hand,
// the sword ray, the arms, Jin's body, a target and the training marks. A pipeline of its
// own, made only when debug_overlay.txt is there; xr_blit.hlsl is the one for play. The
// same root signature (HeadTracking.cpp, SetOverlayConstants).
//
// Straight code, as in highlight.hlsl: fixed places in the constants and selects. The panel
// mode that the blit once had (panelMode, always 0 since the panel became a quad layer) is
// left out; the constant stays, for the layout.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#define BOTH(a, b) and(a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#define BOTH(a, b) ((a) && (b))
#endif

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

// Whether ndc is within `width` of the line from seg.xy to seg.zw. x below -1.5 is no line.
bool OnLine(float2 ndc, float4 seg, float width) {
    float2 ab = seg.zw - seg.xy;
    float t = saturate(dot(ndc - seg.xy, ab) / max(dot(ab, ab), 1e-6));
    return BOTH(seg.x > -1.5, length(ndc - (seg.xy + ab * t)) < width);
}

float4 PSMain(VSOut input) : SV_Target {
    float4 color = source.Sample(linearSampler, input.uv);
    float2 ndc = float2(input.uv.x * 2.0 - 1.0, 1.0 - input.uv.y * 2.0);
    const float4 armColor = float4(0.2, 0.8, 1.0, 1.0);
    color = PICK(OnLine(ndc, arms[0], 0.009), armColor, color);
    color = PICK(OnLine(ndc, arms[1], 0.009), armColor, color);
    color = PICK(OnLine(ndc, arms[2], 0.009), armColor, color);
    color = PICK(OnLine(ndc, arms[3], 0.009), armColor, color);
    // Three squares in the top left corner: melee, bow and both hands tracked.
    [unroll]
    for (int i = 0; i < 3; ++i) {
        float2 origin = float2(0.02 + i * 0.035, 0.02);
        bool inside = BOTH(BOTH(training.x > 0.5, all(input.uv > origin)),
                           all(input.uv < origin + 0.03));
        float value = training[i + 1];
        float4 mark = PICK(value > 0.5, float4(0.2, 1.0, 0.3, 1.0), float4(0.15, 0.15, 0.18, 1.0));
        color = PICK(inside, mark, color);
    }
    const float4 bodyColor = float4(0.4, 1.0, 0.5, 1.0);
    color = PICK(OnLine(ndc, body[0], 0.009), bodyColor, color);
    color = PICK(OnLine(ndc, body[1], 0.009), bodyColor, color);
    color = PICK(OnLine(ndc, body[2], 0.009), bodyColor, color);
    color = PICK(OnLine(ndc, body[3], 0.009), bodyColor, color);
    color = PICK(OnLine(ndc, target, 0.012), float4(1.0, 0.2, 0.6, 1.0), color);
    color = PICK(BOTH(hand.z > 0.5, distance(ndc, hand.xy) < 0.035),
                 float4(0.15, 1.0, 0.35, 1.0), color);
    color = PICK(OnLine(ndc, sword, 0.012), float4(0.75, 0.9, 1.0, 1.0), color);
    return color;
}
