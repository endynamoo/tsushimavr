#pragma once

// The VR menus in the banners' ink look (the owner, 2026-12-16, in the headset: "The entire VR
// menu needs the same makeover as our banners so it makes sense"): the in-game VR menu
// (InGameMenuPanel.h) and the VR main menu at boot (VrMainMenuPanel.h) drawn with one kit:
//   - the panel an ink-wash surface: dark, a little warmer at its top left, soft brushed edges
//     (no hard frame), faint horizontal fibres;
//   - the header: the page's seal (a vermilion square with its kanji: 戦 War, 侍 Samurai, 品
//     Inventory, 装 Equipment, 術 Jutsu, 設 Settings, 練 Training, 休 the paused first page, 元 the
//     main menu's home), the title in spaced serif capitals, a gold brush rule under it;
//   - each button an ink stroke (soft ends, a frayed right end, fibres): plain lacquer red, lit
//     vermilion with a gold brush line under it, chosen (the tracked tale, the worn class) a gold
//     bar and a brush check as before, greyed a dull brown; the one-word buttons (InGameMenu.h
//     OneWord) in the title's serif, the rows that name the player's things in Segoe UI Semibold;
//   - the letters through the banners' path (xr/BannerArt.h FaceSource: Palatino Linotype, Segoe
//     UI Semibold, Yu Mincho or Yu Gothic for the seals), the 5x8 font without them.
// Only the picture changes: every button keeps its box (its click), every page its rows and words.
// vr_ui.txt `style shared` or `style old` keeps the old picture (InkMenus).
//
// Sizes are angles at the menus' distance (1.2 m, 960 pixels over 44 degrees: kPxPerDeg 22): the
// title's capitals 1.22 deg, a button's word 1.1 deg capitals, a row's x-height about 0.67 deg, a
// line's 0.5 (the old 5x8 lines were 0.45).
//
// The picture is composed once per state (Painter: the page, its rows, its lit and chosen ones,
// its lines, the status, the confirmation) and kept; a frame where only a pointer moved copies it
// and draws the dots.
//
// Pure (no Windows, D3D, OpenXR or game code): menu_ink_selftest.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "game/MenuArt.h"
#include "xr/BannerArt.h"
#include "xr/VrUi.h"

