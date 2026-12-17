// Offline checks for the VR menus' ink look (src/game/MenuInk.h; the owner, 2026-12-16: "The
// entire VR menu needs the same makeover as our banners so it makes sense"): the seal of each page,
// the titles in capitals, the rows' states (plain, lit, chosen, greyed), the panel's soft brushed
// edge, a label that fits its row, the picture kept between frames (only the pointers' dots drawn
// each frame), every button still drawn where it is clicked, and the menus' letter sizes as angles.
//
//   build\bin\menu_ink_selftest.exe
//   build\bin\menu_ink_selftest.exe --preview <dir>   (the pages' pictures for tools/menu_ink_image.py)
//
// Built with MENU_INK_BEFORE (tools: the scratch build of the code before the makeover), only the
// preview is compiled, against the old headers: the "before" pictures.

#include <windows.h>  // NOMINMAX, WIN32_LEAN_AND_MEAN: CMakeLists.txt

#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "debug/WideGlyphs.h"
#include "game/ControlsCard.h"
#include "game/InGameMenuPanel.h"
#include "game/SamuraiCreator.h"
#include "game/VrMainMenuPanel.h"
#include "game/WarTable.h"
#ifndef MENU_INK_BEFORE
#include "game/MenuInk.h"
#endif

namespace tsv {
bool g_logToStdout = false;
void Log(const char* fmt, ...) {
    if (!g_logToStdout) return;
    va_list args;
    va_start(args, fmt);
    std::vprintf(fmt, args);
    va_end(args);
    std::printf("\n");
}
}  // namespace tsv

using namespace tsv;
namespace dp = tsv::debugpanel;
namespace ig = tsv::ingamemenu;
namespace vm = tsv::vrmainmenu;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// --- The pages, as the game shows them ---------------------------------------------------------------

std::vector<vm::SaveEntry> Saves() {
    std::vector<vm::SaveFile> files = {{"auto.sav", 900}, {"manual_0002.sav", 700}, {"backup_03.sav", 500}};
    std::vector<vm::SaveEntry> s = vm::SaveList(files);
    for (vm::SaveEntry& e : s) e.label = vm::SlotTitle(e.slot) + "  Dec 16, 13:40";
    return s;
}

// The right hand's laser on the button `at` of `buttons` (u, v of the panel).
template <typename B>
void Point(ig::Hand* h, const std::vector<B>& buttons, size_t at) {
    if (at >= buttons.size()) return;
    const B& b = buttons[at];
    h->onPanel = true;
    h->u = (static_cast<float>(b.x0) + 0.72f * static_cast<float>(b.x1 - b.x0)) / static_cast<float>(ig::kWidth);
    h->v = 0.5f * static_cast<float>(b.y0 + b.y1) / static_cast<float>(ig::kHeight);
}

tsv::quests::Quest MakeQuest(uint64_t key, tsv::quests::Kind kind, const char* place, int level, tsv::quests::State state,
                             float x, float y) {
    tsv::quests::Quest q;
    q.key = key;
    q.kind = kind;
    q.place = place;
    q.level = level;
    q.state = state;
    q.x = x;
    q.y = y;
    return q;
}

ig::PageContent TalesContent() {
    tsv::war::TableIn in;
    in.journal.on = true;
    in.journal.phase = 2;
    in.you.known = true;
    using tsv::quests::Kind;
    using tsv::quests::State;
    in.journal.quests = {MakeQuest(1, Kind::Raid, "Komatsu Forge", 0, State::Active, 30000, 40000),
                         MakeQuest(2, Kind::Fortress, "Town", 3, State::Active, -50000, 10000),
                         MakeQuest(3, Kind::Fortress, "Warcamp", 1, State::Offered, 9000, -70000)};
    in.journal.tracked = tsv::quests::Book::Id(in.journal.quests[1]);
    return tsv::war::TalesPage(in);
}

// The Settings page as xr/HeadTracking.cpp InGameSettingsPage makes it.
ig::PageContent SettingsContent() {
    ig::PageContent page;
    page.title = ig::kPageSettings;
    page.lines.push_back("More settings: the launcher's Settings, and Game > Options.");
    page.lines.push_back("Menu button: this menu (menu_button.txt vr; game for the game's START).");
    page.rows.push_back({"guide", ig::kSettingsControls, true, false, false});
    page.rows.push_back({"debug", ig::kSettingsDebug, true, false, false});
    page.rows.push_back({"card", controlscard::kRowShow, true, false, false});
    return page;
}

