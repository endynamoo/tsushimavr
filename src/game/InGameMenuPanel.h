#pragma once

// The in-game VR menu's picture (InGameMenu.h): drawn on the CPU with the debug panel's canvas
// and font, in the VR main menu's colours (VrMainMenuPanel.h), into the same panel swapchain
// (xr/MenuPanelLayer.cpp). Its place, the lasers' hits and the quads are the main menu's.
//
// No Windows, D3D or OpenXR code: tested by in_game_menu_selftest.

#include <cmath>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/VrMainMenuPanel.h"
#include "xr/BannerArt.h"

namespace tsv::ingamemenu {

namespace dp = tsv::debugpanel;
namespace vm = tsv::vrmainmenu;

// The map dots' colours (MapDot::kind): occupied, clearing, freed, raided, lost.
inline constexpr dp::Rgba kDotColours[5] = {
    {200, 40, 30, 255}, {235, 150, 40, 255}, {90, 200, 90, 255}, {250, 230, 60, 255}, {120, 60, 140, 255}};

inline void DrawMap(dp::Canvas* c, const std::vector<MapDot>& dots) {
    c->Fill(kMapX0, kMapY0, kMapX1, kMapY1, c->Pack(vm::kRowGrey));
    vm::Frame(c, kMapX0, kMapY0, kMapX1, kMapY1, c->Pack(vm::kEdge), 2);
    const int pad = 10, w = kMapX1 - kMapX0 - 2 * pad, h = kMapY1 - kMapY0 - 2 * pad;
    for (int pass = 0; pass < 2; ++pass) {  // the small ones first, settlements on top
        for (const MapDot& d : dots) {
            if (d.big != (pass == 1)) continue;
            const float u = d.u < 0.0f ? 0.0f : d.u > 1.0f ? 1.0f : d.u;
            const float v = d.v < 0.0f ? 0.0f : d.v > 1.0f ? 1.0f : d.v;
            const int x = kMapX0 + pad + static_cast<int>(u * static_cast<float>(w));
            const int y = kMapY0 + pad + static_cast<int>(v * static_cast<float>(h));
            const int k = d.kind >= 0 && d.kind < 5 ? d.kind : 0;
            if (d.you) continue;  // drawn last, over everything
            if (d.big) vm::Dot(c, x, y, 7, c->Pack(vm::kPaper));
            vm::Dot(c, x, y, d.big ? 5 : 3, c->Pack(kDotColours[k]));
        }
    }
    // North is up (WarTable.h Dots, docs/WAR-TABLE.md): an "N" over the box's top edge.
    const int mid = (kMapX0 + kMapX1) / 2;
    c->Text(mid - dp::kCellW, kMapY0 - 22, "N", c->Pack(vm::kPaper), 2, kMapX1);
    // You are here: a white ring, and a line where the head looks.
    for (const MapDot& d : dots) {
        if (!d.you) continue;
        const float u = d.u < 0.0f ? 0.0f : d.u > 1.0f ? 1.0f : d.u;
        const float v = d.v < 0.0f ? 0.0f : d.v > 1.0f ? 1.0f : d.v;
        const int x = kMapX0 + pad + static_cast<int>(u * static_cast<float>(w));
        const int y = kMapY0 + pad + static_cast<int>(v * static_cast<float>(h));
        if (d.facing) {
            const int tx = x + static_cast<int>(18.0f * std::cos(d.yaw));
            const int ty = y - static_cast<int>(18.0f * std::sin(d.yaw));
            for (int ox = -1; ox <= 1; ++ox) c->LineTo(x + ox, y - 1, tx + ox, ty - 1, c->Pack(vm::kPaper), 3);
        }
        vm::Dot(c, x, y, 8, c->Pack(vm::kPaper));
        vm::Dot(c, x, y, 5, c->Pack(vm::kBack));
        vm::Dot(c, x, y, 3, c->Pack(vm::kPaper));
    }
}

// `text` as it fits `width` pixels at `scale` (each letter kCellW * scale, a letter past ASCII
// counted as one): whole when it fits, else cut at a letter with ".." at its end, so a line too long
// shows it is cut (Canvas::Text stops at its maxX without a sign, mid-word).
inline std::string FitText(const std::string& text, int scale, int width) {
    const int cell = dp::kCellW * (scale > 0 ? scale : 1);
    // The last letter needs only its glyph, not the column after it.
    const int room = (width - dp::kGlyphW * (scale > 0 ? scale : 1)) / cell + 1;
    if (room <= 0) return std::string();
    int letters = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) ++letters;
    }
    if (letters <= room) return text;
    const int keep = room > 2 ? room - 2 : 0;
    std::string out;
    int count = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const bool starts = (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80;
        if (starts && count == keep) break;
        if (starts) ++count;
        out += text[i];
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "..";
}