namespace tsv::menuink {

namespace dp = tsv::debugpanel;
namespace ba = tsv::bannerart;
using Face = ba::Face;

// vr_ui.txt `style ink` (the default, also with no file): the menus in this look.
inline bool InkMenus(const vrui::Settings& v) { return v.inkStyle; }

// --- Seals and titles -----------------------------------------------------------------------------

// A page's seal by its name (InGameMenu.h kPageNames, and the names before the one-word rule).
inline std::string SealOfPage(const std::string& name) {
    struct Seal {
        const char* name;
        const char* kanji;
    };
    static const Seal kSeals[] = {
        {"War", "戦"},       {"War table", "戦"},  {"Samurai", "侍"},       {"Make your samurai", "侍"},
        {"Inventory", "品"}, {"Equipment", "装"},  {"Jutsu", "術"},         {"Jutsu loadout", "術"},
        {"Skills", "術"},    {"Settings", "設"},   {"Training", "練"},      {"Training yard", "練"},
        {"Paused", "休"},    {"Home", "元"},       {"Load", "記"},          {"New", "新"},
        {"Quit", "終"},      {"Busy", "待"},       {"Controls", "操"},      {"First steps", "初"},
        {"Talk", "話"},
    };
    for (const Seal& s : kSeals) {
        if (name == s.name) return s.kanji;
    }
    return "報";
}

// A page's title as the header shows it: capitals, ": " as a middle dot ("War table: tales" ->
// "WAR TABLE · TALES").
inline std::string TitleText(const std::string& title) {
    std::string t;
    for (size_t i = 0; i < title.size(); ++i) {
        if (title[i] == ':' && i + 1 < title.size() && title[i + 1] == ' ') {
            t += " \xC2\xB7";
            continue;
        }
        t += title[i];
    }
    return ba::Upper(t);
}

// --- Sizes ------------------------------------------------------------------------------------------

inline constexpr float kPxPerDeg = ba::kMenuPxPerDeg;  // 22
inline constexpr float kTitleCapDeg = 1.22f;
inline constexpr float kNavCapDeg = 1.1f;     // a one-word button (the serif, mixed case)
inline constexpr float kNavMinCapDeg = 0.8f;
inline constexpr float kRowCapDeg = 0.95f;    // a row that names the player's things (Segoe UI)
inline constexpr float kRowMinCapDeg = 0.7f;
inline constexpr float kSpeechCapDeg = 0.86f; // what someone says (the Talk page): over the lines' size
inline constexpr float kLineCapDeg = 0.72f;   // a page's lines, the notes, the status
inline constexpr float kLineMinCapDeg = 0.62f;
inline constexpr float kTagCapDeg = 0.62f;    // a chosen row's tag ("TRACKED")

struct Metrics {
    int titleCap = 0, navCap = 0, navMinCap = 0, rowCap = 0, rowMinCap = 0, lineCap = 0, lineMinCap = 0, tagCap = 0, speechCap = 0;
    int sealX = 40, sealY = 18, seal = 0;
    int titleX = 0, titleBase = 0, ruleY = 0;
};

inline constexpr Metrics MetricsFor(float ppd) {
    Metrics m;
    m.titleCap = ba::PxUp(kTitleCapDeg, ppd);
    m.navCap = ba::PxUp(kNavCapDeg, ppd);
    m.navMinCap = ba::PxUp(kNavMinCapDeg, ppd);
    m.rowCap = ba::PxUp(kRowCapDeg, ppd);
    m.rowMinCap = ba::PxUp(kRowMinCapDeg, ppd);
    m.lineCap = ba::PxUp(kLineCapDeg, ppd);
    m.lineMinCap = ba::PxUp(kLineMinCapDeg, ppd);
    m.tagCap = ba::PxUp(kTagCapDeg, ppd);
    m.speechCap = ba::PxUp(kSpeechCapDeg, ppd);
    m.seal = ba::PxNear(2.3f, ppd);  // 51
    m.sealX = 40;
    m.sealY = 16;
    m.titleX = m.sealX + m.seal + ba::PxNear(0.75f, ppd);
    m.titleBase = m.sealY + (m.seal + m.titleCap) / 2;
    m.ruleY = m.sealY + m.seal + ba::PxNear(0.3f, ppd);
    return m;
}
inline constexpr Metrics MenuMetrics() { return MetricsFor(kPxPerDeg); }

// The letter sizes the menus use, drawn ahead (debug/WideGlyphs.cpp WarmBannerLetters).
inline std::vector<ba::WarmSize> WarmSizes() {
    const Metrics m = MenuMetrics();
    return {{Face::Title, m.titleCap}, {Face::Title, m.navCap}, {Face::Body, m.rowCap},
            {Face::Body, m.lineCap},   {Face::Body, m.tagCap},  {Face::Body, m.speechCap},
            {Face::Seal, m.seal * 70 / 100}};
}

// --- Colours ----------------------------------------------------------------------------------------

inline constexpr dp::Rgba kInkTop{27, 17, 14, 255};
inline constexpr dp::Rgba kInkBottom{12, 8, 7, 255};
inline constexpr float kPanelAlpha = 0.93f;
inline constexpr dp::Rgba kPaper = ba::kPaper;
inline constexpr dp::Rgba kDim{156, 134, 122, 255};
inline constexpr dp::Rgba kGold = ba::kGold;

enum class State : uint8_t { Plain, Lit, Chosen, Grey };

// A row stroke's ink at its top and its bottom, and how solid it is.
inline void StrokeColours(State s, dp::Rgba* top, dp::Rgba* bottom, float* alpha) {
    switch (s) {
        case State::Lit:
            *top = {196, 58, 40, 255};
            *bottom = {150, 36, 26, 255};
            *alpha = 0.97f;
            return;
        case State::Chosen:
            *top = {128, 40, 26, 255};
            *bottom = {92, 28, 19, 255};
            *alpha = 0.96f;
            return;
        case State::Grey:
            *top = {52, 40, 36, 255};
            *bottom = {38, 29, 27, 255};
            *alpha = 0.85f;
            return;
        case State::Plain:
        default:
            *top = {82, 30, 22, 255};
            *bottom = {58, 19, 15, 255};
            *alpha = 0.95f;
            return;
    }
}

// --- Blending ----------------------------------------------------------------------------------------

// Premultiplied `src` over `c` from (x0, y0), whole pixels (integer: a few hundred thousand a draw).
inline void Blit(dp::Canvas* c, const dp::Canvas& src, int x0, int y0) {
    for (int y = 0; y < src.height; ++y) {
        const int cy = y0 + y;
        if (cy < 0 || cy >= c->height) continue;
        const uint32_t* s = &src.pixels[static_cast<size_t>(y) * static_cast<size_t>(src.width)];
        uint32_t* d = &c->pixels[static_cast<size_t>(cy) * static_cast<size_t>(c->width)];
        for (int x = 0; x < src.width; ++x) {
            const int cx = x0 + x;
            const uint32_t v = s[x];
            if (!v || cx < 0 || cx >= c->width) continue;
            const uint32_t keep = 255u - (v >> 24);
            if (keep == 0) {
                d[cx] = v;
                continue;
            }
            const uint32_t o = d[cx];
            // Each byte: src + under, rounded down (premultiplied: a byte of src is at most its
            // alpha, of under at most 255 - that alpha, so no byte carries into the next).
            const uint32_t rb = (((o & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            const uint32_t ga = ((((o >> 8) & 0x00FF00FFu) * keep) >> 8) & 0x00FF00FFu;
            d[cx] = v + (rb | (ga << 8));
        }
    }
}

// --- The washes -------------------------------------------------------------------------------------

// The panel: `w` x `h`, every edge soft and brushed (its line wanders a few pixels), a little
// warmer at the top left, faint fibres.
inline void PanelWash(dp::Canvas* out, int w, int h, float ppd) {
    *out = dp::Canvas(w, h, out->bgra);
    const float feather = 0.75f * ppd;  // 16 px
    const float wander = 0.3f * ppd;    // the edge's line moves this much
    std::vector<float> left(static_cast<size_t>(h)), right(static_cast<size_t>(h)), fibre(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        left[static_cast<size_t>(y)] = 1.0f + wander * ba::Noise1(fy / (0.9f * ppd), 0x1EF7u);
        right[static_cast<size_t>(y)] = 1.0f + wander * (0.6f * ba::Noise1(fy / (0.9f * ppd), 0x2167u) +
                                                         0.4f * ba::Noise1(fy / (0.15f * ppd), 0x2168u));
        fibre[static_cast<size_t>(y)] = 0.9f + 0.1f * ba::Noise1(fy / (0.07f * ppd), 0xF1B4u);
    }
    std::vector<float> top(static_cast<size_t>(w)), bottom(static_cast<size_t>(w)), sweep(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) {
        const float fx = static_cast<float>(x);
        top[static_cast<size_t>(x)] = 1.0f + wander * ba::Noise1(fx / (1.1f * ppd), 0x7091u);
        bottom[static_cast<size_t>(x)] = 1.0f + wander * (0.6f * ba::Noise1(fx / (1.0f * ppd), 0xB071u) +
                                                          0.4f * ba::Noise1(fx / (0.2f * ppd), 0xB072u));
        sweep[static_cast<size_t>(x)] = 0.94f + 0.06f * ba::Noise1(fx / (2.0f * ppd), 0x5EE1u);
    }
    const float fw = static_cast<float>(w), fh = static_cast<float>(h);
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const size_t xi = static_cast<size_t>(x), yi = static_cast<size_t>(y);
            const float a = kPanelAlpha * ba::Smooth((fx - left[yi]) / feather) *
                            ba::Smooth((fw - 1.0f - right[yi] - fx) / feather) * ba::Smooth((fy - top[xi]) / feather) *
                            ba::Smooth((fh - 1.0f - bottom[xi] - fy) / feather) * fibre[yi] * sweep[xi];
            if (a <= 0.002f) continue;
            // Warmer toward the top left.
            const float t = std::clamp(0.55f * fy / fh + 0.45f * fx / fw, 0.0f, 1.0f);
            const dp::Rgba ink{static_cast<uint8_t>(kInkTop.r + (kInkBottom.r - kInkTop.r) * t),
                               static_cast<uint8_t>(kInkTop.g + (kInkBottom.g - kInkTop.g) * t),
                               static_cast<uint8_t>(kInkTop.b + (kInkBottom.b - kInkTop.b) * t), 255};
            out->pixels[yi * static_cast<size_t>(w) + xi] = out->Pack(ink, a);
        }
    }
}

// A button's ink stroke, `w` x `h`: soft at its start, frayed at its end, a little ragged along
// its top and bottom, fibres along it; lighter at its top. Its middle is solid (the word on it).
inline void RowWash(dp::Canvas* out, int w, int h, State s, float ppd) {
    *out = dp::Canvas(w, h, out->bgra);
    dp::Rgba topColour, bottomColour;
    float solid = 0.95f;
    StrokeColours(s, &topColour, &bottomColour, &solid);
    const float start = 0.3f * ppd;   // 7 px
    const float fray = 0.75f * ppd;   // 16 px
    const float edge = 0.09f * ppd;   // 2 px
    std::vector<float> endX(static_cast<size_t>(h)), fibre(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        const float n = 0.6f * ba::Noise1(fy / (0.12f * ppd), 0xE4Du) + 0.4f * ba::Noise1(fy / (0.05f * ppd), 0xE4Eu);
        endX[static_cast<size_t>(y)] = static_cast<float>(w) - 1.0f - 0.5f * ppd * n;
        fibre[static_cast<size_t>(y)] = 0.88f + 0.12f * ba::Noise1(fy / (0.06f * ppd), 0xF1Bu + static_cast<uint32_t>(s));
    }
    std::vector<float> top(static_cast<size_t>(w)), bottom(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) {
        const float fx = static_cast<float>(x);
        top[static_cast<size_t>(x)] = 0.5f + 0.08f * ppd * ba::Noise1(fx / (0.6f * ppd), 0x70Fu);
        bottom[static_cast<size_t>(x)] = 0.5f + 0.08f * ppd * ba::Noise1(fx / (0.55f * ppd), 0xB0Fu);
    }
    const float fh = static_cast<float>(h);
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        const float t = h > 1 ? fy / (fh - 1.0f) : 0.0f;
        const dp::Rgba ink{static_cast<uint8_t>(topColour.r + (bottomColour.r - topColour.r) * t),
                           static_cast<uint8_t>(topColour.g + (bottomColour.g - topColour.g) * t),
                           static_cast<uint8_t>(topColour.b + (bottomColour.b - topColour.b) * t), 255};
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const size_t xi = static_cast<size_t>(x), yi = static_cast<size_t>(y);
            const float a = solid * ba::Smooth((fx + 0.5f) / start) * ba::Smooth((endX[yi] - fx) / fray) *
                            ba::Smooth((fy + 0.5f - top[xi]) / edge) * ba::Smooth((fh - 0.5f - bottom[xi] - fy) / edge) *
                            fibre[yi];
            if (a <= 0.002f) continue;
            out->pixels[yi * static_cast<size_t>(w) + xi] = out->Pack(ink, a);
        }
    }
}

