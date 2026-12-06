// One eye made from the game's middle view and its depth (native_stereo.txt,
// docs/NATIVE-STEREO.md, render/NativeStereo.h has the same steps in C++ for the self-test).
//
// A grid over the game's image, one vertex per `grid` texels, drawn as two triangles per cell
// with no vertex buffer (SV_VertexID). Each vertex reads the game's depth (reverse-Z) at its
// texel and moves sideways by shift / z: the eye's parallax. The depth test (the mod's own
// buffer, cleared to 0, GREATER_EQUAL, the game's depth values) keeps the nearest surface where
// cells fold over each other. A cell whose corners lie at very different distances is an edge:
// it is stretched over what the middle view did not see, so it is drawn behind everything at the
// distance of its farthest corner and in that corner's colour (the background).
//
// Straight code (render/ShaderSet.h): no loops, no branches, no discard, no indexing of
// constants. Culling is off in the pipeline: folded cells are drawn the other way round.
cbuffer Params : register(b0) {
    float4 a;  // x: shift (-offset / tanH, cm); y, z, w: z = y / (d * z + w)
    float4 b;  // x: cells across; y: cells down; z: texels per cell; w: edge (relative)
    float4 c;  // x: width; y: height (texels); z: 1 to tint edge cells; w: unused
};

Texture2D<float4> colourTexture : register(t0);
Texture2D<float> depthTexture : register(t1);
SamplerState linearSampler : register(s0);

struct VSOut {
    float4 position : SV_Position;
    float2 uv : TEXCOORD0;
    float hole : TEXCOORD1;
};

float LinearCm(float d) {
    return a.y / (d * a.z + a.w);
}

// The grid's corner (gx, gy): its texel's centre (0..1) and its depth.
float3 Corner(uint gx, uint gy) {
    const uint grid = (uint)b.z;
    const uint tx = min(gx * grid, (uint)c.x - 1u);
    const uint ty = min(gy * grid, (uint)c.y - 1u);
    const float d = depthTexture.Load(int3(tx, ty, 0));
    return float3((tx + 0.5) / c.x, (ty + 0.5) / c.y, d);
}

VSOut VSMain(uint id : SV_VertexID) {
    const uint cell = id / 6u;
    const uint corner = id - cell * 6u;
    const uint cellsX = (uint)b.x;
    const uint cx = cell % cellsX;
    const uint cy = cell / cellsX;
    const float3 p00 = Corner(cx, cy);
    const float3 p10 = Corner(cx + 1u, cy);
    const float3 p01 = Corner(cx, cy + 1u);
    const float3 p11 = Corner(cx + 1u, cy + 1u);
    // Which corner this vertex is (render/NativeStereo.h CornerX, CornerY).
    const float dx = (float)((0x32u >> corner) & 1u);
    const float dy = (float)((0x2Cu >> corner) & 1u);
    const float3 own = lerp(lerp(p00, p10, dx), lerp(p01, p11, dx), dy);
    // The farthest corner: the least reverse-Z depth.
    const float3 f0 = lerp(p00, p10, step(p10.z, p00.z));
    const float3 f1 = lerp(p01, p11, step(p11.z, p01.z));
    const float3 farthest = lerp(f0, f1, step(f1.z, f0.z));
    const float dNear = max(max(p00.z, p10.z), max(p01.z, p11.z));
    const float hole = step(LinearCm(dNear) * (1.0 + b.w), LinearCm(farthest.z));

    VSOut output;
    output.position = float4(own.x * 2.0 - 1.0 + a.x / LinearCm(own.z), 1.0 - own.y * 2.0,
                             lerp(own.z, farthest.z, hole), 1.0);
    output.uv = lerp(own.xy, farthest.xy, hole);
    output.hole = hole;
    return output;
}

float4 PSMain(VSOut input) : SV_Target {
    const float3 colour = colourTexture.Sample(linearSampler, input.uv).rgb;
    const float tint = input.hole * c.z * 0.7;
    return float4(lerp(colour, float3(1.0, 0.0, 1.0), tint), 1.0);
}
