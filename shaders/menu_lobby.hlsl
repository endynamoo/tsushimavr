// The VR main menu's lobby in 3D (render/MenuLobby.h has what and why): the mod's own meshes
// in the realm's layer, each eye with its own view and projection, a depth buffer of their own.
// One shader for every draw, picked by the constants' shares (no branches): the lobby's static
// meshes (the ground, the mask, the pillar), the panel's torii (placed on the panel's quad each
// frame), the paper and ink scraps and the embers (one mesh, many instances, each placed and
// turned from its instance's hashes and the time). Lit by the pillar (a line of red light, its
// reflection in the glossy ink and lacquer), a cold rim and a faint red hemisphere; fogged into
// the realm's own sky and haze (shaders/menu_realm.hlsl). The glowing draws (the pillar and the
// embers) are added to the image (blend one, one).
//
// Straight code, as every one of the mod's shaders (render/ShaderSet.h): no loops, no indexing
// of constants, no branches and no discard.
cbuffer Constants : register(b0) {
    float4 c0;   // world -> clip, row 0
    float4 c1;   // row 1
    float4 c2;   // row 2
    float4 c3;   // row 3
    float4 c4;   // eye.xyz, time
    float4 c5;   // anchorX, anchorZ, forwardX, forwardZ (the lobby's place and level heading)
    float4 c6;   // floorY, drop, pillarX, pillarZ
    float4 c7;   // the panel's middle.xyz, its half width
    float4 c8;   // the panel's right.xyz (unit), its half height
    float4 c9;   // the panel's up.xyz (unit), frame (1: this draw is the panel's torii)
    float4 c10;  // flake, ember (1: this draw's instances are those), unused, additive (1: glowing)
    float4 c11;  // a laser's hit.xyz, its strength (0 none)
    float4 c12;  // the other laser's
    float4 c13;  // glow (the pillar's strength), fog (1 / m), rim, bands (1: the pillar's look)
    float4 c14;  // light (the pillar's light, times), ambient, translucent (paper lit through), unused
};

struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
    float4 extra : TEXCOORD0;  // x, y: the frame's place on the panel; z: glow; w: gloss or phase
    uint id : SV_InstanceID;
};

struct VSOut {
    float4 position : SV_POSITION;
    float3 world : TEXCOORD0;
    float3 normal : TEXCOORD1;
    float3 color : TEXCOORD2;
    float4 extra : TEXCOORD3;
    float flicker : TEXCOORD4;
};

float Hash1(float n) {
    return frac(sin(n * 12.9898 + 4.1414) * 43758.5453);
}

// Turns v about x by a, then y by b, then z by c.
float3 Turn(float3 v, float a, float b, float c) {
    float ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b), cc = cos(c), sc = sin(c);
    float3 x = float3(v.x, v.y * ca - v.z * sa, v.y * sa + v.z * ca);
    float3 y = float3(x.x * cb + x.z * sb, x.y, -x.x * sb + x.z * cb);
    return float3(y.x * cc - y.y * sc, y.x * sc + y.y * cc, y.z);
}

