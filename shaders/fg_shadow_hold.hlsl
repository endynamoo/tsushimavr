// game-fg's shadow hold (render/FgShadowHold.h, game_fg.txt shadow_hold=): over an eye's made frame,
// the patch of ground where his shadow is comes from the newer real image, turned to the made
// frame's camera, with a soft edge (blended by the alpha: render/GameFrameGenGame.cpp).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing
// of constants, no branches and no discard. FgShadowHold.h Weight is the same on the CPU (tested).
cbuffer Constants : register(b0) {
    float4 c0;  // tanH, tanV, strength, feather (cm)
    float4 c1;  // the made camera's forward, the ground's height from it (cm)
    float4 c2;  // its right
    float4 c3;  // its up
    float4 c4;  // the real image's forward on the made camera's (forward, right, up)
    float4 c5;  // its right
    float4 c6;  // its up
    float4 c7;  // the newer capsule: feet.xy, head's shadow.xy (cm from the made camera)
    float4 c8;  // the earlier capsule
    float4 c9;  // the newer radius, the earlier radius, the farthest (cm), 0
    float4 c10; // the newer camera from the made one on its own (forward, right, up) (cm); 1: turned out
    float4 c11; // the newer image's depth to cm: x / (depth * y + z); w: the slack (cm), 0 no depth gate
};
Texture2D<float4> realImage : register(t0);
// The newer image's depth (the game's, R32_FLOAT, at its render size: read stretched), or a null view.
Texture2D<float> realDepth : register(t1);
SamplerState linearClamp : register(s0);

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
float Capsule(float2 p, float2 a, float2 b) {
    float2 ab = b - a;
    float2 ap = p - a;
    float t = saturate(dot(ap, ab) / max(dot(ab, ab), 1e-6));
    return length(ap - ab * t);
}
float4 PSMain(VSOut i) : SV_TARGET {
    float tx = (i.uv.x * 2.0 - 1.0) * c0.x;
    float ty = (1.0 - i.uv.y * 2.0) * c0.y;
    float3 d = c1.xyz + tx * c2.xyz + ty * c3.xyz;
    float down = step(d.z, -1e-4);
    float t = c1.w / min(d.z, -1e-4);
    float inReach = step(0.0, t) * step(t, c9.z);
    float2 p = d.xy * t;
    float m0 = 1.0 - smoothstep(c9.x - c0.w, c9.x, Capsule(p, c7.xy, c7.zw));
    float m1 = 1.0 - smoothstep(c9.y - c0.w, c9.y, Capsule(p, c8.xy, c8.zw));
    float w = max(m0, m1) * down * inReach * c0.z;
    float3 m = float3(1.0, tx, ty);
    // The ground point this pixel sees, from the newer image's camera (its move turned out too);
    // off the ground (no patch there) the direction only.
    float g = down * inReach * c10.w;
    float s = g * t + (1.0 - g);
    float ra = s * dot(c4.xyz, m) - g * c10.x;
    float rb = s * dot(c5.xyz, m) - g * c10.y;
    float rc = s * dot(c6.xyz, m) - g * c10.z;
    float ia = 1.0 / max(ra, 1e-4);
    float2 uv = float2(0.5 + 0.5 * rb * ia / c0.x, 0.5 - 0.5 * rc * ia / c0.y);
    float4 colour = realImage.SampleLevel(linearClamp, uv, 0);
    // The depth gate (FgShadowHold.h DepthKeep): only where the newer image's surface is the plane's
    // point; the horse, the rider's legs and hands keep AMD's made frame.
    uint dw, dh;
    realDepth.GetDimensions(dw, dh);
    int2 texel = int2(clamp(uv, 0.0, 0.9999) * float2(dw, dh));
    float depth = realDepth.Load(int3(texel, 0));
    float cm = c11.x / (depth * c11.y + c11.z);
    float slack = max(c11.w, 0.12 * ra);
    float keep = 1.0 - smoothstep(slack, 2.0 * slack, abs(cm - ra));
    keep = lerp(1.0, keep, step(1e-3, c11.w));
    return float4(colour.rgb, w * keep);
}
