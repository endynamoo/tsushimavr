// The VR main menu's lobby in 3D (render/MenuLobby.h has what and why): the mod's own meshes
// in the realm's layer, each eye with its own view and projection, a depth buffer of their own.
// One shader for every draw, picked by the constants' shares and each vertex's material (no
// branches): the static scene (the ground and all that stands on it, the mask, the sky's
// dome), the panel's torii (placed on the panel's quad each frame), the paper and ink scraps
// and the embers (one mesh, many instances, each placed and turned from its instance's hashes
// and the time), and the glowing pieces (the pillar, its halo, the eclipse, the lanterns'
// halos), which are added to the image (blend one, one).
//
// Made to cost little (the owner, 2026-12-18: "if we can fake and bake let's do that. No reason
// to tax anyones system on this"): ALL the light is worked out once a vertex, here in VSMain
// (the pillar's line of light and the shadows' strips, the six lanterns, the sky's glow, the
// cold rim, the menu's own glow, what the glossy things mirror, the lasers' small lights on the
// frame, the haze, the sky's colours, how soft a glow is at its edge), and a pixel only takes
// that colour and puts the surface's marks on it: two noises (a coarse one and a fine one, where
// and how strong for each material is the vertex's business: stone's mottle and pits, the earth's
// grit, lacquer's grain and worn patches, paper's and straw's fibre, the ivory's crazing, the
// ink's ripples), the mask's seam, a cylinder of light's bands (the writing on the paper is mesh). No textures, no full-screen pass, no
// light worked out a pixel, no trigonometry a pixel but the bands' two sines.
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
    float4 c7;   // the panel's middle.xyz, its half width (0: no panel)
    float4 c8;   // the panel's right.xyz (unit), its half height
    float4 c9;   // the panel's up.xyz (unit), frame (1: this draw is the panel's torii)
    float4 c10;  // flake, ember (1: this draw's instances are those), spare, additive (1: glowing)
    float4 c11;  // a laser's hit.xyz, its strength (0 none)
    float4 c12;  // the other laser's
    float4 c13;  // glow (the pillar's strength), fog (1 / m), spare, spare
    float4 c14;  // translucent (paper lit through), spare, spare, spare
};

// The materials (render/MenuLobby.h Material; a vertex's uvm.z).
static const float kStone = 1.0;
static const float kPaper = 2.0;
static const float kEarth = 3.0;
static const float kSky = 4.0;
static const float kRidge = 5.0;
static const float kSoft = 6.0;
static const float kIvory = 7.0;
static const float kLacquer = 8.0;
static const float kStraw = 9.0;
static const float kInk = 10.0;
// The realm's atmosphere (2026-12-18), all in the glowing draw.
static const float kMist = 11.0;  // ground mist: wisps from two sliding noises
static const float kRay = 12.0;   // a ray from the eclipse: it pulses (its phase in u)
static const float kWisp = 13.0;  // a spirit wisp: it drifts and bobs (its phase in u)

struct VSIn {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float3 color : COLOR;
    float4 extra : TEXCOORD0;  // x, y: the frame's place on the panel (static: x 1 for the mask's pieces);
                               // z: glow (below 0: shadow); w: gloss, or a cylinder of light's phase
    float3 uvm : TEXCOORD1;    // u, v (ivory: the seam's distances), material
    uint id : SV_InstanceID;
};

struct VSOut {
    float4 position : SV_POSITION;
    float3 color : TEXCOORD0;  // the lit, hazed colour (glowing draws: the light's colour)
    float4 extra : TEXCOORD1;  // x: the grain's strength; y: the height over the floor;
                               // z: a glowing draw's strength here (its glow, its soft edge, the haze, the flicker);
                               // w: a cylinder of light's phase (0: none)
    float4 uvm : TEXCOORD2;    // u, v, material, the seam's glow now (its breathing)
    float4 grain : TEXCOORD3;  // where in the coarse noise (xy) and in the fine one (zw)
    float4 detail : TEXCOORD4; // the fine noise's strength; pits (its low spots, dark); worn patches (the coarse one's
                               // high spots, lighter); crazing (thin dark lines along the fine one's middle)
};

