#pragma once

// The launcher in the VR menu's ink look (the owner, 2026-12-18: "Have a sub also start updating our
// launcher with the same art style"): the pictures (a header painting per settings page, two on the
// home screen, an icon per button, side bar page and Controls tab) and the ink strokes the buttons are
// drawn as. The look is game/MenuInk.h's: a dark warm ink page, light ink, a vermilion accent, a gold
// brush rule; buttons a lacquer-red stroke with soft, frayed ends, lit vermilion with a gold line.
//
// The pictures are the mod's own, painted by tools/launcher_art_bake.py (with the VR menu's brush,
// tools/menu_art_bake.py) and baked into launcher/LauncherArtData.h: one byte a pixel (5 bits of ink,
// 3 of accent), run-length coded, base64. No game image is in them or read by them.
//
// Pure (no Windows code): launcher_selftest decodes every picture, checks the names the launcher asks
// for, and the strokes. Launcher.cpp turns an Image into a DIB and blends it (AlphaBlend).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "launcher/LauncherArtData.h"

namespace tsv::launcherart {

struct Rgb {
    uint8_t r = 0, g = 0, b = 0;
};

// The colours (MenuInk.h, xr/BannerArt.h kPaper, kGold, kVermilion).
inline constexpr Rgb kPaper{244, 236, 220};
inline constexpr Rgb kGold{221, 174, 84};
inline constexpr Rgb kVermilion{206, 64, 44};
inline constexpr Rgb kDimInk{156, 134, 122};

// A picture ready to blend: premultiplied BGRA, top row first (a 32-bit DIB's bytes: B, G, R, A).
struct Image {
    int w = 0, h = 0;
    std::vector<uint32_t> px;
    bool Empty() const { return w <= 0 || h <= 0 || px.empty(); }
};

inline uint32_t Pack(Rgb c, float a) {
    a = std::clamp(a, 0.0f, 1.0f);
    const auto ch = [&](uint8_t v) { return static_cast<uint32_t>(std::lround(v * a)); };
    return (static_cast<uint32_t>(std::lround(a * 255.0f)) << 24) | (ch(c.r) << 16) | (ch(c.g) << 8) | ch(c.b);
}

inline uint8_t Alpha(uint32_t v) { return static_cast<uint8_t>(v >> 24); }

// --- The blob ---------------------------------------------------------------------------------------

inline int Base64Value(char c) {
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

inline const std::vector<uint8_t>& Blob() {
    static const std::vector<uint8_t> blob = [] {
        std::vector<uint8_t> out;
        out.reserve(data::kBlobSize);
        uint32_t acc = 0;
        int bits = 0;
        for (int i = 0; i < data::kChunkCount; ++i) {
            for (const char* p = data::kChunks[i]; *p; ++p) {
                const int v = Base64Value(*p);
                if (v < 0) continue;
                acc = (acc << 6) | static_cast<uint32_t>(v);
                bits += 6;
                if (bits >= 8) {
                    bits -= 8;
                    out.push_back(static_cast<uint8_t>((acc >> bits) & 0xFFu));
                }
            }
        }
        return out;
    }();
    return blob;
}

inline const data::Picture* Find(const std::string& name) {
    if (name.empty()) return nullptr;
    for (const data::Picture& p : data::kPictures) {
        if (name == p.name) return &p;
    }
    return nullptr;
}

inline bool Has(const std::string& name) { return Find(name) != nullptr; }

// A picture's bytes (w * h), from its runs. False (and `out` empty): the runs do not fill it exactly.
inline bool Bytes(const data::Picture& p, std::vector<uint8_t>* out) {
    out->clear();
    const std::vector<uint8_t>& blob = Blob();
    if (static_cast<size_t>(p.offset) + p.size > blob.size() || p.size % 2) return false;
    const size_t total = static_cast<size_t>(p.w) * p.h;
    out->reserve(total);
    for (uint32_t i = 0; i < p.size; i += 2) {
        const uint8_t count = blob[p.offset + i], value = blob[p.offset + i + 1];
        if (out->size() + count > total) {
            out->clear();
            return false;
        }
        out->insert(out->end(), count, value);
    }
    if (out->size() != total) {
        out->clear();
        return false;
    }
    return true;
}

// --- Scaling ----------------------------------------------------------------------------------------

// One plane (0..1) from `sw` x `sh` to `dw` x `dh`: area-averaged when it shrinks, bilinear when it
// grows (each axis on its own).
inline std::vector<float> Resample(const std::vector<float>& src, int sw, int sh, int dw, int dh) {
    const auto axis = [](int s, int d, std::vector<std::vector<std::pair<int, float>>>* taps) {
        taps->assign(static_cast<size_t>(d), {});
        const float scale = static_cast<float>(s) / static_cast<float>(d);
        for (int i = 0; i < d; ++i) {
            auto& t = (*taps)[static_cast<size_t>(i)];
            if (scale > 1.0f) {  // shrink: the source span [a, b) averaged
                const float a = i * scale, b = (i + 1) * scale;
                for (int k = static_cast<int>(std::floor(a)); k < static_cast<int>(std::ceil(b)) && k < s; ++k) {
                    const float w = std::min(b, k + 1.0f) - std::max(a, static_cast<float>(k));
                    if (w > 0.0f) t.push_back({k, w / scale});
                }
            } else {  // grow: between the two nearest
                const float c = (i + 0.5f) * scale - 0.5f;
                const int k = static_cast<int>(std::floor(c));
                const float f = c - k;
                t.push_back({std::clamp(k, 0, s - 1), 1.0f - f});
                t.push_back({std::clamp(k + 1, 0, s - 1), f});
            }
        }
    };
    std::vector<std::vector<std::pair<int, float>>> tx, ty;
    axis(sw, dw, &tx);
    axis(sh, dh, &ty);
    std::vector<float> mid(static_cast<size_t>(dw) * sh, 0.0f);
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < dw; ++x) {
            float v = 0.0f;
            for (const auto& [k, w] : tx[static_cast<size_t>(x)]) v += src[static_cast<size_t>(y) * sw + k] * w;
            mid[static_cast<size_t>(y) * dw + x] = v;
        }
    }
    std::vector<float> out(static_cast<size_t>(dw) * dh, 0.0f);
    for (int y = 0; y < dh; ++y) {
        for (const auto& [k, w] : ty[static_cast<size_t>(y)]) {
            for (int x = 0; x < dw; ++x) out[static_cast<size_t>(y) * dw + x] += mid[static_cast<size_t>(k) * dw + x] * w;
        }
    }
    return out;
}

