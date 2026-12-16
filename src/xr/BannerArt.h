#pragma once

// The banners' look (the owner, 2026-12-16, in the headset: "We need prettier banners. We need a
// better design for them, but it's working"): the mod's own strip (xr/DebugPanelLayer.cpp
// ShowBanner / UpdateBanner: fortress and camp levels, raids, tales, Ki, Resolve, the techniques,
// items, the warnings) drawn as a feudal notice instead of a flat box of 5x8 letters:
//   - a dark ink-wash stroke with soft, brushed edges (no hard rectangle): feathered top and
//     bottom with a ragged brush line, a soft start, a dry-brush end that frays out to the right,
//     faint horizontal fibres;
//   - a vermilion seal at its left with the kind's kanji knocked out in paper: 砦 a fortress or
//     camp, 襲 a raid, 任 a tale, 気 Ki, 決 Resolve, 技 a technique, 品 an item, 危 a warning,
//     報 anything else;
//   - the title in tracked capitals (a serif), a thin gold brush rule under it (vermilion for a
//     raid or a warning), the detail under that (up to kMostRows rows, wrapped at words);
//   - Ki's and Resolve's "[###--]" meters as gold diamonds on the title's line, with the numbers
//     after them (a readout stays one line);
//   - it slides in from the side and fades in over kFadeInMs, and fades out over kFadeOutMs.
// vr_ui.txt `style ink` (the default); `style shared` and `style old` keep the earlier looks.
//
// Sizes are angles, so they hold at any banner_distance (banner_scale 1): the title's capitals
// kTitleCapDeg (1.22 deg; capitals only, so that is its x-height too), shrunk to at most
// kTitleMinCapDeg for a long title; the detail's capitals kBodyCapDeg (0.86 deg: an x-height of
// about 0.61 deg, over vrui::kComfortLetterDeg). The strip is kStripPxPerDeg pixels a degree, a
// little sharper than the headset (Quest 3: about 22 in the middle of the view).
//
// Text comes from the system's fonts through FaceSource (debug/WideGlyphs.cpp: Palatino Linotype
// or Georgia for the title, Segoe UI Semibold for the detail, a Japanese face for the seal); with
// none set (the self-tests), from the panels' 5x8 font, scaled.
//
// Pure (no Windows, D3D, OpenXR or game code): banner_art_selftest (which also writes the preview
// pictures for tools/banner_image.py).

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"

namespace tsv::bannerart {

namespace dp = tsv::debugpanel;

// --- Kinds -----------------------------------------------------------------------------------------

enum class Kind : uint8_t { Auto, Notice, Fortress, Raid, Tale, Ki, Resolve, Ability, Item, Warning };
inline constexpr int kKinds = 10;

inline const char* KindName(Kind k) {
    switch (k) {
        case Kind::Auto: return "auto";
        case Kind::Notice: return "notice";
        case Kind::Fortress: return "fortress";
        case Kind::Raid: return "raid";
        case Kind::Tale: return "tale";
        case Kind::Ki: return "ki";
        case Kind::Resolve: return "resolve";
        case Kind::Ability: return "ability";
        case Kind::Item: return "item";
        case Kind::Warning: return "warning";
    }
    return "?";
}

// The seal's kanji (UTF-8).
inline const char* SealOf(Kind k) {
    switch (k) {
        case Kind::Fortress: return "砦";
        case Kind::Raid: return "襲";
        case Kind::Tale: return "任";
        case Kind::Ki: return "気";
        case Kind::Resolve: return "決";
        case Kind::Ability: return "技";
        case Kind::Item: return "品";
        case Kind::Warning: return "危";
        case Kind::Auto:
        case Kind::Notice: return "報";
    }
    return "報";
}

// The title when the text has none of its own.
inline const char* DefaultTitle(Kind k) {
    switch (k) {
        case Kind::Fortress: return "Fortress";
        case Kind::Raid: return "Raid";
        case Kind::Tale: return "Tale";
        case Kind::Ki: return "Ki";
        case Kind::Resolve: return "Resolve";
        case Kind::Ability: return "Technique";
        case Kind::Item: return "Item";
        case Kind::Warning: return "Warning";
        case Kind::Auto:
        case Kind::Notice: return "Notice";
    }
    return "Notice";
}

// A raid or a warning: the rule in vermilion, not gold.
inline bool Danger(Kind k) { return k == Kind::Raid || k == Kind::Warning; }

inline std::string Lower(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
    return out;
}

inline bool StartsWith(const std::string& s, const char* p) { return s.rfind(p, 0) == 0; }

// The kind from the words, for the callers that do not say (every caller before 2026-12-16):
// "Ki [##---] 2/5", "Resolve [###] 3.0", "Got: <item>", "Tale ...", "Tracking: <tale>", LOW HEALTH
// and DOWNED, a technique's name first ("Chi-Homura: ready"), then a raid anywhere ("The war: ...:
// raids begin"), a fortress level ("Town: stronghold (level 3): ..."), else a notice.
inline Kind Classify(const std::string& text) {
    const std::string t = Lower(text);
    if (t == "ki" || StartsWith(t, "ki ") || StartsWith(t, "ki[") || StartsWith(t, "ki:")) return Kind::Ki;
    if (StartsWith(t, "resolve")) return Kind::Resolve;
    if (StartsWith(t, "got:") || StartsWith(t, "got ") || StartsWith(t, "new item")) return Kind::Item;
    if (StartsWith(t, "tale") || StartsWith(t, "tracking") || StartsWith(t, "journal")) return Kind::Tale;
    if (StartsWith(t, "low health") || StartsWith(t, "downed")) return Kind::Warning;
    static const char* const kTechniques[] = {"mushin",     "kage-kubi", "kage kubi",  "iai:",      "iai ",
                                              "chi-homura", "ghost host", "kemuri",    "hachiman",  "spirit dog",
                                              "genjutsu",   "raiken",    "kanashibari", "shurado"};
    for (const char* name : kTechniques) {
        if (StartsWith(t, name)) return Kind::Ability;
    }
    if (t == "iai") return Kind::Ability;
    if (t.find("raid") != std::string::npos) return Kind::Raid;
    if (t.find("(level ") != std::string::npos || t.find("stronghold") != std::string::npos ||
        t.find("fortified") != std::string::npos || t.find("alerted") != std::string::npos ||
        t.find("dug in") != std::string::npos || t.find("garrison") != std::string::npos) {
        return Kind::Fortress;
    }
    return Kind::Notice;
}

// --- The words: a title, a meter, the detail ------------------------------------------------------

inline constexpr size_t kMostTitleLetters = 24;  // a head longer than this is detail, not a title

struct Parts {
    std::string title;                    // as written (Upper makes it capitals)
    std::string meter;                    // '#' lit, '-' not ("Ki [###--]": "###--")
    std::vector<std::string> paragraphs;  // the detail: the rest of the head, then the text's own rows
};

inline std::string Trim(const std::string& s) {
    size_t a = 0, b = s.size();
    while (a < b && s[a] == ' ') ++a;
    while (b > a && s[b - 1] == ' ') --b;
    return s.substr(a, b - a);
}

inline size_t Letters(const std::string& s) {
    size_t n = 0;
    for (char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}

// Runs of two or more spaces (the 5x8 font's way to set two things apart: "3/5, next 25%  +1 Ki")
// as a middle dot.
inline std::string Spaced(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == ' ' && i + 1 < s.size() && s[i + 1] == ' ') {
            while (i + 1 < s.size() && s[i + 1] == ' ') ++i;
            out += " \xC2\xB7 ";
            continue;
        }
        out += s[i];
    }
    return out;
}

