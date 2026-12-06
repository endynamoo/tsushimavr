#pragma once

// Synchronous stereo by depth reprojection (docs/NATIVE-STEREO.md): the game renders ONE view
// per frame, from the middle of the head, and both eyes are made from that image and its depth
// in the headset's thread (shaders/stereo_reproject.hlsl). Both eyes then show the same moment,
// at the game's full rate, and the game's temporal AA keeps one history (no eye alternation).
// No D3D12 here; tests/stereo_reproject_selftest.cpp checks it, and that the shader agrees.
//
// The geometry. The eyes are parallel (never toed in) and sit half the eye distance to each side
// of the middle view, along its right axis. A point at forward distance z (cm) and image x
// (-1..1, the image's tangent tanH) is at x * tanH * z to the right; seen from an eye moved by
// `offset` cm to the right it is at
//     x' = x - offset / (z * tanH)
// and its height in the image does not change. So the shader moves each texel sideways by
// `shift / z`, with shift = -offset / tanH computed here once per eye.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>

#include "render/GameDepth.h"

namespace tsv::nativestereo {

// The switch: native_stereo.txt in the game's folder. OFF unless it is there (not tested in the
// headset yet). Its hooks (the game's main depth, render/MainDepth.cpp) are only installed when
// it is there when the game starts; while the game runs, deleting it returns to the stereo the
// mod had before (stereo_on.txt's matched pairs, or one image), and putting it back resumes.
inline constexpr const wchar_t* kSwitchFile = L"native_stereo.txt";

// Texels of the game's depth per side of one cell of the warp's grid.
inline constexpr int kDefaultGrid = 2;
// A cell whose farthest corner is more than this much farther (relative) than its nearest is an
// edge: it is drawn behind, in the colour of its farthest corner (it fills the background that
// one eye sees and the middle view did not).
inline constexpr float kDefaultEdge = 0.10f;

struct Settings {
    bool there = false;        // the file is there
    bool stateKnown = false;   // depth_state= was given
    uint32_t depthState = 0;   // the game's main depth's D3D12_RESOURCE_STATES at present
    int grid = kDefaultGrid;   // 1..8
    float edge = kDefaultEdge; // 0.01..10
    float ipdScale = 1.0f;     // 0..3: 0 is flat (both eyes the middle), 1 the real eye distance
    bool showHoles = false;    // tint the edge cells magenta (show_holes=1)
    bool copyByBuffer = false; // copy the depth plane through a buffer (copy=buffer)
};

// Lowercase ASCII.
inline std::string Lower(std::string s) {
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return s;
}

// "key=value" or "key value" lines; '#' starts a comment. Unknown keys and values out of range
// keep the defaults. depth_state takes decimal or 0x-hex (D3D12_RESOURCE_STATES: DEPTH_WRITE
// 0x10, DEPTH_READ 0x20, NON_PIXEL_SHADER_RESOURCE 0x40, PIXEL_SHADER_RESOURCE 0x80, COPY_SOURCE
// 0x800; COMMON 0 is refused: a depth buffer is never promoted from it).
inline Settings Parse(bool there, const std::string& text) {
    Settings s;
    s.there = there;
    if (!there) return s;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        const size_t split = line.find_first_of("= \t");
        if (split == std::string::npos) continue;
        const std::string key = Lower(line.substr(0, split));
        size_t from = line.find_first_not_of("= \t", split);
        if (from == std::string::npos) continue;
        const std::string value = Lower(line.substr(from));
        const char* v = value.c_str();
        char* stop = nullptr;
        if (key == "depth_state") {
            const unsigned long n = std::strtoul(v, &stop, 0);
            if (stop != v && n != 0 && n <= 0xFFFFFFul) {
                s.depthState = static_cast<uint32_t>(n);
                s.stateKnown = true;
            }
        } else if (key == "grid") {
            const long n = std::strtol(v, &stop, 10);
            if (stop != v && n >= 1 && n <= 8) s.grid = static_cast<int>(n);
        } else if (key == "edge") {
            const float f = std::strtof(v, &stop);
            if (stop != v && std::isfinite(f) && f >= 0.01f && f <= 10.0f) s.edge = f;
        } else if (key == "ipd_scale") {
            const float f = std::strtof(v, &stop);
            if (stop != v && std::isfinite(f) && f >= 0.0f && f <= 3.0f) s.ipdScale = f;
        } else if (key == "show_holes") {
            s.showHoles = value[0] == '1' || value.rfind("on", 0) == 0 || value.rfind("yes", 0) == 0;
        } else if (key == "copy") {
            s.copyByBuffer = value.rfind("buffer", 0) == 0;
        }
        if (end == text.size()) break;
    }
    return s;
}

// The eye's offset to the right of the middle view in cm (the game's unit; one metre in the
// headset is 100 cm in the game, as cameramath::EyeView). eye 0 is the left.
inline float EyeOffsetCm(int eye, float halfIpdMetres, float ipdScale) {
    const float half = halfIpdMetres * 100.0f * ipdScale;
    return eye == 0 ? -half : half;
}

// x' - x for a texel at forward distance zCm: -offset / (z * tanH).
inline float ShiftNdc(float offsetCm, float tanH, float zCm) {
    return -offsetCm / (zCm * tanH);
}

// The game's UI in the eyes (xr/WorldUi.h) has no depth of its own: drawn from the middle view
// at the same place in both eyes it would sit at infinity, behind the things it is drawn over.
// It is moved instead as if at kUiCm: this many pixels to the right in an eye image `width`
// wide (negative is left).
inline constexpr float kUiCm = 200.0f;
inline float FixedDepthShiftPx(int eye, float halfIpdMetres, float ipdScale, float tanH,
                               float width, float zCm = kUiCm) {
    if (!(tanH > 0.0f) || !(zCm > 0.0f)) return 0.0f;
    return ShiftNdc(EyeOffsetCm(eye, halfIpdMetres, ipdScale), tanH, zCm) * width * 0.5f;
}