// The size a picture is drawn at inside `w` x `h`, its shape kept.
inline void FitSize(const data::Picture& p, int w, int h, int* outW, int* outH) {
    const float s = std::min(static_cast<float>(w) / p.w, static_cast<float>(h) / p.h);
    *outW = std::max(1, static_cast<int>(std::lround(p.w * s)));
    *outH = std::max(1, static_cast<int>(std::lround(p.h * s)));
}

// The picture `name` at `w` x `h` (its shape kept: FitSize), its ink in `ink`, its accent in
// `accent`, all of it at `alpha`. Empty for an unknown name or a bad bake.
inline Image Render(const std::string& name, int w, int h, Rgb ink, Rgb accent, float alpha = 1.0f) {
    Image out;
    const data::Picture* p = Find(name);
    std::vector<uint8_t> bytes;
    if (!p || w <= 0 || h <= 0 || !Bytes(*p, &bytes)) return out;
    FitSize(*p, w, h, &out.w, &out.h);
    std::vector<float> i5(bytes.size()), a3(bytes.size());
    for (size_t k = 0; k < bytes.size(); ++k) {
        i5[k] = static_cast<float>(bytes[k] >> 3) / 31.0f;
        a3[k] = static_cast<float>(bytes[k] & 7) / 7.0f;
    }
    const std::vector<float> ink5 = Resample(i5, p->w, p->h, out.w, out.h);
    const std::vector<float> acc3 = Resample(a3, p->w, p->h, out.w, out.h);
    out.px.resize(static_cast<size_t>(out.w) * out.h);
    for (size_t k = 0; k < out.px.size(); ++k) {
        const float i = std::clamp(ink5[k], 0.0f, 1.0f), a = std::clamp(acc3[k], 0.0f, 1.0f);
        // The accent laid over the ink (the bake's painter's order), premultiplied.
        const float cover = 1.0f - (1.0f - i) * (1.0f - a);
        const float r = (ink.r * i * (1.0f - a) + accent.r * a) * alpha;
        const float g = (ink.g * i * (1.0f - a) + accent.g * a) * alpha;
        const float b = (ink.b * i * (1.0f - a) + accent.b * a) * alpha;
        const float A = cover * alpha;
        out.px[k] = (static_cast<uint32_t>(std::lround(A * 255.0f)) << 24) |
                    (static_cast<uint32_t>(std::lround(std::min(r, A * 255.0f))) << 16) |
                    (static_cast<uint32_t>(std::lround(std::min(g, A * 255.0f))) << 8) |
                    static_cast<uint32_t>(std::lround(std::min(b, A * 255.0f)));
    }
    return out;
}

