// The title menu's background in the Legends red (title_background.txt; src/game/TitleBackground.h,
// docs/MAIN-MENU.md "The Legends background"): the game's image in the headset, drawn through
// a red-and-black grade while the title world is loaded. It replaces the blit's pixels (no
// blending; render/TitleGrade.cpp).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing
// of constants, no branches and no discard. The grade is TitleBackground.h's Grade, line for
// line: the luma stretched between params.x and params.y, then three clamped lerps along the
// four colours.
cbuffer Constants : register(b0) {
    float4 stop0;   // near black
    float4 stop1;   // deep red
    float4 stop2;   // Legends red
    float4 stop3;   // warm white
    float4 params;  // the luma that is black, the luma that is white, unused, unused
};
Texture2D<float4> source : register(t0);
SamplerState linearSampler : register(s0);

struct VSOut {
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};
VSOut VSMain(uint id : SV_VertexID) {
    float2 uv = float2((id << 1) & 2, id & 2);
    VSOut o;
    o.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    o.uv = uv;
    return o;
}
float4 PSMain(VSOut i) : SV_TARGET {
    float4 c = source.Sample(linearSampler, i.uv);
    float luma = dot(c.rgb, float3(0.2126, 0.7152, 0.0722));
    float t = saturate((luma - params.x) / max(params.y - params.x, 1e-4)) * 3.0;
    float3 g = lerp(stop0.rgb, stop1.rgb, saturate(t));
    g = lerp(g, stop2.rgb, saturate(t - 1.0));
    g = lerp(g, stop3.rgb, saturate(t - 2.0));
    return float4(g, c.a);
}