// The text's parts. Its first row is the head: a meter "[...]" makes the title what is before it
// and the detail what is after it; else the head up to its first ": " is the title (when that is
// short); else a short head is the title alone and a long one the detail under the kind's title.
// "Got: X" (an item) is "Received" and X ("New item" alone for the unnamed one). Rows after the
// head (split at '\n') are more detail.
inline Parts Split(const std::string& raw, Kind kind) {
    Parts p;
    std::string text;
    for (char ch : raw) {
        if (ch == '\t' || ch == '\r') ch = ' ';
        if (ch == '\n' || static_cast<unsigned char>(ch) >= 32) text += ch;
    }
    std::vector<std::string> lines;
    for (size_t at = 0; at <= text.size();) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        lines.push_back(Trim(text.substr(at, end - at)));
        at = end + 1;
    }
    const std::string head = lines.empty() ? std::string() : lines[0];
    std::string detail;
    bool meter = false;
    const size_t open = head.find('[');
    const size_t close = open == std::string::npos ? std::string::npos : head.find(']', open + 1);
    if (close != std::string::npos && close > open + 1 && close - open - 1 <= 12) {
        std::string m;
        bool ok = true;
        for (size_t i = open + 1; i < close; ++i) {
            const char c = head[i];
            if (c == '#' || c == '=' || c == '*') m += '#';
            else if (c == '-' || c == '.' || c == '_' || c == ' ') m += '-';
            else ok = false;
        }
        if (ok) {
            meter = true;
            p.meter = m;
            p.title = Trim(head.substr(0, open));
            std::string after = Trim(head.substr(close + 1));
            while (!after.empty() && (after[0] == ',' || after[0] == ';' || after[0] == ':')) after = Trim(after.substr(1));
            detail = after;
        }
    }
    if (!meter) {
        const size_t colon = head.find(": ");
        if (colon != std::string::npos && colon > 0 && Letters(head.substr(0, colon)) <= kMostTitleLetters) {
            p.title = Trim(head.substr(0, colon));
            detail = Trim(head.substr(colon + 2));
        } else if (Letters(head) <= kMostTitleLetters) {
            p.title = head;
        } else {
            detail = head;
        }
    }
    if (kind == Kind::Item && Lower(p.title) == "got") {
        if (detail.empty() || Lower(detail) == "new item") {
            p.title = "New item";
            detail.clear();
        } else {
            p.title = "Received";
        }
    }
    if (p.title.empty()) p.title = DefaultTitle(kind);
    // The detail as a sentence: its first letter a capital ("drive the Mongols out" -> "Drive ...").
    const auto sentence = [](std::string d) {
        if (!d.empty() && d[0] >= 'a' && d[0] <= 'z') d[0] = static_cast<char>(d[0] - 'a' + 'A');
        return Spaced(d);
    };
    if (!detail.empty()) p.paragraphs.push_back(sentence(detail));
    for (size_t i = 1; i < lines.size(); ++i) {
        if (!lines[i].empty()) p.paragraphs.push_back(sentence(lines[i]));
    }
    return p;
}

// Capitals: ASCII, Latin-1's letters, and Latin Extended-A's pairs (the o of onryo with its line,
// U+014D, to U+014C).
inline std::string Upper(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const size_t start = i;
        uint32_t cp = dp::NextLetter(s, &i);
        if (cp >= 'a' && cp <= 'z') {
            out += static_cast<char>(cp - 'a' + 'A');
            continue;
        }
        if (cp >= 0xE0 && cp <= 0xFE && cp != 0xF7) cp -= 0x20;
        else if (((cp >= 0x100 && cp <= 0x137) || (cp >= 0x14A && cp <= 0x177)) && (cp & 1)) cp -= 1;
        else {
            out += s.substr(start, i - start);
            continue;
        }
        if (cp < 0x800) {
            out += static_cast<char>(0xC0 | (cp >> 6));
            out += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            out += s.substr(start, i - start);
        }
    }
    return out;
}

// --- Letters --------------------------------------------------------------------------------------

enum class Face : uint8_t { Title, Body, Seal };

// The glyph of `cp` in `face`, sized so that the face's capital H is `capPx` tall (Seal: the em is
// `capPx`); its `top` counted from the baseline (negative: above it), `left` from the pen, then
// `advance` on. nullptr: the face has no such letter (the 5x8 font draws it). The source keeps what
// it returns for the process's life (debug/WideGlyphs.cpp).
using FaceGlyphFn = const dp::WideGlyph* (*)(Face face, uint32_t cp, int capPx);
inline std::atomic<FaceGlyphFn>& FaceSource() {
    static std::atomic<FaceGlyphFn> fn{nullptr};
    return fn;
}

