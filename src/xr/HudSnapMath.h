#pragma once

// hud.txt snapshot (xr/HudSnapshot.h): the pure part. The words in hud.txt, the eye's field of
// view and the quads' places (OpenXR's conventions: a view looks down -Z with +X right and +Y up,
// its fov angles left and down negative; a quad lies in its pose's XY plane, facing +Z, row 0 of
// its image at +Y), the coverage of a quad by the eye's frame (which of its edges are cut off),
// the preview image of the quads in the eye's frame, and the game's pixel formats to 8-bit RGBA.
// Header only and no Windows or OpenXR code, so hud_snapshot_selftest can use it.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace tsv::hudsnap {

// --- hud.txt's words ----------------------------------------------------------------------------
// snapshot [seconds]   a snapshot every so many seconds (10 without a number; 1 to 3600)
// snapshot_now         one snapshot each time hud.txt is saved with this word in it
// snapshot_keep <n>    keep the newest n PNG files (50 without it; 3 to 1000)
// snapshot_dir <path>  where (default C:/Apps/tsushimavr-recordings/hud_snaps when that folder's
//                      parent is there, else %LOCALAPPDATA%/TsushimaVR/hud_snaps); never the game
//                      folder
struct Config {
    bool on = false;       // `snapshot`: the timed snapshots
    float every = 10.0f;   // seconds between them
    bool now = false;      // `snapshot_now`
    int keep = 50;         // PNG files kept
    std::string dir;       // `snapshot_dir`, as written (empty: the default)
    bool any() const { return on || now; }
};

inline Config Parse(const std::string& text) {
    Config c;
    size_t start = 0;
    while (start <= text.size()) {
        size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(start, end - start);
        start = end + 1;
        const size_t comment = line.find_first_of("#;");
        if (comment != std::string::npos) line.resize(comment);
        for (char& ch : line) {
            if (ch == '=' || ch == '\t' || ch == '\r') ch = ' ';
        }
        size_t a = line.find_first_not_of(' ');
        if (a == std::string::npos) continue;
        size_t b = line.find(' ', a);
        std::string name = line.substr(a, b == std::string::npos ? std::string::npos : b - a);
        for (char& ch : name) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        std::string rest;
        if (b != std::string::npos) {
            const size_t r = line.find_first_not_of(' ', b);
            if (r != std::string::npos) {
                rest = line.substr(r);
                while (!rest.empty() && rest.back() == ' ') rest.pop_back();
            }
        }
        float value = 0.0f;
        const bool number = !rest.empty() && std::sscanf(rest.c_str(), "%f", &value) == 1 && value == value;
        if (name == "snapshot") {
            c.on = !(number && value <= 0.0f);
            if (number && value > 0.0f) c.every = value < 1.0f ? 1.0f : (value > 3600.0f ? 3600.0f : value);
        } else if (name == "snapshot_now") {
            c.now = true;
        } else if (name == "snapshot_keep" && number) {
            const int n = static_cast<int>(value + 0.5f);
            c.keep = n < 3 ? 3 : (n > 1000 ? 1000 : n);
        } else if (name == "snapshot_dir" && !rest.empty()) {
            if (rest.size() >= 2 && rest.front() == '"' && rest.back() == '"') rest = rest.substr(1, rest.size() - 2);
            c.dir = rest;
        }
    }
    return c;
}

// True when `path` is `dir` or inside it (case and slash direction ignored): the game folder is
// never written.
inline bool Inside(const std::wstring& path, const std::wstring& dir) {
    const auto norm = [](std::wstring s) {
        for (wchar_t& ch : s) {
            if (ch == L'/') ch = L'\\';
            if (ch >= L'A' && ch <= L'Z') ch = static_cast<wchar_t>(ch - L'A' + L'a');
        }
        while (!s.empty() && s.back() == L'\\') s.pop_back();
        return s;
    };
    const std::wstring p = norm(path), d = norm(dir);
    if (d.empty()) return false;
    return p == d || (p.size() > d.size() && p.compare(0, d.size(), d) == 0 && p[d.size()] == L'\\');
}

