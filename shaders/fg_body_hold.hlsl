// game-fg's body hold (render/FgBodyHold.h, game_fg.txt body_hold=): over an eye's made frame, every
// pixel that is near in either of the eye's two real images and is not the ground plane under him
// (his own body, the horse, what his hands hold, the creator's look) comes from the newer real image,
// turned to the made frame's camera by the turn only (blended by the alpha).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing of
// constants, no branches and no discard. FgBodyHold.h does the same on the CPU (tested).
cbuffer Constants : register(b0) {
    float4 c0;   // tanH, tanV, strength, near (cm)
    float4 c1;   // the made camera's forward (world), the ground's height from it (cm)
    float4 c2;   // its right, 1 at a cut
    float4 c3;   // its up, 1: the plane known
    float4 c4;   // the newer image's forward on the made camera's (forward, right, up)
    float4 c5;   // its right
    float4 c6;   // its up
    float4 c7;   // the newer camera from the made one on its own axes (cm), the plane's slack (cm)
    float4 c8;   // the earlier image's forward
    float4 c9;   // its right
    float4 c10;  // its up
    float4 c11;  // the earlier camera from the made one on its own axes (cm), 1: its depth there
    float4 c12;  // the depth to cm: x / (depth * y + z); w: far (cm; 0: no far hold)
};
Texture2D<float4> realImage : register(t0);
Texture2D<float> newerDepth : register(t1);
Texture2D<float> earlierDepth : register(t2);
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
float DepthCm(Texture2D<float> depth, float2 uv) {
    uint w, h;
    depth.GetDimensions(w, h);
    int2 texel = int2(clamp(uv, 0.0, 0.9999) * float2(w, h));
    float d = depth.Load(int3(texel, 0));
    return c12.x / (d * c12.y + c12.z);
}
// FgBodyHold.h Body: near and not the plane.
float Body(float cm, float ahead, float plane) {
    float close = 1.0 - smoothstep(c0.w, c0.w * 1.25, cm);
    float slack = max(c7.w, 0.12 * ahead);
    float ground = plane * (1.0 - smoothstep(slack, 2.0 * slack, abs(cm - ahead)));
    return close * (1.0 - ground);
}
float Inside(float2 uv) {
    return step(0.0, uv.x) * step(uv.x, 1.0) * step(0.0, uv.y) * step(uv.y, 1.0);
}
float4 PSMain(VSOut i) : SV_TARGET {
    float tx = (i.uv.x * 2.0 - 1.0) * c0.x;
    float ty = (1.0 - i.uv.y * 2.0) * c0.y;
    float3 m = float3(1.0, tx, ty);
    // The plane: where the made frame's ray meets it (t along the ray, cm).
    float dz = c1.z + tx * c2.z + ty * c3.z;
    float t = c1.w / min(dz, -1e-4);
    float plane = c3.w * step(dz, -1e-4) * step(0.0, t);
    // The newer image, by the turn only.
    float na = dot(c4.xyz, m);
    float nb = dot(c5.xyz, m);
    float nc = dot(c6.xyz, m);
    float ni = 1.0 / max(na, 1e-4);
    float2 nuv = float2(0.5 + 0.5 * nb * ni / c0.x, 0.5 - 0.5 * nc * ni / c0.y);
    float cmNow = DepthCm(newerDepth, nuv);
    float bodyNow = Body(cmNow, t * na - c7.x, plane) * Inside(nuv) * step(1e-4, na);
    // The earlier image, by the turn only: where he was (the old place of an arm) gets the newer
    // image's background.
    float ea = dot(c8.xyz, m);
    float eb = dot(c9.xyz, m);
    float ec = dot(c10.xyz, m);
    float ei = 1.0 / max(ea, 1e-4);
    float2 euv = float2(0.5 + 0.5 * eb * ei / c0.x, 0.5 - 0.5 * ec * ei / c0.y);
    float cmBefore = DepthCm(earlierDepth, euv);
    float bodyBefore = Body(cmBefore, t * ea - c11.x, plane) * Inside(euv) * step(1e-4, ea) * c11.w;
    // far_hold= (FgBodyHold.h Far): far in both images (the newer's alone without the earlier depth).
    float farOn = step(1.0, c12.w);
    float farNow = smoothstep(c12.w, c12.w * 1.25, cmNow);
    float farBefore = lerp(1.0, smoothstep(c12.w, c12.w * 1.25, cmBefore), c11.w);
    float farW = farOn * farNow * farBefore;
    // A cut (FgShadowHold.h IsCut): the whole made frame is the newer image, turned.
    float w = max(max(max(bodyNow, bodyBefore), farW), c2.w) * c0.z * Inside(nuv);
    float4 colour = realImage.SampleLevel(linearClamp, nuv, 0);
    return float4(colour.rgb, w);
}