// The 5x8 font's scale for capitals `capPx` tall (its capitals are 7 rows).
inline int FallbackScale(int capPx) { return std::max(1, (capPx + 3) / 7); }

inline bool UsableGlyph(const dp::WideGlyph* g) {
    return g && g->advance > 0 && g->w >= 0 && g->h >= 0 &&
           g->alpha.size() >= static_cast<size_t>(g->w) * static_cast<size_t>(g->h);
}

// `text`'s width in `face` at `capPx`, `track` pixels between letters.
inline int TextWidth(Face face, const std::string& text, int capPx, int track) {
    const FaceGlyphFn fn = FaceSource().load(std::memory_order_acquire);
    int w = 0, n = 0;
    for (size_t i = 0; i < text.size();) {
        const uint32_t cp = dp::NextLetter(text, &i);
        if (n++) w += track;
        const dp::WideGlyph* g = fn ? fn(face, cp, capPx) : nullptr;
        w += UsableGlyph(g) ? g->advance : dp::kCellW * FallbackScale(capPx);
    }
    return w;
}

// Premultiplied `src` over the pixel at (x, y), `cover` (0..1) of it.
inline void Over(dp::Canvas* c, int x, int y, uint32_t src, float cover) {
    if (!(cover > 0.0f) || x < 0 || y < 0 || x >= c->width || y >= c->height) return;
    uint32_t& d = c->pixels[static_cast<size_t>(y) * static_cast<size_t>(c->width) + static_cast<size_t>(x)];
    const float k = cover > 1.0f ? 1.0f : cover;
    const float keep = 1.0f - static_cast<float>((src >> 24) & 0xFF) / 255.0f * k;
    uint32_t out = 0;
    for (int s = 0; s < 32; s += 8) {
        const float v = static_cast<float>((src >> s) & 0xFF) * k + static_cast<float>((d >> s) & 0xFF) * keep;
        out |= static_cast<uint32_t>(v >= 255.0f ? 255.0f : v + 0.5f) << s;
    }
    d = out;
}

// A coverage mask over the pixels from (x0, y0), in `v` (premultiplied; integer, the menus draw
// a few thousand letters a page).
inline void OverMask(dp::Canvas* c, int x0, int y0, const dp::WideGlyph& g, uint32_t v) {
    const uint32_t sa = v >> 24;
    for (int gy = 0; gy < g.h; ++gy) {
        const int y = y0 + gy;
        if (y < 0 || y >= c->height) continue;
        const uint8_t* row = &g.alpha[static_cast<size_t>(gy) * static_cast<size_t>(g.w)];
        uint32_t* d = &c->pixels[static_cast<size_t>(y) * static_cast<size_t>(c->width)];
        for (int gx = 0; gx < g.w; ++gx) {
            const uint32_t a = row[gx];
            const int x = x0 + gx;
            if (!a || x < 0 || x >= c->width) continue;
            const uint32_t keep = 255u - (sa * a + 127u) / 255u;
            const uint32_t o = d[x];
            uint32_t out = 0;
            for (int k = 0; k < 32; k += 8) {
                const uint32_t sum = (((v >> k) & 0xFFu) * a + ((o >> k) & 0xFFu) * keep + 127u) / 255u;
                out |= (sum > 255u ? 255u : sum) << k;
            }
            d[x] = out;
        }
    }
}

// `text` in `face` from x, on the baseline, up to maxX (a letter that would cross it is not drawn).
// Returns the pen's end.
inline int DrawText(dp::Canvas* c, int x, int baseline, const std::string& text, Face face, int capPx, int track,
                    dp::Rgba colour, int maxX) {
    const FaceGlyphFn fn = FaceSource().load(std::memory_order_acquire);
    const uint32_t v = c->Pack(colour);
    int n = 0;
    for (size_t i = 0; i < text.size();) {
        const size_t start = i;
        const uint32_t cp = dp::NextLetter(text, &i);
        if (n++) x += track;
        const dp::WideGlyph* g = fn ? fn(face, cp, capPx) : nullptr;
        if (UsableGlyph(g)) {
            if (x + g->advance > maxX + 1) break;
            if (g->w > 0) OverMask(c, x + g->left, baseline + g->top, *g, v);
            x += g->advance;
            continue;
        }
        const int sc = FallbackScale(capPx);
        if (x + dp::kGlyphW * sc > maxX) break;
        const std::string one = cp == 0xB7 ? std::string(".") : text.substr(start, i - start);
        c->Text(x, baseline - 7 * sc, one, v, sc, maxX);
        x += dp::kCellW * sc;
    }
    return x;
}

// --- Sizes ---------------------------------------------------------------------------------------

inline constexpr float kTitleCapDeg = 1.22f;     // the title's capitals (its x-height: capitals only)
inline constexpr float kTitleMinCapDeg = 1.0f;   // a long title shrinks to this, then is cut
inline constexpr float kTitleTrackDeg = 0.12f;   // between its letters
inline constexpr float kBodyCapDeg = 0.86f;      // the detail's capitals (x-height about 0.61)
inline constexpr float kBodyXRatio = 0.7f;       // x-height over cap height (Segoe UI 0.71, Georgia 0.70)
inline constexpr float kPadVDeg = 0.42f;
inline constexpr float kPadLeftDeg = 0.7f;
inline constexpr float kSealDeg = 2.1f;
inline constexpr float kSealGapDeg = 0.6f;
inline constexpr float kTailDeg = 2.6f;          // the text ends this far before the stroke's end (its frayed end)
inline constexpr float kRuleGapDeg = 0.3f;
inline constexpr float kRuleDeg = 0.1f;
inline constexpr float kBodyGapDeg = 0.36f;
inline constexpr float kRowPitchDeg = 1.3f;
inline constexpr float kDescentDeg = 0.28f;
inline constexpr float kMeterGapDeg = 0.45f;
inline constexpr int kMostRows = 3;              // detail rows; more is cut with "..."

