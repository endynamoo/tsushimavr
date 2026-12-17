#pragma once

// How the gadget meshes are shaded (shaders/gadget_mesh.hlsl), the owner 2026-12-16 in the
// headset: "Gadgets need real shading - they look flat." No D3D12 or game code here:
// tests/gadget_mesh_selftest.cpp checks these, and the shader does the same, step for step.
//
// Before: one light per vertex (the ambient share 0.45 plus the rest by N.L), times the game's
// image around the shape. A dark texture under it read as a black cut-out, the steel as grey
// paint. Now, per pixel, in about linear light (the image and the colours squared):
//
//   the scene's light   the game's image around the shape (ten reads, as before) is what a
//                       grey card (0.18) there would show: E = around / 0.18 (at most 1.6).
//                       That is the game's own exposure: a shape is never brighter or darker
//                       than the world around it. Only 0.3 of the image's colour is the light's
//                       (LightOf): before, all of it was, and a shape over grass turned green.
//                       The sun's part is by E's brightness, in the sun's own colour.
//   from the sides      the eight reads around it, each weighed by how much the surface faces
//                       its way across the image (RingWeight): a side facing a bright sky is lit
//                       by it, one facing the ground by the ground.
//   the sun or moon     its share of E (SunLight.share: about 0.6 in the day, less with the sun
//                       low or the moon's light) comes from the game's light (its direction and
//                       colour, render/SceneLight.h) by N.L, kDirectScale so that a shape's
//                       mean is the scene's own light; the rest from the sides.
//   the fist            a held shape is darkened where the fist wraps it (FistOcclusion: a
//                       sphere's occlusion of a surface) and in its shadow (FistShadow).
//   shine               Blinn-Phong for the sun's highlight (Shininess from the roughness),
//                       Schlick's Fresnel; the scene's image as what the surface reflects
//                       (sharper for metal, blurred by its roughness). Steel (Vertex::m 1: the kunai's blade and ring, an
//                       arrowhead) reflects about 0.5 of the light in its own grey and has little
//                       diffuse colour; wood, cloth, the gourd and feathers 0.04, rougher. A
//                       reflection toward the eye's own side (none of it in the image) is the
//                       reads above the shape where it points up, those below where it points
//                       down (MirrorBehind: sky over ground).
//   forged steel        the owner on 9217b007e (2026-12-16 ~14:00): "metal too smooth, needs
//                       roughness". Steel's roughness is now 0.45 on average (was 0.32: a
//                       mirror), and varies over the blade (SteelRoughness): brushed streaks,
//                       fine across the blade and long along it (Streaks), and forge marks a
//                       centimetre across (Blotches), from a value noise of the shape's own
//                       place (so the marks stay on the blade as it moves). Half its highlight is
//                       brushed along the blade (its Z: BrushedHighlight, Ashikhmin-Shirley's
//                       exponents), drawn out across it; what it mirrors is blurred by the roughness (MirrorSharpness,
//                       MirrorBlur) and dimmer at a grazing view (FresnelRough). Its colour is
//                       darker in the forge scale and toward its edges as seen (SteelShade). Wood,
//                       cloth, the gourd and feathers keep their matte 0.62.
//
// References (public): Schlick, "An Inexpensive BRDF Model for Physically-based Rendering"
// (1994); the normalised Blinn-Phong factor (n + 8) / (8 pi) (Akenine-Moller et al., Real-Time
// Rendering, 4th ed., 9.8); a sphere's occlusion (r / d)^2 N.d (Inigo Quilez,
// iquilezles.org/articles/sphereao); roughness on Schlick's Fresnel (Lagarde, "Spherical
// Gaussian approximation for Blinn-Phong, Phong and Fresnel", 2012); the anisotropic lobe
// (Ashikhmin and Shirley, "An Anisotropic Phong BRDF Model", 2000).

#include <cmath>
#include <cstdint>

