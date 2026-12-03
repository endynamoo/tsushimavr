// The torso gadgets' meshes (render/GadgetMesh.h): lit from above, with a depth of their own.
// A face turned away from the eye gets alpha 0, and blending leaves the image as it was there.
// A part with a texture of the game's (paint.x 1) takes its colour from it; one without (0)
// from its vertices.
//
// Straight code only, in the form render/ShaderSet.h's other shaders were made safe in for a
// tester's NVIDIA driver: no loops, no indexing, no branches, no discard. The texture is
// sampled on every pixel, and the paint picks between it and the vertices' colour by a lerp.
#if defined(__HLSL_VERSION) && __HLSL_VERSION >= 2021
#define PICK(c, a, b) select(c, a, b)
#else
#define PICK(c, a, b) ((c) ? (a) : (b))
#endif

cbuffer Constants : register(b0) {
    float4 row0;  // clip = (row0 . p, row1 . p, row2 . p, row3 . p) for p = (position, 1)
    float4 row1;
    float4 row2;
    float4 row3;
    float4 eye;    // xyz: the eye, in the mesh's space
    float4 light;  // xyz: toward the light, in the mesh's space; w: the ambient share
    float4 tint;   // rgb: times the colour; a: alpha
    float4 paint;  // x: the texture's share of the colour (1 or 0)
};

// Its bytes as stored, sRGB-encoded as the vertices' colours and the image are; mip mapped,
// wrapping, anisotropic (the root signature's static sampler).
Texture2D colourMap : register(t0);
SamplerState colourSampler : register(s0);

struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float2 uv : TEXCOORD0;
    float3 color : COLOR;
};

struct VSOut {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 shade : TEXCOORD1;  // the light and the tint, times the colour
    float2 uv : TEXCOORD2;
    float facing : TEXCOORD0;
};

VSOut VSMain(VSIn v) {
    float4 p = float4(v.position, 1.0);
    VSOut o;
    o.position = float4(dot(row0, p), dot(row1, p), dot(row2, p), dot(row3, p));
    float3 n = normalize(v.normal);
    float lit = light.w + (1.0 - light.w) * saturate(dot(n, light.xyz));
    o.color = v.color;
    o.shade = tint.rgb * lit;
    o.uv = v.uv;
    o.facing = dot(n, eye.xyz - v.position);
    return o;
}

float4 PSMain(VSOut i) : SV_TARGET {
    float3 texel = colourMap.Sample(colourSampler, i.uv).rgb;
    float3 base = lerp(i.color, texel, paint.x);
    return float4(base * i.shade, PICK(i.facing > 0.0, tint.a, 0.0));
}