// The strip in the headset: kStripPxPerDeg pixels a degree, dp::kInkWidthPx wide, kStripWidthM
// wide at dp::kBannerBaseDistance (23 degrees; the old wrapped strip was 21, its text 20).
inline constexpr float kStripPxPerDeg = 32.0f;
inline constexpr int kStripWidthPx = dp::kInkWidthPx;
inline constexpr float kStripWidthM = 0.36621f;  // 2 * 0.9 * tan(11.5 deg)

inline constexpr int PxNear(float deg, float ppd) { return static_cast<int>(deg * ppd + 0.5f); }
inline constexpr int PxUp(float deg, float ppd) {
    const int v = static_cast<int>(deg * ppd);
    return static_cast<float>(v) < deg * ppd ? v + 1 : v;
}

struct Metrics {
    float pxPerDeg = kStripPxPerDeg;
    int width = kStripWidthPx;
    int padTop = 0, padBottom = 0, padLeft = 0;
    int seal = 0, sealGap = 0, tail = 0;
    int textX = 0, textRight = 0;  // the text's column
    int titleCap = 0, titleMinCap = 0, titleTrack = 0;
    int ruleGap = 0, ruleThick = 0, bodyGap = 0;
    int bodyCap = 0, rowPitch = 0, descent = 0, meterGap = 0;
};

inline constexpr Metrics MetricsFor(float ppd, int width) {
    Metrics m;
    m.pxPerDeg = ppd;
    m.width = width;
    m.padTop = m.padBottom = PxNear(kPadVDeg, ppd);
    m.padLeft = PxNear(kPadLeftDeg, ppd);
    m.seal = PxNear(kSealDeg, ppd);
    m.sealGap = PxNear(kSealGapDeg, ppd);
    m.tail = PxNear(kTailDeg, ppd);
    m.textX = m.padLeft + m.seal + m.sealGap;
    m.textRight = width - m.tail;
    m.titleCap = PxUp(kTitleCapDeg, ppd);
    m.titleMinCap = PxUp(kTitleMinCapDeg, ppd);
    m.titleTrack = std::max(1, PxNear(kTitleTrackDeg, ppd));
    m.ruleGap = PxNear(kRuleGapDeg, ppd);
    m.ruleThick = std::max(2, PxNear(kRuleDeg, ppd));
    m.bodyGap = PxNear(kBodyGapDeg, ppd);
    m.bodyCap = PxUp(kBodyCapDeg, ppd);
    m.rowPitch = PxNear(kRowPitchDeg, ppd);
    m.descent = PxNear(kDescentDeg, ppd);
    m.meterGap = PxNear(kMeterGapDeg, ppd);
    return m;
}

inline constexpr Metrics StripMetrics() { return MetricsFor(kStripPxPerDeg, kStripWidthPx); }

// The in-game menu's pixels a degree (960 pixels over its 44 degrees at 1.2 m): its confirmation in
// this look (game/InGameMenuPanel.h ToastArt).
inline constexpr float kMenuPxPerDeg = 22.0f;

// The letter sizes the banners use most (the strip's and the menu's: the title, the detail, the
// seal's em), for the font source to draw ahead (debug/WideGlyphs.cpp WarmBannerLetters), off the
// XR thread.
struct WarmSize {
    Face face;
    int px;
};
inline std::vector<WarmSize> WarmSizes() {
    std::vector<WarmSize> out;
    for (float ppd : {kStripPxPerDeg, kMenuPxPerDeg}) {
        const Metrics m = MetricsFor(ppd, 512);
        out.push_back({Face::Title, m.titleCap});
        out.push_back({Face::Body, m.bodyCap});
        out.push_back({Face::Seal, m.seal * 70 / 100});
    }
    return out;
}

// The strip's height with `rows` rows of detail (0: the title alone, or a readout on one line).
inline constexpr int HeightPx(const Metrics& m, int rows) {
    const int sealBox = m.seal + m.padTop + m.padBottom;
    if (rows <= 0) {
        const int one = m.padTop + m.titleCap + m.ruleGap + m.ruleThick + m.descent + m.padBottom;
        return one > sealBox ? one : sealBox;
    }
    const int r = rows > kMostRows ? kMostRows : rows;
    const int h = m.padTop + m.titleCap + m.ruleGap + m.ruleThick + m.bodyGap + m.bodyCap + (r - 1) * m.rowPitch +
                  m.descent + m.padBottom;
    return h > sealBox ? h : sealBox;
}

static_assert(HeightPx(StripMetrics(), kMostRows) <= dp::kInkMaxHeightPx, "the tallest strip fits the swapchain");
static_assert(kStripWidthPx <= dp::kBannerMaxW, "the strip fits the swapchain");

// The strip's size for the band and the quad (BannerLayout.h PlaceLeft, debug/DebugPanel.h
// PlaceBanner): `rows` rows of detail.
inline constexpr dp::BannerStyle StripStyle(int rows) {
    return dp::BannerStyle{1 + (rows < 0 ? 0 : rows > kMostRows ? kMostRows : rows), 2, kStripWidthM, kStripWidthPx,
                           HeightPx(StripMetrics(), rows)};
}
inline constexpr dp::BannerStyle kTallestStrip = StripStyle(kMostRows);

// A title's letter spacing at `cap`.
inline int Track(const Metrics& m, int cap) { return std::max(1, m.titleTrack * cap / std::max(1, m.titleCap)); }

// A meter's diamonds on a title `cap` tall: each this big, this far apart.
inline int PipSize(int cap) { return std::max(4, cap * 52 / 100); }
inline int PipGap(int cap) { return std::max(2, cap * 22 / 100); }
inline int MeterWidth(const Metrics& m, const std::string& meter, int cap) {
    if (meter.empty()) return 0;
    const int n = static_cast<int>(meter.size());
    return m.meterGap + n * PipSize(cap) + (n - 1) * PipGap(cap);
}