float Hash1(float n) {
    return frac(sin(n * 12.9898 + 4.1414) * 43758.5453);
}
float Hash2(float2 p) {
    return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453);
}
// The pixels' hash (no sine).
float HashP(float2 p) {
    float3 q = frac(float3(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return frac((q.x + q.y) * q.z);
}
float NoiseP(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = HashP(i), b = HashP(i + float2(1.0, 0.0)), c = HashP(i + float2(0.0, 1.0)), d = HashP(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
float Noise2(float2 p) {
    float2 i = floor(p);
    float2 f = frac(p);
    f = f * f * (3.0 - 2.0 * f);
    float a = Hash2(i), b = Hash2(i + float2(1.0, 0.0)), c = Hash2(i + float2(0.0, 1.0)), d = Hash2(i + float2(1.0, 1.0));
    return lerp(lerp(a, b, f.x), lerp(c, d, f.x), f.y);
}
float Fbm2(float2 p) {
    return 0.667 * Noise2(p) + 0.333 * Noise2(p * 2.03 + 17.3);
}
float Is(float material, float which) {
    return saturate(1.0 - abs(material - which));
}

// Turns v about x by a, then y by b, then z by c.
float3 Turn(float3 v, float a, float b, float c) {
    float ca = cos(a), sa = sin(a), cb = cos(b), sb = sin(b), cc = cos(c), sc = sin(c);
    float3 x = float3(v.x, v.y * ca - v.z * sa, v.y * sa + v.z * ca);
    float3 y = float3(x.x * cb + x.z * sb, x.y, -x.x * sb + x.z * cb);
    return float3(y.x * cc - y.y * sc, y.x * sc + y.y * cc, y.z);
}

// The sky along `dir`: black overhead, a deep red glow low over the horizon, slow mist in it
// (`mist` 0..1; 0.5, its mean, for the haze).
float3 Sky(float3 dir, float mist) {
    float low = exp(-abs(dir.y) * 7.5);
    return float3(0.082, 0.0055, 0.004) * low * (0.45 + 1.1 * mist) + float3(0.0012, 0.0002, 0.0006) * (1.0 - low);
}

// One lantern's light at P: its warm colour times this (its flame flickering a little).
float Lamp(float3 P, float3 N, float2 at, float phase, float through) {
    float t = c4.w;
    float3 d = float3(at.x, c6.x - c6.y + 1.13, at.y) - P;
    float d2 = dot(d, d);
    float3 L = d * rsqrt(max(d2, 1e-4));
    float flicker = 0.9 + 0.07 * sin(t * 7.3 + phase * 5.0) + 0.05 * sin(t * 12.7 + phase * 9.0);
    float ndl = dot(N, L);
    return flicker * (saturate(ndl * 0.85 + 0.15) + through * saturate(-ndl)) / (1.0 + d2 * 0.42) *
           smoothstep(11.0, 5.0, sqrt(d2));
}

VSOut VSMain(VSIn v) {
    float id = (float)v.id;
    float t = c4.w;
    float drop = c6.y;
    float2 f = c5.zw;
    float h1 = Hash1(id * 1.13 + 0.5);
    float h2 = Hash1(id * 2.71 + 1.7);
    float h3 = Hash1(id * 3.97 + 2.3);
    float h4 = Hash1(id * 5.31 + 3.9);
    float h5 = Hash1(id * 7.19 + 5.1);
    float h6 = Hash1(id * 9.43 + 6.7);

    // A scrap: on a ring round the menu's spot (more of them near; none nearer than 1.8 m, past
    // the panel at 1.2 m, which the compositor draws over the realm), rising in gusts, swaying
    // and tumbling as a leaf does (its turning speeds up and slows), small at the bottom and
    // the top of its climb (so it comes and goes without a pop).
    float ringR = lerp(1.8, 16.0, h1 * h1);
    float spin = h6 > 0.5 ? 1.0 : -1.0;
    float ang = h2 * 6.2831853 + t * (0.015 + 0.03 * h5) * spin;
    float climb = 9.0;
    float gust = 0.35 * sin(t * 0.21 + h1 * 6.2831853) + 0.2 * sin(t * 0.47 + h4 * 6.2831853);
    float fy = frac(h3 + (t * (0.10 + 0.20 * h4) + gust * (0.3 + 0.5 * h2)) / climb) * climb - drop;
    float grow = smoothstep(-drop, 0.8, fy) * smoothstep(climb - drop, climb - 2.5, fy);
    float strip = h2 > 0.78 ? 1.0 : 0.0;  // a long strip (a talisman) among the sheets
    float size = (0.07 + 0.09 * h5) * grow * (h6 > 0.88 ? 0.55 : 1.0);  // the ink scraps are small
    float3 centre = float3(cos(ang) * ringR + sin(t * 0.7 + h1 * 20.0) * 0.25 + sin(t * 0.23 + h3 * 9.0) * 0.3, fy,
                           sin(ang) * ringR + cos(t * 0.5 + h2 * 20.0) * 0.25 + cos(t * 0.19 + h5 * 9.0) * 0.3);
    float a1 = h1 * 6.2831853 + t * (0.5 + 1.1 * h2) + 0.9 * sin(t * (0.6 + h3) + h4 * 6.2831853);
    float a2 = h4 * 6.2831853 + t * (0.3 + 0.9 * h3) + 0.7 * sin(t * (0.4 + h5) + h1 * 6.2831853);
    float a3 = h6 * 6.2831853 + t * 0.3;
    float sx = lerp(0.8 + 0.6 * h2, 0.55, strip), sy = lerp(0.7 + 0.5 * h4, 1.9, strip);
    float curl = h3 > 0.5 ? 1.0 : -1.0;
    float3 flakeP = centre + Turn(v.position * float3(sx, sy, curl) * size, a1, a2, a3);
    float3 flakeN = Turn(normalize(v.normal * float3(1.0 / sx, 1.0 / sy, curl)), a1, a2, a3);
    float ink = h6 > 0.88 ? 1.0 : 0.0;
    float dyed = h5 > 0.84 ? 1.0 : 0.0;
    float isSheet = Is(v.uvm.z, kPaper);  // (not the writing's strokes: they stay dark on a dyed sheet)
    float3 flakeC = lerp(lerp(v.color, float3(0.50, 0.06, 0.04), dyed * isSheet), float3(0.012, 0.006, 0.006), ink);

    // An ember: near the pillar (rising fast, high) or round the player (slow, low).
    float2 toPillar = c6.zw - c5.xy;
    float2 pillarLocal = float2(-f.y * toPillar.x + f.x * toPillar.y, -f.x * toPillar.x - f.y * toPillar.y);
    float atPillar = h1 > 0.45 ? 1.0 : 0.0;
    float er = lerp(lerp(2.0, 9.0, h2), 3.5 * sqrt(h2), atPillar);
    float eh = lerp(6.0, 30.0, atPillar);
    float ey = frac(h3 + t * lerp(0.25, 1.2, atPillar) * (0.6 + 0.8 * h4) / eh) * eh - drop;
    float ea = h5 * 6.2831853 + t * 0.2 * (h6 - 0.5) + ey * 0.15;
    float3 ec = float3(cos(ea) * er + sin(t * 1.3 + h1 * 30.0) * 0.15 + pillarLocal.x * atPillar, ey,
                       sin(ea) * er + cos(t * 0.9 + h2 * 30.0) * 0.12 + pillarLocal.y * atPillar);
    float es = (0.012 + 0.02 * h4) * smoothstep(-drop, 0.5, ey) * smoothstep(eh - drop, eh * 0.6, ey);
    float3 emberP = ec + v.position * es;

    float fs = c10.x, es2 = c10.y;
    float keep = 1.0 - fs - es2;
    float3 local = v.position * keep + flakeP * fs + emberP * es2;
    float3 localN = v.normal * (keep + es2) + flakeN * fs;
    float3 raw = v.color * (keep + es2) + flakeC * fs;
    // A spirit wisp drifts and bobs on its own (all its vertices share its phase).
    float wispPhase = v.uvm.x * 6.2831853;
    local += Is(v.uvm.z, kWisp) * keep *
             float3(0.55 * sin(t * 0.13 + wispPhase), 0.22 * sin(t * 0.41 + wispPhase * 1.7), 0.55 * cos(t * 0.11 + wispPhase * 2.3));
    float gloss = lerp(v.extra.w, 0.6, ink * fs);  // ink scraps are glossy

    // The lobby's space (x right of the heading, y up from the floor, -z ahead) to the world.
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
    normal = normalize(lerp(normal, fn, c9.w));

    // --- The light, once a vertex -------------------------------------------------------------
    float3 P = world;
    float3 toEye = c4.xyz - P;
    float dist = length(toEye);
    float3 V = toEye / max(dist, 1e-4);
    float3 N = normal * (dot(normal, V) < 0.0 ? -1.0 : 1.0);  // the side toward the eye (thin sheets are seen from both)
    float material = v.uvm.z;
    float stone = Is(material, kStone), earth = Is(material, kEarth), sky = Is(material, kSky), ridge = Is(material, kRidge);
    float mask = v.extra.x * (1.0 - c9.w) * keep;  // the mask's pieces: their own light
    float shadow = saturate(-v.extra.z);
    float emit = max(v.extra.z, 0.0);
    float breath = 1.0 + 0.05 * sin(t * 0.55);
    float2 rel = P.xz - c5.xy;
    float2 lp = float2(-f.y * rel.x + f.x * rel.y, -f.x * rel.x - f.y * rel.y);  // the lobby's own space
    float height = P.y - c6.x;

    // The surface. Earth: dark soil, reddened in patches, wet in places.
    float3 albedo = raw;
    float patch = Fbm2(lp * 0.33 + 3.1);
    float wet = smoothstep(0.62, 0.76, Fbm2(lp * 0.21 + 27.0));
    float3 soil = lerp(float3(0.040, 0.026, 0.026), float3(0.105, 0.032, 0.024), smoothstep(0.3, 0.75, patch));
    albedo = lerp(albedo, soil * (1.0 - 0.6 * wet), earth);
    gloss = lerp(gloss, 0.04 + 0.5 * wet, earth);
    float bright = dot(albedo, float3(0.333, 0.333, 0.333));

    // The pillar: a tall line of light, from a little above level; what stands in its way
    // shadows it (the shadows' strips). The mask has a light of its own: from one side and
    // below, whiter, so the ivory reads and the face has a lit side and a dark one.
    float2 maskLight = c5.xy + float2(-f.y, f.x) * 150.0 + f * 70.0;  // render/MenuLobby.h kMaskLightRight, kMaskLightAhead
    float2 toAxis = lerp(c6.zw, maskLight, mask) - P.xz;
    float across = length(toAxis);
    float2 toward = toAxis / max(across, 1e-3);
    float3 L = normalize(float3(toward.x, lerp(0.9, -0.55, mask), toward.y));
    float3 lightCol = lerp(float3(1.0, 0.20, 0.085), float3(1.0, 0.80, 0.62), lerp(0.12, 0.85, mask));
    float att = c13.x * lerp(1.0, 115.0, mask) * breath * 40.0 / pow(across + 3.0, 1.6);
    float ndl = saturate(dot(N, L) * 0.8 + 0.2);
    float through = saturate(-dot(N, L)) * c14.x;  // paper lit from behind glows through
    float3 col = albedo * lightCol * att * (ndl + 0.8 * through) * (1.0 - shadow);

    // The lanterns: two pairs along the way to the pillar, a pair before the first gate (the way
    // to the gates is the pillar's, mirrored in the heading). render/MenuLobby.h LanternAt has the same.
    float2 u = normalize(c6.zw - c5.xy);
    float2 uSide = float2(-u.y, u.x);
    float2 g = 2.0 * dot(u, f) * f - u;
    float2 gSide = float2(-g.y, g.x);
    float2 anchor = c5.xy;
    float lamps = Lamp(P, N, anchor + u * 5.0 + uSide * 1.3, 1.0, c14.x) + Lamp(P, N, anchor + u * 5.0 - uSide * 1.3, 2.0, c14.x) +
                  Lamp(P, N, anchor + u * 11.0 + uSide * 1.3, 3.0, c14.x) + Lamp(P, N, anchor + u * 11.0 - uSide * 1.3, 4.0, c14.x) +
                  Lamp(P, N, anchor + g * 7.5 + gSide * 1.9, 5.0, c14.x) + Lamp(P, N, anchor + g * 7.5 - gSide * 1.9, 6.0, c14.x);
    col += albedo * float3(1.0, 0.56, 0.24) * lamps * 1.5 * (1.0 - mask);

    // The sky's glow from below the horizon, the dark above.
    col += albedo * lerp(float3(0.034, 0.005, 0.004), float3(0.007, 0.008, 0.012), N.y * 0.5 + 0.5) * lerp(1.0, 4.0, mask);

    // The cold rim: on the edges turned from the eye, on the side away from the light (so a
    // thing has a warm side and a cool one); not on the flat ground.
    float3 Lc = normalize(float3(-toward.x, 0.45, -toward.y));
    float nv = saturate(dot(N, V));
    float edgeOn = 1.0 - nv;
    col += float3(0.22, 0.32, 0.58) * (edgeOn * edgeOn * edgeOn) * saturate(dot(N, Lc) + 0.25) * 0.5 * lerp(1.0, 1.3, mask) *
           (0.25 + 0.75 * saturate(bright * 6.0 + gloss)) * (1.0 - earth) * saturate(1.25 - N.y * 1.2);

    // The menu's own glow: a small pale light just before the panel, on its torii, the rope and
    // the dais (the pillar is behind them: without it their near sides would be in the dark).
    float3 dp = c7.xyz + facing * 0.3 - P;
    float pd2 = dot(dp, dp);
    col += albedo * float3(1.0, 0.80, 0.66) * (c7.w > 0.0 ? 1.0 : 0.0) * 0.34 / (1.0 + pd2 * 2.2) *
           saturate(dot(N, dp * rsqrt(max(pd2, 1e-4))) * 0.75 + 0.25);

    // What glows of its own (the lanterns' windows, the mask's eyes), breathing.
    float pulse = 0.88 + 0.12 * sin(t * 1.7 + P.y * 0.3);
    col += raw * emit * pulse * c13.x;

    // What a glossy thing mirrors: the pillar's core (the reflected ray's nearest approach to
    // its line: a streak of light in the ink, the lacquer and the wet ground) and the sky's low glow.
    float3 R = reflect(-V, N);
    float away = (1.0 - nv) * (1.0 - nv);
    float fresnel = 0.05 + 0.95 * away * away;
    float2 o2 = P.xz - c6.zw;
    float rr = max(dot(R.xz, R.xz), 1e-4);
    float tc = max(-dot(o2, R.xz) / rr, 0.0);
    float2 miss = o2 + R.xz * tc;
    float yAt = P.y + R.y * tc - c6.x;
    float streak = exp(-dot(miss, miss) / 0.5) * saturate(1.0 - yAt / 60.0) * (yAt > -0.5 ? 1.0 : 0.0);
    col += gloss * (1.0 - 0.7 * shadow) * (float3(0.082, 0.0055, 0.004) * exp(-abs(R.y) * 7.5) * fresnel * 1.4 +
                                           float3(1.0, 0.26, 0.12) * streak * (0.25 + 0.75 * fresnel) * 1.5 * c13.x * breath);

    // The lasers' hits: small warm lights where they meet the panel (on the frame round it).
    float3 d0 = c11.xyz - P;
    float3 d1 = c12.xyz - P;
    float l0 = c11.w * 0.004 / (dot(d0, d0) + 0.0015) * saturate(dot(N, normalize(d0)) + 0.2);
    float l1 = c12.w * 0.004 / (dot(d1, d1) + 0.0015) * saturate(dot(N, normalize(d1)) + 0.2);
    col += (albedo + gloss * 0.25) * float3(1.0, 0.8, 0.65) * (l0 + l1) * c9.w;

    // The haze: toward the sky's own colour behind it (the far ridges keep more of their dark,
    // the mask nearly all of its light). And the sky's dome itself: its glow and its mist.
    float3 dir = -V;
    float haze = 1.0 - exp(-dist * lerp(c13.y, 1.0 / 420.0, mask) * lerp(1.0, 0.42, ridge));
    col = lerp(col, Sky(dir, 0.5), haze);
    float2 m = dir.xz / (abs(dir.y) + 0.3);
    col = lerp(col, Sky(dir, Fbm2(m * 1.3 + float2(t * 0.012, t * 0.007))), sky);

    // The glowing draws: how strong here: the glow, soft at a cylinder's or a halo's edge (where
    // it turns from the eye), less through the haze, an ember's flicker.
    float softGlow = Is(material, kSoft) + Is(material, kWisp);
    float rayM = Is(material, kRay), mistM = Is(material, kMist), wispM = Is(material, kWisp);
    float layer = v.extra.w > 0.01 ? 1.0 : 0.0;
    float facingV = abs(dot(normal, V));
    float soft = lerp(1.0, facingV * facingV, saturate(layer + softGlow));
    soft *= lerp(1.0, facingV * facingV * facingV * facingV, softGlow);
    float flicker = lerp(1.0, 0.55 + 0.45 * sin(t * 9.0 + h1 * 40.0), es2);
    float strength = v.extra.z * soft * exp(-dist * c13.y * 0.5 * (1.0 - sky - rayM)) * flicker * c13.x * (1.0 + 0.05 * sin(t * 0.55) * layer);
    // The atmosphere's own life: a ray pulses slowly, a wisp breathes, the mist thins near the eye.
    strength *= lerp(1.0, 0.55 + 0.45 * sin(t * 0.33 + wispPhase), rayM) * lerp(1.0, 0.8 + 0.2 * sin(t * 2.3 + wispPhase * 3.0), wispM) *
                lerp(1.0, saturate((dist - 1.2) / 2.5), mistM);

    VSOut o;
    float4 p = float4(world, 1.0);
    o.position = float4(dot(c0, p), dot(c1, p), dot(c2, p), dot(c3, p));
    o.color = lerp(col, raw, c10.w);
    // The surface's detail: where in the two noises, and how much of each mark, by material.
    // (In the lobby's space, so it stays on the thing; a flying scrap's in its own.) The fine
    // marks fade with distance, before they would shimmer.
    float paperM = Is(material, kPaper), ivoryM = Is(material, kIvory), lacquer = Is(material, kLacquer);
    float straw = Is(material, kStraw), inkM = Is(material, kInk);
    float2 sp = lp + height * float2(0.37, 0.71);                    // (it follows a thing up its sides)
    float2 own = lerp(lp + height * float2(0.61, 0.23), v.position.xy * 0.12, fs);
    float2 along = float2((lp.x + lp.y * 0.7) * 90.0, height * 2.5);  // streaks running up and down
    // The mist's wisps: two noises in the lobby's space, sliding at their own speeds and ways.
    float2 mistCoarse = lp * 0.22 + float2(t * 0.030, t * 0.012) + v.uvm.x;
    float2 mistFine = lp * 0.70 + float2(-t * 0.050, t * 0.025) + v.uvm.x * 1.7;
    float2 coarse = mistCoarse * mistM + sp * 5.0 * stone + (lp * 2.9 + 11.0) * earth + own * 14.0 * paperM + P.xy * 0.22 * ivoryM +
                    sp * 2.6 * lacquer + sp * 9.0 * straw + lp * 1.7 * inkM;
    float2 fine = mistFine * mistM + sp * 41.0 * stone + lp * 27.0 * earth + own * float2(420.0, 60.0) * paperM + P.xy * 1.15 * ivoryM +
                  along * lacquer + sp * float2(300.0, 45.0) * straw + lp * float2(2.6, 17.0) * inkM;
    float near = saturate(1.6 - dist / 9.0) * (1.0 - ivoryM) + ivoryM;
    float mid = saturate(1.5 - dist / 34.0) * (1.0 - ivoryM) + ivoryM;
    o.grain = float4(coarse, fine);
    o.detail = float4(0.40 * stone + 0.45 * earth + 0.22 * paperM + 0.10 * ivoryM + 0.32 * lacquer + 0.45 * straw + 0.55 * inkM,
                      0.55 * stone + 0.25 * earth,
                      (0.55 * lacquer + 0.25 * stone) * mid,
                      0.42 * ivoryM) * float4(near, near, 1.0, 1.0);
    o.extra = float4((0.75 * stone + 0.8 * earth + 0.22 * paperM + 0.30 * ivoryM + 0.30 * lacquer + 0.25 * straw + 0.3 * inkM) * mid,
                     height, strength,
                     v.extra.w * c10.w);
    o.uvm = float4(v.uvm.xyz, pulse * c13.x);
    return o;
}

float4 PSMain(VSOut i) : SV_TARGET {
    float material = i.uvm.z;
    float ivory = Is(material, kIvory);

    // The lit colour, and the surface's own marks on it (VSMain has which, by material).
    // 2026-12-18 (the owner: "The textures looks flat and need detail noise", "like a fancy bump
    // map"): the fine noise is two octaves, the second turned 37 degrees and doubled, so the value
    // noise's square cells no longer show; and it is read again a step along, the difference
    // shading it as relief (an emboss: the light from one side of the grain), so stone, lacquer,
    // ivory and paper look raised and pitted, not painted. Three more value-noise reads a pixel,
    // all on the materials that have a grain (detail.x 0 elsewhere: sky, glows).
    float n1 = NoiseP(i.grain.xy);
    float2 q = i.grain.zw;
    float2 qt = float2(q.x * 0.799 - q.y * 0.602, q.x * 0.602 + q.y * 0.799) * 2.07 + 5.31;
    float n2 = 0.62 * NoiseP(q) + 0.38 * NoiseP(qt);
    float2 qs = q + float2(0.31, 0.19);
    float2 qst = float2(qs.x * 0.799 - qs.y * 0.602, qs.x * 0.602 + qs.y * 0.799) * 2.07 + 5.31;
    float relief = n2 - (0.62 * NoiseP(qs) + 0.38 * NoiseP(qst));
    float3 col = i.color * (1.0 + i.extra.x * (n1 - 0.5) + i.detail.x * (n2 - 0.5) * 0.8);
    col *= 1.0 + clamp(relief * i.detail.x * 5.5, -0.45, 0.45);
    col *= (1.0 - i.detail.y * smoothstep(0.27, 0.16, n2)) * (1.0 + i.detail.z * smoothstep(0.60, 0.74, n1)) *
           (1.0 - i.detail.w * smoothstep(0.03, 0.0, abs(n2 - 0.5)));
    //   The mask's ivory: its crack (u: the distance to it, signed by its side, so the line stays
    //   sharp between vertices; v: its branch's, left of it only): a glowing seam, chipped dark
    //   at its edges.
    float seam = min(abs(i.uvm.x), abs(i.uvm.y) + (i.uvm.x > 0.0 ? 1.0 : 0.0));
    float seamEdge = max(fwidth(seam), 0.0015);
    float seamGlow = smoothstep(0.0095 + seamEdge, 0.0095 - seamEdge, seam) * ivory;
    col *= 1.0 - 0.75 * smoothstep(0.045, 0.0095, seam) * ivory;
    col += float3(1.0, 0.19, 0.05) * seamGlow * i.uvm.w;

    // The brightest parts roll off softly, and a grain finer than the image's steps keeps the
    // dark gradients from banding.
    float3 over = max(col - 0.7, 0.0);
    col = min(col, 0.7) + 0.3 * over / (over + 0.3);
    col += (HashP(i.position.xy) - 0.5) * (0.0006 + col * 0.006);

    // The glowing draws: their colour times their strength; a cylinder of light's bands rising,
    // and its fade at its foot and with height.
    float t = c4.w;
    float height = i.extra.y;
    float layer = i.extra.w > 0.01 ? 1.0 : 0.0;
    float bands = lerp(1.0, 0.62 + 0.38 * sin(height * 0.9 - t * 2.2 + i.extra.w * 3.0) * sin(height * 0.23 + t * 0.4 + i.extra.w),
                       layer);
    float fade = lerp(1.0, saturate(1.0 - height / 62.0) * smoothstep(-0.2, 2.5, height + 0.2), layer);
    // The ground mist: only where its two noises are high, in soft wisps.
    float mistP = Is(material, kMist);
    float wisps = smoothstep(0.40, 0.82, n1 * 0.62 + NoiseP(i.grain.zw) * 0.38);
    float3 glow = i.color * i.extra.z * bands * fade * lerp(1.0, wisps * 1.8, mistP);

    return float4(lerp(col, glow, c10.w), 1.0);
}
