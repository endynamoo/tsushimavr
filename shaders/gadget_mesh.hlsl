// The torso gadgets' meshes (render/GadgetMesh.h): lit by the game's sun or moon and the light of
// the game's image where they are, with a depth of their own and the game's. The shading's math is
// render/GadgetShade.h's, step for step (per pixel: the scene's light from the sides each face
// faces, the sun's share by N.L and its highlight, the image as what the surface reflects, steel
// apart from wood and cloth, and the fist's shade on a held shape).
// A face turned away from the eye gets alpha 0, and blending leaves the image as it was there.
// A baked shape (render/MeshOcclusion.h, the dead samurai: its vertices' occlusion, Vertex::o) is
// two-sided instead (its cloth is open: a sleeve, a collar; its plates thin), each side by its own
// sky: its light from the sides by the share of the sky each point sees, the sun's only within the
// cone it is open to (a bent-cone test: the crook of an arm, the side on the ground and the folds
// take no sun), and its shade on the game's ground (Vertex::m kGroundShade) darkens the image under it.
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
    float4 light;  // xyz: toward the light, in the mesh's space; w: the ambient share (unlit way)
    float4 tint;   // rgb: times the colour; a: alpha
    float4 paint;  // x: the texture's share of the colour (1 or 0); y: 1 lit by the scene
                   // (the game's image is bound at t1); zw: 1 / the target's size
    float4 depth;  // the game's depth at t2 (render/GameDepth.h): its distance from the eye is
                   // x / (d * y + z) cm; w: how far behind that a pixel still shows (cm), 1e30
                   // when the game's depth is not used (game_depth.txt)
    float4 spot;   // xy: where the shape's light is read in the scene image (0..1 across and
                   // down: its origin, in this image or, under native stereo, the left eye's,
                   // so both eyes are lit the same); z: 1 the soft depth test
                   // (render/GameDepth.h SoftKeep), 0 the hard one (Keep); w: its fade (cm)
    float4 sun;    // rgb: the game's light's colour (luminance 1); w: its share of the light
    float4 fist;   // xyz: the fist that holds the shape (its space); w: its radius, 0 not held
    float4 moved;  // xy: the game's depth is read this many target pixels back (a made frame's
                   // pixel is where the newer image had it plus this); zw: 0
    float4 copy;   // xyz: the step from the game's shape beside it to this one (the extra arrows
                   // beside the game's nocked one; a point less this is the same point of the
                   // game's), the mesh's space; w: the share of its look taken from there where
                   // alike (GadgetShade.h CopyTrust), 0 none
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
    float metal : TEXCOORD1;
    float4 occ : TEXCOORD2;  // Vertex::o: the bent normal and the sky's share (0, 0, 0, 1: none)
};

struct VSOut {
    float4 position : SV_POSITION;
    float3 color : COLOR;
    float3 shade : TEXCOORD1;  // the light and the tint, times the colour (the unlit way)
    float2 uv : TEXCOORD2;
    float facing : TEXCOORD0;
    float viewCm : TEXCOORD3;  // the distance along the view (clip w), cm
    float3 local : TEXCOORD4;  // the point, in the mesh's space
    float3 normal : TEXCOORD5;
    float metal : TEXCOORD6;
    float4 occ : TEXCOORD7;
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
    o.local = v.position;
    o.normal = n;
    o.metal = v.metal;
    o.occ = v.occ;
    return o;
}

float3 SceneAt(float2 at, int2 last) {
    float3 c = sceneImage.Load(int3(clamp(int2(at), int2(0, 0), last), 0)).rgb;
    return c * c;  // about linear (the image is sRGB-encoded)
}

float KeepFade(float meshCm, float d, float fade) {
    return saturate((depth.x / (d * depth.y + depth.z) + depth.w - meshCm) / fade + 0.5);
}

// GadgetShade.h LightOf: the light a part of the image stands for: its brightness, and only a
// part of its colour (green grass is lit by white light; a blue sky does light things blue).
float3 LightOf(float3 c) {
    float l = dot(c, float3(0.2126, 0.7152, 0.0722));
    return lerp(float3(l, l, l), c, 0.3);
}

// GadgetShade.h RingWeight.
float RingWeight(float2 d, float2 n) {
    return max(1.0 + dot(d, n), 0.15);
}

// GadgetShade.h Fresnel, three channels.
float3 Fresnel(float3 f0, float cosine) {
    float m = 1.0 - saturate(cosine);
    float m2 = m * m;
    return f0 + (1.0 - f0) * (m2 * m2 * m);
}