ig::PageContent SamuraiContent() {
    creator::Look look;
    look.pick[1] = 1;
    creator::PageState st;
    st.previewOn = true;
    st.shown = 14;
    st.hidden = 3;
    return creator::Page(look, creator::Config{}, st);
}

std::vector<std::string> Pages() {
    return {ig::kPageInventory, ig::kPageWar, ig::kPageEquipment, ig::kPageSamurai, ig::kPageSettings, ig::kPageSkills,
            ig::kPageTraining};
}

int PageIndex(const char* name) {
    const std::vector<std::string> p = Pages();
    for (size_t i = 0; i < p.size(); ++i) {
        if (p[i] == name) return static_cast<int>(i);
    }
    return 0;
}

ig::Machine OnPage(const char* name, const ig::PageContent& content) {
    ig::Machine m;
    m.Open(Pages());
    m.ShowPage(PageIndex(name));
    m.SetContent(content);
    return m;
}

// The laser on a button: lit (the machine's hover and focus), as the moment before a click.
void Hover(ig::Machine* m, ig::Hand hands[2], size_t at) {
    Point(&hands[1], m->Buttons(), at);
    ig::Input in;
    in.hand[1] = hands[1];
    m->Update(in);
}

void Dump(const std::string& dir, const std::string& name, const dp::Canvas& c) {
    const std::string path = dir + "\\" + name + ".rgba";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::printf("could not write %s\n", path.c_str());
        return;
    }
    std::fprintf(f, "%d %d\n", c.width, c.height);
    std::fwrite(c.pixels.data(), 4, c.pixels.size(), f);
    std::fclose(f);
}

// The pages for tools/menu_ink_image.py: the VR main menu's home, the in-game menu's first page,
// War > Tales (a tale just picked: its confirmation), Samurai and Settings.
int Preview(const std::string& dir, const char* prefix) {
    g_logToStdout = true;
    dp::wideglyphs::Install();
    {
        vm::Machine m;
        m.Open(true, false, Saves(), true, true);
        ig::Hand hands[2];
        Point(&hands[1], vm::Buttons(m.view()), 1);
        vm::Input in;
        in.hand[1] = hands[1];
        m.Update(in);
        dp::Canvas c(vm::kWidth, vm::kHeight, false);
        vm::Draw(&c, m, hands);
        Dump(dir, std::string(prefix) + "home", c);
    }
    {
        ig::Machine m;
        m.Open(Pages());
        ig::Hand hands[2];
        Hover(&m, hands, 4);  // War, in the right column
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "paused", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageWar, TalesContent());
        ig::Hand hands[2];
        Hover(&m, hands, 1);
        m.SetStatus("Tracking: Town");
        m.SetToast("Tracking: Town", 3000);
        dp::Canvas toast;
        ig::ToastArt(&toast, m.toast(), false);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true, &toast);
        Dump(dir, std::string(prefix) + "tales", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageSamurai, SamuraiContent());
        ig::Hand hands[2];
        Hover(&m, hands, 1);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "samurai", c);
    }
    {
        ig::Machine m = OnPage(ig::kPageSettings, SettingsContent());
        ig::Hand hands[2];
        Hover(&m, hands, 0);
        dp::Canvas c(ig::kWidth, ig::kHeight, false);
        ig::Draw(&c, m, hands, true);
        Dump(dir, std::string(prefix) + "settings", c);
    }
    std::printf("preview written to %s\n", dir.c_str());
    return 0;
}

#ifndef MENU_INK_BEFORE
namespace mi = tsv::menuink;

uint8_t Alpha(uint32_t px) { return static_cast<uint8_t>(px >> 24); }
uint32_t At(const dp::Canvas& c, int x, int y) { return c.pixels[static_cast<size_t>(y) * c.width + x]; }