// --- The strokes ------------------------------------------------------------------------------------

// Smooth value noise in -1..1 along one line, features about 1 apart.
inline float Hash(int i, uint32_t seed) {
    uint32_t h = static_cast<uint32_t>(i) * 0x9E3779B1u ^ seed * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    h *= 0x297A2D39u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xFFFFu) / 32767.5f - 1.0f;
}

inline float Noise1(float x, uint32_t seed) {
    const int i = static_cast<int>(std::floor(x));
    const float f = x - i, t = f * f * (3.0f - 2.0f * f);
    return Hash(i, seed) + (Hash(i + 1, seed) - Hash(i, seed)) * t;
}

inline float Smooth(float x) {
    const float t = std::clamp(x, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

// A button's state, as the VR menu's (MenuInk.h State): Plain lacquer red, Lit vermilion (pointed at,
// Play), Chosen a deeper red (pressed, the page shown), Grey (disabled).
enum class State : uint8_t { Plain, Lit, Chosen, Grey };

inline void StrokeColours(State s, Rgb* top, Rgb* bottom, float* solid) {
    switch (s) {
        case State::Lit: *top = {196, 58, 40}; *bottom = {150, 36, 26}; *solid = 0.97f; return;
        case State::Chosen: *top = {128, 40, 26}; *bottom = {92, 28, 19}; *solid = 0.96f; return;
        case State::Grey: *top = {52, 40, 36}; *bottom = {38, 29, 27}; *solid = 0.85f; return;
        case State::Plain:
        default: *top = {82, 30, 22}; *bottom = {58, 19, 15}; *solid = 0.95f; return;
    }
}

// A button's ink stroke, `w` x `h` pixels, `unit` pixels a launcher pixel (the Windows scale): soft at
// its start, frayed at its end, a little ragged along its top and bottom, fibres along it, lighter at
// its top; its middle solid (the word on it). MenuInk.h RowWash's look, sized for the launcher.
inline Image Stroke(int w, int h, State s, float unit, uint32_t seed = 0) {
    Image out;
    if (w <= 0 || h <= 0) return out;
    out.w = w;
    out.h = h;
    out.px.assign(static_cast<size_t>(w) * h, 0u);
    Rgb top, bottom;
    float solid = 0.95f;
    StrokeColours(s, &top, &bottom, &solid);
    unit = std::max(0.5f, unit);
    const float start = 4.0f * unit, fray = std::min(12.0f * unit, w * 0.25f), edge = 1.4f * unit;
    std::vector<float> endX(static_cast<size_t>(h)), fibre(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y) / unit;
        const float n = 0.6f * Noise1(fy / 2.5f, 0xE4Du + seed) + 0.4f * Noise1(fy / 1.1f, 0xE4Eu + seed);
        endX[static_cast<size_t>(y)] = w - 1.0f - 6.0f * unit * (0.5f + 0.5f * n);
        fibre[static_cast<size_t>(y)] = 0.86f + 0.14f * Noise1(fy / 1.2f, 0xF1Bu + seed);
    }
    std::vector<float> ragTop(static_cast<size_t>(w)), ragBottom(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) {
        const float fx = static_cast<float>(x) / unit;
        ragTop[static_cast<size_t>(x)] = unit * (0.5f + 0.9f * (0.5f + 0.5f * Noise1(fx / 12.0f, 0x70Fu + seed)));
        ragBottom[static_cast<size_t>(x)] = unit * (0.5f + 0.9f * (0.5f + 0.5f * Noise1(fx / 11.0f, 0xB0Fu + seed)));
    }
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y), t = h > 1 ? fy / (h - 1.0f) : 0.0f;
        const Rgb c{static_cast<uint8_t>(top.r + (bottom.r - top.r) * t), static_cast<uint8_t>(top.g + (bottom.g - top.g) * t),
                    static_cast<uint8_t>(top.b + (bottom.b - top.b) * t)};
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const size_t xi = static_cast<size_t>(x), yi = static_cast<size_t>(y);
            const float a = solid * Smooth((fx + 0.5f) / start) * Smooth((endX[yi] - fx) / fray) *
                            Smooth((fy + 0.5f - ragTop[xi]) / edge) * Smooth((h - 0.5f - ragBottom[xi] - fy) / edge) *
                            fibre[yi];
            if (a > 0.002f) out.px[yi * w + xi] = Pack(c, a);
        }
    }
    return out;
}