// --- geometry -----------------------------------------------------------------------------------
struct Pose {
    float p[3] = {0, 0, 0};
    float q[4] = {0, 0, 0, 1};  // x, y, z, w
};
struct Fov {
    float left = -0.8f, right = 0.8f, up = 0.8f, down = -0.8f;  // radians
};
struct Eye {
    Pose pose;
    Fov fov;
};
struct Quad {
    Pose pose;
    float width = 1.0f, height = 1.0f;  // metres
    int rectX = 0, rectY = 0, rectW = 0, rectH = 0;  // the sub-image in its swapchain
    bool hud = false;             // its swapchain is the HUD's: its pixels are in the snapshot
    bool unpremultiplied = false; // XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT
    bool placed = true;           // in the views' space (else it is only listed)
    int eyeOnly = -1;             // 0 or 1: shown to that eye only (XrEyeVisibility); -1 both
};

inline void Rotate(const float q[4], const float v[3], float out[3]) {
    // v + 2w(u x v) + 2 u x (u x v)
    const float ux = q[0], uy = q[1], uz = q[2], w = q[3];
    const float tx = 2.0f * (uy * v[2] - uz * v[1]);
    const float ty = 2.0f * (uz * v[0] - ux * v[2]);
    const float tz = 2.0f * (ux * v[1] - uy * v[0]);
    out[0] = v[0] + w * tx + (uy * tz - uz * ty);
    out[1] = v[1] + w * ty + (uz * tx - ux * tz);
    out[2] = v[2] + w * tz + (ux * ty - uy * tx);
}
inline void RotateInverse(const float q[4], const float v[3], float out[3]) {
    const float c[4] = {-q[0], -q[1], -q[2], q[3]};
    Rotate(c, v, out);
}

// World point to the eye's image: u right 0..1, v down 0..1 (outside the frame: beyond 0..1).
// False behind the eye.
inline bool Project(const Eye& eye, const float world[3], float* u, float* v) {
    const float d[3] = {world[0] - eye.pose.p[0], world[1] - eye.pose.p[1], world[2] - eye.pose.p[2]};
    float local[3];
    RotateInverse(eye.pose.q, d, local);
    if (!(local[2] < -1.0e-5f)) return false;
    const float tx = local[0] / -local[2];
    const float ty = local[1] / -local[2];
    const float l = std::tan(eye.fov.left), r = std::tan(eye.fov.right);
    const float up = std::tan(eye.fov.up), dn = std::tan(eye.fov.down);
    *u = (tx - l) / (r - l);
    *v = (up - ty) / (up - dn);
    return true;
}

// The world direction through (u, v) of the eye's image.
inline void Ray(const Eye& eye, float u, float v, float dir[3]) {
    const float l = std::tan(eye.fov.left), r = std::tan(eye.fov.right);
    const float up = std::tan(eye.fov.up), dn = std::tan(eye.fov.down);
    const float local[3] = {l + u * (r - l), up - v * (up - dn), -1.0f};
    Rotate(eye.pose.q, local, dir);
}

// A ray against a quad: its image's (qu right, qv down) where the ray meets it, both 0..1 inside.
// False when the ray runs along it or it is behind.
inline bool Hit(const Quad& quad, const float origin[3], const float dir[3], float* qu, float* qv) {
    const float o[3] = {origin[0] - quad.pose.p[0], origin[1] - quad.pose.p[1], origin[2] - quad.pose.p[2]};
    float lo[3], ld[3];
    RotateInverse(quad.pose.q, o, lo);
    RotateInverse(quad.pose.q, dir, ld);
    if (std::fabs(ld[2]) < 1.0e-7f) return false;
    const float t = -lo[2] / ld[2];
    if (!(t > 0.0f)) return false;
    const float x = lo[0] + t * ld[0];
    const float y = lo[1] + t * ld[1];
    *qu = x / quad.width + 0.5f;
    *qv = 0.5f - y / quad.height;
    return *qu >= 0.0f && *qu <= 1.0f && *qv >= 0.0f && *qv <= 1.0f;
}