void Seals() {
    for (const std::string& p : Pages()) {
        const std::string s = mi::SealOfPage(p);
        size_t at = 0;
        const uint32_t cp = dp::NextLetter(s, &at);
        Check("seals: one kanji a page", cp >= 0x4E00 && cp <= 0x9FFF && at == s.size());
    }
    Check("seals: the owner's", mi::SealOfPage("War") == std::string("\xE6\x88\xA6") &&
                                    mi::SealOfPage("Samurai") == std::string("\xE4\xBE\x8D") &&
                                    mi::SealOfPage("Inventory") == std::string("\xE5\x93\x81") &&
                                    mi::SealOfPage("Equipment") == std::string("\xE8\xA3\x85") &&
                                    mi::SealOfPage("Skills") == std::string("\xE8\xA1\x93") &&
                                    mi::SealOfPage("Settings") == std::string("\xE8\xA8\xAD") &&
                                    mi::SealOfPage("Training") == std::string("\xE7\xB7\xB4"));
    Check("seals: an old page name too", mi::SealOfPage("War table") == mi::SealOfPage("War"));
    Check("seals: anything else", !mi::SealOfPage("Something new").empty());
    Check("titles: capitals, a dot for the colon", mi::TitleText("War table: tales") == "WAR TABLE \xC2\xB7 TALES" &&
                                                       mi::TitleText("Paused") == "PAUSED");
}

void Sizes() {
    const mi::Metrics m = mi::MenuMetrics();
    char line[160];
    const float ppd = mi::kPxPerDeg;
    std::snprintf(line, sizeof(line), "sizes: the title's capitals at least 1.2 deg (%.2f)", m.titleCap / ppd);
    Check(line, m.titleCap / ppd >= 1.2f);
    std::snprintf(line, sizeof(line), "sizes: a button's word at least 0.95 deg capitals (%.2f)", m.navCap / ppd);
    Check(line, m.navCap / ppd >= 0.95f);
    std::snprintf(line, sizeof(line), "sizes: a row's x-height at least 0.6 deg (%.2f)", m.rowCap * 0.7f / ppd);
    Check(line, m.rowCap * 0.7f / ppd >= 0.6f);
    std::snprintf(line, sizeof(line), "sizes: a line's x-height at least 0.45 deg (%.2f)", m.lineCap * 0.7f / ppd);
    Check(line, m.lineCap * 0.7f / ppd >= 0.45f);
    Check("sizes: the least a row shrinks to", m.rowMinCap * 0.7f / ppd >= 0.45f);
    Check("sizes: the header above the rows", m.ruleY < 96 && m.titleBase < m.ruleY && m.sealY + m.seal <= 92);
}

// Every button's middle is in a row stroke (its click and its picture where they were).
template <typename B>
void ButtonsDrawn(const char* name, const dp::Canvas& c, const std::vector<B>& buttons) {
    bool all = true;
    for (const B& b : buttons) {
        const uint32_t px = At(c, (b.x0 + b.x1) / 2, (b.y0 + b.y1) / 2);
        all = all && Alpha(px) > 200;
    }
    Check(name, all);
}

