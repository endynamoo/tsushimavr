// The game's image in the headset: one sample per pixel, nothing else. The only pipeline the
// mod needs, so it is the simplest one a driver can get (a tester's NVIDIA driver overflowed
// its shader compiler's stack while the mod made its pipelines, 2026-12-03). The debug lines
// that it used to draw too (debug_overlay.txt) are in xr_blit_debug.hlsl, a pipeline of its
// own that is only made when they are asked for. The root signature (HeadTracking.cpp) is
// the same for both: the constants at b1 and b2 are only read by the debug one.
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
    return source.Sample(linearSampler, input.uv);
}
