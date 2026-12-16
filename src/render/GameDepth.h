#pragma once

// The game's own depth, for the mod's meshes (docs/GAME-DEPTH-PLAN.md): how a value in the
// game's depth buffer turns into a distance from the eye, and the test the gadget meshes'
// shader (shaders/gadget_mesh.hlsl) makes with it. No D3D12 here; tests/game_depth_selftest.cpp
// checks it, and that the shader does the same.
//
// The game's projection, from View::RebuildProjection (+0x8083A0, read from the pinned exe,
// 2026-12-03 [static]) with near n = view+0x664 and far f = view+0x668 (10 and 1e7 cm [live],
// docs/RE-NOTES.md). Row vectors, the view's z the distance along its forward axis:
//   row 2 = (0, 0, -n / (f - n), 1), row 3 = (0, 0, n f / (f - n), 0)
// so clip w = z, and the depth z / w = n (f - z) / ((f - n) z): 1 at the near plane, 0 at the
// far one. Reverse-Z: nearer is MORE, and the sky (cleared) is 0.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

namespace tsv::gamedepth {

inline constexpr float kGameNearCm = 10.0f;  // view+0x664
inline constexpr float kGameFarCm = 1.0e7f;  // view+0x668
// Params.w for "off": no surface of the game's is that far in front of a mesh.
inline constexpr float kOff = 1.0e30f;
// How far behind the game's surface a mesh's pixel still shows (cm): the game's depth is of
// the frame it was rendered for, and Jin's hand holds what the meshes draw.
// 12 cm (the owner, 2026-12-16 ~15:58, live: "the kunai Z depth layer has to be over us"): at 3 the
// player's own armoured forearm hid the kunai worn on it; the fingers still hide what they cover
// through the mod's own finger depth (HandDepth.h), and the world 12 cm or more in front still does.
inline constexpr float kDefaultBiasCm = 12.0f;

// DXGI_FORMAT numbers (checked against dxgiformat.h by tests/draw_trace_vtable.cpp).
inline constexpr uint32_t kR32G8X24Typeless = 19;
inline constexpr uint32_t kD32FloatS8 = 20;  // the game's main depth (draw_trace_1.log)
inline constexpr uint32_t kR32FloatX8X24 = 21;
inline constexpr uint32_t kR32Typeless = 39;
inline constexpr uint32_t kD32Float = 40;
inline constexpr uint32_t kR32Float = 41;

// The game's depth for a point `zCm` along the view's forward axis.
inline float DeviceDepth(float zCm, float nearCm = kGameNearCm, float farCm = kGameFarCm) {
    return nearCm * (farCm - zCm) / ((farCm - nearCm) * zCm);
}

// The distance along the view's forward axis (cm) of a depth value: the inverse.
inline float LinearCm(float depth, float nearCm = kGameNearCm, float farCm = kGameFarCm) {
    return nearCm * farCm / (nearCm + depth * (farCm - nearCm));
}

// The shader's float4 `depth` (gadget_mesh.hlsl): distance = x / (depth * y + z), the same as
// LinearCm with the division by f done here once; w: the bias (cm), or kOff.
struct Params {
    float x = kGameNearCm;
    float y = 1.0f;
    float z = 0.0f;
    float w = kOff;
};

inline Params MakeParams(bool on, float biasCm = kDefaultBiasCm, float nearCm = kGameNearCm,
                         float farCm = kGameFarCm) {
    Params p;
    p.x = nearCm;
    p.y = 1.0f - nearCm / farCm;
    p.z = nearCm / farCm;
    p.w = on ? biasCm : kOff;
    return p;
}

// What the shader computes, step for step (the HLSL is straight code: no branch, no discard).
inline float ShaderCm(float depth, const Params& p) {
    return p.x / (depth * p.y + p.z);
}

// HLSL step(a, x): 1 when x >= a.
inline float Step(float a, float x) {
    return x >= a ? 1.0f : 0.0f;
}

// 1 where a mesh's pixel `meshCm` along the view shows, 0 where the game's surface is in front
// of it by more than the bias. Multiplies the pixel's alpha.
inline float Keep(float meshCm, float depth, const Params& p) {
    return Step(meshCm, ShaderCm(depth, p) + p.w);
}

// The soft test (game_depth.txt edge=soft, docs/GADGET-RENDER-PLAN.md section 7): instead of 1 or
// 0 at the bias, a share that falls from 1 to 0 over `fadeCm` centred on it, so a surface of a
// gadget that lies about the bias behind the game's (a kunai flat on the bracer, the gourd
// against the belt) fades evenly instead of flickering in and out with the game's jitter.
inline float Saturate(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }

inline float KeepFade(float meshCm, float depth, const Params& p, float fadeCm) {
    const float fade = fadeCm > 0.01f ? fadeCm : 0.01f;
    return Saturate((ShaderCm(depth, p) + p.w - meshCm) / fade + 0.5f);
}

// The soft test over the 2 x 2 texels around a pixel's place in the depth texture, mixed by how
// near it is to each (`fx`, `fy` in 0..1 from the first): a silhouette of the game's (his arm's
// edge over a gadget) is an even edge at the depth's own size, not a stair that moves with each
// frame's jitter. d00, d10 (to the right), d01 (down), d11.
inline float SoftKeep(float meshCm, float d00, float d10, float d01, float d11, float fx,
                      float fy, const Params& p, float fadeCm) {
    const float k00 = KeepFade(meshCm, d00, p, fadeCm);
    const float k10 = KeepFade(meshCm, d10, p, fadeCm);
    const float k01 = KeepFade(meshCm, d01, p, fadeCm);
    const float k11 = KeepFade(meshCm, d11, p, fadeCm);
    const float top = k00 + (k10 - k00) * fx;
    const float bottom = k01 + (k11 - k01) * fx;
    return top + (bottom - top) * fy;
}

inline constexpr float kDefaultFadeCm = 2.0f;

// The texel of a depth texture `width` x `height` under the target's pixel (px, py), with
// `invW`, `invH` 1 / the target's size: the same place in the image (the blit stretches the
// game's image over the eye's target).
inline void Texel(float px, float py, float invW, float invH, uint32_t width, uint32_t height,
                  int* tx, int* ty) {
    const float w = static_cast<float>(width ? width : 1);
    const float h = static_cast<float>(height ? height : 1);
    int x = static_cast<int>(px * invW * w);
    int y = static_cast<int>(py * invH * h);
    const int lastX = static_cast<int>(w) - 1, lastY = static_cast<int>(h) - 1;
    *tx = x < 0 ? 0 : (x > lastX ? lastX : x);
    *ty = y < 0 ? 0 : (y > lastY ? lastY : y);
}

// How the depth plane of a resource of `format` reaches a texture of the mod's: which
// subresource to copy (the depth plane is plane 0: subresource 0 for one mip and one slice),
// the format of the mod's texture and of its view.
struct CopyPlan {
    bool ok = false;
    uint32_t subresource = 0;
    uint32_t textureFormat = kR32Typeless;
    uint32_t viewFormat = kR32Float;
};

inline CopyPlan PlanCopy(uint32_t format) {
    CopyPlan plan;
    switch (format) {
    case kR32G8X24Typeless:
    case kD32FloatS8:
    case kR32FloatX8X24:
    case kR32Typeless:
    case kD32Float:
    case kR32Float:
        plan.ok = true;
        break;
    default:
        break;
    }
    return plan;
}

// game_depth.txt in the game's folder: there, the meshes are hidden behind the game's surfaces;
// not there (the default until a headset test), they are not. Its text, all optional: the
// bias in cm, then near and far in cm (the View's, 10 and 1e7).
struct Settings {
    bool on = false;
    float biasCm = kDefaultBiasCm;
    float nearCm = kGameNearCm;
    float farCm = kGameFarCm;
};

// `there`: the file exists; `text`: what it holds. Numbers out of range keep the defaults.
inline Settings ParseSettings(bool there, const std::string& text) {
    Settings s;
    s.on = there;
    if (!there) return s;
    float values[3] = {s.biasCm, s.nearCm, s.farCm};
    const char* at = text.c_str();
    for (int i = 0; i < 3; ++i) {
        char* end = nullptr;
        const float v = std::strtof(at, &end);
        if (end == at) break;
        values[i] = v;
        at = end;
    }
    if (std::isfinite(values[0]) && values[0] >= 0.0f && values[0] <= 100.0f) s.biasCm = values[0];
    if (std::isfinite(values[1]) && std::isfinite(values[2]) && values[1] > 0.1f &&
        values[2] > values[1] * 10.0f) {
        s.nearCm = values[1];
        s.farCm = values[2];
    }
    return s;
}

inline Params ParamsFor(const Settings& s) {
    return MakeParams(s.on, s.biasCm, s.nearCm, s.farCm);
}

// The switch's file in the game's folder (docs/GADGET-RENDER-PLAN.md). Its hooks (the main
// depth, render/MainDepth.cpp) are only installed when it is there when the game starts.
inline constexpr const wchar_t* kSwitchFile = L"game_depth.txt";

// The main depth's D3D12_RESOURCE_STATES at every present in draw_trace_2.log (2026-12-05,
// build v1053.9.1110.1020): NON_PIXEL_SHADER_RESOURCE, the same at all four presents, never
// aliased or discarded, its lists executed on the game's one direct queue.
inline constexpr uint32_t kMeasuredState = 0x40;

// All of game_depth.txt: the numbers of Settings on the first line that starts with one, and
// "key=value" lines: depth_state (decimal or 0x-hex; 0 is refused) to override the measured
// state, copy=buffer to copy through a buffer. '#' starts a comment.
//
// The words of fix/gadget-render (docs/GADGET-RENDER-PLAN.md section 6), each with its default:
//   scaled=1     the game's depth is taken at its render size when the game upscales (FSR
//                quality, balanced, performance: a 1792x1920 depth under a 2688x2880 image);
//                the shader reads it stretched. 0: only a depth of the image's own size (the
//                rule before, which found no depth at all while upscaling).
//   occluders=auto  the mod's stand-in shapes of the arms and torso are left out of a draw that
//                has the game's depth (it has the real arms and armour); `keep` draws them too.
//   light=game   the gadgets' light comes from the game's own sun or moon (the time of day's
//                directional light); `above`: the fixed light from above, as before.
// The words of feat/gadget-shading (section 7), each with its default:
//   edge=soft    the depth test fades over `fade` cm around the bias and is mixed over the 2 x 2
//                depth texels around each pixel (SoftKeep): no flicker where a gadget lies on
//                his armour, an even edge where his arm crosses it. `hard`: 1 or 0 at the bias,
//                at the nearest texel (the test before).
//   fade=2       how many cm the soft test fades over (0.1 to 20).
//   stereo_light=left  under native stereo's two renders the right eye's gadgets read their
//                light from the left eye's image, at the place the left eye's gadgets read it:
//                both eyes lit the same. `own`: each eye from its own image.
struct FileSettings {
    Settings depth;
    uint32_t state = kMeasuredState;
    bool byBuffer = false;
    bool scaled = true;
    bool keepOccluders = false;
    bool gameLight = true;
    bool softEdge = true;
    float fadeCm = kDefaultFadeCm;
    bool stereoLightLeft = true;
};

// "1", "on", "yes", "true", "game", "auto" (and anything else) read as true; "0", "off", "no",
// "false" as false.
inline bool WordTrue(const std::string& value) {
    std::string v = value.substr(0, value.find_first_of(" \t"));
    for (char& k : v) {
        if (k >= 'A' && k <= 'Z') k = static_cast<char>(k - 'A' + 'a');
    }
    return !(v == "0" || v == "off" || v == "no" || v == "false");
}

// Whether a main depth of `depthW` x `depthH` belongs to an image of `imageW` x `imageH`: the
// same size, or (`scaled`) the game's render size under its upscaler: not larger, at least a
// third of it across, and the same shape within 1% (the upscaler keeps the shape; FSR's
// quality modes are 1/1.5, 1/1.7, 1/2 and 1/3 of each side).
inline bool DepthFitsImage(uint32_t depthW, uint32_t depthH, uint32_t imageW, uint32_t imageH,
                           bool scaled) {
    if (depthW == 0 || depthH == 0 || imageW == 0 || imageH == 0) return false;
    if (depthW == imageW && depthH == imageH) return true;
    if (!scaled || depthW > imageW || depthH > imageH) return false;
    if (depthW * 3 < imageW || depthH * 3 < imageH) return false;
    const double depthShape = static_cast<double>(depthW) / depthH;
    const double imageShape = static_cast<double>(imageW) / imageH;
    return std::fabs(depthShape / imageShape - 1.0) <= 0.01;
}

inline FileSettings ParseFile(bool there, const std::string& text) {
    FileSettings f;
    std::string numbers;
    size_t at = 0;
    while (there && at < text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) continue;
        line = line.substr(first);
        const char c = line[0];
        if ((c >= '0' && c <= '9') || c == '.' || c == '-' || c == '+') {
            if (numbers.empty()) numbers = line;
            continue;
        }
        std::string key = line.substr(0, line.find_first_of("= \t"));
        for (char& k : key) {
            if (k >= 'A' && k <= 'Z') k = static_cast<char>(k - 'A' + 'a');
        }
        const size_t from = line.find_first_not_of("= \t", key.size());
        if (from == std::string::npos) continue;
        const std::string value = line.substr(from);
        if (key == "depth_state") {
            char* stop = nullptr;
            const unsigned long n = std::strtoul(value.c_str(), &stop, 0);
            if (stop != value.c_str() && n != 0 && n <= 0xFFFFFFul) {
                f.state = static_cast<uint32_t>(n);
            }
        } else if (key == "copy") {
            f.byBuffer = value.rfind("buffer", 0) == 0 || value.rfind("BUFFER", 0) == 0;
        } else if (key == "scaled") {
            f.scaled = WordTrue(value);
        } else if (key == "occluders") {
            f.keepOccluders = value.rfind("keep", 0) == 0 || value.rfind("KEEP", 0) == 0;
        } else if (key == "light") {
            f.gameLight = !(value.rfind("above", 0) == 0 || value.rfind("ABOVE", 0) == 0 ||
                            !WordTrue(value));
        } else if (key == "edge") {
            f.softEdge = !(value.rfind("hard", 0) == 0 || value.rfind("HARD", 0) == 0 ||
                           !WordTrue(value));
        } else if (key == "fade") {
            char* stop = nullptr;
            const float v = std::strtof(value.c_str(), &stop);
            if (stop != value.c_str() && std::isfinite(v) && v >= 0.1f && v <= 20.0f) {
                f.fadeCm = v;
            }
        } else if (key == "stereo_light") {
            f.stereoLightLeft = !(value.rfind("own", 0) == 0 || value.rfind("OWN", 0) == 0 ||
                                  !WordTrue(value));
        }
    }
    f.depth = ParseSettings(there, numbers);
    return f;
}

}  // namespace tsv::gamedepth