// --- The layout ------------------------------------------------------------------------------------

using Measure = std::function<int(const std::string&)>;

// `text` cut (at a letter) with "..." so it is at most `width` wide.
inline std::string CutToWidth(const std::string& text, int width, const Measure& measure) {
    std::string s = text;
    while (!s.empty()) {
        if (measure(s + "...") <= width) return s + "...";
        size_t back = s.size() - 1;
        while (back > 0 && (static_cast<unsigned char>(s[back]) & 0xC0) == 0x80) --back;
        s.resize(back);
        while (!s.empty() && s.back() == ' ') s.pop_back();
    }
    return "...";
}

// `text` in rows at most `width` wide, broken at spaces (a word too long for a row at a letter).
inline std::vector<std::string> WrapWidth(const std::string& text, int width, const Measure& measure) {
    std::vector<std::string> rows;
    std::string row;
    size_t at = 0;
    while (at < text.size()) {
        while (at < text.size() && text[at] == ' ') ++at;
        if (at >= text.size()) break;
        size_t end = text.find(' ', at);
        if (end == std::string::npos) end = text.size();
        std::string word = text.substr(at, end - at);
        at = end;
        const std::string tried = row.empty() ? word : row + " " + word;
        if (measure(tried) <= width) {
            row = tried;
            continue;
        }
        if (!row.empty()) rows.push_back(row);
        row.clear();
        // A word wider than a row: as many letters as fit, row by row.
        while (measure(word) > width) {
            size_t take = 0, i = 0;
            while (i < word.size()) {
                size_t next = i;
                dp::NextLetter(word, &next);
                if (measure(word.substr(0, next)) > width) break;
                i = next;
                take = next;
            }
            if (take == 0) {
                dp::NextLetter(word, &take);  // at least one letter
            }
            rows.push_back(word.substr(0, take));
            word = word.substr(take);
        }
        row = word;
    }
    if (!row.empty()) rows.push_back(row);
    return rows;
}

struct Laid {
    Kind kind = Kind::Notice;
    std::string title;         // in capitals, fitted (shrunk, else cut)
    int titleCap = 0;
    int titleWidth = 0;
    std::string meter;
    std::string inlineDetail;  // a readout's numbers, on the title's line after the meter
    std::vector<std::string> rows;
    bool cut = false;          // something did not fit (cut with "...")
    int height = 0;
};

// The text laid out on a strip of `m`: its kind (Classify for Auto), the title (shrunk from
// titleCap to titleMinCap to fit, then cut), the meter, the detail wrapped at words into at most
// kMostRows rows. A meter whose detail fits after it on the title's line stays one line.
inline Laid Lay(const std::string& text, Kind kind, const Metrics& m) {
    Laid l;
    l.kind = kind == Kind::Auto ? Classify(text) : kind;
    const Parts p = Split(text, l.kind);
    l.meter = p.meter;
    const int room = m.textRight - m.textX;
    l.title = Upper(p.title);
    int cap = m.titleCap;
    int w = TextWidth(Face::Title, l.title, cap, Track(m, cap));
    if (w + MeterWidth(m, l.meter, cap) > room) {
        // The size that fits, from the widths (they scale with it), then a step or two down: each
        // size tried is drawn by the font source, so not every size from titleCap down.
        const int fit = cap * room / std::max(1, w + MeterWidth(m, l.meter, cap));
        cap = std::clamp(fit, m.titleMinCap, cap);
        w = TextWidth(Face::Title, l.title, cap, Track(m, cap));
        while (cap > m.titleMinCap && w + MeterWidth(m, l.meter, cap) > room) {
            --cap;
            w = TextWidth(Face::Title, l.title, cap, Track(m, cap));
        }
    }
    if (w + MeterWidth(m, l.meter, cap) > room) {
        const Measure title = [&](const std::string& s) { return TextWidth(Face::Title, s, cap, Track(m, cap)); };
        l.title = CutToWidth(l.title, room - MeterWidth(m, l.meter, cap), title);
        w = title(l.title);
        l.cut = true;
    }
    l.titleCap = cap;
    l.titleWidth = w;
    const Measure body = [&](const std::string& s) { return TextWidth(Face::Body, s, m.bodyCap, 0); };
    if (!l.meter.empty() && p.paragraphs.size() <= 1) {
        const std::string d = p.paragraphs.empty() ? std::string() : p.paragraphs[0];
        const int dw = d.empty() ? 0 : m.meterGap + body(d);
        if (w + MeterWidth(m, l.meter, cap) + dw <= room) {
            l.inlineDetail = d;
            l.height = HeightPx(m, 0);
            return l;
        }
    }
    for (const std::string& para : p.paragraphs) {
        for (const std::string& r : WrapWidth(para, room, body)) l.rows.push_back(r);
    }
    if (static_cast<int>(l.rows.size()) > kMostRows) {
        l.rows.resize(kMostRows);
        l.rows.back() = CutToWidth(l.rows.back(), room, body);
        l.cut = true;
    }
    l.height = HeightPx(m, static_cast<int>(l.rows.size()));
    return l;
}

// --- Drawing ---------------------------------------------------------------------------------------

inline constexpr dp::Rgba kInkTop{26, 19, 16, 255};
inline constexpr dp::Rgba kInkBottom{11, 8, 7, 255};
inline constexpr float kInkAlpha = 0.86f;
inline constexpr dp::Rgba kPaper{244, 236, 220, 255};
inline constexpr dp::Rgba kDetail{218, 208, 190, 255};
inline constexpr dp::Rgba kGold{221, 174, 84, 255};
inline constexpr dp::Rgba kVermilion{206, 64, 44, 255};
inline constexpr dp::Rgba kSealRed{184, 48, 34, 255};

inline float Smooth(float t) {
    if (!(t > 0.0f)) return 0.0f;
    if (t >= 1.0f) return 1.0f;
    return t * t * (3.0f - 2.0f * t);
}

