// The torso gadgets' meshes (render/GadgetMesh.h): lit from above, with no depth. A face
// turned away from the eye gets alpha 0, and blending leaves the image as it was there.
//
// Straight code only, in the form render/ShaderSet.h's other shaders were made safe in for a
// tester's NVIDIA driver: no loops, no indexing, no branches, no discard.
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
};

struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
};

struct VSOut {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float facing : TEXCOORD0;
};

VSOut VSMain(VSIn v) {
    float4 p = float4(v.position, 1.0);
    VSOut o;
    o.position = float4(dot(row0, p), dot(row1, p), dot(row2, p), dot(row3, p));
    float3 n = normalize(v.normal);
    float lit = light.w + (1.0 - light.w) * saturate(dot(n, light.xyz));
    o.color = v.color * tint.rgb * lit;
    o.facing = dot(n, eye.xyz - v.position);
    return o;
}

float4 PSMain(VSOut i) : SV_TARGET {
    return float4(i.color, PICK(i.facing > 0.0, tint.a, 0.0));
}
