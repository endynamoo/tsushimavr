#include "debug/WideGlyphs.h"

#include <windows.h>

#include <cstdio>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "common/Log.h"
#include "debug/DebugPanel.h"
#include "game/MenuInk.h"
#include "xr/BannerArt.h"

namespace tsv::debugpanel::wideglyphs {
namespace {

constexpr const wchar_t* kFonts[] = {L"Yu Gothic UI", L"Meiryo UI", L"MS Gothic", L"Segoe UI Symbol", L"Segoe UI"};
constexpr int kMostLine = 128;
constexpr size_t kMostCached = 4096;

std::mutex g_mu;
std::map<uint64_t, std::unique_ptr<WideGlyph>> g_cache;  // nullptr: no font has it
HDC g_dc = nullptr;
int g_made = 0, g_missing = 0;

bool Cjk(uint32_t cp) { return cp >= 0x2E80; }  // kanji, kana, and the symbols (the torii)

// g_mu held. The glyph of `cp` in `font` at `em` pixels, or false (not in that font).
bool Draw(const wchar_t* font, uint32_t cp, int em, int baseline, WideGlyph* out) {
    HFONT f = CreateFontW(-em, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                          CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, font);
    if (!f) return false;
    HGDIOBJ old = SelectObject(g_dc, f);
    bool ok = false;
    WCHAR wc = static_cast<WCHAR>(cp);
    WORD index = 0xFFFF;
    if (GetGlyphIndicesW(g_dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF) {
        MAT2 m = {};
        m.eM11.value = 1;
        m.eM22.value = 1;
        GLYPHMETRICS gm = {};
        const DWORD size = GetGlyphOutlineW(g_dc, cp, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
        if (size != GDI_ERROR) {
            out->advance = gm.gmCellIncX > 0 ? gm.gmCellIncX : static_cast<int>(gm.gmBlackBoxX);
            out->left = gm.gmptGlyphOrigin.x;
            out->top = baseline - gm.gmptGlyphOrigin.y;
            if (size == 0) {  // a blank
                out->w = out->h = 0;
                ok = out->advance > 0;
            } else {
                std::vector<uint8_t> grey(size);
                if (GetGlyphOutlineW(g_dc, cp, GGO_GRAY8_BITMAP, &gm, size, grey.data(), &m) != GDI_ERROR) {
                    const int w = static_cast<int>(gm.gmBlackBoxX), h = static_cast<int>(gm.gmBlackBoxY);
                    const int pitch = (w + 3) & ~3;
                    if (w > 0 && h > 0 && static_cast<size_t>(pitch) * h <= grey.size()) {
                        out->w = w;
                        out->h = h;
                        out->alpha.resize(static_cast<size_t>(w) * h);
                        for (int y = 0; y < h; ++y) {
                            for (int x = 0; x < w; ++x) {
                                const int g = grey[static_cast<size_t>(y) * pitch + x];  // 0..64
                                out->alpha[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(g >= 64 ? 255 : g * 4);
                            }
                        }
                        ok = true;
                    }
                }
            }
        }
    }
    SelectObject(g_dc, old);
    DeleteObject(f);
    return ok;
}

// --- The banners' faces (xr/BannerArt.h FaceSource) ---------------------------------------------
//
// The title: a book serif in bold (Palatino Linotype, a calligrapher's roman, else Georgia, ...);
// the detail: Segoe UI Semibold (the launcher's and the controls guide's letters); the seal: a
// Japanese face in bold (Yu Mincho where it is installed, else Yu Gothic). Each the first one the
// system has (GDI would otherwise put another font in its place without a word).

struct FaceFont {
    const wchar_t* name;
    int weight;
};
constexpr FaceFont kTitleFonts[] = {{L"Palatino Linotype", FW_BOLD}, {L"Georgia", FW_BOLD}, {L"Constantia", FW_BOLD},
                                    {L"Cambria", FW_BOLD},           {L"Times New Roman", FW_BOLD}, {L"Segoe UI", FW_BOLD}};
constexpr FaceFont kBodyFonts[] = {{L"Segoe UI Semibold", FW_NORMAL}, {L"Segoe UI", FW_SEMIBOLD}, {L"Arial", FW_BOLD}};
constexpr FaceFont kSealFonts[] = {{L"Yu Mincho", FW_BOLD}, {L"Yu Gothic", FW_BOLD}, {L"Yu Gothic UI", FW_BOLD},
                                   {L"Meiryo", FW_BOLD},    {L"MS Gothic", FW_NORMAL}};
// A letter the title's or the detail's face lacks (a jutsu's kanji in a menu row, the torii):
// the seal's faces, then the symbols' (the VR menus' rows and lines, game/MenuInk.h).
constexpr FaceFont kSymbolFont = {L"Segoe UI Symbol", FW_NORMAL};

struct FaceState {
    std::vector<const FaceFont*> fonts;  // the ones the system has, in order
    float capRatio = 0.7f;               // the first one's capital H over its em
};
FaceState g_faces[3];
bool g_facesChosen = false;
bool g_symbolThere = false;  // Segoe UI Symbol (g_mu)

HFONT MakeFont(const FaceFont& f, int em) {
    return CreateFontW(-em, 0, 0, 0, f.weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS,
                       CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, f.name);
}

// g_mu held: whether the system has `f` itself (not a stand-in).
bool FontThere(const FaceFont& f) {
    HFONT h = MakeFont(f, 64);
    if (!h) return false;
    HGDIOBJ old = SelectObject(g_dc, h);
    wchar_t got[LF_FACESIZE] = {};
    GetTextFaceW(g_dc, LF_FACESIZE, got);
    SelectObject(g_dc, old);
    DeleteObject(h);
    return _wcsicmp(got, f.name) == 0;
}

// g_mu held: the capital H's height over the em in `f`.
float CapRatio(const FaceFont& f) {
    constexpr int kEm = 256;
    float ratio = 0.7f;
    HFONT h = MakeFont(f, kEm);
    if (!h) return ratio;
    HGDIOBJ old = SelectObject(g_dc, h);
    MAT2 m = {};
    m.eM11.value = 1;
    m.eM22.value = 1;
    GLYPHMETRICS gm = {};
    if (GetGlyphOutlineW(g_dc, L'H', GGO_METRICS, &gm, 0, nullptr, &m) != GDI_ERROR && gm.gmBlackBoxY > 0) {
        ratio = static_cast<float>(gm.gmBlackBoxY) / static_cast<float>(kEm);
    }
    SelectObject(g_dc, old);
    DeleteObject(h);
    return ratio;
}

// g_mu held.
void ChooseFaces() {
    if (g_facesChosen) return;
    if (!g_dc) g_dc = CreateCompatibleDC(nullptr);
    if (!g_dc) return;
    g_facesChosen = true;
    const auto choose = [](FaceState* s, const FaceFont* list, size_t n) {
        for (size_t i = 0; i < n; ++i) {
            if (FontThere(list[i])) s->fonts.push_back(&list[i]);
        }
        if (!s->fonts.empty()) s->capRatio = CapRatio(*s->fonts[0]);
    };
    choose(&g_faces[0], kTitleFonts, std::size(kTitleFonts));
    choose(&g_faces[1], kBodyFonts, std::size(kBodyFonts));
    choose(&g_faces[2], kSealFonts, std::size(kSealFonts));
    g_symbolThere = FontThere(kSymbolFont);
    char names[3][64] = {};
    for (int i = 0; i < 3; ++i) {
        if (g_faces[i].fonts.empty()) {
            std::snprintf(names[i], sizeof(names[i]), "none (the 5x8 font)");
        } else {
            WideCharToMultiByte(CP_UTF8, 0, g_faces[i].fonts[0]->name, -1, names[i], sizeof(names[i]) - 1, nullptr, nullptr);
        }
    }
    Log("banner letters: title %s (capitals %.2f of the em), detail %s (%.2f), seal %s", names[0], g_faces[0].capRatio,
        names[1], g_faces[1].capRatio, names[2]);
}

// g_mu held. The glyph of `cp` in `f` at `em` pixels, its top from the baseline, or false.
bool DrawFace(const FaceFont& f, uint32_t cp, int em, WideGlyph* out) {
    HFONT h = MakeFont(f, em);
    if (!h) return false;
    HGDIOBJ old = SelectObject(g_dc, h);
    bool ok = false;
    WCHAR wc = static_cast<WCHAR>(cp);
    WORD index = 0xFFFF;
    if (GetGlyphIndicesW(g_dc, &wc, 1, &index, GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF) {
        MAT2 m = {};
        m.eM11.value = 1;
        m.eM22.value = 1;
        GLYPHMETRICS gm = {};
        const DWORD size = GetGlyphOutlineW(g_dc, cp, GGO_GRAY8_BITMAP, &gm, 0, nullptr, &m);
        if (size != GDI_ERROR) {
            out->advance = gm.gmCellIncX > 0 ? gm.gmCellIncX : static_cast<int>(gm.gmBlackBoxX);
            out->left = gm.gmptGlyphOrigin.x;
            out->top = -gm.gmptGlyphOrigin.y;
            if (size == 0) {
                out->w = out->h = 0;
                ok = out->advance > 0;
            } else {
                std::vector<uint8_t> grey(size);
                if (GetGlyphOutlineW(g_dc, cp, GGO_GRAY8_BITMAP, &gm, size, grey.data(), &m) != GDI_ERROR) {
                    const int w = static_cast<int>(gm.gmBlackBoxX), gh = static_cast<int>(gm.gmBlackBoxY);
                    const int pitch = (w + 3) & ~3;
                    if (w > 0 && gh > 0 && static_cast<size_t>(pitch) * gh <= grey.size()) {
                        out->w = w;
                        out->h = gh;
                        out->alpha.resize(static_cast<size_t>(w) * gh);
                        for (int y = 0; y < gh; ++y) {
                            for (int x = 0; x < w; ++x) {
                                const int g = grey[static_cast<size_t>(y) * pitch + x];  // 0..64
                                out->alpha[static_cast<size_t>(y) * w + x] = static_cast<uint8_t>(g >= 64 ? 255 : g * 4);
                            }
                        }
                        ok = true;
                    }
                }
            }
        }
    }
    SelectObject(g_dc, old);
    DeleteObject(h);
    return ok;
}

const WideGlyph* FaceGlyph(bannerart::Face face, uint32_t cp, int capPx) {
    const int which = static_cast<int>(face);
    if (cp > 0xFFFF || capPx <= 0 || capPx > 200 || which < 0 || which > 2) return nullptr;
    const uint64_t key = (static_cast<uint64_t>(which + 1) << 40) | (static_cast<uint64_t>(cp) << 16) |
                         static_cast<uint64_t>(capPx);
    std::lock_guard lock(g_mu);
    const auto it = g_cache.find(key);
    if (it != g_cache.end()) return it->second.get();
    if (g_cache.size() >= kMostCached) return nullptr;
    ChooseFaces();
    std::unique_ptr<WideGlyph> g;
    const FaceState& s = g_faces[which];
    const int em = face == bannerart::Face::Seal
                       ? capPx
                       : static_cast<int>(static_cast<float>(capPx) / (s.capRatio > 0.3f ? s.capRatio : 0.7f) + 0.5f);
    for (const FaceFont* f : s.fonts) {
        auto one = std::make_unique<WideGlyph>();
        if (DrawFace(*f, cp, em, one.get())) {
            g = std::move(one);
            break;
        }
    }
    if (!g && face != bannerart::Face::Seal && cp >= 0x80) {
        std::vector<const FaceFont*> more = g_faces[2].fonts;
        if (g_symbolThere) more.push_back(&kSymbolFont);
        for (const FaceFont* f : more) {
            auto one = std::make_unique<WideGlyph>();
            if (DrawFace(*f, cp, em, one.get())) {
                g = std::move(one);
                break;
            }
        }
    }
    const WideGlyph* out = g.get();
    g_cache[key] = std::move(g);
    return out;
}

const WideGlyph* Glyph(uint32_t cp, int lineH) {
    if (cp > 0xFFFF || lineH <= 0 || lineH > kMostLine) return nullptr;
    const uint64_t key = (static_cast<uint64_t>(cp) << 16) | static_cast<uint64_t>(lineH);
    std::lock_guard lock(g_mu);
    const auto it = g_cache.find(key);
    if (it != g_cache.end()) return it->second.get();
    if (g_cache.size() >= kMostCached) return nullptr;
    if (!g_dc) g_dc = CreateCompatibleDC(nullptr);
    std::unique_ptr<WideGlyph> g;
    if (g_dc) {
        // Kanji a half again the line's height (the ASCII font's 8 rows are too few for them);
        // Latin letters (o with its line) as tall as the font's capitals. The baseline is the font's
        // (7 of its 8 rows down).
        const int em = Cjk(cp) ? lineH * 3 / 2 : lineH * 9 / 8;
        const int baseline = Cjk(cp) ? lineH * 7 / 8 + lineH / 4 : lineH * 7 / 8;
        for (const wchar_t* font : kFonts) {
            auto one = std::make_unique<WideGlyph>();
            if (Draw(font, cp, em, baseline, one.get())) {
                g = std::move(one);
                break;
            }
        }
    }
    const WideGlyph* out = g.get();
    if (out) {
        ++g_made;
    } else if (g_missing++ < 8) {
        Log("panel letters: U+%04X has no glyph in the system's fonts: drawn as '?'", cp);
    }
    g_cache[key] = std::move(g);
    return out;
}

}  // namespace

void WarmBannerLetters() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::thread([] {
            const ULONGLONG start = GetTickCount64();
            int made = 0;
            std::vector<bannerart::WarmSize> sizes = bannerart::WarmSizes();
            for (const bannerart::WarmSize& w : menuink::WarmSizes()) sizes.push_back(w);  // the VR menus'
            for (const bannerart::WarmSize& w : sizes) {
                if (w.face == bannerart::Face::Seal) {
                    for (int k = 0; k < bannerart::kKinds; ++k) {
                        const std::string kanji = bannerart::SealOf(static_cast<bannerart::Kind>(k));
                        size_t at = 0;
                        made += FaceGlyph(w.face, NextLetter(kanji, &at), w.px) != nullptr;
                    }
                    for (const char* page : {"War", "Samurai", "Inventory", "Equipment", "Jutsu", "Settings", "Training",
                                             "Paused", "Home", "Load", "New", "Quit", "Busy", "Talk"}) {
                        const std::string kanji = menuink::SealOfPage(page);
                        size_t at = 0;
                        made += FaceGlyph(w.face, NextLetter(kanji, &at), w.px) != nullptr;
                    }
                    continue;
                }
                for (uint32_t cp = 32; cp < 127; ++cp) made += FaceGlyph(w.face, cp, w.px) != nullptr;
                made += FaceGlyph(w.face, 0xB7, w.px) != nullptr;  // the middle dot
            }
            Log("banner letters: %d drawn ahead in %llu ms (off the XR thread)", made,
                static_cast<unsigned long long>(GetTickCount64() - start));
        }).detach();
    });
}

void Install() {
    static std::once_flag once;
    std::call_once(once, [] {
        WideGlyphSource().store(&Glyph, std::memory_order_release);
        bannerart::FaceSource().store(&FaceGlyph, std::memory_order_release);
        Log("panel letters: past ASCII from the system's fonts (Yu Gothic UI, Meiryo UI, MS Gothic, Segoe UI Symbol)");
        std::lock_guard lock(g_mu);
        ChooseFaces();
    });
}

}  // namespace tsv::debugpanel::wideglyphs