// A point of the quad (qu, qv as Hit's) in the world.
inline void QuadPoint(const Quad& quad, float qu, float qv, float out[3]) {
    const float local[3] = {(qu - 0.5f) * quad.width, (0.5f - qv) * quad.height, 0.0f};
    float w[3];
    Rotate(quad.pose.q, local, w);
    out[0] = quad.pose.p[0] + w[0];
    out[1] = quad.pose.p[1] + w[1];
    out[2] = quad.pose.p[2] + w[2];
}

// How much of a quad the eye's frame shows, and past which sides of the frame (left, right, top,
// bottom as the eye sees them) it runs: there the frame cuts it off.
struct Coverage {
    float visible = 0.0f;  // share of the quad's area inside the frame (0..1)
    bool cutLeft = false, cutRight = false, cutTop = false, cutBottom = false;
    bool behind = false;   // some of it is behind the eye
    float yawDeg = 0.0f, pitchDeg = 0.0f;  // its centre from the eye's forward (right, up +)
    float spanDeg = 0.0f;  // its width as seen from the eye (degrees)
    bool cut() const { return cutLeft || cutRight || cutTop || cutBottom; }
};

inline Coverage Cover(const Eye& eye, const Quad& quad, int steps = 32) {
    Coverage c;
    int inside = 0, total = 0;
    for (int j = 0; j <= steps; ++j) {
        for (int i = 0; i <= steps; ++i) {
            const float qu = static_cast<float>(i) / steps, qv = static_cast<float>(j) / steps;
            float w[3], u = 0.0f, v = 0.0f;
            QuadPoint(quad, qu, qv, w);
            const bool front = Project(eye, w, &u, &v);
            constexpr float kEdge = 1.0e-4f;  // a point on the frame's edge is in it
            const bool in = front && u >= -kEdge && u <= 1.0f + kEdge && v >= -kEdge && v <= 1.0f + kEdge;
            if (!front) c.behind = true;
            ++total;
            if (in) ++inside;
            if (front) {
                if (u < -kEdge) c.cutLeft = true;
                if (u > 1.0f + kEdge) c.cutRight = true;
                if (v < -kEdge) c.cutTop = true;
                if (v > 1.0f + kEdge) c.cutBottom = true;
            }
        }
    }
    c.visible = total ? static_cast<float>(inside) / total : 0.0f;
    const float d[3] = {quad.pose.p[0] - eye.pose.p[0], quad.pose.p[1] - eye.pose.p[1], quad.pose.p[2] - eye.pose.p[2]};
    float local[3];
    RotateInverse(eye.pose.q, d, local);
    constexpr float kDeg = 57.2957795f;
    c.yawDeg = std::atan2(local[0], -local[2]) * kDeg;
    c.pitchDeg = std::atan2(local[1], std::sqrt(local[0] * local[0] + local[2] * local[2])) * kDeg;
    float a[3], b[3];
    QuadPoint(quad, 0.0f, 0.5f, a);
    QuadPoint(quad, 1.0f, 0.5f, b);
    float da[3] = {a[0] - eye.pose.p[0], a[1] - eye.pose.p[1], a[2] - eye.pose.p[2]};
    float db[3] = {b[0] - eye.pose.p[0], b[1] - eye.pose.p[1], b[2] - eye.pose.p[2]};
    const float la = std::sqrt(da[0] * da[0] + da[1] * da[1] + da[2] * da[2]);
    const float lb = std::sqrt(db[0] * db[0] + db[1] * db[1] + db[2] * db[2]);
    if (la > 0.0f && lb > 0.0f) {
        float dot = (da[0] * db[0] + da[1] * db[1] + da[2] * db[2]) / (la * lb);
        dot = dot > 1.0f ? 1.0f : (dot < -1.0f ? -1.0f : dot);
        c.spanDeg = std::acos(dot) * kDeg;
    }
    return c;
}