// GadgetShade.h FresnelRough, three channels.
float3 FresnelRough(float3 f0, float cosine, float rough) {
    float m = 1.0 - saturate(cosine);
    float m2 = m * m;
    float3 top = max(float3(1.0 - rough, 1.0 - rough, 1.0 - rough), f0);
    return f0 + (top - f0) * (m2 * m2 * m);
}

// GadgetShade.h Hash01 and ValueNoise: the same bits.
float Hash01(int2 c) {
    uint2 q = asuint(c);
    uint n = ((q.x * 1597334677u) ^ (q.y * 3812015801u)) * 1597334677u;
    return float(n >> 8) * (1.0 / 16777216.0);
}

float ValueNoise(float2 p) {
    float2 c = floor(p);
    float2 f = p - c;
    float2 u = f * f * (3.0 - 2.0 * f);
    int2 i = int2(c);
    float a = Hash01(i);
    float b = Hash01(i + int2(1, 0));
    float cc = Hash01(i + int2(0, 1));
    float d = Hash01(i + int2(1, 1));
    return lerp(lerp(a, b, u.x), lerp(cc, d, u.x), u.y);
}

float4 PSMain(VSOut i, bool front : SV_IsFrontFace) : SV_TARGET {
    // paint.x 2: the texture's alpha cuts the part (the dead samurai's hair: render/GadgetMeshData.h
    // Part::cutout); 1 and 0 as before.
    float4 texel4 = colourMap.Sample(colourSampler, i.uv);
    float3 texel = texel4.rgb;
    float3 base = lerp(i.color, texel, saturate(paint.x));
    float cutout = lerp(1.0, step(0.5, texel4.a), saturate(paint.x - 1.0));
    float3 flat = base * i.shade;

    // The light where it is: one place for the whole shape (spot.xy, its origin), so what lies
    // behind it in the image does not show through it as light and shade; ten reads, the place
    // twice, four 3% of the image's height away and four 6% away on the diagonals.
    uint w = 1, h = 1;
    sceneImage.GetDimensions(w, h);
    float2 size = float2(max(w, 1u), max(h, 1u));
    float2 at = spot.xy * size;
    int2 last = int2(size) - int2(1, 1);
    float r = 0.03 * size.y;
    float q = 0.0424 * size.y;  // 6% on a diagonal
    float3 c0 = SceneAt(at, last);
    float3 cR = SceneAt(at + float2(r, 0.0), last);
    float3 cL = SceneAt(at - float2(r, 0.0), last);
    float3 cD = SceneAt(at + float2(0.0, r), last);
    float3 cU = SceneAt(at - float2(0.0, r), last);
    float3 cDR = SceneAt(at + float2(q, q), last);
    float3 cUL = SceneAt(at - float2(q, q), last);
    float3 cUR = SceneAt(at + float2(q, -q), last);
    float3 cDL = SceneAt(at + float2(-q, q), last);
    float3 around = (2.0 * c0 + cR + cL + cD + cU + cDR + cUL + cUR + cDL) * 0.1;

    // The surface (GadgetShade.h): its normal toward the eye's side, the eye, the light.
    float3 V = normalize(eye.xyz - i.local);
    float3 N = normalize(i.normal);
    // Baked (Vertex::o xyz unit; 0 for the gadgets: all of this is 1 for them). Its side by its
    // triangle's own facing (wound counter-clockwise seen from outside, the pipeline's front: GadgetMesh.cpp),
    // not by the smooth normal's, which turns away at an outline; its inside (a sleeve's, a collar's,
    // a plate's back) by its own baked sky.
    float bentLen = length(i.occ.xyz);
    float baked = saturate(bentLen * 4.0);
    float side = PICK(baked > 0.5, PICK(front, 1.0, -1.0), PICK(dot(N, V) < 0.0, -1.0, 1.0));
    N = N * side;
    float3 L = normalize(light.xyz);
    float inside = 0.5 - 0.5 * side;
    // Its outside's sky and bent normal (Vertex::o), or its inside's: the back side's share (Vertex::m on
    // a baked vertex) about its flipped normal.
    float3 B = PICK(inside > 0.5, N, i.occ.xyz / max(bentLen, 1e-4));
    float open = PICK(inside > 0.5, saturate(i.metal), saturate(i.occ.w));
    // The open cone's half angle (a cosine-weighted share of the sky w is sin^2 of it): the sun is
    // seen within it, softly over its rim.
    float coneCos = sqrt(saturate(1.0 - open));
    float sunSeen = lerp(1.0, smoothstep(coneCos - 0.3, coneCos + 0.1, dot(B, L)), baked);
    // The light from the sides by the sky it sees, never below 30% of it (the game's bounce light: its
    // shadows are not black).
    float ambientSeen = 0.3 + 0.7 * open;
    float skySeen = lerp(1.0, ambientSeen, baked);
    float3 H = normalize(L + V + float3(0.0, 0.0, 1e-5));
    float nDotL = saturate(dot(N, L));
    float nDotV = saturate(dot(N, V));
    float nDotH = saturate(dot(N, H));
    float vDotH = saturate(dot(V, H));
    // The image's own ways in the mesh's space: across (right), up, and away from the eye.
    float3 across = normalize(row0.xyz);
    float3 upward = normalize(row1.xyz);
    float3 away = normalize(row3.xyz);
    float2 facing = float2(dot(N, across), -dot(N, upward));  // across and down the image
    float3 R = reflect(-V, N);
    float2 mirror = float2(dot(R, across), -dot(R, upward));
    float mirrorLen = max(length(mirror), 1e-3);
    float2 mirrorWay = mirror / mirrorLen;

    // From the sides: the eight reads weighed by the way the surface faces (RingWeight).
    const float k = 0.7071;
    float wR = RingWeight(float2(1.0, 0.0), facing), wL = RingWeight(float2(-1.0, 0.0), facing);
    float wD = RingWeight(float2(0.0, 1.0), facing), wU = RingWeight(float2(0.0, -1.0), facing);
    float wDR = RingWeight(float2(k, k), facing), wUL = RingWeight(float2(-k, -k), facing);
    float wUR = RingWeight(float2(k, -k), facing), wDL = RingWeight(float2(-k, k), facing);
    float3 sides = (wR * cR + wL * cL + wD * cD + wU * cU + wDR * cDR + wUL * cUL + wUR * cUR + wDL * cDL) /
                   (wR + wL + wD + wU + wDR + wUL + wUR + wDL);
    // The surface: steel or not (Vertex::m). Forged steel (GadgetShade.h): its roughness over
    // the blade from brushed streaks (fine across it, long along its Z) and forge marks, in the
    // shape's own place, so they stay on it.
    float metal = saturate(i.metal) * (1.0 - baked);  // a baked vertex's m is its back side's sky
    float width = i.local.x + 0.35 * i.local.y;  // across the blade
    float streaks = 0.65 * ValueNoise(float2(width * 9.0, i.local.z * 0.35)) +
                    0.35 * ValueNoise(float2(width * 23.0, i.local.z * 0.9));
    float blotches = 0.6 * ValueNoise(float2(width * 0.8, i.local.z * 0.8)) +
                     0.4 * ValueNoise(float2(width * 2.1, i.local.z * 2.1 + 17.0));
    float steelRough = clamp(0.45 + 0.16 * (streaks - 0.5) + 0.12 * (blotches - 0.5), 0.35, 0.58);
    float rough = lerp(0.62, steelRough, metal);

    // What it mirrors: the reads the reflection points to, as sharp as its roughness allows
    // (MirrorSharpness), where it points into the scene (MirrorBehind for the eye's own side,
    // below).
    float sharp = 6.0 - 4.5 * saturate((rough - 0.2) / 0.5);
    float mR = pow(saturate(0.5 + 0.5 * dot(float2(1.0, 0.0), mirrorWay)), sharp);
    float mL = pow(saturate(0.5 + 0.5 * dot(float2(-1.0, 0.0), mirrorWay)), sharp);
    float mD = pow(saturate(0.5 + 0.5 * dot(float2(0.0, 1.0), mirrorWay)), sharp);
    float mU = pow(saturate(0.5 + 0.5 * dot(float2(0.0, -1.0), mirrorWay)), sharp);
    float mDR = pow(saturate(0.5 + 0.5 * dot(float2(k, k), mirrorWay)), sharp);
    float mUL = pow(saturate(0.5 + 0.5 * dot(float2(-k, -k), mirrorWay)), sharp);
    float mUR = pow(saturate(0.5 + 0.5 * dot(float2(k, -k), mirrorWay)), sharp);
    float mDL = pow(saturate(0.5 + 0.5 * dot(float2(-k, k), mirrorWay)), sharp);
    float3 mirrored = (mR * cR + mL * cL + mD * cD + mU * cU + mDR * cDR + mUL * cUL + mUR * cUR + mDL * cDL +
                       0.02 * around) /
                      (mR + mL + mD + mU + mDR + mUL + mUR + mDL + 0.02);
    // Toward the eye's own side nothing of it is in the image: the reads above for a reflection
    // that points up the image, those below for one that points down (sky over ground).
    float3 above = (cU + cUL + cUR) * (1.0 / 3.0);
    float3 below = (cD + cDL + cDR) * (1.0 / 3.0);
    float3 behind = lerp(below, above, saturate(0.5 + 0.75 * dot(R, upward)));
    float into = saturate(dot(R, away) + 0.35);
    float3 seen = lerp(behind, mirrored, into * saturate(mirrorLen * 1.5));
    // Rough: blurred into the light from the sides (MirrorBlur).
    seen = lerp(seen, lerp(around, sides, 0.5), saturate(rough * 1.2));

    // The light: the scene's (a grey card's 0.18; LightOf), the sun's share of it by N.L.
    float3 E = min(LightOf(around) * (1.0 / 0.18), float3(1.6, 1.6, 1.6));
    float3 Eside = min(LightOf(sides) * (1.0 / 0.18), float3(1.6, 1.6, 1.6));
    float Esun = dot(E, float3(0.2126, 0.7152, 0.0722));
    float share = saturate(sun.w);
    // The fist (GadgetShade.h FistOcclusion, FistShadow); none with fist.w 0.
    float held = step(0.001, fist.w);
    float3 toFist = fist.xyz - i.local;
    float fistCm = max(length(toFist), 1e-3);
    float hug = saturate(fist.w * fist.w / (fistCm * fistCm));
    float occlusion = (1.0 - 0.85 * held * saturate(dot(N, toFist) / fistCm) * hug) * skySeen;
    float along = dot(toFist, L);
    float off = length(toFist - L * along);
    float shadow = lerp(1.0, smoothstep(fist.w * 0.6, fist.w * 1.25, off), held * step(0.0, along)) * sunSeen;
    float3 direct = Esun * sun.rgb * (share * 2.2 * nDotL * shadow);
    float3 fromSides = Eside * ((1.0 - share) * occlusion);

    // Its colour about linear; steel's darker in the forge scale and toward its edges as seen
    // (SteelShade).
    float steelShade = (0.72 + 0.33 * smoothstep(0.25, 0.75, blotches)) * (1.0 - 0.3 * (1.0 - nDotV) * (1.0 - nDotV));
    float3 albedo = base * base * lerp(1.0, steelShade, metal);
    float a = rough * rough;
    float shininess = 2.0 / (a * a) - 2.0;
    float3 f0 = lerp(float3(0.04, 0.04, 0.04), 0.5 * (albedo + 0.56), metal);
    float3 F = Fresnel(f0, vDotH);
    float3 Fseen = FresnelRough(f0, nDotV, rough);
    float3 diffuse = albedo * lerp(1.0, 0.25, metal) * (direct + fromSides);
    // The sun's highlight: Blinn-Phong, and for steel half of it brushed along its Z
    // (BrushedHighlight, Ashikhmin-Shirley's two exponents): sharp along the grooves, wide across
    // them, so it is drawn out across the blade.
    float3 groove = normalize(float3(1e-4, 0.0, 1.0) - N * N.z);
    float3 aside = cross(N, groove);
    float hT = dot(H, groove);
    float hB = dot(H, aside);
    float nT = shininess * 2.0;
    float nB = shininess * 0.3;
    float spread = (nT * hT * hT + nB * hB * hB) / max(1.0 - nDotH * nDotH, 1e-4);
    float brushed = sqrt((nT + 8.0) * (nB + 8.0)) / (shininess + 8.0) * pow(nDotH, spread);
    float lobe = lerp(pow(nDotH, shininess), brushed, 0.5 * metal);
    float3 highlight = F * ((shininess + 8.0) / 8.0 * lobe) * Esun * sun.rgb * (share * 2.2 * nDotL * shadow);
    float3 reflected = Fseen * seen * occlusion;
    float3 ours = diffuse + highlight + reflected;
    // The game's own shape beside it (multi_hold.txt arrow_match): the same point of it, as the
    // image shows it, lit by the game itself. Taken where it is alike (CopyTrust: about the same
    // hue as ours there, a dark one whatever its hue, and within 16 times as bright or dark), else
    // ours: a read that misses the game's arrow (the sky past its edge, the grass) changes nothing.
    float4 twin = float4(i.local - copy.xyz, 1.0);
    float twinW = max(dot(row3, twin), 1e-3);
    float originW = max(row3.w, 1e-3);
    float2 twinAt = float2(0.5 + 0.5 * dot(row0, twin) / twinW, 0.5 - 0.5 * dot(row1, twin) / twinW) +
                    (spot.xy - float2(0.5 + 0.5 * row0.w / originW, 0.5 - 0.5 * row1.w / originW));
    float3 twinSeen = SceneAt(twinAt * size, last);
    float3 lumaW = float3(0.2126, 0.7152, 0.0722);
    float twinLuma = dot(twinSeen, lumaW);
    float oursLuma = dot(ours, lumaW);
    float apart = abs(log2((twinLuma + 0.003) / (oursLuma + 0.003)));
    float3 twinHue = twinSeen / (twinSeen.r + twinSeen.g + twinSeen.b + 1e-4);
    float3 oursHue = ours / (ours.r + ours.g + ours.b + 1e-4);
    float hueMatters = smoothstep(0.002, 0.02, min(twinLuma, oursLuma));
    float trust = (1.0 - smoothstep(4.0, 6.0, apart)) *
                  (1.0 - hueMatters * smoothstep(0.08, 0.2, length(twinHue - oursHue)));
    float3 linearLit = lerp(ours, twinSeen, saturate(copy.w) * trust) * tint.rgb;
    float3 scene = sqrt(saturate(linearLit));

    // The game's surface at this pixel: a mesh behind it by more than depth.w is not shown
    // (alpha 0 leaves the game's image). step, not a branch: 1 where it shows. On a made frame
    // the game's depth is the newer image's: read where that image had this pixel (moved.xy).
    uint dw = 1, dh = 1;
    gameDepth.GetDimensions(dw, dh);
    float2 dsize = float2(max(dw, 1u), max(dh, 1u));
    int2 dlast = int2(dsize) - int2(1, 1);
    float2 dat = (i.position.xy - moved.xy) * paint.zw * dsize;
    int2 dtexel = clamp(int2(dat), int2(0, 0), dlast);
    float d = gameDepth.Load(int3(dtexel, 0));
    float gameCm = depth.x / (d * depth.y + depth.z);
    float hard = step(i.viewCm, gameCm + depth.w);
    // The soft test: the 2 x 2 texels around the pixel's place, each fading over spot.w cm
    // around the bias, mixed by how near the place is to each (render/GameDepth.h SoftKeep).
    float2 dp = dat - 0.5;
    float2 db = floor(dp);
    float2 df = dp - db;
    int2 t0 = clamp(int2(db), int2(0, 0), dlast);
    int2 t1 = clamp(int2(db) + int2(1, 1), int2(0, 0), dlast);
    float fade = max(spot.w, 0.01);
    float k00 = KeepFade(i.viewCm, gameDepth.Load(int3(t0.x, t0.y, 0)), fade);
    float k10 = KeepFade(i.viewCm, gameDepth.Load(int3(t1.x, t0.y, 0)), fade);
    float k01 = KeepFade(i.viewCm, gameDepth.Load(int3(t0.x, t1.y, 0)), fade);
    float k11 = KeepFade(i.viewCm, gameDepth.Load(int3(t1.x, t1.y, 0)), fade);
    float soft = lerp(lerp(k00, k10, df.x), lerp(k01, k11, df.x), df.y);
    float keep = lerp(hard, soft, saturate(spot.z));
    // The shade on the ground (Vertex::m kGroundShade): black over the image by the light the shape
    // takes from the ground there, its sky (open) and, where the sun is outside its open cone, the
    // sun's share (the ground faces up: N.L is L's height).
    float groundShade = saturate(-i.metal);
    float sunUp = saturate(L.z);
    float unshaded = share * 2.2 * sunUp + (1.0 - share);
    float shaded = share * 2.2 * sunUp * sunSeen + (1.0 - share) * ambientSeen;
    float darker = saturate(1.0 - shaded / max(unshaded, 1e-3));
    float alpha = lerp(PICK(i.facing > 0.0, tint.a, 0.0), tint.a, baked) * keep * cutout;
    float4 drawn = float4(lerp(flat, scene, paint.y), alpha);
    return lerp(drawn, float4(0.0, 0.0, 0.0, darker * keep), groundShade);
}
