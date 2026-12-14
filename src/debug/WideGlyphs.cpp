#include "debug/WideGlyphs.h"

#include <windows.h>

#include <map>
#include <memory>
#include <mutex>

#include "common/Log.h"
#include "debug/DebugPanel.h"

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

void Install() {
    static std::once_flag once;
    std::call_once(once, [] {
        WideGlyphSource().store(&Glyph, std::memory_order_release);
        Log("panel letters: past ASCII from the system's fonts (Yu Gothic UI, Meiryo UI, MS Gothic, Segoe UI Symbol)");
    });
}

}  // namespace tsv::debugpanel::wideglyphs
