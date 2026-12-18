// The realm behind the VR main menu (docs/VR-MAIN-MENU.md 3.2, src/render/MenuRealm.h, whose
// cpu::Shade is a copy of this for the self-test: keep the two in step). One full-screen pass
// per eye, opaque, with that eye's rays: a sky from black to a red haze, a dark red ground at
// the player's floor with paper scraps, a pillar of red light ahead, and three rings of paper
// and ink flakes drifting up round the menu's spot. No textures, no game files.
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing
// of constants, no branches and no discard (the flake rings are one function called three times).
cbuffer Constants : register(b0) {
    float4 c0;  // eye.xyz, floorY
    float4 c1;  // right.xyz, tanLeft
    float4 c2;  // up.xyz, tanRight
    float4 c3;  // back.xyz (the eye's +Z), tanDown
    float4 c4;  // tanUp, time, pillarX, pillarZ
    float4 c5;  // anchorX, anchorZ, glow, lobby (1: the 3D lobby over it, render/MenuRealm.h kLobbyDrop/kLobbyCore)
};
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
float Hash(float x, float y) {
    return frac(sin(x * 127.1 + y * 311.7) * 43758.5453);
}
// One ring of flakes: radius R, cell g, rising `rise` m/s. x: how much flake, y: ink (1) or paper.
float2 Flakes(float3 d, float R, float g, float rise, float seed) {
    float3 eye = c0.xyz;
    float2 o = eye.xz - c5.xy;
    float a = max(dot(d.xz, d.xz), 1e-5);
    float b = 2.0 * dot(o, d.xz);
    float c = dot(o, o) - R * R;
    float t = (-b + sqrt(max(b * b - 4.0 * a * c, 0.0))) / (2.0 * a);
    float3 p = eye + d * t;
    float px = p.x - c5.x;
    float pz = p.z - c5.y;
    float s = atan2(pz, px) * R;
    float y = (p.y - c0.w) - c4.y * rise;
    float cx = floor(s / g);
    float cy = floor(y / g);
    float fx = frac(s / g);
    float fy = frac(y / g);
    float h = Hash(cx + seed, cy);
    float h2 = Hash(cy + seed * 1.7, cx + 3.1);
    float2 m = float2(0.2 + 0.6 * h, 0.2 + 0.6 * h2);
    float2 q = float2(fx - m.x, (fy - m.y) * 1.8);
    float size = 0.10 + 0.12 * Hash(cx, cy + seed);
    float spot = smoothstep(size, size * 0.4, length(q));
    float present = h > 0.55 ? 1.0 : 0.0;
    float away = saturate(1.0 - t / 40.0);
    return float2(spot * present * away, h2 > 0.65 ? 1.0 : 0.0);
}
float3 Mix(float3 col, float2 flake) {
    flake.x *= 1.0 - c5.w;  // the 3D lobby draws its own scraps
    float3 tone = flake.y > 0.5 ? float3(0.015, 0.0, 0.0) : float3(0.85, 0.22, 0.12);
    return lerp(col, tone, flake.x);
}
float4 PSMain(VSOut i) : SV_TARGET {
    float3 eye = c0.xyz;
    float floorY = c0.w;
    float tx = lerp(c1.w, c2.w, i.uv.x);
    float ty = lerp(c4.x, c3.w, i.uv.y);
    float3 d = normalize(c1.xyz * tx + c2.xyz * ty - c3.xyz);
    // The sky.
    float3 horizon = float3(0.16, 0.012, 0.008);
    float3 col = lerp(horizon, float3(0.0, 0.0, 0.0), saturate(d.y * 2.5));
    // The ground, at the real floor.
    float down = min(d.y, -1e-4);
    float t = (floorY - c5.w * 0.18 - eye.y) / down;  // 0.18: kLobbyDrop
    float2 gp = eye.xz + d.xz * t;
    float cell = Hash(floor(gp.x * 1.5), floor(gp.y * 1.5));
    float2 f = frac(gp * 1.5) - 0.5;
    float paper = smoothstep(0.35, 0.15, length(f)) * (cell > 0.6 ? 1.0 : 0.0);
    float dist = length(gp - eye.xz);
    float fog = saturate(dist / 40.0);
    float3 ground = float3(0.09 + 0.10 * paper, 0.006 + 0.01 * paper, 0.004 + 0.006 * paper);
    ground = lerp(ground, horizon, fog);
    float onGround = smoothstep(0.0, -0.02, d.y) * (eye.y > floorY ? 1.0 : 0.0);
    col = lerp(col, ground, onGround);
    // The pillar: the ray's nearest approach to its vertical line.
    float2 o = eye.xz - c4.zw;
    float dd = max(dot(d.xz, d.xz), 1e-6);
    float tc = max(-dot(o, d.xz) / dd, 0.0);
    float2 n = o + d.xz * tc;
    float r = length(n);
    float yAt = eye.y + d.y * tc - floorY;
    float tall = saturate(1.0 - yAt / 60.0) * (yAt > -0.5 ? 1.0 : 0.0);
    float core = lerp(1.0, 0.35, c5.w);  // 0.35: kLobbyCore
    float beam = (exp(-r * r / 0.6) * 0.9 * core + exp(-r / 4.0) * 0.12) * tall * c5.z;
    col += float3(1.0, 0.16, 0.06) * beam;
    // The flakes, near to far.
    col = Mix(col, Flakes(d, 2.5, 0.35, 0.25, 1.0));
    col = Mix(col, Flakes(d, 6.0, 0.7, 0.4, 7.0));
    col = Mix(col, Flakes(d, 14.0, 1.5, 0.6, 13.0));
    return float4(col, 1.0);
}