namespace tsv::gadgetshade {

inline constexpr float kGrey = 0.18f;         // a grey card's share of the light
inline constexpr float kMostLight = 1.6f;     // E's most (a bright sky behind is not all on it)
inline constexpr float kDirectScale = 2.2f;   // N.L's mean over the side the eye sees, about 1 / 2.2
inline constexpr float kRoughMetal = 0.45f;   // forged steel's mean (SteelRoughness)
inline constexpr float kRoughMetalLeast = 0.35f;
inline constexpr float kRoughMetalMost = 0.58f;
inline constexpr float kRoughOther = 0.62f;
inline constexpr float kBrushedShare = 0.5f;  // of steel's highlight brushed along it
inline constexpr float kSteelF0 = 0.56f;      // steel's reflectance at normal incidence
inline constexpr float kOtherF0 = 0.04f;
inline constexpr float kMetalDiffuse = 0.25f;  // of a metal's colour still diffuse (its wear, the texture)
inline constexpr float kFistDark = 0.85f;     // the most the fist's occlusion takes away

inline float Saturate(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float SmoothStep(float a, float b, float x) {
    const float t = Saturate((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
}
inline float Dot3(const float a[3], const float b[3]) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

// E: the light where the shape is, from the image's linear value around it.
inline float SceneLight(float around) {
    const float e = around / kGrey;
    return e < kMostLight ? e : kMostLight;
}

inline constexpr float kLightChroma = 0.3f;  // of the image's colour that is the light's

inline float Luma(const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; }

// The light a part of the image (linear) stands for: its brightness, kLightChroma of its colour.
inline void LightOf(const float c[3], float out[3]) {
    const float l = Luma(c);
    for (int k = 0; k < 3; ++k) out[k] = l + (c[k] - l) * kLightChroma;
}

// A reflection toward the eye's side: between the reads below and above the shape by how far it
// points up the image (`up`, the reflection's dot with the image's up: -1 to 1).
inline float MirrorBehind(float below, float above, float up) {
    const float t = Saturate(0.5f + 0.75f * up);
    return below + (above - below) * t;
}

// A read `dx`, `dy` (unit, across and down the image) from the shape's place, for a surface
// whose normal points `nx`, `ny` across and down (its length: how much it faces sideways): 1
// all ways for a surface facing the eye, up to 2 toward the way it faces and 0.15 away.
inline float RingWeight(float dx, float dy, float nx, float ny) {
    const float w = 1.0f + (dx * nx + dy * ny);
    return w > 0.15f ? w : 0.15f;
}

// The Blinn-Phong exponent for a roughness (GGX's alpha = roughness^2; n = 2 / alpha^2 - 2).
inline float Shininess(float roughness) {
    const float a = roughness * roughness;
    return 2.0f / (a * a) - 2.0f;
}

// Schlick's Fresnel for one channel.
inline float Fresnel(float f0, float cosine) {
    const float m = 1.0f - Saturate(cosine);
    const float m2 = m * m;
    return f0 + (1.0f - f0) * m2 * m2 * m;
}

// The reflectance at normal incidence of a channel whose colour (linear) is `albedo`: a metal's
// is between its own and steel's grey (a dark-painted blade still shines), other things 0.04.
inline float F0(float albedo, float metal) {
    const float steel = 0.5f * (albedo + kSteelF0);
    return kOtherF0 + (steel - kOtherF0) * Saturate(metal);
}

// --- Forged steel -------------------------------------------------------------------------------

// A hash of a whole-numbered cell, 0 to 1 (the shader's uint arithmetic, the same bits).
inline float Hash01(int32_t x, int32_t y) {
    const uint32_t a = static_cast<uint32_t>(x) * 1597334677u;
    const uint32_t b = static_cast<uint32_t>(y) * 3812015801u;
    const uint32_t n = (a ^ b) * 1597334677u;
    return static_cast<float>(n >> 8) * (1.0f / 16777216.0f);
}

// Value noise, 0 to 1: the cells' hashes mixed smoothly.
inline float ValueNoise(float x, float y) {
    const float cx = std::floor(x), cy = std::floor(y);
    const float fx = x - cx, fy = y - cy;
    const float ux = fx * fx * (3.0f - 2.0f * fx), uy = fy * fy * (3.0f - 2.0f * fy);
    const int32_t ix = static_cast<int32_t>(cx), iy = static_cast<int32_t>(cy);
    const float a = Hash01(ix, iy), b = Hash01(ix + 1, iy), c = Hash01(ix, iy + 1), d = Hash01(ix + 1, iy + 1);
    const float top = a + (b - a) * ux, bottom = c + (d - c) * ux;
    return top + (bottom - top) * uy;
}

// Brushed streaks (shape space, cm): fine across the blade (`across`), long along it (`along`).
inline float Streaks(float across, float along) {
    return 0.65f * ValueNoise(across * 9.0f, along * 0.35f) + 0.35f * ValueNoise(across * 23.0f, along * 0.9f);
}

// Forge marks, about a centimetre across.
inline float Blotches(float across, float along) {
    return 0.6f * ValueNoise(across * 0.8f, along * 0.8f) + 0.4f * ValueNoise(across * 2.1f, along * 2.1f + 17.0f);
}

// Steel's roughness at a point: 0.45 moved by the streaks and the marks, within 0.35..0.58.
inline float SteelRoughness(float streaks, float blotches) {
    const float r = kRoughMetal + 0.16f * (streaks - 0.5f) + 0.12f * (blotches - 0.5f);
    return r < kRoughMetalLeast ? kRoughMetalLeast : (r > kRoughMetalMost ? kRoughMetalMost : r);
}

// A surface's roughness: steel's there (SteelRoughness) as far as it is metal, else matte.
inline float Roughness(float metal, float steel = kRoughMetal) {
    return kRoughOther + (steel - kRoughOther) * Saturate(metal);
}

// Steel's colour darkened in the forge scale (low blotches) and toward its edges as the eye sees
// them (the oxide where the grinding did not reach): 0.5 to 1.05 of it.
inline float SteelShade(float blotches, float nDotV) {
    const float scale = 0.72f + 0.33f * SmoothStep(0.25f, 0.75f, blotches);
    const float rim = 1.0f - Saturate(nDotV);
    return scale * (1.0f - 0.3f * rim * rim);
}

// The brushed highlight (Ashikhmin-Shirley's two exponents): `hT`, `hB` the half vector's parts
// along the grooves (the shape's Z on the surface) and across them; twice as sharp along them and
// 0.3 as sharp across, so it is drawn out across the blade. The same normalisation as Highlight's.
inline float BrushedHighlight(float nDotH, float hT, float hB, float shininess) {
    const float nT = shininess * 2.0f, nB = shininess * 0.3f;
    const float rest = 1.0f - nDotH * nDotH;
    const float spread = (nT * hT * hT + nB * hB * hB) / (rest > 1.0e-4f ? rest : 1.0e-4f);
    return std::sqrt((nT + 8.0f) * (nB + 8.0f)) / 8.0f * std::pow(Saturate(nDotH), spread);
}

// Schlick's Fresnel with roughness (Lagarde): a rough surface mirrors at most 1 - roughness at a
// grazing view.
inline float FresnelRough(float f0, float cosine, float roughness) {
    const float m = 1.0f - Saturate(cosine);
    const float m2 = m * m;
    const float top = std::fmax(1.0f - roughness, f0);
    return f0 + (top - f0) * m2 * m2 * m;
}

// How sharp what it mirrors is: the ring reads' weights to this power, 6 at roughness 0.2 down to
// 1.5 at 0.7; and how much of it is blurred into the light from the sides.
inline float MirrorSharpness(float roughness) { return 6.0f - 4.5f * Saturate((roughness - 0.2f) / 0.5f); }
inline float MirrorBlur(float roughness) { return Saturate(roughness * 1.2f); }

// --- The extra arrows beside the game's (multi_hold.txt arrow_match) -----------------------------
//
// The owner, 2026-12-16 ~15:10: "the shading should match more" (the extra arrows beside the
// game's nocked one). Each extra arrow is the game's moved sideways (MultiHold.h ChildPose), so
// each of its points has the same point of the game's arrow a fixed step away; the shader reads
// the image there (the game's arrow as the game lit it: its sun, its sky, its exposure, its
// material) and takes that look where it is alike: CopyTrust, from their hues (each colour over
// its sum: within 0.08 full, past 0.2 none; a dark colour's hue says little, so below a linear
// luminance of 0.02 it counts less, below 0.002 not at all) and the luminance of the read against
// ours (within 16 times full, past 64 times none: the game's may be far brighter or darker than
// ours, which is what the copy mends; the hue tells the game's arrow from the sky and the grass). A read that misses the game's arrow (the sky past its edge, the
// grass) is not alike and keeps our own shading.
inline float CopyTrust(float twinLuma, float oursLuma, float hueApart) {
    const float apart = std::fabs(std::log2((twinLuma + 0.003f) / (oursLuma + 0.003f)));
    const float hueMatters = SmoothStep(0.002f, 0.02f, std::fmin(twinLuma, oursLuma));
    return (1.0f - SmoothStep(4.0f, 6.0f, apart)) * (1.0f - hueMatters * SmoothStep(0.08f, 0.2f, hueApart));
}

// How far apart two colours' hues are: each over its sum, the distance between them.
inline float HueApart(const float a[3], const float b[3]) {
    const float sa = a[0] + a[1] + a[2] + 1.0e-4f, sb = b[0] + b[1] + b[2] + 1.0e-4f;
    float d2 = 0.0f;
    for (int k = 0; k < 3; ++k) {
        const float d = a[k] / sa - b[k] / sb;
        d2 += d * d;
    }
    return std::sqrt(d2);
}

// The sun's highlight, per unit of its light on the surface: (n + 8) / 8 N.H^n, the normalised
// Blinn-Phong lobe times pi (the shader's light is the image's, a diffuse surface's being
// albedo times it).
inline float Highlight(float nDotH, float shininess) {
    return (shininess + 8.0f) / 8.0f * std::pow(Saturate(nDotH), shininess);
}

// How much of the light from the sides the fist takes from a surface at `p` facing `n` (unit),
// the fist a sphere at `centre` of `radius` (0: none): 1 untouched, down to 1 - kFistDark.
inline float FistOcclusion(const float p[3], const float n[3], const float centre[3], float radius) {
    if (!(radius > 0.0f)) return 1.0f;
    const float d[3] = {centre[0] - p[0], centre[1] - p[1], centre[2] - p[2]};
    const float l = std::sqrt(Dot3(d, d));
    const float dist = l > 1.0e-3f ? l : 1.0e-3f;
    const float toward = Saturate(Dot3(n, d) / dist);
    const float size = Saturate(radius * radius / (dist * dist));
    return 1.0f - kFistDark * toward * size;
}

// Whether the sun reaches `p` past the fist (toward the light `l`, unit): 1 in the light, 0 in
// the fist's shadow, soft at its edge; 1 with no fist or the fist on the far side.
inline float FistShadow(const float p[3], const float l[3], const float centre[3], float radius) {
    if (!(radius > 0.0f)) return 1.0f;
    const float d[3] = {centre[0] - p[0], centre[1] - p[1], centre[2] - p[2]};
    const float along = Dot3(d, l);
    if (along < 0.0f) return 1.0f;
    const float off[3] = {d[0] - l[0] * along, d[1] - l[1] * along, d[2] - l[2] * along};
    return SmoothStep(radius * 0.6f, radius * 1.25f, std::sqrt(Dot3(off, off)));
}

// --- The game's light (render/SceneLight.h) --------------------------------------------------

// Its colour, luminance 1, from the sun's and the moon's colours as the time of day has them
// (+0x20 and +0x80): the brighter one's (the renderer's own blend weighs them by brightness),
// each channel within 0.4..1.8 of the luminance; white when neither can be read. `moon` says
// which was taken.
inline bool LightColour(const float sun[3], const float moon[3], float out[3], bool* moon_taken) {
    out[0] = out[1] = out[2] = 1.0f;
    if (moon_taken) *moon_taken = false;
    const auto luma = [](const float c[3]) { return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2]; };
    const auto sane = [](const float c[3]) {
        for (int k = 0; k < 3; ++k) {
            if (!std::isfinite(c[k]) || c[k] < 0.0f || c[k] > 1.0e6f) return false;
        }
        return true;
    };
    const bool sunOk = sun && sane(sun) && luma(sun) > 1.0e-4f;
    const bool moonOk = moon && sane(moon) && luma(moon) > 1.0e-4f;
    if (!sunOk && !moonOk) return false;
    const bool takeMoon = moonOk && (!sunOk || luma(moon) > luma(sun));
    const float* c = takeMoon ? moon : sun;
    const float l = luma(c);
    for (int k = 0; k < 3; ++k) {
        const float v = c[k] / l;
        out[k] = v < 0.4f ? 0.4f : (v > 1.8f ? 1.8f : v);
    }
    if (moon_taken) *moon_taken = takeMoon;
    return true;
}

// Its share of the light where the shapes are: high with the light well up (0.6), less as it
// nears the horizon (0.3: long shadows, the sky's light), and less by the moon (its light is
// weak beside the night's sky glow and the game's lamps). `z` the direction toward it's up.
inline float DirectShare(float z, bool moon) {
    const float up = SmoothStep(0.02f, 0.35f, z);
    const float share = 0.3f + 0.3f * up;
    return moon ? share * 0.7f : share;
}

}  // namespace tsv::gadgetshade