// --- A picked row and the confirmation (the owner, 2026-12-16: "I didn't see a real good visual
// feedback that a Tale was selected") ------------------------------------------------------------

// A chosen row (PageRow::chosen): a warmer red than a plain row, a gold bar at its left.
inline constexpr dp::Rgba kRowChosen{120, 34, 22, 245};
inline constexpr int kChosenBar = 8;

// The tag at a chosen row's right ("TRACKED"): its width at scale 2, the pill round it.
inline int TagWidth(const std::string& tag) {
    return tag.empty() ? 0 : static_cast<int>(tag.size()) * dp::kCellW * 2 - 2 + 2 * 12;
}

inline std::string UpperAscii(const std::string& s) {
    std::string out = s;
    for (char& c : out) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
    return out;
}

// The check in a chosen row's box: one brush stroke down, then a longer one up.
inline void CheckMark(dp::Canvas* c, int bx, int by, int box, uint32_t v) {
    const float b = static_cast<float>(box);
    const float x = static_cast<float>(bx), y = static_cast<float>(by);
    bannerart::Brush(c, x + 0.20f * b, y + 0.52f * b, x + 0.42f * b, y + 0.76f * b, 2.6f, 3.4f, v);
    bannerart::Brush(c, x + 0.42f * b, y + 0.76f * b, x + 0.84f * b, y + 0.20f * b, 3.4f, 1.6f, v);
}

// The confirmation at the panel's foot, right of Back: the banners' ink look (xr/BannerArt.h) at
// the panel's own size (960 pixels over its 44 degrees: 22 a degree), at most two rows of detail.
inline constexpr int kToastX = 340;
inline constexpr int kToastW = 580;
inline constexpr int kToastBottom = 624;
inline constexpr int kToastRows = 2;
inline constexpr uint64_t kToastMs = 3000;
inline bannerart::Metrics ToastMetrics() { return bannerart::MetricsFor(bannerart::kMenuPxPerDeg, kToastW); }

// The confirmation's picture for `text` (drawn once when it is set; Draw lays it over the panel).
inline void ToastArt(dp::Canvas* out, const std::string& text, bool bgra) {
    const bannerart::Metrics tm = ToastMetrics();
    bannerart::Laid l = bannerart::Lay(text, bannerart::Kind::Auto, tm);
    if (static_cast<int>(l.rows.size()) > kToastRows) {
        l.rows.resize(kToastRows);
        const bannerart::Measure body = [&](const std::string& s) {
            return bannerart::TextWidth(bannerart::Face::Body, s, tm.bodyCap, 0);
        };
        l.rows.back() = bannerart::CutToWidth(l.rows.back(), tm.textRight - tm.textX, body);
        l.height = bannerart::HeightPx(tm, kToastRows);
    }
    *out = dp::Canvas(kToastW, l.height, bgra);
    bannerart::Draw(out, l, tm);
}