inline uint32_t Hash(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}
inline float Rand01(int i, uint32_t seed) {
    return static_cast<float>(Hash(static_cast<uint32_t>(i) * 0x9E3779B1u ^ seed) & 0xFFFFFFu) / 16777215.0f;
}
// Smooth 1-D value noise in 0..1 (the same every time: no shimmer when a strip is drawn again).
inline float Noise1(float t, uint32_t seed) {
    const float f0 = std::floor(t);
    const int i = static_cast<int>(f0);
    const float f = Smooth(t - f0);
    return Rand01(i, seed) + (Rand01(i + 1, seed) - Rand01(i, seed)) * f;
}

// The ink-wash stroke `w` x `h` into `out` (premultiplied, the canvas's byte order).
inline void InkWash(dp::Canvas* out, int w, int h, float ppd) {
    *out = dp::Canvas(w, h, out->bgra);
    const float featherL = 0.85f * ppd, featherR = 1.3f * ppd;
    const float featherV = std::min(0.34f * ppd, static_cast<float>(h) * 0.2f);
    const float fray = 1.6f * ppd;  // how far in the ragged end reaches
    std::vector<float> endX(static_cast<size_t>(h)), fibre(static_cast<size_t>(h));
    for (int y = 0; y < h; ++y) {
        const float n = 0.6f * Noise1(static_cast<float>(y) / (0.16f * ppd), 0xA11CEu) +
                        0.4f * Noise1(static_cast<float>(y) / (0.05f * ppd), 0xB0B5u);
        endX[static_cast<size_t>(y)] = static_cast<float>(w) - 2.0f - fray * (0.1f + 0.9f * n);
        fibre[static_cast<size_t>(y)] = 0.84f + 0.16f * Noise1(static_cast<float>(y) / (0.06f * ppd), 0xF1B3u);
    }
    std::vector<float> top(static_cast<size_t>(w)), bottom(static_cast<size_t>(w)), sweep(static_cast<size_t>(w));
    for (int x = 0; x < w; ++x) {
        const float fx = static_cast<float>(x);
        // The stroke thins toward its end (its top comes down and its bottom up a little).
        const float thin = 0.08f * static_cast<float>(h) * Smooth((fx - 0.84f * static_cast<float>(w)) / (0.16f * static_cast<float>(w)));
        top[static_cast<size_t>(x)] = 1.0f + thin + 0.14f * ppd * Noise1(fx / (0.55f * ppd), 0x7A11u);
        bottom[static_cast<size_t>(x)] = 1.0f + thin + 0.12f * ppd * Noise1(fx / (0.5f * ppd), 0xB077u);
        sweep[static_cast<size_t>(x)] = 0.9f + 0.1f * Noise1(fx / (1.6f * ppd), 0x5EEDu);
    }
    for (int y = 0; y < h; ++y) {
        const float fy = static_cast<float>(y);
        const float t = h > 1 ? fy / static_cast<float>(h - 1) : 0.0f;
        const dp::Rgba ink{static_cast<uint8_t>(kInkTop.r + (kInkBottom.r - kInkTop.r) * t),
                           static_cast<uint8_t>(kInkTop.g + (kInkBottom.g - kInkTop.g) * t),
                           static_cast<uint8_t>(kInkTop.b + (kInkBottom.b - kInkTop.b) * t), 255};
        for (int x = 0; x < w; ++x) {
            const float fx = static_cast<float>(x);
            const size_t xi = static_cast<size_t>(x), yi = static_cast<size_t>(y);
            const float a = kInkAlpha * Smooth((fx + 1.0f) / featherL) * Smooth((endX[yi] - fx) / featherR) *
                            Smooth((fy - top[xi]) / featherV) *
                            Smooth((static_cast<float>(h - 1) - bottom[xi] - fy) / featherV) * fibre[yi] * sweep[xi];
            if (a > 0.002f) out->pixels[yi * static_cast<size_t>(w) + xi] = out->Pack(ink, a);
        }
    }
}

// The seal: a vermilion square `s` wide at (x, y), rough-edged and a little mottled, a thin paper
// line inside its edge, the kind's kanji knocked out in paper (or `kanji`, UTF-8: the VR menus'
// pages, game/MenuInk.h).
inline void Seal(dp::Canvas* c, int x, int y, int s, Kind kind, const char* kanji = nullptr) {
    if (s < 8) return;
    const float fs = static_cast<float>(s);
    const float rough = std::max(0.8f, fs * 0.025f);
    const float corner = fs * 0.08f;
    for (int py = -2; py < s + 2; ++py) {
        for (int px = -2; px < s + 2; ++px) {
            const float fx = static_cast<float>(px) + 0.5f, fy = static_cast<float>(py) + 0.5f;
            const float jl = rough * Noise1(fy / 3.0f, 0x51u), jr = rough * Noise1(fy / 3.0f, 0x52u);
            const float jt = rough * Noise1(fx / 3.0f, 0x53u), jb = rough * Noise1(fx / 3.0f, 0x54u);
            float d = std::min(std::min(fx - jl, fs - jr - fx), std::min(fy - jt, fs - jb - fy));
            // The corners a little round.
            const float cx = std::clamp(fx, corner, fs - corner), cy = std::clamp(fy, corner, fs - corner);
            const float r = std::sqrt((fx - cx) * (fx - cx) + (fy - cy) * (fy - cy));
            if (r > 0.0f) d = std::min(d, corner - r);
            const float cover = std::clamp(d + 0.5f, 0.0f, 1.0f);
            if (cover <= 0.0f) continue;
            const float tone = 0.84f + 0.16f * Noise1(fx / 5.0f + 31.0f * Noise1(fy / 7.0f, 0x55u), 0x56u);
            const dp::Rgba red{static_cast<uint8_t>(kSealRed.r * tone), static_cast<uint8_t>(kSealRed.g * tone),
                               static_cast<uint8_t>(kSealRed.b * tone), 255};
            Over(c, x + px, y + py, c->Pack(red, 0.96f), cover);
        }
    }
    // The paper line inside the edge.
    const int inset = std::max(2, s / 11), line = std::max(1, s / 40);
    const uint32_t paper = c->Pack(kPaper, 0.85f);
    for (int k = 0; k < line; ++k) {
        for (int i = inset; i < s - inset; ++i) {
            Over(c, x + i, y + inset + k, paper, 1.0f);
            Over(c, x + i, y + s - inset - 1 - k, paper, 1.0f);
            Over(c, x + inset + k, y + i, paper, 1.0f);
            Over(c, x + s - inset - 1 - k, y + i, paper, 1.0f);
        }
    }
    // The kanji: the face's, else the panels' wide glyphs, else the kind's first letter.
    const std::string letter = kanji && *kanji ? std::string(kanji) : std::string(SealOf(kind));
    size_t at = 0;
    const uint32_t cp = dp::NextLetter(letter, &at);
    const int em = s * 70 / 100;  // WarmSizes draws the seals at this em ahead
    const uint32_t ink = c->Pack(kPaper);
    const FaceGlyphFn fn = FaceSource().load(std::memory_order_acquire);
    const dp::WideGlyph* g = fn ? fn(Face::Seal, cp, em) : nullptr;
    if (!UsableGlyph(g) || g->w <= 0) {
        const dp::WideGlyphFn wide = dp::WideGlyphSource().load(std::memory_order_acquire);
        g = wide ? wide(cp, em * 2 / 3) : nullptr;
    }
    if (UsableGlyph(g) && g->w > 0) {
        OverMask(c, x + (s - g->w) / 2, y + (s - g->h) / 2, *g, ink);
        return;
    }
    const std::string first(1, DefaultTitle(kind)[0]);
    const int sc = std::max(1, (s - 2 * inset - 6) / dp::kGlyphH);
    c->Text(x + (s - dp::kGlyphW * sc) / 2, y + (s - 7 * sc) / 2, first, ink, sc, x + s);
}

