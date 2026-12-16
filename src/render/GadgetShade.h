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
//                       (sharper for metal). Steel (Vertex::m 1: the kunai's blade and ring, an
//                       arrowhead) reflects about 0.5 of the light in its own grey and has little
//                       diffuse colour; wood, cloth, the gourd and feathers 0.04, rougher. A
//                       reflection toward the eye's own side (none of it in the image) is the
//                       reads above the shape where it points up, those below where it points
//                       down (MirrorBehind: sky over ground).
//
// References (public): Schlick, "An Inexpensive BRDF Model for Physically-based Rendering"
// (1994); the normalised Blinn-Phong factor (n + 8) / (8 pi) (Akenine-Moller et al., Real-Time
// Rendering, 4th ed., 9.8); a sphere's occlusion (r / d)^2 N.d (Inigo Quilez,
// iquilezles.org/articles/sphereao).

#include <cmath>

namespace tsv::gadgetshade {

inline constexpr float kGrey = 0.18f;         // a grey card's share of the light
inline constexpr float kMostLight = 1.6f;     // E's most (a bright sky behind is not all on it)
inline constexpr float kDirectScale = 2.2f;   // N.L's mean over the side the eye sees, about 1 / 2.2
inline constexpr float kRoughMetal = 0.32f;
inline constexpr float kRoughOther = 0.62f;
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

inline float Roughness(float metal) { return kRoughOther + (kRoughMetal - kRoughOther) * Saturate(metal); }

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