// The near plane for the depth: the view's own when it was read (ViewNear.h sets 16.5 cm by
// default), else the game's 10 cm.
inline float NearCmOr(float viewNearCm) {
    return viewNearCm >= 1.0f && viewNearCm <= 120.0f ? viewNearCm : gamedepth::kGameNearCm;
}

// The shader's root constants (b0), 12 values. Layout as in stereo_reproject.hlsl.
struct Constants {
    float shift = 0.0f;   // -offset / tanH (cm): x' = x + shift / z
    float depthX = gamedepth::kGameNearCm;  // z = depthX / (d * depthY + depthZ), GameDepth.h
    float depthY = 1.0f;
    float depthZ = 0.0f;
    float cellsX = 0.0f;  // cells of the grid across and down
    float cellsY = 0.0f;
    float grid = 1.0f;    // texels per cell side
    float edge = kDefaultEdge;
    float width = 0.0f;   // of the depth (and colour) image, texels
    float height = 0.0f;
    float showHoles = 0.0f;
    float unused = 0.0f;
};
static_assert(sizeof(Constants) == 12 * 4, "12 root constants");

// Cells across one side: the grid's last vertex is the last texel, so (size - 1) / grid,
// rounded up, and at least 1.
inline uint32_t Cells(uint32_t size, int grid) {
    const uint32_t g = static_cast<uint32_t>(grid < 1 ? 1 : grid);
    if (size < 2) return 1;
    return (size - 1 + g - 1) / g;
}

inline Constants MakeConstants(int eye, float halfIpdMetres, float tanH, uint32_t width,
                               uint32_t height, const Settings& s,
                               float nearCm = gamedepth::kGameNearCm,
                               float farCm = gamedepth::kGameFarCm) {
    Constants c;
    const float offset = EyeOffsetCm(eye, halfIpdMetres, s.ipdScale);
    c.shift = tanH > 0.0f ? -offset / tanH : 0.0f;
    const gamedepth::Params p = gamedepth::MakeParams(true, 0.0f, nearCm, farCm);
    c.depthX = p.x;
    c.depthY = p.y;
    c.depthZ = p.z;
    c.cellsX = static_cast<float>(Cells(width, s.grid));
    c.cellsY = static_cast<float>(Cells(height, s.grid));
    c.grid = static_cast<float>(s.grid);
    c.edge = s.edge;
    c.width = static_cast<float>(width);
    c.height = static_cast<float>(height);
    c.showHoles = s.showHoles ? 1.0f : 0.0f;
    return c;
}

// Vertices the draw needs: two triangles (6 vertices, no index buffer) per cell.
inline uint32_t VertexCount(const Constants& c) {
    return static_cast<uint32_t>(c.cellsX) * static_cast<uint32_t>(c.cellsY) * 6u;
}

// Which corner of its cell vertex `corner` (0..5) is: the triangles (0,0) (1,0) (0,1) and
// (0,1) (1,0) (1,1). The shader takes these bits from the same masks (straight code).
inline uint32_t CornerX(uint32_t corner) { return (0x32u >> corner) & 1u; }
inline uint32_t CornerY(uint32_t corner) { return (0x2Cu >> corner) & 1u; }

// HLSL step(a, x).
inline float Step(float a, float x) { return x >= a ? 1.0f : 0.0f; }

// One corner of the grid: its texel's centre in the image (0..1) and its depth.
struct Corner {
    float u = 0.0f, v = 0.0f, d = 0.0f;
};

// What the vertex shader makes of a vertex, step for step: its place in the eye's image
// (x, y: -1..1, y up), its depth there (reverse-Z, the game's), where it samples the colour
// (u, v) and whether its cell is an edge (1) or not (0). `corners`: the cell's four, in the
// order (0,0) (1,0) (0,1) (1,1). `own`: which of them this vertex is.
struct WarpedVertex {
    float x = 0.0f, y = 0.0f, depth = 0.0f, u = 0.0f, v = 0.0f, hole = 0.0f;
};

inline float LinearCm(const Constants& c, float d) {
    return c.depthX / (d * c.depthY + c.depthZ);
}

inline Corner Pick(const Corner& a, const Corner& b, float t) {
    Corner r;
    r.u = a.u + (b.u - a.u) * t;
    r.v = a.v + (b.v - a.v) * t;
    r.d = a.d + (b.d - a.d) * t;
    return r;
}

inline WarpedVertex Warp(const Constants& c, const Corner corners[4], int own) {
    // The farthest corner (least reverse-Z depth), as the shader picks it.
    const Corner f0 = Pick(corners[0], corners[1], Step(corners[1].d, corners[0].d));
    const Corner f1 = Pick(corners[2], corners[3], Step(corners[3].d, corners[2].d));
    const Corner farthest = Pick(f0, f1, Step(f1.d, f0.d));
    const float dNear = std::fmax(std::fmax(corners[0].d, corners[1].d),
                                  std::fmax(corners[2].d, corners[3].d));
    const float hole = Step(LinearCm(c, dNear) * (1.0f + c.edge), LinearCm(c, farthest.d));
    const Corner& me = corners[own];
    WarpedVertex w;
    w.x = me.u * 2.0f - 1.0f + c.shift / LinearCm(c, me.d);
    w.y = 1.0f - me.v * 2.0f;
    w.depth = me.d + (farthest.d - me.d) * hole;
    w.u = me.u + (farthest.u - me.u) * hole;
    w.v = me.v + (farthest.v - me.v) * hole;
    w.hole = hole;
    return w;
}

}  // namespace tsv::nativestereo