// A gold brush rule, `w` x `h` (h about the stroke's thickness plus 2): pressed at its start, thinning
// and fading toward its end (vr_menu_image.py brush_rule, MenuInk.h ba::Rule).
inline Image Rule(int w, int h, Rgb colour = kGold) {
    Image out;
    if (w <= 0 || h <= 0) return out;
    out.w = w;
    out.h = h;
    out.px.assign(static_cast<size_t>(w) * h, 0u);
    const float thick = std::max(1.0f, h - 2.0f), mid = h / 2.0f;
    for (int x = 0; x < w; ++x) {
        const float u = static_cast<float>(x) / std::max(1, w - 1);
        const float t = thick * (0.55f + 0.45f * std::min(1.0f, u / 0.06f)) * (1.0f - 0.7f * std::max(0.0f, (u - 0.5f) / 0.5f));
        const float fade = (1.0f - 0.9f * std::max(0.0f, (u - 0.72f) / 0.28f)) * Smooth(u / 0.01f + 0.2f);
        const float half = t / 2.0f;
        for (int y = 0; y < h; ++y) {
            const float cover = std::clamp(half + 0.5f - std::fabs(y + 0.5f - mid), 0.0f, 1.0f) * fade;
            if (cover > 0.002f) out.px[static_cast<size_t>(y) * w + x] = Pack(colour, cover);
        }
    }
    return out;
}

// --- What the launcher shows where ----------------------------------------------------------------------

// A settings page's header: its seal (a kanji in a vermilion square, as the VR menu's pages), its title
// and its painting. The launcher's Page numbers (LauncherCore.h Page): 1 Graphics, 2 Mod, 3 Help,
// 4 System, 7 Controls.
struct Header {
    const wchar_t* seal;
    const wchar_t* title;
    const char* painting;
};

inline Header HeaderOf(int page) {
    switch (page) {
        case 1: return {L"\u753B", L"Graphics", "head_graphics"};  // 画 the picture
        case 2: return {L"\u6539", L"Mod", "head_mod"};            // 改 change
        case 3: return {L"\u52A9", L"Help", "head_help"};          // 助 help
        case 4: return {L"\u6A5F", L"System", "head_system"};      // 機 the machine
        case 7: return {L"\u64CD", L"Controls", "head_controls"};  // 操 to handle (the VR guide's seal)
        default: return {L"", L"", ""};
    }
}

// The side bar's icon for a page (by its number, as HeaderOf).
inline const char* PageIcon(int page) {
    switch (page) {
        case 1: return "picture";
        case 2: return "debug";
        case 3: return "guide";
        case 4: return "system";
        case 7: return "controls";
        default: return "";
    }
}

// The Controls page's tab icons (ControlsTable.h Context: Movement, Sword, Riding, Gear, Menus).
inline const char* TabIcon(int context) {
    static const char* const kIcons[] = {"kagebashiri", "katana", "horse", "bow", "clap"};
    return context >= 0 && context < 5 ? kIcons[context] : "";
}

// The home screen: its seal, its title, its two paintings.
inline constexpr const wchar_t* kHomeSeal = L"\u5143";  // 元 (the VR main menu's home)
inline constexpr const char* kHomeLeft = "home_left";
inline constexpr const char* kHomeRight = "home_right";

}  // namespace tsv::launcherart