VSOut VSMain(VSIn v) {
    float id = (float)v.id;
    float t = c4.w;
    float drop = c6.y;
    float h1 = Hash1(id * 1.13 + 0.5);
    float h2 = Hash1(id * 2.71 + 1.7);
    float h3 = Hash1(id * 3.97 + 2.3);
    float h4 = Hash1(id * 5.31 + 3.9);
    float h5 = Hash1(id * 7.19 + 5.1);
    float h6 = Hash1(id * 9.43 + 6.7);

    // A scrap: on a ring round the menu's spot (more of them near; none nearer than 1.8 m, past
    // the panel at 1.2 m, which the compositor draws over the realm), rising and tumbling, small
    // at the bottom and the top of its climb (so it comes and goes without a pop).
    float ringR = lerp(1.8, 16.0, h1 * h1);
    float spin = h6 > 0.5 ? 1.0 : -1.0;
    float ang = h2 * 6.2831853 + t * (0.015 + 0.03 * h5) * spin;
    float climb = 9.0;
    float fy = frac(h3 + t * (0.10 + 0.22 * h4) / climb) * climb - drop;
    float grow = smoothstep(-drop, 0.8, fy) * smoothstep(climb - drop, climb - 2.5, fy);
    float size = (0.07 + 0.09 * h5) * grow;
    float3 centre = float3(cos(ang) * ringR + sin(t * 0.7 + h1 * 20.0) * 0.25, fy,
                           sin(ang) * ringR + cos(t * 0.5 + h2 * 20.0) * 0.25);
    float a1 = h1 * 6.2831853 + t * (0.6 + 1.4 * h2);
    float a2 = h4 * 6.2831853 + t * (0.4 + 1.1 * h3);
    float a3 = h6 * 6.2831853 + t * 0.3;
    float sx = 0.8 + 0.6 * h2, sy = 0.7 + 0.5 * h4;
    float curl = h3 > 0.5 ? 1.0 : -1.0;
    float3 flakeP = centre + Turn(v.position * float3(sx, sy, curl) * size, a1, a2, a3);
    float3 flakeN = Turn(normalize(v.normal * float3(1.0 / sx, 1.0 / sy, curl)), a1, a2, a3);
    float ink = h6 > 0.72 ? 1.0 : 0.0;
    float dyed = h5 > 0.82 ? 1.0 : 0.0;
    float3 flakeC = lerp(lerp(v.color, float3(0.62, 0.10, 0.07), dyed), float3(0.012, 0.006, 0.006), ink);

    // An ember: near the pillar (rising fast, high) or round the player (slow, low).
    float atPillar = h1 > 0.45 ? 1.0 : 0.0;
    float er = lerp(lerp(2.0, 9.0, h2), 3.5 * sqrt(h2), atPillar);
    float eh = lerp(6.0, 30.0, atPillar);
    float ey = frac(h3 + t * lerp(0.25, 1.2, atPillar) * (0.6 + 0.8 * h4) / eh) * eh - drop;
    float ea = h5 * 6.2831853 + t * 0.2 * (h6 - 0.5) + ey * 0.15;
    float3 ec = float3(cos(ea) * er + sin(t * 1.3 + h1 * 30.0) * 0.15, ey,
                       sin(ea) * er - 25.0 * atPillar);  // 25: the pillar ahead (kPillarAhead)
    float es = (0.012 + 0.02 * h4) * smoothstep(-drop, 0.5, ey) * smoothstep(eh - drop, eh * 0.6, ey);
    float3 emberP = ec + v.position * es;

    float fs = c10.x, es2 = c10.y;
    float keep = 1.0 - fs - es2;
    float3 local = v.position * keep + flakeP * fs + emberP * es2;
    float3 localN = v.normal * (keep + es2) + flakeN * fs;
    float3 colour = v.color * (keep + es2) + flakeC * fs;
    float4 extra = v.extra;
    extra.w = lerp(extra.w, 0.6, ink * fs);  // ink scraps are glossy

    // The lobby's space (x right of the heading, y up from the floor, -z ahead) to the world.
    float2 f = c5.zw;
    float3 world = float3(c5.x - f.y * local.x - f.x * local.z, c6.x + local.y, c5.y + f.x * local.x - f.y * local.z);
    float3 normal = float3(-f.y * localN.x - f.x * localN.z, localN.y, f.x * localN.x - f.y * localN.z);

    // The torii: placed on the panel's quad (its anchors on the panel, its offsets in m); the
    // posts' feet at the real floor.
    float3 right = c8.xyz, up = c9.xyz;
    float3 facing = cross(right, up);
    float toFloor = v.extra.y < -5.0 ? 1.0 : 0.0;
    float anchorV = v.extra.y * (1.0 - toFloor);
    float3 fw = c7.xyz + right * (v.extra.x * c7.w + v.position.x) + up * (anchorV * c8.w + v.position.y) +
                facing * v.position.z;
    fw.y = lerp(fw.y, c6.x + v.position.y, toFloor);
    float3 fn = right * v.normal.x + up * v.normal.y + facing * v.normal.z;
    world = lerp(world, fw, c9.w);
    normal = lerp(normal, fn, c9.w);

    VSOut o;
    float4 p = float4(world, 1.0);
    o.position = float4(dot(c0, p), dot(c1, p), dot(c2, p), dot(c3, p));
    o.world = world;
    o.normal = normal;
    o.color = colour;
    o.extra = extra;
    o.flicker = lerp(1.0, 0.55 + 0.45 * sin(t * 9.0 + h1 * 40.0), es2);
    return o;
}