// The brush rule from xa to xb under y: pressed at its start, thinning and fading to its end.
inline void Rule(dp::Canvas* c, int xa, int xb, int y, int thick, dp::Rgba colour) {
    const int len = xb - xa;
    if (len < 8) return;
    const uint32_t v = c->Pack(colour);
    for (int x = xa; x < xb; ++x) {
        const float u = static_cast<float>(x - xa) / static_cast<float>(len);
        const float t = static_cast<float>(thick) * (0.55f + 0.45f * Smooth(u / 0.06f)) * (1.0f - 0.7f * Smooth((u - 0.5f) / 0.5f));
        const float fade = 1.0f - 0.9f * Smooth((u - 0.72f) / 0.28f);
        const float cy = static_cast<float>(y) + 0.5f * static_cast<float>(thick) + 0.25f * static_cast<float>(thick) * u;
        for (int py = y - 2; py <= y + thick + 2; ++py) {
            const float cover = std::clamp(0.5f * t + 0.5f - std::fabs(static_cast<float>(py) + 0.5f - cy), 0.0f, 1.0f);
            Over(c, x, py, v, cover * fade);
        }
    }
}

// A brush stroke from (x0, y0) to (x1, y1), `r0` thick (a radius) at its start and `r1` at its end:
// the menu's check mark for a picked row (game/InGameMenuPanel.h).
inline void Brush(dp::Canvas* c, float x0, float y0, float x1, float y1, float r0, float r1, uint32_t v) {
    const float dx = x1 - x0, dy = y1 - y0;
    const float len2 = dx * dx + dy * dy;
    const float most = std::max(r0, r1) + 1.0f;
    const int left = static_cast<int>(std::floor(std::min(x0, x1) - most)), right = static_cast<int>(std::ceil(std::max(x0, x1) + most));
    const int top = static_cast<int>(std::floor(std::min(y0, y1) - most)), bottom = static_cast<int>(std::ceil(std::max(y0, y1) + most));
    for (int py = top; py <= bottom; ++py) {
        for (int px = left; px <= right; ++px) {
            const float fx = static_cast<float>(px) + 0.5f, fy = static_cast<float>(py) + 0.5f;
            const float t = len2 > 0.0f ? std::clamp(((fx - x0) * dx + (fy - y0) * dy) / len2, 0.0f, 1.0f) : 0.0f;
            const float cx = x0 + dx * t, cy = y0 + dy * t;
            const float d = std::sqrt((fx - cx) * (fx - cx) + (fy - cy) * (fy - cy));
            const float r = r0 + (r1 - r0) * t;
            Over(c, px, py, v, std::clamp(r - d + 0.5f, 0.0f, 1.0f));
        }
    }
}

// The meter's diamonds from x, their middle on `midY`: lit ones filled gold, the others a ring.
inline int Meter(dp::Canvas* c, int x, int midY, const std::string& meter, int cap) {
    const int size = PipSize(cap), gap = PipGap(cap);
    const float r = 0.5f * static_cast<float>(size);
    const uint32_t lit = c->Pack(kGold), dim = c->Pack(kGold, 0.55f);
    for (char m : meter) {
        const float cx = static_cast<float>(x) + r, cy = static_cast<float>(midY);
        for (int py = midY - size; py <= midY + size; ++py) {
            for (int px = x - 1; px <= x + size + 1; ++px) {
                const float d = std::fabs(static_cast<float>(px) + 0.5f - cx) + std::fabs(static_cast<float>(py) + 0.5f - cy);
                const float in = std::clamp(r - d + 0.5f, 0.0f, 1.0f);
                if (m == '#') {
                    Over(c, px, py, lit, in);
                } else {
                    const float ring = in * std::clamp(d - (r - 2.2f) + 0.5f, 0.0f, 1.0f);
                    Over(c, px, py, dim, ring);
                }
            }
        }
        x += size + gap;
    }
    return x - gap;
}