void Panel() {
    ig::Machine m;
    m.Open(Pages());
    ig::Hand hands[2];
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    mi::Painter painter;
    ig::Draw(&c, m, hands, true, nullptr, &painter);
    Check("panel: soft corners", Alpha(At(c, 0, 0)) < 40 && Alpha(At(c, c.width - 1, c.height - 1)) < 40);
    Check("panel: dense in the middle", Alpha(At(c, c.width / 2, 300)) > 200);
    Check("panel: a soft edge, not a line", Alpha(At(c, 1, c.height / 2)) < Alpha(At(c, 24, c.height / 2)));
    ButtonsDrawn("panel: every button of the first page drawn", c, m.Buttons());
    // The seal at the top left: vermilion.
    const mi::Metrics mm = mi::MenuMetrics();
    const uint32_t red = At(c, mm.sealX + mm.seal / 8, mm.sealY + mm.seal / 8);
    Check("panel: the seal", (red & 0xFF) > 120 && ((red >> 8) & 0xFF) < 70);
    // The same picture again: kept, the same pixels; the pointer's dot moves on a kept picture.
    dp::Canvas again(ig::kWidth, ig::kHeight, false);
    ig::Draw(&again, m, hands, true, nullptr, &painter);
    Check("panel: the same every time", again.pixels == c.pixels);
    Check("panel: composed once", painter.composed() == 1);
    hands[1].onPanel = true;
    hands[1].u = 0.33f;
    hands[1].v = 0.9f;
    ig::Draw(&again, m, hands, true, nullptr, &painter);
    Check("panel: a pointer's dot does not compose again", painter.composed() == 1 && again.pixels != c.pixels);
    // A lit button composes again (and is brighter than before).
    ig::Input in;
    Point(&in.hand[1], m.Buttons(), 1);
    m.Update(in);
    ig::Hand lit[2];
    lit[1] = in.hand[1];
    ig::Draw(&again, m, lit, true, nullptr, &painter);
    Check("panel: a lit button composes again", painter.composed() == 2);
    const ig::Button& b = m.Buttons()[1];
    const uint32_t before = At(c, b.x0 + 60, b.y0 + 8), after = At(again, b.x0 + 60, b.y0 + 8);
    Check("panel: lit is brighter", (after & 0xFF) > (before & 0xFF) + 30);
    // Timing: a kept picture is a copy (well under a millisecond), a new one a few.
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 20; ++i) {
        lit[1].u = 0.33f + 0.001f * static_cast<float>(i);
        ig::Draw(&again, m, lit, true, nullptr, &painter);
    }
    const double kept =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20.0;
    std::printf("menu: a kept picture %.2f ms a frame\n", kept);
    Check("panel: a kept picture is cheap", kept < 2.0);
    // A new state (the laser on another button): composed again; how long that takes.
    const std::vector<ig::Button> all = m.Buttons();
    const auto t1 = std::chrono::steady_clock::now();
    for (int i = 0; i < 10; ++i) {
        ig::Input next;
        Point(&next.hand[1], all, static_cast<size_t>(i % 2 ? 1 : 4));
        m.Update(next);
        ig::Hand h2[2];
        h2[1] = next.hand[1];
        ig::Draw(&again, m, h2, true, nullptr, &painter);
    }
    const double compose =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 10.0;
    std::printf("menu: a new state composed in %.2f ms\n", compose);
    Check("panel: a new state is composed", painter.composed() >= 12);
}

void Rows() {
    // The Tales page: the chosen row's gold bar, its check, its tag; the rows' buttons drawn.
    ig::Machine m = OnPage(ig::kPageWar, TalesContent());
    ig::Hand hands[2];
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    ig::Draw(&c, m, hands, true);
    ButtonsDrawn("rows: every button of the Tales page drawn", c, m.Buttons());
    const std::vector<ig::Button> buttons = m.Buttons();
    const ig::Button* row = nullptr;
    for (const ig::Button& b : buttons) {
        if (b.item == ig::Item::Row && b.index == 1) row = &b;
    }
    Check("rows: the chosen row is a button", row != nullptr);
    if (row) {
        const uint32_t bar = At(c, row->x0 + 3, (row->y0 + row->y1) / 2);
        Check("rows: the chosen row's gold bar", (bar & 0xFF) > 190 && ((bar >> 8) & 0xFF) > 140 && ((bar >> 16) & 0xFF) < 140);
        int gold = 0;
        for (int x = row->x1 - 130; x < row->x1 - 10; ++x) {
            const uint32_t p = At(c, x, (row->y0 + row->y1) / 2);
            gold += (p & 0xFF) > 190 && ((p >> 8) & 0xFF) > 140 && ((p >> 16) & 0xFF) < 140;
        }
        Check("rows: the tag at the right", gold > 4);
    }
    // A greyed row is dimmer than a plain one.
    ig::PageContent grey = SettingsContent();
    grey.rows[1].enabled = false;
    ig::Machine g = OnPage(ig::kPageSettings, grey);
    dp::Canvas gc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&gc, g, hands, true);
    const std::vector<ig::Button> gb = g.Buttons();
    const uint32_t plain = At(gc, gb[0].x0 + 200, gb[0].y0 + 10), dim = At(gc, gb[1].x0 + 200, gb[1].y0 + 10);
    Check("rows: greyed is greyer", (dim & 0xFF) < (plain & 0xFF));
    // The Samurai page (rows in the right column) and the first page's Quit and Back.
    ig::Machine s = OnPage(ig::kPageSamurai, SamuraiContent());
    dp::Canvas sc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&sc, s, hands, true);
    ButtonsDrawn("rows: every button of the Samurai page drawn", sc, s.Buttons());
    // The war map: its box still drawn.
    tsv::war::TableIn in;
    in.journal.on = true;
    tsv::territory::Place p;
    p.id = 1;
    p.name = "Komatsu Forge";
    p.x = 1000;
    p.y = 2000;
    in.places.push_back(p);
    ig::Machine mapm = OnPage(ig::kPageWar, tsv::war::MapPage(in));
    dp::Canvas mc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&mc, mapm, hands, true);
    Check("rows: the war map's box", Alpha(At(mc, (ig::kMapX0 + ig::kMapX1) / 2, ig::kMapY0 + 6)) > 200);
    ButtonsDrawn("rows: every button of the War page drawn", mc, mapm.Buttons());
    // The quit question.
    ig::Machine q;
    q.Open(Pages());
    for (const ig::Button& b : q.Buttons()) {
        if (b.item != ig::Item::Quit) continue;
        ig::Input qi;
        qi.hand[1].onPanel = true;
        qi.hand[1].u = (b.x0 + b.x1) * 0.5f / ig::kWidth;
        qi.hand[1].v = (b.y0 + b.y1) * 0.5f / ig::kHeight;
        qi.hand[1].trigger = 0.0f;
        q.Update(qi);
        qi.hand[1].trigger = 1.0f;
        q.Update(qi);
    }
    dp::Canvas qc(ig::kWidth, ig::kHeight, false);
    ig::Draw(&qc, q, hands, true);
    Check("rows: the quit question", q.page() == ig::Page::ConfirmQuit);
    ButtonsDrawn("rows: Yes and No drawn", qc, q.Buttons());
}