float4 PSMain(VSOut i) : SV_TARGET {
    float3 eye = c4.xyz;
    float t = c4.w;
    float floorY = c6.x;
    float3 P = i.world;
    float3 toEye = eye - P;
    float dist = length(toEye);
    float3 V = toEye / max(dist, 1e-4);
    float3 N0 = normalize(i.normal);
    float side = dot(N0, V) < 0.0 ? -1.0 : 1.0;
    float3 N = N0 * side;  // the side toward the eye (thin sheets are seen from both)
    float3 albedo = i.color;
    float gloss = i.extra.w;
    float3 red = float3(1.0, 0.22, 0.10);

    // The pillar: a line of light; from a point, the nearest of it a little above.
    float2 toAxis = c6.zw - P.xz;
    float across = length(toAxis);
    float3 L = normalize(float3(toAxis.x, 2.5, toAxis.y));
    float att = c13.x * c14.x * 6.0 / (across + 4.0);
    float ndl = saturate(dot(N, L));
    float through = saturate(-dot(N, L)) * c14.z;  // paper lit from behind glows through
    float3 col = albedo * red * att * (ndl + 0.8 * through);
    // Its reflection: the reflected ray's nearest approach to the pillar's line (as the realm
    // draws the beam), a streak of red in the ink and the lacquer.
    float3 R = reflect(-V, N);
    float2 o = P.xz - c6.zw;
    float rr = max(dot(R.xz, R.xz), 1e-4);
    float tc = max(-dot(o, R.xz) / rr, 0.0);
    float2 miss = o + R.xz * tc;
    float yAt = P.y + R.y * tc - floorY;
    float streak = exp(-dot(miss, miss) / 0.8) * saturate(1.0 - yAt / 60.0) * (yAt > -0.5 ? 1.0 : 0.0);
    col += red * streak * gloss * 1.4 * c13.x;
    // The cold rim, from above the pillar's side, on the edges turned from the eye.
    float3 Lc = normalize(float3(c5.z * 0.6, 1.0, c5.w * 0.6));
    float edge = 1.0 - saturate(dot(N, V));
    col += float3(0.30, 0.38, 0.55) * (edge * edge * edge) * saturate(dot(N, Lc) + 0.35) * 0.5 * c13.z;
    // The hemisphere: the red ground below, the dark above.
    col += albedo * lerp(float3(0.05, 0.006, 0.004), float3(0.012, 0.014, 0.02), N.y * 0.5 + 0.5) * c14.y;
    // The lasers' hits: small warm lights where they meet the panel (on the frame round it).
    float3 d0 = c11.xyz - P;
    float3 d1 = c12.xyz - P;
    float l0 = c11.w * 0.004 / (dot(d0, d0) + 0.0015) * saturate(dot(N, normalize(d0)) + 0.2);
    float l1 = c12.w * 0.004 / (dot(d1, d1) + 0.0015) * saturate(dot(N, normalize(d1)) + 0.2);
    col += (albedo + gloss * 0.25) * float3(1.0, 0.8, 0.65) * (l0 + l1);
    // What glows of its own (the mask's eyes, mouth and crack), breathing slowly.
    col += float3(1.0, 0.16, 0.04) * i.extra.z * (0.85 + 0.15 * sin(t * 1.7 + P.y * 0.3)) * c13.x;
    // The realm's haze: toward its sky's colour in this direction (menu_realm.hlsl's sky).
    float3 dir = -V;
    float3 sky = lerp(float3(0.16, 0.012, 0.008), float3(0.0, 0.0, 0.0), saturate(dir.y * 2.5));
    col = lerp(col, sky, saturate(dist * c13.y));

    // The glowing draws: their colour times their glow, the pillar's soft edges, its bands
    // rising and its fade with height; the embers' flicker.
    float height = P.y - floorY;
    float facingV = abs(dot(N0, V));
    float layer = c13.w * (i.extra.w > 0.01 ? 1.0 : 0.0);  // the cylinders (a phase); not the ground's glow
    float soft = lerp(1.0, facingV * facingV, layer);
    float bands = lerp(1.0, 0.65 + 0.35 * sin(height * 0.9 - t * 2.2 + i.extra.w * 3.0), layer);
    float fade = lerp(1.0, saturate(1.0 - height / 60.0), layer);
    float3 glow = i.color * i.extra.z * soft * bands * fade * i.flicker * c13.x;
    glow *= 1.0 - saturate(dist * c13.y * 0.5);

    return float4(lerp(col, glow, c10.w), 1.0);
}