// --- Words --------------------------------------------------------------------------------------------

inline int Track(Face face, int cap) { return face == Face::Title ? std::max(1, cap / 12) : 0; }

inline int Width(Face face, const std::string& text, int cap) { return ba::TextWidth(face, text, cap, Track(face, cap)); }

// The largest size from `cap` down to `least` at which `text` is at most `width` wide (`least` when
// none is).
inline int FitCap(Face face, const std::string& text, int cap, int least, int width) {
    int w = Width(face, text, cap);
    if (w <= width) return cap;
    int c = std::clamp(cap * width / std::max(1, w), least, cap);
    while (c > least && Width(face, text, c) > width) --c;
    return c;
}

// `text` at `cap` within `width`: whole, or cut with "...".
inline std::string FitWords(Face face, const std::string& text, int cap, int width) {
    if (Width(face, text, cap) <= width) return text;
    const ba::Measure measure = [&](const std::string& s) { return Width(face, s, cap); };
    return ba::CutToWidth(text, width, measure);
}

// `text` from x on the baseline, shrunk (to `least`) then cut to `width`. Returns the pen's end.
inline int Words(dp::Canvas* c, int x, int baseline, const std::string& text, Face face, int cap, int least, int width,
                 dp::Rgba colour) {
    const int size = FitCap(face, text, cap, least, width);
    return ba::DrawText(c, x, baseline, FitWords(face, text, size, width), face, size, Track(face, size), colour,
                        x + width);
}

