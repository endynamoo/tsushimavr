#pragma once

// The in-game VR menu's picture (InGameMenu.h): drawn on the CPU with the debug panel's canvas
// and font, in the VR main menu's colours (VrMainMenuPanel.h), into the same panel swapchain
// (xr/MenuPanelLayer.cpp). Its place, the lasers' hits and the quads are the main menu's.
//
// No Windows, D3D or OpenXR code: tested by in_game_menu_selftest.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "game/InGameMenu.h"
#include "game/MenuArt.h"
#include "game/MenuInk.h"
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
        case Item::GameMenu: return "Game";
        case Item::Map: return "Map";
        case Item::Quit: return "Quit";
        case Item::Back: return m.OnHidden() ? "Leave" : "Back";
        case Item::Yes: return "Yes";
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

// The whole panel as it was before the ink look (vr_ui.txt `style shared` or `style old`).
// `paused`: the game's time is stopped (the first page says so). `toast`: the confirmation's
// picture (ToastArt), shown while the machine has one.
inline void DrawOld(dp::Canvas* c, const Machine& m, const Hand hands[2], bool paused, const dp::Canvas* toast = nullptr) {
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
        c->Text(40, 372, "Game: the game's own pause menu (skills, map,", c->Pack(vm::kDim), 2, 600);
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
        const std::vector<std::string>& speech = m.content().speech;
        int linesTop = 96;
        for (size_t i = 0; i < speech.size() && i < kSpeechRows; ++i, linesTop += kLineH) {
            c->Text(40, linesTop, FitText(speech[i], 2, right - 40), c->Pack(vm::kNote), 2, right);
        }
        if (SideNotesFit(m.content())) {
            c->Text(kSideX0, kSideNotesTop, m.content().sideTitle, c->Pack(vm::kNote), 3, kSideX1);
            const auto& notes = m.content().sideNotes;
            for (size_t i = 0; i < notes.size() && i < kSideNotesMost; ++i) {
                c->Text(kSideX0, kSideNotesTop + kSideNoteTitleH + static_cast<int>(i) * kSideNoteH, notes[i].text,
                        c->Pack(vm::kPaper), 2, kSideX1);
            }
        }
        for (size_t i = 0; i < shown; ++i) {
            c->Text(40, linesTop + static_cast<int>(i) * kLineH, FitText(lines[i], 2, right - 40), c->Pack(vm::kPaper), 2,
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

// --- The ink look (game/MenuInk.h; the owner, 2026-12-16: "The entire VR menu needs the same
// makeover as our banners") ----------------------------------------------------------------------

namespace mi = tsv::menuink;

// The page's seal: its name (the added page's), the first page's "Paused", the quit question's.
inline std::string SealName(const Machine& m) {
    switch (m.page()) {
        case Page::Main: return "Paused";
        case Page::ConfirmQuit: return "Quit";
        case Page::Added:
            return m.added() >= 0 && m.added() < static_cast<int>(m.pages().size()) ? m.pages()[static_cast<size_t>(m.added())]
                                                                                    : std::string();
    }
    return std::string();
}

// What the picture shows but the pointers' dots: its key (menuink::Painter keeps the picture
// until it changes).
inline uint64_t StateKey(const Machine& m, bool paused, const dp::Canvas* toast) {
    mi::Key k;
    k.Add(static_cast<int64_t>(m.page())).Add(static_cast<int64_t>(m.added())).Add(static_cast<int64_t>(paused));
    k.Add(static_cast<int64_t>(m.focus())).Add(static_cast<int64_t>(m.hover(0))).Add(static_cast<int64_t>(m.hover(1)));
    for (const std::string& p : m.pages()) k.Add(p);
    const PageContent& c = m.content();
    k.Add(c.title).Add(static_cast<int64_t>(c.side));
    for (const std::string& l : c.lines) k.Add(l);
    k.Add(c.sideTitle);
    for (const SideNote& n : c.sideNotes) k.Add(n.icon).Add(n.text).Add(static_cast<int64_t>(n.tone));
    k.Add(static_cast<int64_t>(c.speech.size()));
    for (const std::string& l : c.speech) k.Add(l);
    k.Add(c.art).Add(static_cast<int64_t>(c.artFrame)).Add(c.artCaption).Add(c.artNote);
    for (const std::string& l : c.lineIcons) k.Add(l);
    for (const ArtTile& t : c.tiles) k.Add(t.icon).Add(static_cast<int64_t>(t.frame) * 2 + (t.dim ? 1 : 0));
    k.Add(static_cast<int64_t>(c.hero) | static_cast<int64_t>(c.gridModels) << 1).Add(c.artSub);
    k.Add(static_cast<int64_t>(c.heroSize));
    for (const GridCell& g : c.grid) {
        k.Add(g.icon).Add(g.caption).Add(g.badge).Add(g.row).Add(g.detail).Add(g.mesh);
        k.Add(static_cast<int64_t>(g.frame) * 4 + (g.dim ? 1 : 0) + static_cast<int64_t>(g.line) * 16);
    }
    for (const PageRow& r : c.rows) {
        k.Add(r.id).Add(r.label).Add(r.tag).Add(r.icon).Add(r.badge);
        k.Add(static_cast<int64_t>(r.enabled) | static_cast<int64_t>(r.toggle) << 1 | static_cast<int64_t>(r.ticked) << 2 |
              static_cast<int64_t>(r.chosen) << 3);
    }
    for (const MapDot& d : c.dots) {
        k.Add(d.u).Add(d.v).Add(d.yaw).Add(static_cast<int64_t>(d.kind)).Add(
            static_cast<int64_t>(d.big) | static_cast<int64_t>(d.you) << 1 | static_cast<int64_t>(d.facing) << 2);
    }
    k.Add(m.status()).Add(m.toast());
    k.Add(static_cast<int64_t>(reinterpret_cast<uintptr_t>(toast))).Add(static_cast<int64_t>(toast ? toast->height : 0));
    return k.value();
}

// The war table's map in the ink look: a darker ink box with a gold hairline, the dots as before.
inline void DrawMapInk(dp::Canvas* c, const std::vector<MapDot>& dots) {
    const uint32_t box = c->Pack(mi::kInkBottom, 0.9f);
    for (int y = kMapY0; y < kMapY1; ++y) {
        for (int x = kMapX0; x < kMapX1; ++x) bannerart::Over(c, x, y, box, 1.0f);
    }
    const uint32_t gold = c->Pack(mi::kGold, 0.7f);
    for (int x = kMapX0; x < kMapX1; ++x) {
        bannerart::Over(c, x, kMapY0, gold, 1.0f);
        bannerart::Over(c, x, kMapY1 - 1, gold, 1.0f);
    }
    for (int y = kMapY0 + 1; y < kMapY1 - 1; ++y) {
        bannerart::Over(c, kMapX0, y, gold, 1.0f);
        bannerart::Over(c, kMapX1 - 1, y, gold, 1.0f);
    }
    // The dots and the ring at the old map's places (DrawMap), settlements over the small ones.
    const std::vector<MapDot>& shifted = dots;
    const int pad = 10, w = kMapX1 - kMapX0 - 2 * pad, h = kMapY1 - kMapY0 - 2 * pad;
    for (int pass = 0; pass < 2; ++pass) {
        for (const MapDot& d : shifted) {
            if (d.you || d.big != (pass == 1)) continue;
            const float u = d.u < 0.0f ? 0.0f : d.u > 1.0f ? 1.0f : d.u;
            const float v = d.v < 0.0f ? 0.0f : d.v > 1.0f ? 1.0f : d.v;
            const int x = kMapX0 + pad + static_cast<int>(u * static_cast<float>(w));
            const int y = kMapY0 + pad + static_cast<int>(v * static_cast<float>(h));
            const int k = d.kind >= 0 && d.kind < 5 ? d.kind : 0;
            if (d.big) vm::Dot(c, x, y, 7, c->Pack(mi::kPaper));
            vm::Dot(c, x, y, d.big ? 5 : 3, c->Pack(kDotColours[k]));
        }
    }
    const int mid = (kMapX0 + kMapX1) / 2;
    bannerart::DrawText(c, mid - 7, kMapY0 - 6, "N", mi::Face::Title, 16, 0, mi::kPaper, kMapX1);
    for (const MapDot& d : shifted) {
        if (!d.you) continue;
        const float u = d.u < 0.0f ? 0.0f : d.u > 1.0f ? 1.0f : d.u;
        const float v = d.v < 0.0f ? 0.0f : d.v > 1.0f ? 1.0f : d.v;
        const int x = kMapX0 + pad + static_cast<int>(u * static_cast<float>(w));
        const int y = kMapY0 + pad + static_cast<int>(v * static_cast<float>(h));
        if (d.facing) {
            const int tx = x + static_cast<int>(18.0f * std::cos(d.yaw));
            const int ty = y - static_cast<int>(18.0f * std::sin(d.yaw));
            for (int ox = -1; ox <= 1; ++ox) c->LineTo(x + ox, y - 1, tx + ox, ty - 1, c->Pack(mi::kPaper), 3);
        }
        vm::Dot(c, x, y, 8, c->Pack(mi::kPaper));
        vm::Dot(c, x, y, 5, c->Pack(mi::kInkBottom));
        vm::Dot(c, x, y, 3, c->Pack(mi::kPaper));
    }
}

// --- The art (game/MenuArt.h; the owner, 2026-12-18: "We need artwork in our VR menu in game for
// everything cause it's too much text and We need images to make it feel more complete") -------------

namespace ma = tsv::menuart;

// The header's painting: right of the title, standing on the gold rule.
inline constexpr int kHeaderArtRight = 930;
// The first page's painting under Map (the hint lines it replaced are one line now).
inline constexpr int kSceneX = 40, kSceneY = 382;
// A plate (PageContent::art) on a side page: under the lines, above Back (540) or the status (506).
inline constexpr int kPlateMost = 96, kPlateLeast = 56;
inline constexpr dp::Rgba kSideBad{238, 128, 104, 255};  // a side note that is bad news
inline constexpr int kLineIcon = 24;  // a line's picture
inline constexpr int kTileMost = 64, kTileLeast = 40;  // a strip's tiles
inline constexpr int kLineIconGap = 8;

// The picture a button shows ("" none): the first page's own, a page's, a row's (its own or by its id).
inline std::string ButtonIcon(const Button& b, const Machine& m) {
    switch (b.item) {
        case Item::Resume: return ma::kResumeIcon;
        case Item::GameMenu: return ma::kGameIcon;
        case Item::Map: return ma::kMapIcon;
        case Item::Quit: return ma::kQuitIcon;
        case Item::Back: return m.OnHidden() ? "leave" : "previous";
        case Item::No: return "previous";
        case Item::Yes: return "done";
        case Item::OpenPage:
            return b.index >= 0 && b.index < static_cast<int>(m.pages().size())
                       ? ma::PageIcon(m.pages()[static_cast<size_t>(b.index)])
                       : std::string();
        case Item::Row: {
            const auto& rows = m.content().rows;
            if (b.index < 0 || b.index >= static_cast<int>(rows.size())) return "";
            const PageRow& r = rows[static_cast<size_t>(b.index)];
            return !r.icon.empty() ? r.icon : ma::RowIcon(r.id, r.label);
        }
        default: return "";
    }
}

// The picture of line `i` ("" none): the page's own for it, else by its first words.
inline std::string LineArt(const PageContent& c, size_t i) {
    if (i < c.lineIcons.size() && !c.lineIcons[i].empty()) return c.lineIcons[i];
    return i < c.lines.size() ? ma::LineIcon(c.lines[i]) : std::string();
}

// Where a side page's plate goes, under lines ending at `linesEnd`: its top and size (size 0: no room).
inline void PlateBox(int linesEnd, bool status, int* top, int* size) {
    const int bottom = status ? 498 : 530;
    int s = std::min(kPlateMost, bottom - linesEnd);
    if (s < kPlateLeast) s = 0;
    *size = s;
    *top = s ? bottom - s : 0;
}
inline void PlateBox(const PageContent& c, bool status, int* top, int* size) {
    const size_t shown = c.lines.size() < static_cast<size_t>(kMaxLines) ? c.lines.size() : kMaxLines;
    PlateBox(96 + static_cast<int>(shown) * kLineH + 10, status, top, size);
}

// The picture without the pointers, in the ink look, into `c` (the panel's wash already in it).
inline void Compose(dp::Canvas* c, mi::Painter* p, const Machine& m, bool paused, const dp::Canvas* toast) {
    const mi::Metrics mm = mi::MenuMetrics();
    const Page page = m.page();
    ma::Library* art = p->Art();
    // The page's painting first, the title and its rule over it.
    const std::string head = ma::HeaderOf(SealName(m));
    if (const ma::data::Picture* pic = ma::Find(head)) {
        ma::Draw(c, art, head, kHeaderArtRight - pic->w, mm.ruleY + 2 - pic->h, 0, 0, ma::kHeader);
    }
    mi::Header(c, mm, Title(m), p->Seal(SealName(m), mm.seal, c->bgra));
    const std::vector<Button> buttons = m.Buttons();
    for (size_t i = 0; i < buttons.size(); ++i) {
        const Button& b = buttons[i];
        const bool lit = b.enabled && (static_cast<int>(i) == m.focus() || static_cast<int>(i) == m.hover(0) ||
                                       static_cast<int>(i) == m.hover(1));
        const PageRow* row = b.item == Item::Row && b.index >= 0 && b.index < static_cast<int>(m.content().rows.size())
                                 ? &m.content().rows[static_cast<size_t>(b.index)]
                                 : nullptr;
        const bool chosen = row && row->chosen && b.enabled;
        const mi::State state = !b.enabled ? mi::State::Grey : lit ? mi::State::Lit : chosen ? mi::State::Chosen : mi::State::Plain;
        mi::Stroke(c, p, b.x0, b.y0, b.x1, b.y1, state);
        if (chosen) c->Fill(b.x0, b.y0 + 2, b.x0 + kChosenBar, b.y1 - 2, c->Pack(mi::kGold));
        const dp::Rgba ink = b.enabled ? mi::kPaper : mi::kDim;
        int x = b.x0 + 20;
        int right = b.x1 - 18;
        if (row) {
            if (row->toggle) {
                const int box = 36, bx = b.x0 + 12 + (chosen ? kChosenBar : 0), by = b.y0 + (b.y1 - b.y0 - box) / 2;
                mi::Box(c, bx, by, box, lit, chosen, row->ticked);
                x = bx + box + 16;
            }
            if (chosen && !row->tag.empty()) right = mi::Tag(c, mm, b.x1, b.y0, b.y1, row->tag) - 12;
            else if (!row->badge.empty()) right = mi::Tag(c, mm, b.x1, b.y0, b.y1, row->badge) - 12;
        }
        // Its picture: at the right end of Resume (a tall button with a line under its word), else at
        // its left, the word after it.
        const std::string icon = ButtonIcon(b, m);
        const ma::Tint tint = b.enabled ? ma::kPlain : ma::kGrey;
        if (b.item == Item::Resume && ma::Has(icon)) {
            const int size = b.y1 - b.y0 - 16;
            ma::Draw(c, art, icon, b.x1 - 30 - size, b.y0 + 8, size, size, tint);
            right = b.x1 - 30 - size - 12;
        }
        const std::string label = Label(b, m);
        if (b.item != Item::Resume && ma::Has(icon)) {
            // A side page's rows are narrow (280 px): a smaller picture leaves their value room; a label
            // that would shrink past its least size or be cut with it ("Inventory 5/24 (1 new)") keeps its room
            // and goes without.
            const bool narrow = b.item == Item::Row && b.x1 - b.x0 <= kSideX1 - kSideX0;
            const int size = std::min(narrow ? 36 : 44, b.y1 - b.y0 - 10);
            const bool navWord = b.item != Item::Row || (label.find(':') == std::string::npos && OneWord(label));
            const mi::Face f = navWord ? mi::Face::Title : mi::Face::Body;
            const int least = navWord ? mm.navMinCap : mm.rowMinCap;
            const bool fits = mi::Width(f, label, least) <= right - x - size - 4;
            if (fits) {
                ma::Draw(c, art, icon, x - 6, b.y0 + (b.y1 - b.y0 - size) / 2, size, size, tint);
                x += size + 4;
            }
        }
        if (b.item == Item::Resume) {
            mi::Words(c, x, b.y0 + 18 + mm.navCap, label, mi::Face::Title, mm.navCap, mm.navMinCap, right - x, ink);
            mi::Words(c, x, b.y0 + 78, paused ? "The game is paused." : "The game's controls are held.", mi::Face::Body,
                      mm.lineCap, mm.lineMinCap, right - x, mi::kGold);
            continue;
        }
        // The one-word buttons in the title's serif (the pages' links and actions too: "Mark",
        // "Back", "Tales (2 open)"); the rows that name the player's own things or a setting's
        // value ("Fort L3: Town ...", "Hair: game's") in Segoe UI.
        const bool nav = b.item != Item::Row || (label.find(':') == std::string::npos && OneWord(label));
        const mi::Face face = nav ? mi::Face::Title : mi::Face::Body;
        const int cap = nav ? mm.navCap : mm.rowCap;
        const int least = nav ? mm.navMinCap : mm.rowMinCap;
        const int size = mi::FitCap(face, label, cap, least, right - x);
        mi::Words(c, x, mi::MiddleBase(b.y0, b.y1, size), label, face, size, least, right - x, ink);
    }
    const auto line = [&](int top, const std::string& text, int right, dp::Rgba colour, int x = 40) {
        mi::Words(c, x, top + mm.lineCap, text, mi::Face::Body, mm.lineCap, mm.lineMinCap, right - x, colour);
    };
    if (page == Page::Main) {
        // The painting where the hint lines were; the hint in one line over it.
        ma::Draw(c, art, "scene_paused", kSceneX, kSceneY, 0, 0, ma::kHeader);
        line(356, "Game: the game's own menu (skills, map, options).", 600, mi::kDim);
        line(572, "Menu button or B: back to the game", 600, mi::kDim);
    }
    if (page == Page::Added) {
        const PageContent& content = m.content();
        const auto& lines = content.lines;
        const bool map = !content.dots.empty();
        if (map) DrawMapInk(c, content.dots);
        const bool left = map || content.side;
        const int right = left ? kMapX0 - 16 : c->width - 40;
        // Pictures before words (InGameMenu.h PlanOf): the hero over line 0, the grid over its lines.
        const GridPlan plan = PlanOf(content, ma::Has(content.art));
        if (plan.hero) {
            const int hx = 40, hy = 96, hs = HeroSizeOf(content);
            if (content.artFrame >= 0) ma::Frame(c, hx, hy, hs, content.artFrame);
            // Its game model is drawn over the page later (AddHeroModel; its icon while not read).
            if (!HeroModelled(content)) {
                int px = 0, py = 0, ps = 0;
                HeroPicture(content, &px, &py, &ps);
                ma::Draw(c, art, content.art, px, py, ps, ps);
            }
            const int tx = hx + hs + 20;
            int x = tx;
            const int base = hy + std::max(50, hs / 2 - 8);  // a little over the picture's middle
            if (!content.artCaption.empty()) {
                const bool kanji = static_cast<unsigned char>(content.artCaption[0]) >= 0x80;
                const dp::Rgba col = content.artFrame >= 0 ? ma::RarityColour(content.artFrame) : mi::kPaper;
                x = mi::Words(c, tx, base, content.artCaption, kanji ? mi::Face::Seal : mi::Face::Title,
                              kanji ? mm.titleCap * 2 : mm.titleCap, mm.navMinCap, right - tx, col) + 16;
            }
            if (!content.artNote.empty()) {
                mi::Words(c, x, base, content.artNote, mi::Face::Title, mm.titleCap, mm.navMinCap, right - x, mi::kGold);
            }
            if (!content.artSub.empty()) line(base + 14, content.artSub, right, mi::kDim, tx);
        }
        // How they are, under the rows: a word, then a picture and its words for each need.
        if (SideNotesFit(content)) {
            const int x0 = kSideX0 + 4;
            mi::Words(c, x0, kSideNotesTop + mm.navCap, content.sideTitle, mi::Face::Title, mm.navCap, mm.navMinCap,
                      kSideX1 - x0, mi::kGold);
            for (size_t i = 0; i < content.sideNotes.size() && i < kSideNotesMost; ++i) {
                const SideNote& n = content.sideNotes[i];
                const int top = kSideNotesTop + kSideNoteTitleH + static_cast<int>(i) * kSideNoteH;
                ma::Draw(c, art, n.icon, x0, top, kSideNoteIcon, kSideNoteIcon, n.tone >= 2 ? ma::kGrey : ma::kPlain);
                line(top + (kSideNoteIcon - mm.lineCap) / 2, n.text, kSideX1,
                     n.tone >= 2 ? kSideBad : n.tone == 1 ? mi::kGold : mi::kPaper, x0 + kSideNoteIcon + 10);
            }
        }
        // The words someone says: larger than the lines, on their own (no picture beside them).
        for (size_t i = 0; plan.speechTop && i < content.speech.size() && i < kSpeechRows; ++i) {
            const int top = plan.speechTop + static_cast<int>(i) * kSpeechH;
            mi::Words(c, 40, top + mm.speechCap, content.speech[i], mi::Face::Body, mm.speechCap, mm.lineCap, right - 40,
                      mi::kPaper);
        }
        for (size_t k = 0; k < plan.shown.size(); ++k) {
            const size_t i = plan.shown[k];
            const int top = plan.linesTop + static_cast<int>(k) * kLineH;
            const std::string icon = lines[i].empty() ? std::string() : LineArt(content, i);
            int x = 40;
            if (ma::Has(icon)) {
                ma::Draw(c, art, icon, 40, top + (kLineH - kLineIcon) / 2 - 2, kLineIcon, kLineIcon);
                x += kLineIcon + kLineIconGap;
            }
            line(top, lines[i], right, mi::kPaper, x);
        }
        if (plan.grid) {
            // The rows lit now (a laser on them, or the stick's focus): their cells lit too.
            std::vector<std::string> litRows;
            for (size_t i = 0; i < buttons.size(); ++i) {
                const Button& b = buttons[i];
                const bool on = b.enabled && (static_cast<int>(i) == m.focus() || static_cast<int>(i) == m.hover(0) ||
                                              static_cast<int>(i) == m.hover(1));
                if (on && b.item == Item::Row && b.index >= 0 && b.index < static_cast<int>(content.rows.size())) {
                    litRows.push_back(content.rows[static_cast<size_t>(b.index)].id);
                }
            }
            std::string detail;
            for (size_t i = 0; i < content.grid.size() && i < plan.boxes.size(); ++i) {
                const GridCell& cell = content.grid[i];
                const GridPlan::Box& b = plan.boxes[i];
                const bool lit = !cell.row.empty() && std::find(litRows.begin(), litRows.end(), cell.row) != litRows.end();
                if (lit && !cell.detail.empty()) detail = cell.detail;
                // The cell: a breath of ink, a gold edge when lit, the rarity's frame round its picture.
                const uint32_t wash = c->Pack(lit ? dp::Rgba{150, 44, 30, 255} : mi::kInkTop, lit ? 0.55f : 0.5f);
                for (int y = b.y0; y < b.y1; ++y) {
                    for (int x = b.x0; x < b.x1; ++x) bannerart::Over(c, x, y, wash, 1.0f);
                }
                if (lit) {
                    bannerart::Rule(c, b.x0 + 4, b.x1 - 4, b.y1 - 3, 2, mi::kGold);
                }
                int px = 0, py = 0, ps = 0;
                GridPicture(b, &px, &py, &ps);
                if (cell.frame >= 0 && !cell.dim) ma::Frame(c, px - 4, py - 4, ps + 8, cell.frame);
                // A game model there is drawn over the page later (ItemShelf.h DrawCells, its icon
                // when the model is not read): the picture is left to it.
                if (cell.mesh.empty() || !content.gridModels) {
                    ma::Draw(c, art, cell.icon, px, py, ps, ps, cell.dim ? ma::kGrey : ma::kPlain);
                }
                if (!cell.badge.empty()) {
                    // On a dark slip of ink, so it reads over the rarity's frame under it.
                    const int bw = std::min(mi::Width(mi::Face::Body, cell.badge, mm.tagCap), b.x1 - b.x0 - 8);
                    const uint32_t slip = c->Pack(mi::kInkBottom, 0.85f);
                    for (int y = b.y0 + 1; y < b.y0 + 9 + mm.tagCap && y < b.y1; ++y) {
                        for (int x = b.x0 + 1; x < b.x0 + 8 + bw; ++x) bannerart::Over(c, x, y, slip, 1.0f);
                    }
                    mi::Words(c, b.x0 + 4, b.y0 + 4 + mm.tagCap, cell.badge, mi::Face::Body, mm.tagCap, mm.tagCap,
                              b.x1 - b.x0 - 8, cell.dim ? mi::kDim : mi::kGold);
                }
                if (!cell.caption.empty()) {
                    const int cap = mm.lineMinCap;
                    const std::string words = mi::FitWords(mi::Face::Body, cell.caption, cap, b.x1 - b.x0 - 8);
                    const int w = mi::Width(mi::Face::Body, words, cap);
                    mi::Words(c, b.x0 + (b.x1 - b.x0 - w) / 2, b.y1 - 10, words, mi::Face::Body, cap, cap, b.x1 - b.x0 - 8,
                              cell.dim ? mi::kDim : lit ? mi::kPaper : dp::Rgba{226, 214, 196, 255});
                }
            }
            // (Not over the status line: a grid down to its top leaves the status the room.)
            const bool statusUnder = !m.status().empty() && plan.detailTop + kGridDetailH > 506;
            if (!detail.empty() && plan.detailTop && !statusUnder) line(plan.detailTop, detail, right, mi::kGold);
        }
        // The plate: what the page is about, large, under the lines (a side page: the rows are right);
        // or the page's strip of tiles in its place. Not with a hero or a grid (they say it).
        const bool status = !m.status().empty();
        const int linesEnd = plan.linesTop + static_cast<int>(plan.shown.size()) * kLineH + 10;
        if (plan.hero || plan.grid) {
        } else if (content.side && !map && !content.tiles.empty()) {
            int top = 0, room = 0;
            PlateBox(linesEnd, status, &top, &room);
            const int n = static_cast<int>(content.tiles.size());
            const int gap = 10;
            const int size = std::min({kTileMost, room, (kMapX0 - 16 - 40 - (n - 1) * gap) / std::max(1, n)});
            if (room && size >= kTileLeast) {
                const int y = top + room - size;
                for (int i = 0; i < n; ++i) {
                    const ArtTile& t = content.tiles[static_cast<size_t>(i)];
                    const int x = 40 + i * (size + gap);
                    if (t.frame >= 0 && !t.dim) ma::Frame(c, x, y, size, t.frame);
                    const int pad = size / 8;
                    ma::Draw(c, art, t.icon, x + pad, y + pad, size - 2 * pad, size - 2 * pad, t.dim ? ma::kGrey : ma::kPlain);
                }
            }
        } else if (content.side && !map && ma::Has(content.art)) {
            int top = 0, size = 0;
            PlateBox(linesEnd, status, &top, &size);
            if (size) {
                if (content.artFrame >= 0) ma::Frame(c, 40, top, size, content.artFrame);
                const int pad = content.artFrame >= 0 ? size / 10 : 0;
                ma::Draw(c, art, content.art, 40 + pad, top + pad, size - 2 * pad, size - 2 * pad);
                const int tx = 40 + size + 24;
                const int base = top + size * 11 / 20;  // the caption's baseline, a little under the middle
                if (!content.artCaption.empty()) {
                    const bool kanji = static_cast<unsigned char>(content.artCaption[0]) >= 0x80;
                    const int cap = kanji ? 2 * mm.navCap : mm.navCap;
                    const dp::Rgba col = content.artFrame >= 0 ? ma::RarityColour(content.artFrame) : mi::kPaper;
                    mi::Words(c, tx, base, content.artCaption, kanji ? mi::Face::Seal : mi::Face::Title, cap, mm.navMinCap,
                              kMapX0 - 16 - tx, col);
                }
                if (!content.artNote.empty()) line(base + 10, content.artNote, kMapX0 - 16, mi::kGold, tx);
            }
        }
    }
    if (page == Page::ConfirmQuit) {
        mi::Words(c, 40, 120 + mm.navCap, "Close the game?", mi::Face::Title, mm.navCap, mm.navMinCap, c->width - 80,
                  mi::kPaper);
        line(180, "Anything since the game's last save is lost.", c->width - 40, mi::kDim);
        line(206, "B goes back.", c->width - 40, mi::kDim);
    }
    const bool toastUp = toast && !m.toast().empty() && toast->width > 0 && toast->height > 0;
    if (toastUp) mi::Blit(c, *toast, kToastX, kToastBottom - toast->height);
    if (!m.status().empty() && !toastUp) {
        const int y = page == Page::Main ? 440 : 506;
        const bool narrow = page == Page::Main || (page == Page::Added && m.content().side);
        line(y, m.status(), narrow ? 600 : c->width - 40, mi::kGold);
    }
}

// The whole panel: in the ink look (`ink`, vr_ui.txt `style ink`, the default) composed once per
// state into `painter`'s kept picture (none: composed now) and copied, the pointers' dots over it;
// else as before (DrawOld).
inline void Draw(dp::Canvas* c, const Machine& m, const Hand hands[2], bool paused, const dp::Canvas* toast = nullptr,
                 mi::Painter* painter = nullptr, bool ink = true) {
    if (!ink) {
        DrawOld(c, m, hands, paused, toast);
        return;
    }
    mi::Painter local;
    mi::Painter* p = painter ? painter : &local;
    const uint64_t key = StateKey(m, paused, toast);
    if (!p->Has(key, c->width, c->height, c->bgra)) {
        dp::Canvas* base = p->Begin(c->width, c->height, c->bgra);
        Compose(base, p, m, paused, toast);
        p->Done(key);
    }
    p->CopyTo(c);
    for (int h = 0; h < 2; ++h) {
        if (!hands[h].onPanel) continue;
        const int px = static_cast<int>(hands[h].u * static_cast<float>(c->width));
        const int py = static_cast<int>(hands[h].v * static_cast<float>(c->height));
        mi::Dot(c, px, py, 9, c->Pack(vm::kEdge));
        mi::Dot(c, px, py, 6, c->Pack(vm::kDot));
    }
}

}  // namespace tsv::ingamemenu
