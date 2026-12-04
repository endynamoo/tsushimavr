// The torso gadgets' meshes (render/GadgetMesh.h): lit from above, with a depth of their own.
// A face turned away from the eye gets alpha 0, and blending leaves the image as it was there.
// A part with a texture of the game's (paint.x 1) takes its colour from it; one without (0)
// from its vertices. With the game's depth for the image (t2; not fed in the game yet), a pixel behind
// the game's own surface (a wall, an enemy, Jin) gets alpha 0 too (docs/GAME-DEPTH-PLAN.md).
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
    float4 paint;  // x: the texture's share of the colour (1 or 0); y: 1 lit by the scene
                   // (the game's image is bound at t1); zw: 1 / the target's size
    float4 depth;  // the game's depth at t2 (render/GameDepth.h): its distance from the eye is
                   // x / (d * y + z) cm; w: how far behind that a pixel still shows (cm), 1e30
                   // when the game's depth is not used (game_depth.txt)
};

// Its bytes as stored, sRGB-encoded as the vertices' colours and the image are; mip mapped,
// wrapping, anisotropic (the root signature's static sampler).
Texture2D colourMap : register(t0);
SamplerState colourSampler : register(s0);
// The game's own image for this eye, as the blit stretched it over the target (so a pixel's
// place in the target is its place in it). Read around a gadget, it is the light there: the
// gadgets are lit by the scene (the owner, bout 119: "get these gadgets to actually be
// shaded"). It does not hold the gadgets (they are drawn over its copy).
Texture2D sceneImage : register(t1);
// The game's own depth for this eye's image (reverse-Z, R32_FLOAT), copied from its depth
// buffer at present; a null view (all 0: the sky, nothing in front) when there is none.
Texture2D<float> gameDepth : register(t2);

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
    float viewCm : TEXCOORD3;  // the distance along the view (clip w), cm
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
    o.viewCm = o.position.w;
    return o;
}

float3 SceneAt(float2 at, int2 last) {
    float3 c = sceneImage.Load(int3(clamp(int2(at), int2(0, 0), last), 0)).rgb;
    return c * c;  // about linear (the image is sRGB-encoded)
}

float4 PSMain(VSOut i) : SV_TARGET {
    float3 texel = colourMap.Sample(colourSampler, i.uv).rgb;
    float3 base = lerp(i.color, texel, paint.x);
    float3 flat = base * i.shade;
    // The light around it: five reads of the game's image, here and 3% of its height away.
    uint w = 1, h = 1;
    sceneImage.GetDimensions(w, h);
    float2 size = float2(max(w, 1u), max(h, 1u));
    float2 at = i.position.xy * paint.zw * size;
    int2 last = int2(size) - int2(1, 1);
    float r = 0.03 * size.y;
    float3 around = (SceneAt(at, last) + SceneAt(at + float2(r, 0.0), last) +
                     SceneAt(at - float2(r, 0.0), last) + SceneAt(at + float2(0.0, r), last) +
                     SceneAt(at - float2(0.0, r), last)) * 0.2;
    // What lies around reflects about 0.18 of its light: the light is that over 0.18, at
    // most 1.6 (a bright sky behind is not all on it). Its own shape's light on top.
    float3 light = min(around * (1.0 / 0.18), float3(1.6, 1.6, 1.6));
    float3 scene = sqrt(saturate(base * base * light * i.shade));
    // The game's surface at this pixel: a mesh behind it by more than depth.w is not shown
    // (alpha 0 leaves the game's image). step, not a branch: 1 where it shows.
    uint dw = 1, dh = 1;
    gameDepth.GetDimensions(dw, dh);
    float2 dsize = float2(max(dw, 1u), max(dh, 1u));
    int2 dtexel = clamp(int2(i.position.xy * paint.zw * dsize), int2(0, 0), int2(dsize) - int2(1, 1));
    float d = gameDepth.Load(int3(dtexel, 0));
    float gameCm = depth.x / (d * depth.y + depth.z);
    float keep = step(i.viewCm, gameCm + depth.w);
    return float4(lerp(flat, scene, paint.y), PICK(i.facing > 0.0, tint.a, 0.0) * keep);
}