// The baseline that sets capitals `cap` tall in the middle of y0..y1.
inline int MiddleBase(int y0, int y1, int cap) { return (y0 + y1 + cap) / 2; }

// --- The kit ------------------------------------------------------------------------------------------

// The header: the page's seal (`seal`: its picture, Painter::Seal), its title in spaced capitals,
// the gold rule under them.
inline void Header(dp::Canvas* c, const Metrics& m, const std::string& title, const dp::Canvas& seal) {
    Blit(c, seal, m.sealX - 2, m.sealY - 2);
    Words(c, m.titleX, m.titleBase, TitleText(title), Face::Title, m.titleCap, m.titleCap * 3 / 4,
          c->width - 40 - m.titleX, kPaper);
    ba::Rule(c, m.sealX, c->width - 30, m.ruleY, 3, kGold);
}

// A tag at a chosen row's right ("TRACKED"): gold capitals in a dark pill with a gold edge.
// Returns its left edge (the label stops short of it).
inline int Tag(dp::Canvas* c, const Metrics& m, int x1, int y0, int y1, const std::string& tag) {
    const std::string t = ba::Upper(tag);
    const int pad = 10, th = m.tagCap + 14;
    const int tw = Width(Face::Body, t, m.tagCap) + 2 * pad;
    const int tx = x1 - 14 - tw, ty = (y0 + y1 - th) / 2;
    for (int y = ty; y < ty + th; ++y) {
        for (int x = tx; x < tx + tw; ++x) ba::Over(c, x, y, c->Pack(kInkBottom, 0.92f), 1.0f);
    }
    const uint32_t gold = c->Pack(kGold);
    for (int x = tx; x < tx + tw; ++x) {
        c->Set(x, ty, gold);
        c->Set(x, ty + 1, gold);
        c->Set(x, ty + th - 1, gold);
        c->Set(x, ty + th - 2, gold);
    }
    for (int y = ty; y < ty + th; ++y) {
        c->Set(tx, y, gold);
        c->Set(tx + 1, y, gold);
        c->Set(tx + tw - 1, y, gold);
        c->Set(tx + tw - 2, y, gold);
    }
    ba::DrawText(c, tx + pad, MiddleBase(ty, ty + th, m.tagCap), t, Face::Body, m.tagCap, 0, kGold, tx + tw - 2);
    return tx;
}