// --- pixels -------------------------------------------------------------------------------------
struct Image {
    uint32_t width = 0, height = 0;
    std::vector<uint8_t> rgba;  // straight 8-bit RGBA rows, width * 4 bytes each
};

inline float HalfToFloat(uint16_t h) {
    const uint32_t sign = (h >> 15) & 1, exp = (h >> 10) & 31, man = h & 1023;
    float v;
    if (exp == 0) v = std::ldexp(static_cast<float>(man), -24);
    else if (exp == 31) v = man ? 0.0f : 65504.0f;
    else v = std::ldexp(static_cast<float>(man | 1024), static_cast<int>(exp) - 25);
    return sign ? -v : v;
}
// An unsigned float of `bits` mantissa bits and 5 exponent bits (R11G11B10_FLOAT).
inline float SmallFloat(uint32_t v, int manBits) {
    const uint32_t exp = (v >> manBits) & 31, man = v & ((1u << manBits) - 1);
    if (exp == 0) return std::ldexp(static_cast<float>(man), -14 - manBits);
    if (exp == 31) return man ? 0.0f : 65504.0f;
    return std::ldexp(static_cast<float>(man | (1u << manBits)), static_cast<int>(exp) - 15 - manBits);
}
inline uint8_t LinearToSrgb8(float x) {
    if (!(x > 0.0f)) return 0;
    if (x >= 1.0f) return 255;
    const float s = x <= 0.0031308f ? 12.92f * x : 1.055f * std::pow(x, 1.0f / 2.4f) - 0.055f;
    return static_cast<uint8_t>(s * 255.0f + 0.5f);
}

// The DXGI formats the game's UI target and the HUD swapchain come in (numbers from
// dxgiformat.h). 8-bit formats are kept as stored (an _SRGB image's bytes are already sRGB);
// float formats are linear and written as sRGB. True when the format is known.
inline bool FormatKnown(int format) {
    switch (format) {
        case 27: case 28: case 29:  // R8G8B8A8 typeless, unorm, unorm_srgb
        case 87: case 90: case 91:  // B8G8R8A8 unorm, typeless, unorm_srgb
        case 88: case 92: case 93:  // B8G8R8X8 unorm, typeless, unorm_srgb
        case 23: case 24:           // R10G10B10A2 typeless, unorm
        case 9: case 10:            // R16G16B16A16 typeless, float
        case 26:                    // R11G11B10_FLOAT
            return true;
        default:
            return false;
    }
}
inline uint32_t BytesPerPixel(int format) {
    return (format == 9 || format == 10) ? 8u : 4u;
}

