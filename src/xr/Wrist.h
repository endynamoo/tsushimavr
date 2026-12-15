#pragma once

// R7 of the VR UI rework (docs/VR-UI-REWORK.md, vr_ui.txt `wrist`): the left wrist's picture,
// health and Resolve, drawn on the CPU with the debug panel's canvas and font in the shared panel
// look (debug/DebugPanel.h style). xr/WristLayer.cpp copies it into its quad's swapchain; the
// placement and the glance are xr/VrUi.h's. Pure: vr_ui_selftest draws it.

#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "xr/VrUi.h"

namespace tsv::wrist {

namespace dp = tsv::debugpanel;

// The picture: 320 x 128 for a panel 10 x 4 cm, two rows (the label at scale 3: 24 pixels,
// 7.5 mm: about 1.1 degrees at a reading distance of 40 cm).
inline constexpr int kWidth = 320;
inline constexpr int kHeight = 128;
inline constexpr int kLabelScale = 3;
inline constexpr int kRowY[2] = {14, 72};
inline constexpr int kBarX = 150;
inline constexpr int kBarW = kWidth - kBarX - 14;
inline constexpr int kBarH = 22;

inline constexpr dp::Rgba kHealth{200, 40, 32, 255};
inline constexpr dp::Rgba kHealthLow{240, 90, 40, 255};
inline constexpr dp::Rgba kEmpty{60, 30, 28, 220};

// Health's bar and Resolve's pips; a row whose value is not read says so ("--").
inline void Draw(dp::Canvas* c, const vrui::Vitals& v) {
    namespace st = dp::style;
    c->Fill(0, 0, c->width, c->height, c->Pack(st::kBack));
    const uint32_t edge = c->Pack(st::kEdge);
    const int e = st::kEdgePx;
    c->Fill(0, 0, c->width, e, edge);
    c->Fill(0, c->height - e, c->width, c->height, edge);
    c->Fill(0, 0, e, c->height, edge);
    c->Fill(c->width - e, 0, c->width, c->height, edge);
    const uint32_t ink = c->Pack(st::kPaper);
    const uint32_t empty = c->Pack(kEmpty);
    const int glyph = dp::kGlyphH * kLabelScale;
    // Health.
    const int y0 = kRowY[0];
    c->Text(14, y0 + (40 - glyph) / 2, v.downed ? "DOWN" : "HEALTH", ink, kLabelScale, kBarX - 6);
    c->Fill(kBarX, y0 + (40 - kBarH) / 2, kBarX + kBarW, y0 + (40 + kBarH) / 2, empty);
    if (v.healthRead) {
        const float share = vrui::HealthShare(v);
        const int w = static_cast<int>(share * kBarW + 0.5f);
        c->Fill(kBarX, y0 + (40 - kBarH) / 2, kBarX + w, y0 + (40 + kBarH) / 2,
                c->Pack(share < 0.3f ? kHealthLow : kHealth));
    } else {
        c->Text(kBarX + 8, y0 + (40 - glyph) / 2, "--", ink, kLabelScale, kBarX + kBarW);
    }
    // Resolve: a pip each, the part of one filled in part.
    const int y1 = kRowY[1];
    c->Text(14, y1 + (40 - glyph) / 2, "RESOLVE", ink, kLabelScale, kBarX - 6);
    if (v.resolveRead) {
        const int n = vrui::ResolvePips(v);
        const int gap = 4;
        const int w = (kBarW - (n - 1) * gap) / n;
        const uint32_t full = c->Pack(st::kNote);
        for (int i = 0; i < n; ++i) {
            const int x = kBarX + i * (w + gap);
            const int top = y1 + (40 - kBarH) / 2, bottom = y1 + (40 + kBarH) / 2;
            c->Fill(x, top, x + w, bottom, empty);
            float part = v.resolve - static_cast<float>(i);
            part = part < 0.0f ? 0.0f : (part > 1.0f ? 1.0f : part);
            if (part > 0.0f) c->Fill(x, top, x + static_cast<int>(part * w + 0.5f), bottom, full);
        }
    } else {
        c->Text(kBarX + 8, y1 + (40 - glyph) / 2, "--", ink, kLabelScale, kBarX + kBarW);
    }
}

// One line for the log.
inline std::string Describe(const vrui::Vitals& v) {
    char line[160];
    std::snprintf(line, sizeof(line), "health %s%.0f%% (%.1f of the most seen %.1f)%s, Resolve %s%.1f (%d pips)",
                  v.healthRead ? "" : "not read, ", 100.0f * vrui::HealthShare(v), v.health, v.most,
                  v.downed ? ", downed" : "", v.resolveRead ? "" : "not read, ", v.resolve, vrui::ResolvePips(v));
    return line;
}

}  // namespace tsv::wrist