// The box of a toggle row (36 px) with a brush check (picked or ticked), and the chosen row's
// gold bar at its left.
inline void Box(dp::Canvas* c, int bx, int by, int box, bool lit, bool chosen, bool ticked) {
    const uint32_t edge = c->Pack(lit ? kPaper : chosen || ticked ? kGold : dp::Rgba{150, 60, 45, 255});
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < box; ++i) {
            c->Set(bx + i, by + k, edge);
            c->Set(bx + i, by + box - 1 - k, edge);
            c->Set(bx + k, by + i, edge);
            c->Set(bx + box - 1 - k, by + i, edge);
        }
    }
    if (chosen || ticked) {
        const float b = static_cast<float>(box), x = static_cast<float>(bx), y = static_cast<float>(by);
        const uint32_t v = c->Pack(chosen ? kPaper : kGold);
        ba::Brush(c, x + 0.20f * b, y + 0.52f * b, x + 0.42f * b, y + 0.76f * b, 2.6f, 3.4f, v);
        ba::Brush(c, x + 0.42f * b, y + 0.76f * b, x + 0.84f * b, y + 0.20f * b, 3.4f, 1.6f, v);
    }
}

// The pointers' dots (drawn over the kept picture each frame).
inline void Dot(dp::Canvas* c, int cx, int cy, int r, uint32_t v) {
    for (int y = -r; y <= r; ++y) {
        for (int x = -r; x <= r; ++x) {
            if (x * x + y * y <= r * r) c->Set(cx + x, cy + y, v);
        }
    }
}

// --- The painter: washes kept, the picture kept per state ---------------------------------------------

// One state's key (FNV-1a 64 over what the picture shows).
class Key {
public:
    Key& Add(const std::string& s) {
        for (char ch : s) Byte(static_cast<uint8_t>(ch));
        Byte(0xFF);
        return *this;
    }
    Key& Add(int64_t v) {
        for (int i = 0; i < 8; ++i) Byte(static_cast<uint8_t>(static_cast<uint64_t>(v) >> (8 * i)));
        return *this;
    }
    Key& Add(float v) {
        uint32_t u = 0;
        std::memcpy(&u, &v, sizeof(u));
        return Add(static_cast<int64_t>(u));
    }
    uint64_t value() const { return h_; }

private:
    void Byte(uint8_t b) {
        h_ ^= b;
        h_ *= 1099511628211ull;
    }
    uint64_t h_ = 14695981039346656037ull;
};