inline std::string Label(const Button& b, const Machine& m) {
    switch (b.item) {
        case Item::Resume: return "Resume";
        case Item::GameMenu: return "Game menu";
        case Item::Map: return "Map";
        case Item::Quit: return "Quit game";
        case Item::Back: return "Back";
        case Item::Yes: return "Yes, quit";
        case Item::No: return "No";
        case Item::OpenPage:
            return b.index >= 0 && b.index < static_cast<int>(m.pages().size()) ? m.pages()[static_cast<size_t>(b.index)]
                                                                                : "?";
        case Item::Row: {
            const auto& rows = m.content().rows;
            return b.index >= 0 && b.index < static_cast<int>(rows.size()) ? rows[static_cast<size_t>(b.index)].label
                                                                            : "?";
        }
        default: return "";
    }
}

inline std::string Title(const Machine& m) {
    switch (m.page()) {
        case Page::Main: return "Paused";
        case Page::ConfirmQuit: return "Quit game";
        case Page::Added:
            if (!m.content().title.empty()) return m.content().title;
            return m.added() >= 0 && m.added() < static_cast<int>(m.pages().size())
                       ? m.pages()[static_cast<size_t>(m.added())]
                       : "?";
    }
    return "";
}

// The whole panel. `paused`: the game's time is stopped (the first page says so). `toast`: the
// confirmation's picture (ToastArt), shown while the machine has one.
inline void Draw(dp::Canvas* c, const Machine& m, const Hand hands[2], bool paused, const dp::Canvas* toast = nullptr) {
    c->Fill(0, 0, c->width, c->height, c->Pack(vm::kBack));
    vm::Frame(c, 0, 0, c->width, c->height, c->Pack(vm::kEdge), 3);
    const Page page = m.page();
    c->Text(40, 28, Title(m), c->Pack(vm::kPaper), 5, c->width - 40);
    const std::vector<Button> buttons = m.Buttons();
    for (size_t i = 0; i < buttons.size(); ++i) {
        const Button& b = buttons[i];
        const bool lit = b.enabled && (static_cast<int>(i) == m.focus() || static_cast<int>(i) == m.hover(0) ||
                                       static_cast<int>(i) == m.hover(1));
        const uint32_t text = c->Pack(b.enabled ? vm::kPaper : vm::kDim);
        const PageRow* row = b.item == Item::Row && b.index >= 0 && b.index < static_cast<int>(m.content().rows.size())
                                 ? &m.content().rows[static_cast<size_t>(b.index)]
                                 : nullptr;
        const bool chosen = row && row->chosen && b.enabled;
        c->Fill(b.x0, b.y0, b.x1, b.y1,
                c->Pack(!b.enabled ? vm::kRowGrey : lit ? vm::kRowLit : chosen ? kRowChosen : vm::kRow));
        if (lit) vm::Frame(c, b.x0, b.y0, b.x1, b.y1, c->Pack(vm::kPaper), 3);
        else if (chosen) vm::Frame(c, b.x0, b.y0, b.x1, b.y1, c->Pack(vm::kNote), 2);
        if (chosen) c->Fill(b.x0, b.y0, b.x0 + kChosenBar, b.y1, c->Pack(vm::kNote));
        int x = b.x0 + 20;
        int right = b.x1 - 10;
        if (row) {
            if (row->toggle) {
                const int box = 36, bx = b.x0 + 12 + (chosen ? kChosenBar : 0), by = b.y0 + (b.y1 - b.y0 - box) / 2;
                vm::Frame(c, bx, by, bx + box, by + box, c->Pack(lit ? vm::kPaper : chosen ? vm::kNote : vm::kEdge), 4);
                if (chosen) CheckMark(c, bx, by, box, c->Pack(vm::kPaper));
                else if (row->ticked) c->Fill(bx + 9, by + 9, bx + box - 9, by + box - 9, c->Pack(vm::kNote));
                x = bx + box + 16;
            }
            if (chosen && !row->tag.empty()) {
                // The tag: gold capitals in a dark pill with a gold edge, at the row's right.
                const std::string tag = UpperAscii(row->tag);
                const int tw = TagWidth(tag), th = 30;
                const int tx = b.x1 - 12 - tw, ty = b.y0 + (b.y1 - b.y0 - th) / 2;
                c->Fill(tx, ty, tx + tw, ty + th, c->Pack(vm::kBack));
                vm::Frame(c, tx, ty, tx + tw, ty + th, c->Pack(vm::kNote), 2);
                c->Text(tx + 12, ty + (th - dp::kGlyphH * 2) / 2 + 1, tag, c->Pack(vm::kNote), 2, tx + tw - 4);
                right = tx - 12;
            }
        }
        const std::string label = Label(b, m);
        if (b.item == Item::Resume) {
            c->Text(x, b.y0 + 14, label, text, 4, b.x1 - 10);
            c->Text(x, b.y0 + 62, paused ? "The game is paused." : "The game's controls are held.",
                    c->Pack(vm::kNote), 2, b.x1 - 10);
            continue;
        }
        int scale = b.item == Item::Row ? 3 : 4;
        // A label too long for its button at that size goes down a size (the side column's rows, the
        // tight and two-column rows), and at 2 is cut with ".." (FitText).
        while (scale > 2 && FitText(label, scale, right - x) != label) --scale;
        const int h = dp::kGlyphH * scale;
        c->Text(x, b.y0 + (b.y1 - b.y0 - h) / 2, FitText(label, scale, right - x), text, scale, right);
    }
    if (page == Page::Main) {
        c->Text(40, 372, "Game menu: the game's own pause menu (skills, map,", c->Pack(vm::kDim), 2, 600);
        c->Text(40, 398, "options); the menu button closes it again.", c->Pack(vm::kDim), 2, 600);
        c->Text(40, 572, "Menu button or B: back to the game", c->Pack(vm::kDim), 2, 600);
    }
    if (page == Page::Added) {
        const auto& lines = m.content().lines;
        const bool map = !m.content().dots.empty();
        if (map) DrawMap(c, m.content().dots);
        const bool left = map || m.content().side;  // the lines kept left of the map or the rows
        const size_t shown = lines.size() < static_cast<size_t>(kMaxLines) ? lines.size() : kMaxLines;
        const int right = left ? kMapX0 - 16 : c->width - 40;
        for (size_t i = 0; i < shown; ++i) {
            c->Text(40, 96 + static_cast<int>(i) * kLineH, FitText(lines[i], 2, right - 40), c->Pack(vm::kPaper), 2,
                    right);
        }
    }
    if (page == Page::ConfirmQuit) {
        c->Text(40, 120, "Close the game?", c->Pack(vm::kPaper), 3, c->width - 40);
        c->Text(40, 180, "Anything since the game's last save is lost.", c->Pack(vm::kDim), 2, c->width - 40);
        c->Text(40, 206, "B goes back.", c->Pack(vm::kDim), 2, c->width - 40);
    }
    const bool toastUp = toast && !m.toast().empty() && toast->width > 0 && toast->height > 0;
    if (toastUp) {
        const int ty = kToastBottom - toast->height;
        for (int y = 0; y < toast->height; ++y) {
            for (int x = 0; x < toast->width; ++x) {
                const uint32_t v = toast->pixels[static_cast<size_t>(y) * static_cast<size_t>(toast->width) + static_cast<size_t>(x)];
                if (v) bannerart::Over(c, kToastX + x, ty + y, v, 1.0f);
            }
        }
    }
    if (!m.status().empty() && !toastUp) {
        const int y = page == Page::Main ? 440 : 506;
        const bool narrow = page == Page::Main || (page == Page::Added && m.content().side);
        const int right = narrow ? 600 : c->width - 40;
        c->Text(40, y, FitText(m.status(), 2, right - 40), c->Pack(vm::kNote), 2, right);
    }
    for (int h = 0; h < 2; ++h) {
        if (!hands[h].onPanel) continue;
        const int px = static_cast<int>(hands[h].u * static_cast<float>(c->width));
        const int py = static_cast<int>(hands[h].v * static_cast<float>(c->height));
        vm::Dot(c, px, py, 9, c->Pack(vm::kEdge));
        vm::Dot(c, px, py, 6, c->Pack(vm::kDot));
    }
}

}  // namespace tsv::ingamemenu