void Boot() {
    vm::Machine m;
    m.Open(true, false, Saves(), true, true);
    ig::Hand hands[2];
    dp::Canvas c(vm::kWidth, vm::kHeight, false);
    vm::Draw(&c, m, hands);
    const std::vector<vm::Button> buttons = vm::Buttons(m.view());
    std::vector<vm::Button> rows;
    for (const vm::Button& b : buttons) {
        if (b.item != vm::Item::AutoLoad) rows.push_back(b);
    }
    ButtonsDrawn("boot: every button of the home page drawn", c, rows);
    Check("boot: soft corners", Alpha(At(c, 0, 0)) < 40);
    // Load: the saves.
    vm::Machine l;
    l.Open(true, false, Saves(), true, true);
    vm::Input in;
    Point(&in.hand[1], vm::Buttons(l.view()), 1);
    in.hand[1].trigger = 0.0f;
    l.Update(in);
    in.hand[1].trigger = 1.0f;
    l.Update(in);
    dp::Canvas lc(vm::kWidth, vm::kHeight, false);
    vm::Draw(&lc, l, hands);
    Check("boot: the Load page", l.page() == vm::Page::Load);
    ButtonsDrawn("boot: every save drawn", lc, vm::Buttons(l.view()));
}

void Words() {
    // The fit: a word too wide for its row at its size goes down a size, never past the least.
    const mi::Metrics m = mi::MenuMetrics();
    const int cap = mi::FitCap(mi::Face::Body, "a label far too long for this row of the panel at all", m.rowCap, m.rowMinCap, 200);
    Check("words: shrinks to the least", cap == m.rowMinCap);
    Check("words: a short one keeps its size", mi::FitCap(mi::Face::Body, "Done", m.rowCap, m.rowMinCap, 400) == m.rowCap);
    const std::string cut = mi::FitWords(mi::Face::Body, std::string(80, 'w'), m.rowMinCap, 200);
    Check("words: then cut with dots", cut.size() > 3 && cut.substr(cut.size() - 3) == "..." &&
                                           bannerart::TextWidth(bannerart::Face::Body, cut, m.rowMinCap, 0) <= 200);
}
#endif

}  // namespace

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "--preview") return Preview(argv[2], argc > 3 ? argv[3] : "");
#ifndef MENU_INK_BEFORE
    Seals();
    Sizes();
    Panel();
    Rows();
    Boot();
    Words();
    // With the system's fonts: the same checks hold (the menus draw with them in the headset).
    dp::wideglyphs::Install();
    {
        const bannerart::FaceGlyphFn fn = bannerart::FaceSource().load();
        if (fn && fn(mi::Face::Seal, 0x6226, 30)) {
            Check("fonts: a kanji in a row's face (the seal's fonts)", fn(mi::Face::Body, 0x6226, 21) != nullptr &&
                                                                          fn(mi::Face::Title, 0x6226, 25) != nullptr);
        }
    }
    Panel();
    Rows();
    Boot();
#endif
    std::printf("menu_ink_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