// The XR thread's (one per menu): the panel's wash and the strokes kept by size and state, and the
// picture without the pointers kept until its state's key changes.
class Painter {
public:
    const dp::Canvas& Panel(int w, int h, bool bgra) {
        if (panel_.width != w || panel_.height != h || panel_.bgra != bgra) {
            panel_.bgra = bgra;
            PanelWash(&panel_, w, h, kPxPerDeg);
        }
        return panel_;
    }
    // A page's seal (the banners' xr/BannerArt.h Seal with its kanji), `size` square, 2 px of room
    // round it.
    const dp::Canvas& Seal(const std::string& page, int size, bool bgra) {
        const std::string kanji = SealOfPage(page);
        for (const KeptSeal& k : seals_) {
            if (k.kanji == kanji && k.size == size && k.art.bgra == bgra) return k.art;
        }
        if (seals_.size() >= 24) seals_.erase(seals_.begin());
        KeptSeal k;
        k.kanji = kanji;
        k.size = size;
        k.art = dp::Canvas(size + 4, size + 4, bgra);
        ba::Seal(&k.art, 2, 2, size, ba::Kind::Notice, kanji.c_str());
        seals_.push_back(std::move(k));
        return seals_.back().art;
    }
    const dp::Canvas& Stroke(int w, int h, State s, bool bgra) {
        for (const Kept& k : strokes_) {
            if (k.w == w && k.h == h && k.s == s && k.wash.bgra == bgra) return k.wash;
        }
        if (strokes_.size() >= 48) strokes_.erase(strokes_.begin());
        Kept k;
        k.w = w;
        k.h = h;
        k.s = s;
        k.wash.bgra = bgra;
        RowWash(&k.wash, w, h, s, kPxPerDeg);
        strokes_.push_back(std::move(k));
        return strokes_.back().wash;
    }
    // True when the kept picture is this state's (no compose needed).
    bool Has(uint64_t key, int w, int h, bool bgra) const {
        return composedOnce_ && key == key_ && base_.width == w && base_.height == h && base_.bgra == bgra;
    }
    // The picture to compose into (the panel's wash already in it).
    dp::Canvas* Begin(int w, int h, bool bgra) {
        const dp::Canvas& p = Panel(w, h, bgra);
        if (base_.width != w || base_.height != h || base_.pixels.size() != p.pixels.size()) {
            base_ = p;
        } else {
            base_.bgra = bgra;
            std::memcpy(base_.pixels.data(), p.pixels.data(), p.pixels.size() * sizeof(uint32_t));
        }
        return &base_;
    }
    void Done(uint64_t key) {
        key_ = key;
        composedOnce_ = true;
        ++composed_;
    }
    // The kept picture into `c` (the same size), for the pointers' dots over it.
    void CopyTo(dp::Canvas* c) const {
        if (c->pixels.size() == base_.pixels.size()) {
            std::memcpy(c->pixels.data(), base_.pixels.data(), base_.pixels.size() * sizeof(uint32_t));
        }
    }
    int composed() const { return composed_; }
    // The menu's pictures (game/MenuArt.h), kept at the sizes and tints asked.
    menuart::Library* Art() { return &art_; }

private:
    struct Kept {
        int w = 0, h = 0;
        State s = State::Plain;
        dp::Canvas wash;
    };
    struct KeptSeal {
        std::string kanji;
        int size = 0;
        dp::Canvas art;
    };
    dp::Canvas panel_;
    std::vector<Kept> strokes_;
    std::vector<KeptSeal> seals_;
    dp::Canvas base_;
    menuart::Library art_;
    uint64_t key_ = 0;
    bool composedOnce_ = false;
    int composed_ = 0;
};

// A button's stroke over the picture, with the lit button's gold line under its words.
inline void Stroke(dp::Canvas* c, Painter* p, int x0, int y0, int x1, int y1, State s) {
    Blit(c, p->Stroke(x1 - x0, y1 - y0, s, c->bgra), x0, y0);
    if (s == State::Lit) ba::Rule(c, x0 + 14, x1 - 24, y1 - 7, 2, kGold);
}

}  // namespace tsv::menuink
