// The HUD's mip chain (the VR UI rework's R6, vr_ui.txt `hud_texture sharp`, xr/HudLayer.cpp):
// each level from the one above it, a pixel the mean of the four under it (one linear sample at
// their shared corner, the level above being twice the size). The HUD's image is premultiplied,
// so the mean keeps its edges clean. Straight code, as the other shaders (render/ShaderSet.h).
// The same shader then fills the runtime's one-level image from the whole chain: `lod` is 0 for
// the levels (each SRV holds one level), and xr/VrUi.h SharpHudImage's lod for that last pass
// (a trilinear sample between the two levels nearest the runtime's size). The single quad's
// linger draws a held copy of the runtime's image with it too, at `fade`, under the live one.
Texture2D<float4> source : register(t0);
SamplerState linearSampler : register(s0);

cbuffer Level : register(b0) {
    float lod;
    float fade;  // 1 for the chain and the runtime's image; the single quad's linger (xr/HudSingle.h
                 // Presence::Fade) draws its held image under the live one at this share
};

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
    return source.SampleLevel(linearSampler, input.uv, lod) * fade;  // premultiplied: all four
}