inline bool ToRgba8(int format, const uint8_t* src, size_t pitch, uint32_t width, uint32_t height, Image* out) {
    if (!FormatKnown(format) || !src || !out) return false;
    out->width = width;
    out->height = height;
    out->rgba.assign(static_cast<size_t>(width) * height * 4, 0);
    for (uint32_t y = 0; y < height; ++y) {
        const uint8_t* row = src + pitch * y;
        uint8_t* dst = out->rgba.data() + static_cast<size_t>(width) * 4 * y;
        for (uint32_t x = 0; x < width; ++x, dst += 4) {
            switch (format) {
                case 27: case 28: case 29:
                    std::memcpy(dst, row + x * 4, 4);
                    break;
                case 87: case 90: case 91: case 88: case 92: case 93: {
                    const uint8_t* p = row + x * 4;
                    dst[0] = p[2];
                    dst[1] = p[1];
                    dst[2] = p[0];
                    dst[3] = (format == 88 || format == 92 || format == 93) ? 255 : p[3];
                    break;
                }
                case 23: case 24: {
                    uint32_t v;
                    std::memcpy(&v, row + x * 4, 4);
                    dst[0] = static_cast<uint8_t>(((v >> 0) & 1023) * 255 / 1023);
                    dst[1] = static_cast<uint8_t>(((v >> 10) & 1023) * 255 / 1023);
                    dst[2] = static_cast<uint8_t>(((v >> 20) & 1023) * 255 / 1023);
                    dst[3] = static_cast<uint8_t>(((v >> 30) & 3) * 85);
                    break;
                }
                case 9: case 10: {
                    uint16_t h[4];
                    std::memcpy(h, row + x * 8, 8);
                    for (int k = 0; k < 3; ++k) dst[k] = LinearToSrgb8(HalfToFloat(h[k]));
                    const float a = HalfToFloat(h[3]);
                    dst[3] = static_cast<uint8_t>((a <= 0.0f ? 0.0f : (a >= 1.0f ? 1.0f : a)) * 255.0f + 0.5f);
                    break;
                }
                case 26: {
                    uint32_t v;
                    std::memcpy(&v, row + x * 4, 4);
                    dst[0] = LinearToSrgb8(SmallFloat(v & 2047, 6));
                    dst[1] = LinearToSrgb8(SmallFloat((v >> 11) & 2047, 6));
                    dst[2] = LinearToSrgb8(SmallFloat((v >> 22) & 1023, 5));
                    dst[3] = 255;
                    break;
                }
                default:
                    break;
            }
        }
    }
    return true;
}

// The outline colour of quad i in the preview (and in the log line).
struct Swatch {
    uint8_t r, g, b;
    const char* name;
};
inline const Swatch& QuadColour(int i) {
    static const Swatch kColours[8] = {{40, 230, 70, "green"},   {40, 210, 240, "cyan"},
                                       {250, 220, 40, "yellow"}, {230, 60, 230, "magenta"},
                                       {250, 140, 30, "orange"}, {70, 110, 255, "blue"},
                                       {240, 240, 240, "white"}, {255, 140, 190, "pink"}};
    return kColours[(i % 8 + 8) % 8];
}