// Draws laid-out banners; keeps the ink-wash strokes it made (one per size) so a readout drawn again
// every few hundred ms costs a copy, not the stroke. One thread at a time.
class Painter {
public:
    void Draw(dp::Canvas* c, const Laid& l, const Metrics& m, int x0 = 0, int y0 = 0) {
        const dp::Canvas& wash = Wash(m.width, l.height, m.pxPerDeg, c->bgra);
        for (int y = 0; y < wash.height; ++y) {
            for (int x = 0; x < wash.width; ++x) {
                const uint32_t v = wash.pixels[static_cast<size_t>(y) * static_cast<size_t>(wash.width) + static_cast<size_t>(x)];
                if (v) Over(c, x0 + x, y0 + y, v, 1.0f);
            }
        }
        const bool rows = !l.rows.empty();
        int base = 0, sealY = 0;
        if (rows) {
            base = y0 + m.padTop + l.titleCap;
            const int block = m.titleCap + m.ruleGap + m.ruleThick + m.bodyGap + m.bodyCap;
            sealY = y0 + m.padTop + (block - m.seal) / 2;
        } else {
            base = y0 + (l.height - m.ruleGap - m.ruleThick + l.titleCap) / 2;
            sealY = y0 + (l.height - m.seal) / 2;
        }
        Seal(c, x0 + m.padLeft, sealY, m.seal, l.kind);
        const int right = x0 + m.textRight;
        int x = DrawText(c, x0 + m.textX, base, l.title, Face::Title, l.titleCap, Track(m, l.titleCap), kPaper, right);
        if (!l.meter.empty()) x = Meter(c, x + m.meterGap, base - l.titleCap / 2, l.meter, l.titleCap);
        if (!l.inlineDetail.empty()) DrawText(c, x + m.meterGap, base, l.inlineDetail, Face::Body, m.bodyCap, 0, kDetail, right);
        const int ruleY = base + m.ruleGap;
        const dp::Rgba accent = Danger(l.kind) ? kVermilion : kGold;
        if (!rows) {
            const int end = std::max(x, x0 + m.textX + l.titleWidth) + m.meterGap;
            Rule(c, x0 + m.textX, std::min(end + 2 * m.meterGap, right + m.tail / 2), ruleY, m.ruleThick, accent);
            return;
        }
        Rule(c, x0 + m.textX, right + m.tail / 3, ruleY, m.ruleThick, accent);
        int row = ruleY + m.ruleThick + m.bodyGap + m.bodyCap;
        for (const std::string& r : l.rows) {
            DrawText(c, x0 + m.textX, row, r, Face::Body, m.bodyCap, 0, kDetail, right);
            row += m.rowPitch;
        }
    }

private:
    struct Kept {
        int w = 0, h = 0;
        float ppd = 0.0f;
        bool bgra = false;
        dp::Canvas wash;
    };
    const dp::Canvas& Wash(int w, int h, float ppd, bool bgra) {
        for (const Kept& k : kept_) {
            if (k.w == w && k.h == h && k.ppd == ppd && k.bgra == bgra) return k.wash;
        }
        if (kept_.size() >= 8) kept_.erase(kept_.begin());
        Kept k;
        k.w = w;
        k.h = h;
        k.ppd = ppd;
        k.bgra = bgra;
        k.wash.bgra = bgra;
        InkWash(&k.wash, w, h, ppd);
        kept_.push_back(std::move(k));
        return kept_.back().wash;
    }
    std::vector<Kept> kept_;
};

// One banner, drawn at once (the self-tests, the menu's confirmation).
inline void Draw(dp::Canvas* c, const Laid& l, const Metrics& m, int x0 = 0, int y0 = 0) {
    Painter p;
    p.Draw(c, l, m, x0, y0);
}

// --- Motion ----------------------------------------------------------------------------------------

inline constexpr uint64_t kFadeInMs = 250;
inline constexpr uint64_t kFadeOutMs = 220;   // under a readout's refresh gap (300 of its 600 ms)
inline constexpr float kSlideInDeg = 1.4f;    // it comes in from this far out
inline constexpr float kSlideOutDeg = 0.7f;   // and drifts this far out as it goes
inline constexpr int kAlphaSteps = 12;        // the strip is sent again at each step of its fade

struct Motion {
    float alpha = 1.0f;
    float slideDeg = 0.0f;  // outward (away from the view's middle)
};

// Where a banner `totalMs` long is `shownMs` into its time: in (eased out) over kFadeInMs, out over
// the last kFadeOutMs.
inline Motion MotionAt(uint64_t shownMs, uint64_t totalMs) {
    Motion mo;
    const float t = static_cast<float>(shownMs) / static_cast<float>(kFadeInMs);
    const float in = t >= 1.0f ? 1.0f : 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t);
    const uint64_t left = totalMs > shownMs ? totalMs - shownMs : 0;
    const float out = left >= kFadeOutMs ? 1.0f : Smooth(static_cast<float>(left) / static_cast<float>(kFadeOutMs));
    mo.alpha = in < out ? in : out;
    mo.slideDeg = (1.0f - in) * kSlideInDeg + (1.0f - out) * kSlideOutDeg;
    return mo;
}

inline int AlphaStep(float alpha) {
    const int s = static_cast<int>(alpha * static_cast<float>(kAlphaSteps) + 0.5f);
    return s < 0 ? 0 : s > kAlphaSteps ? kAlphaSteps : s;
}

// `from` at `step` of kAlphaSteps into `to` (the same size): premultiplied, so every byte scales.
inline void Faded(const dp::Canvas& from, dp::Canvas* to, int step) {
    if (to->pixels.size() != from.pixels.size()) *to = dp::Canvas(from.width, from.height, from.bgra);
    const uint32_t k = static_cast<uint32_t>(std::clamp(step, 0, kAlphaSteps)) * 256u / kAlphaSteps;
    for (size_t i = 0; i < from.pixels.size(); ++i) {
        const uint32_t p = from.pixels[i];
        const uint32_t rb = ((p & 0x00FF00FFu) * k >> 8) & 0x00FF00FFu;
        const uint32_t ga = (((p >> 8) & 0x00FF00FFu) * k >> 8) & 0x00FF00FFu;
        to->pixels[i] = rb | (ga << 8);
    }
}

}  // namespace tsv::bannerart
