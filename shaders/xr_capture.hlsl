// xr_capture.txt (docs/XR-CAPTURE.md, src/xr/XrCapture.cpp): the recorded eye, put together as the
// runtime puts the headset's view together. One draw per composition layer, in the frame's order,
// into the recording's image (B8G8R8A8 sRGB: sampled and blended in linear, as the runtime does),
// each a full-screen triangle over the eye's region. Per pixel: the camera's ray (the eye's
// tangents across the region), then the layer's uv on it:
//   kind 0, a projection view: the ray turned into that view (rotation only), by its tangents;
//   kind 1, a quad: the ray against its plane (both faces), by its size;
//   kind 2, a cylinder (XR_KHR_composition_layer_cylinder): the ray against the arc, from inside.
// Out of the layer: nothing (alpha 0). The colour premultiplied out of here; the pipeline blends
// ONE, INV_SRC_ALPHA. src/xr/XrCaptureMath.h is this on the CPU (tests/xr_capture_selftest.cpp).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing of
// constants, no branches and no discard: every kind is worked out and the one asked for is picked.
cbuffer Constants : register(b0) {
    float4 cam;     // tanX = cam.x + u * cam.y, tanY = cam.z + v * cam.w (the region's uv, v down)
    float4 kind;    // x: 0 projection, 1 quad, 2 cylinder; y: 0 opaque, 1 premultiplied, 2 unpremultiplied
    float4 rect;    // the texture's part: u0, v0, du, dv
    float4 centre;  // quad/cylinder: centre (camera space), radius; projection: tangents l, r, u, d
    float4 ax;      // its x axis, the quad's half width / the cylinder's angle (projection: rotation row 1)
    float4 ay;      // its y axis, the quad's half height / the cylinder's height (row 2)
    float4 az;      // its z axis, the quad's normal (row 3)
    float4 texel;   // 1/width, 1/height of the texture
};
Texture2D<float4> image : register(t0);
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

float Inside(float2 uv) {
    return step(0.0, uv.x) * step(uv.x, 1.0) * step(0.0, uv.y) * step(uv.y, 1.0);
}

// The arc at one root: its uv and whether the point is on it.
float3 ArcAt(float3 o, float3 l, float t) {
    float3 p = o + l * t;
    float phi = atan2(p.x, -p.z);
    float2 uv = float2(phi / max(ax.w, 1e-4) + 0.5, 0.5 - p.y / max(ay.w, 1e-4));
    return float3(uv, Inside(uv) * step(0.0, t));
}

float4 PSMain(VSOut input) : SV_Target {
    float3 d = float3(cam.x + input.uv.x * cam.y, cam.z + input.uv.y * cam.w, -1.0);

    // A projection view.
    float3 pv = float3(dot(ax.xyz, d), dot(ay.xyz, d), dot(az.xyz, d));
    float ahead = step(1e-6, -pv.z);
    float pz = max(-pv.z, 1e-6);
    // (Each kind's numbers are worked out from every kind's constants: the divisions are kept off
    // zero, and the pick below is a select, so another kind's infinity never reaches this one.)
    float spanX = centre.y - centre.x;
    float spanY = centre.z - centre.w;
    spanX = abs(spanX) < 1e-6 ? 1e-6 : spanX;
    spanY = abs(spanY) < 1e-6 ? 1e-6 : spanY;
    float2 uvP = float2((pv.x / pz - centre.x) / spanX, (centre.z - pv.y / pz) / spanY);
    float okP = ahead * Inside(uvP);

    // A quad: half sizes in ax.w and ay.w (so the uv is hit / (2 * half) + 0.5).
    float denom = dot(d, az.xyz);
    float facing = step(1e-6, abs(denom));
    float safe = denom + (1.0 - facing) * 1e-6;
    float t = dot(centre.xyz, az.xyz) / safe;
    float3 hit = d * t - centre.xyz;
    float2 uvQ = float2(dot(hit, ax.xyz) / max(2.0 * ax.w, 1e-6) + 0.5,
                        0.5 - dot(hit, ay.xyz) / max(2.0 * ay.w, 1e-6));
    float okQ = facing * step(0.0, t) * Inside(uvQ);

    // A cylinder: the ray in its frame (origin o, direction l), against x^2 + z^2 = r^2.
    float3 o = float3(-dot(centre.xyz, ax.xyz), -dot(centre.xyz, ay.xyz), -dot(centre.xyz, az.xyz));
    float3 l = float3(dot(d, ax.xyz), dot(d, ay.xyz), dot(d, az.xyz));
    float a = max(l.x * l.x + l.z * l.z, 1e-12);
    float b = 2.0 * (o.x * l.x + o.z * l.z);
    float c = o.x * o.x + o.z * o.z - centre.w * centre.w;
    float disc = b * b - 4.0 * a * c;
    float real = step(0.0, disc);
    float sq = sqrt(max(disc, 0.0));
    float3 nearArc = ArcAt(o, l, (-b - sq) / (2.0 * a));
    float3 farArc = ArcAt(o, l, (-b + sq) / (2.0 * a));
    float2 uvC = lerp(farArc.xy, nearArc.xy, nearArc.z);
    float okC = real * max(nearArc.z, farArc.z);

    // Selects, not sums: a NaN in a kind not asked for never gets through (0 times NaN is NaN).
    float2 uv = kind.x < 0.5 ? uvP : (kind.x < 1.5 ? uvQ : uvC);
    float ok = kind.x < 0.5 ? okP : (kind.x < 1.5 ? okQ : okC);

    // Four taps a quarter of a pixel's footprint apart (the eye is usually larger than the
    // recording), held to two texels so a layer's edge does not smear.
    float2 st = rect.xy + saturate(uv) * rect.zw;
    float2 dx = clamp(ddx(st) * 0.25, -2.0 * texel.xy, 2.0 * texel.xy);
    float2 dy = clamp(ddy(st) * 0.25, -2.0 * texel.xy, 2.0 * texel.xy);
    float4 colour = 0.25 * (image.SampleLevel(linearClamp, st + dx + dy, 0.0) +
                            image.SampleLevel(linearClamp, st + dx - dy, 0.0) +
                            image.SampleLevel(linearClamp, st - dx + dy, 0.0) +
                            image.SampleLevel(linearClamp, st - dx - dy, 0.0));
    float opaque = step(kind.y, 0.5);
    float unpremultiplied = step(1.5, kind.y);
    float alpha = lerp(colour.a, 1.0, opaque);
    float3 rgb = colour.rgb * lerp(1.0, colour.a, unpremultiplied);
    return float4(rgb, alpha) * ok;
}
