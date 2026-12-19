#pragma once

// xr_capture.txt's pure parts (docs/XR-CAPTURE.md, xr/XrCapture.h): the words, the pacing, the
// readback ring and its drop rule, where the eye's pixels go in the recording, and the maths that
// places the mod's own composition layers (quads, cylinders, a projection) in the recorded eye the
// way the runtime does. shaders/xr_capture.hlsl does the same per pixel; tests/xr_capture_selftest
// checks these. No Windows, D3D12 or OpenXR code here.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <string>

namespace tsv::xr::xrcap {

// ---- The switch ------------------------------------------------------------------------------

enum class Eye { Left = 0, Right = 1, Both = 2 };

struct Settings {
    bool on = false;
    Eye eye = Eye::Right;          // eye right|left|both (both: side by side, each half the width)
    int width = 1920;              // size W H: the stream's frame (even numbers, for yuv420)
    int height = 1080;
    int fps = 60;                  // fps N (1..120): frames a second, never more than the headset's
    std::string pipe = "tsushimavr_xr";  // pipe <name>: \\.\pipe\<name>
    bool fit = false;              // fit: the whole eye, with bars; crop (default): its middle
    float scale = 1.0f;            // scale <s>: eye pixels per recorded pixel in crop (1..4)
    bool understood = true;        // every word known
};

inline bool PipeNameOk(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (const char c : name) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}

// The file's text. No file: off (shipped off). A file with no `off`: on.
inline Settings Parse(bool exists, const std::string& text) {
    Settings s;
    if (!exists) return s;
    s.on = true;
    std::istringstream in(text);
    std::string word;
    while (in >> word) {
        std::transform(word.begin(), word.end(), word.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (word == "on") {
            s.on = true;
        } else if (word == "off") {
            s.on = false;
        } else if (word == "eye") {
            std::string e;
            if (!(in >> e)) { s.understood = false; break; }
            std::transform(e.begin(), e.end(), e.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (e == "left") s.eye = Eye::Left;
            else if (e == "right") s.eye = Eye::Right;
            else if (e == "both") s.eye = Eye::Both;
            else s.understood = false;
        } else if (word == "size") {
            int w = 0, h = 0;
            if (!(in >> w >> h) || w < 64 || h < 64 || w > 7680 || h > 4320) {
                s.understood = false;
                in.clear();
                continue;
            }
            s.width = w & ~1;
            s.height = h & ~1;
        } else if (word == "fps") {
            int f = 0;
            if (!(in >> f) || f < 1 || f > 120) {
                s.understood = false;
                in.clear();
                continue;
            }
            s.fps = f;
        } else if (word == "pipe") {
            std::string name;
            if (!(in >> name) || !PipeNameOk(name)) {
                s.understood = false;
                continue;
            }
            s.pipe = name;
        } else if (word == "fit") {
            s.fit = true;
        } else if (word == "crop") {
            s.fit = false;
        } else if (word == "scale") {
            float v = 0.0f;
            if (!(in >> v) || !(v >= 1.0f && v <= 4.0f)) {
                s.understood = false;
                in.clear();
                continue;
            }
            s.scale = v;
        } else if (!word.empty() && word[0] == '#') {
            std::string rest;
            std::getline(in, rest);  // a comment to the end of the line
        } else {
            s.understood = false;
        }
    }
    return s;
}

// ---- Pacing ----------------------------------------------------------------------------------

// Which headset frames are recorded: at most `fps` a second, on the clock (microseconds), never
// in a burst to catch up (a late frame moves the next one on).
struct Pacer {
    int64_t next = -1;
    bool Due(int64_t nowUs, int fps) {
        const int64_t period = 1000000 / std::max(1, fps);
        if (next < 0 || nowUs - next > period) {  // the first, or far behind: start again from now
            next = nowUs + period;
            return true;
        }
        if (nowUs + period / 8 < next) return false;  // an eighth early still counts (90 Hz into 60)
        next += period;
        return true;
    }
};

// ---- The readback ring -----------------------------------------------------------------------

// The recorded frames go round kSlots readback buffers in order. The XR thread takes the slot at
// `head` only when it is Free (else the frame is dropped: the writer never holds up the headset);
// the writer thread takes them back in the same order from `tail` once the GPU has finished them.
// Single producer (the XR thread), single consumer (the writer); the real one keeps `state` in
// atomics (XrCapture.cpp), this one is the rule.
enum class SlotState : uint8_t { Free = 0, Recorded = 1, Writing = 2 };
constexpr int kSlots = 4;

struct Ring {
    SlotState state[kSlots] = {};
    uint64_t fenceValue[kSlots] = {};
    uint32_t head = 0;  // the next slot the XR thread fills
    uint32_t tail = 0;  // the next slot the writer empties
    uint64_t taken = 0;
    uint64_t dropped = 0;

    // XR thread: the slot for this frame, or -1 (dropped).
    int Claim() {
        const int slot = static_cast<int>(head % kSlots);
        if (state[slot] != SlotState::Free) {
            ++dropped;
            return -1;
        }
        return slot;
    }
    // XR thread: the slot's copy was submitted; its fence value.
    void Submitted(int slot, uint64_t fence) {
        fenceValue[slot] = fence;
        state[slot] = SlotState::Recorded;
        ++head;
        ++taken;
    }
    // Writer: the next slot to write, once the GPU is past its fence; -1 if none waits.
    int Next(uint64_t completed) {
        const int slot = static_cast<int>(tail % kSlots);
        if (state[slot] != SlotState::Recorded || completed < fenceValue[slot]) return -1;
        state[slot] = SlotState::Writing;
        return slot;
    }
    void Written(int slot) {
        state[slot] = SlotState::Free;
        ++tail;
    }
};

// ---- Where the eye's pixels go ---------------------------------------------------------------

struct Rect {
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
};

// One eye's part of the recording: `src` the eye image's pixels shown, `dst` where they go in the
// recorded frame (its region's pixels: the whole region in crop, a centred box with bars in fit).
struct Placement {
    Rect src;
    Rect dst;
};

// crop: the middle of the eye at `scale` eye pixels per recorded pixel (more when the eye is too
// small for that, so the region is always filled); fit: the whole eye, as large as fits.
inline Placement Place(int eyeW, int eyeH, int outW, int outH, bool fit, float scale) {
    Placement p;
    const float ew = static_cast<float>(std::max(1, eyeW)), eh = static_cast<float>(std::max(1, eyeH));
    const float ow = static_cast<float>(std::max(1, outW)), oh = static_cast<float>(std::max(1, outH));
    if (fit) {
        const float s = std::max(ew / ow, eh / oh);  // eye pixels per recorded pixel
        p.src = {0.0f, 0.0f, ew, eh};
        p.dst.w = std::round(ew / s);
        p.dst.h = std::round(eh / s);
        p.dst.x = std::floor((ow - p.dst.w) * 0.5f);
        p.dst.y = std::floor((oh - p.dst.h) * 0.5f);
        return p;
    }
    // `scale` eye pixels per recorded pixel, never more than the eye holds (an eye smaller than
    // the frame is stretched to fill it).
    const float per = std::min(std::max(scale, 1e-3f), std::min(ew / ow, eh / oh));
    p.src.w = ow * per;
    p.src.h = oh * per;
    p.src.x = (ew - p.src.w) * 0.5f;
    p.src.y = (eh - p.src.h) * 0.5f;
    p.dst = {0.0f, 0.0f, ow, oh};
    return p;
}

// The camera's tangents across the placed region: at the region's uv (0..1, y down) the ray is
// (tanX, tanY, -1) in the eye's view space (OpenXR: x right, y up, -z ahead), with
// tanX = a0 + u * a1 and tanY = b0 + v * b1. `left` etc. are the eye's tangents (left, down < 0).
struct CameraMap {
    float a0 = 0.0f, a1 = 0.0f, b0 = 0.0f, b1 = 0.0f;
};

inline CameraMap MapCamera(const Rect& src, int eyeW, int eyeH, float left, float right, float up, float down) {
    const float ew = static_cast<float>(std::max(1, eyeW)), eh = static_cast<float>(std::max(1, eyeH));
    const float u0 = src.x / ew, u1 = (src.x + src.w) / ew;
    const float v0 = src.y / eh, v1 = (src.y + src.h) / eh;
    CameraMap m;
    m.a0 = left + u0 * (right - left);
    m.a1 = (u1 - u0) * (right - left);
    m.b0 = up + v0 * (down - up);
    m.b1 = (v1 - v0) * (down - up);
    return m;
}

// ---- Poses -----------------------------------------------------------------------------------

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};
struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};
struct Pose {
    Quat q;
    Vec3 p;
};

inline Vec3 Add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3 Sub(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vec3 Mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
inline Quat Conj(Quat q) { return {-q.x, -q.y, -q.z, q.w}; }
inline Quat QMul(Quat a, Quat b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
inline Vec3 Rotate(Quat q, Vec3 v) {
    const Vec3 u{q.x, q.y, q.z};
    const Vec3 t = Mul(Cross(u, v), 2.0f);
    return Add(Add(v, Mul(t, q.w)), Cross(u, t));
}
// The pose `b` (in space S) seen from pose `a` (in S): a^-1 * b.
inline Pose Relative(const Pose& a, const Pose& b) {
    const Quat inv = Conj(a.q);
    return {QMul(inv, b.q), Rotate(inv, Sub(b.p, a.p))};
}
inline Pose Compose(const Pose& a, const Pose& b) { return {QMul(a.q, b.q), Add(a.p, Rotate(a.q, b.p))}; }

// ---- The layers, as the shader gets them -----------------------------------------------------

enum class Kind : int { Projection = 0, Quad = 1, Cylinder = 2 };
enum class Alpha : int { Opaque = 0, Premultiplied = 1, Unpremultiplied = 2 };

// shaders/xr_capture.hlsl's constants, 8 float4s (32 values), in this order.
struct Constants {
    float cam[4];     // CameraMap: a0, a1, b0, b1
    float kind[4];    // Kind, Alpha, 0, 0
    float rect[4];    // the image's part sampled: u0, v0, du, dv (0..1 of the texture)
    float centre[4];  // quad/cylinder: its centre in the camera's space, the cylinder's radius;
                      // projection: its tangents left, right, up, down
    float ax[4];      // quad/cylinder: its x axis, the quad's half width / the cylinder's angle;
                      // projection: the first row of the camera-to-view rotation
    float ay[4];      // its y axis, the quad's half height / the cylinder's height; or the 2nd row
    float az[4];      // its z axis (the quad's normal), 0; or the 3rd row
    float texel[4];   // 1/width, 1/height of the texture, 0, 0 (the downscale's taps)
};
static_assert(sizeof(Constants) == 32 * sizeof(float));

// A quad or cylinder's frame in the camera's space (the camera pose and layer pose both in one
// space): centre and the three unit axes.
inline void LayerFrame(const Pose& camera, const Pose& layer, Vec3* centre, Vec3* x, Vec3* y, Vec3* z) {
    const Pose rel = Relative(camera, layer);
    *centre = rel.p;
    *x = Rotate(rel.q, {1.0f, 0.0f, 0.0f});
    *y = Rotate(rel.q, {0.0f, 1.0f, 0.0f});
    *z = Rotate(rel.q, {0.0f, 0.0f, 1.0f});
}

inline bool Inside01(float u, float v) { return u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f; }

// A ray from the camera (origin) along `d` against a quad of `width` x `height` metres at
// `centre` with axes x, y (normal z): its uv (0..1, v down), or false. Both faces show.
inline bool QuadUv(Vec3 d, Vec3 centre, Vec3 x, Vec3 y, Vec3 z, float width, float height, float uv[2]) {
    const float denom = Dot(d, z);
    if (std::fabs(denom) < 1e-6f) return false;
    const float t = Dot(centre, z) / denom;
    if (t <= 0.0f) return false;
    const Vec3 hit = Sub(Mul(d, t), centre);
    uv[0] = Dot(hit, x) / width + 0.5f;
    uv[1] = 0.5f - Dot(hit, y) / height;
    return Inside01(uv[0], uv[1]);
}

// XR_KHR_composition_layer_cylinder: the arc of `radius` round the pose's y axis, `angle` wide
// (radians) centred on its -z, `height` = radius * angle / aspectRatio tall, seen from inside
// (the nearer hit that lands on the arc, else the farther).
inline bool CylinderUv(Vec3 d, Vec3 centre, Vec3 x, Vec3 y, Vec3 z, float radius, float angle, float height,
                       float uv[2]) {
    const Vec3 o{-Dot(centre, x), -Dot(centre, y), -Dot(centre, z)};
    const Vec3 l{Dot(d, x), Dot(d, y), Dot(d, z)};
    const float a = l.x * l.x + l.z * l.z;
    if (a < 1e-12f) return false;
    const float b = 2.0f * (o.x * l.x + o.z * l.z);
    const float c = o.x * o.x + o.z * o.z - radius * radius;
    const float disc = b * b - 4.0f * a * c;
    if (disc < 0.0f) return false;
    const float sq = std::sqrt(disc);
    const float roots[2] = {(-b - sq) / (2.0f * a), (-b + sq) / (2.0f * a)};
    for (const float t : roots) {
        if (t <= 0.0f) continue;
        const Vec3 p = Add(o, Mul(l, t));
        const float phi = std::atan2(p.x, -p.z);
        const float u = phi / angle + 0.5f;
        const float v = 0.5f - p.y / height;
        if (Inside01(u, v)) {
            uv[0] = u;
            uv[1] = v;
            return true;
        }
    }
    return false;
}

// A projection view: the camera's ray turned into that view (rotation only, as the runtime's
// reprojection of a rotation), and its uv by the view's tangents (left, right, up, down).
inline bool ProjectionUv(Vec3 dView, float left, float right, float up, float down, float uv[2]) {
    if (dView.z >= -1e-6f) return false;
    const float tx = dView.x / -dView.z, ty = dView.y / -dView.z;
    uv[0] = (tx - left) / (right - left);
    uv[1] = (up - ty) / (up - down);
    return Inside01(uv[0], uv[1]);
}

// The ray at the region's uv through the camera map.
inline Vec3 CameraRay(const CameraMap& m, float u, float v) { return {m.a0 + u * m.a1, m.b0 + v * m.b1, -1.0f}; }

// The layer's colour over what is under it, as the runtime's blend: a premultiplied source,
// alpha 1 when the layer does not blend by its alpha (XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT
// unset), the colour times alpha for XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT. One channel.
inline float Blend(float under, float colour, float alpha, Alpha mode) {
    const float a = mode == Alpha::Opaque ? 1.0f : alpha;
    const float c = mode == Alpha::Unpremultiplied ? colour * alpha : colour;
    return c + under * (1.0f - a);
}

// The pitch of a readback row (D3D12: rows on 256 bytes) and whether a frame goes out in one write.
inline uint32_t RowPitch(uint32_t width, uint32_t bytesPerPixel) {
    const uint32_t row = width * bytesPerPixel;
    return (row + 255u) & ~255u;
}
inline bool TightRows(uint32_t width) { return RowPitch(width, 4) == width * 4; }

}  // namespace tsv::xr::xrcap