// The preview of one eye: its frame `width` wide (the height by its fov's shape) on a dark grid
// (a line each 10 degrees, brighter at the centre), each placed quad blended in layer order (the
// HUD's with its pixels, any other filled faintly), each quad's outline in its colour, and a red
// mark on the frame's border wherever an outline leaves the frame (a cut edge).
inline Image ComposeEye(const Eye& eye, const Quad* quads, int count, const Image* hud, uint32_t width,
                        int eyeIndex = -1) {
    const auto shown = [&](const Quad& q) { return q.placed && (q.eyeOnly < 0 || eyeIndex < 0 || q.eyeOnly == eyeIndex); };
    Image out;
    const float l = std::tan(eye.fov.left), r = std::tan(eye.fov.right);
    const float up = std::tan(eye.fov.up), dn = std::tan(eye.fov.down);
    if (!(r > l) || !(up > dn) || width < 16) return out;
    out.width = width;
    out.height = static_cast<uint32_t>(width * (up - dn) / (r - l) + 0.5f);
    if (out.height < 16) out.height = 16;
    if (out.height > 4 * width) out.height = 4 * width;
    out.rgba.assign(static_cast<size_t>(out.width) * out.height * 4, 255);
    constexpr float kDeg = 0.0174532925f;
    for (uint32_t y = 0; y < out.height; ++y) {
        const float v0 = (y + 0.5f) / out.height;
        const float ty = up - v0 * (up - dn);
        const float ty1 = up - (y + 1.5f) / out.height * (up - dn);
        for (uint32_t x = 0; x < out.width; ++x) {
            uint8_t* p = out.rgba.data() + (static_cast<size_t>(y) * out.width + x) * 4;
            const float tx = l + (x + 0.5f) / out.width * (r - l);
            const float tx1 = l + (x + 1.5f) / out.width * (r - l);
            uint8_t g = 28;
            // a 10-degree grid: the pixel's angle range crosses a multiple of 10 degrees
            const float ax0 = std::atan(tx) / kDeg, ax1 = std::atan(tx1) / kDeg;
            const float ay0 = std::atan(ty) / kDeg, ay1 = std::atan(ty1) / kDeg;
            if (std::floor(ax0 / 10.0f) != std::floor(ax1 / 10.0f)) g = std::floor(ax1 / 10.0f) == 0.0f ? 110 : 60;
            if (std::floor(ay0 / 10.0f) != std::floor(ay1 / 10.0f)) g = std::floor(ay0 / 10.0f) == 0.0f ? 110 : (g > 60 ? g : 60);
            p[0] = p[1] = p[2] = g;
            float dir[3];
            Ray(eye, (x + 0.5f) / out.width, v0, dir);
            float rgb[3] = {static_cast<float>(g), static_cast<float>(g), static_cast<float>(g)};
            for (int k = 0; k < count; ++k) {
                const Quad& q = quads[k];
                if (!shown(q)) continue;
                float qu = 0.0f, qv = 0.0f;
                if (!Hit(q, eye.pose.p, dir, &qu, &qv)) continue;
                float src[3], a;
                if (q.hud && hud && hud->width && hud->height && q.rectW > 0 && q.rectH > 0) {
                    int sx = q.rectX + static_cast<int>(qu * q.rectW);
                    int sy = q.rectY + static_cast<int>(qv * q.rectH);
                    sx = sx < 0 ? 0 : (sx >= static_cast<int>(hud->width) ? static_cast<int>(hud->width) - 1 : sx);
                    sy = sy < 0 ? 0 : (sy >= static_cast<int>(hud->height) ? static_cast<int>(hud->height) - 1 : sy);
                    const uint8_t* s = hud->rgba.data() + (static_cast<size_t>(sy) * hud->width + sx) * 4;
                    a = s[3] / 255.0f;
                    for (int c = 0; c < 3; ++c) src[c] = q.unpremultiplied ? s[c] * a : s[c];
                } else {
                    const Swatch& sw = QuadColour(k);
                    a = 0.18f;
                    src[0] = sw.r * a;
                    src[1] = sw.g * a;
                    src[2] = sw.b * a;
                }
                for (int c = 0; c < 3; ++c) {
                    const float o = src[c] + rgb[c] * (1.0f - a);
                    rgb[c] = o > 255.0f ? 255.0f : o;
                }
            }
            for (int c = 0; c < 3; ++c) p[c] = static_cast<uint8_t>(rgb[c] + 0.5f);
        }
    }
    const auto plot = [&](int x, int y, uint8_t r8, uint8_t g8, uint8_t b8) {
        if (x < 0 || y < 0 || x >= static_cast<int>(out.width) || y >= static_cast<int>(out.height)) return;
        uint8_t* p = out.rgba.data() + (static_cast<size_t>(y) * out.width + x) * 4;
        p[0] = r8;
        p[1] = g8;
        p[2] = b8;
    };
    for (int k = 0; k < count; ++k) {
        const Quad& q = quads[k];
        if (!shown(q)) continue;
        const Swatch& sw = QuadColour(k);
        constexpr int kSteps = 600;
        for (int e = 0; e < 4; ++e) {
            for (int s = 0; s <= kSteps; ++s) {
                const float t = static_cast<float>(s) / kSteps;
                const float qu = e == 0 ? t : (e == 1 ? 1.0f : (e == 2 ? 1.0f - t : 0.0f));
                const float qv = e == 0 ? 0.0f : (e == 1 ? t : (e == 2 ? 1.0f : 1.0f - t));
                float w[3], u = 0.0f, v = 0.0f;
                QuadPoint(q, qu, qv, w);
                if (!Project(eye, w, &u, &v)) continue;
                const int px = static_cast<int>(std::floor(u * out.width));
                const int py = static_cast<int>(std::floor(v * out.height));
                if (u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f) {
                    for (int d = -1; d <= 1; ++d) {
                        plot(px + d, py, sw.r, sw.g, sw.b);
                        plot(px, py + d, sw.r, sw.g, sw.b);
                    }
                } else {
                    // cut: a red mark on the nearest border, 4 px deep
                    const int cx = px < 0 ? 0 : (px >= static_cast<int>(out.width) ? static_cast<int>(out.width) - 1 : px);
                    const int cy = py < 0 ? 0 : (py >= static_cast<int>(out.height) ? static_cast<int>(out.height) - 1 : py);
                    for (int d = 0; d < 4; ++d) {
                        const int mx = px < 0 ? cx + d : (px >= static_cast<int>(out.width) ? cx - d : cx);
                        const int my = py < 0 ? cy + d : (py >= static_cast<int>(out.height) ? cy - d : cy);
                        plot(mx, my, 255, 30, 30);
                    }
                }
            }
        }
    }
    return out;
}

// Two images side by side (the left eye's, a gap, the right eye's), on black.
inline Image SideBySide(const Image& a, const Image& b, uint32_t gap = 8) {
    Image out;
    out.width = a.width + gap + b.width;
    out.height = a.height > b.height ? a.height : b.height;
    out.rgba.assign(static_cast<size_t>(out.width) * out.height * 4, 0);
    for (size_t i = 3; i < out.rgba.size(); i += 4) out.rgba[i] = 255;
    const auto blit = [&](const Image& im, uint32_t x0) {
        for (uint32_t y = 0; y < im.height; ++y) {
            std::memcpy(out.rgba.data() + (static_cast<size_t>(y) * out.width + x0) * 4,
                        im.rgba.data() + static_cast<size_t>(y) * im.width * 4, static_cast<size_t>(im.width) * 4);
        }
    };
    blit(a, 0);
    blit(b, a.width + gap);
    return out;
}

// One line for the log about a quad: "q0 green hud 1.20x0.40 m yaw -3 pitch -18 span 40 deg,
// 100% in view" or "... 72% in view, cut left+top".
inline std::string Describe(int index, const Quad& q, const Coverage& c) {
    char text[200];
    std::string cuts;
    if (c.cutLeft) cuts += "left+";
    if (c.cutRight) cuts += "right+";
    if (c.cutTop) cuts += "top+";
    if (c.cutBottom) cuts += "bottom+";
    if (!cuts.empty()) cuts.pop_back();
    if (!q.placed) {
        std::snprintf(text, sizeof(text), "q%d %s %s %.2fx%.2f m (another space: not placed)", index,
                      QuadColour(index).name, q.hud ? "hud" : "other", q.width, q.height);
        return text;
    }
    std::snprintf(text, sizeof(text), "q%d %s %s %.2fx%.2f m rect %d,%d %dx%d yaw %.0f pitch %.0f span %.0f deg, %.0f%% in view%s%s%s",
                  index, QuadColour(index).name, q.hud ? "hud" : "other", q.width, q.height, q.rectX, q.rectY,
                  q.rectW, q.rectH, c.yawDeg, c.pitchDeg, c.spanDeg, c.visible * 100.0f,
                  cuts.empty() ? "" : ", cut ", cuts.c_str(), c.behind ? " (partly behind)" : "");
    return text;
}

// How many of `have` snapshot PNGs to delete (the oldest) so only the newest `keep` stay.
inline size_t Excess(size_t have, int keep) {
    return keep > 0 && have > static_cast<size_t>(keep) ? have - static_cast<size_t>(keep) : 0;
}

}  // namespace tsv::hudsnap
