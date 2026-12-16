// Offline checks for the banners' ink look (src/xr/BannerArt.h) and the war table's picked tale
// (src/game/WarTable.h, src/game/InGameMenu.h, src/game/InGameMenuPanel.h): the kinds from the words,
// the title / meter / detail split, the layout by the letters' widths (rows, cut, shrink), the sizes
// as angles (the title's capitals at least 1.2 deg, the detail's x-height at least 0.6), the strip in
// the swapchain, the stroke's soft edges and the same pixels every time, the slide and fade, the
// chosen row (its bar, its check, its tag) and the confirmation's toast.
//
//   build\bin\banner_art_selftest.exe
//   build\bin\banner_art_selftest.exe --preview <dir>   (the pictures for tools/banner_image.py,
//                                                         with the system's fonts)

#include <windows.h>  // NOMINMAX, WIN32_LEAN_AND_MEAN: CMakeLists.txt

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <string>
#include <vector>

#include "debug/DebugPanel.h"
#include "debug/WideGlyphs.h"
#include "game/InGameMenuPanel.h"
#include "game/WarTable.h"
#include "xr/BannerArt.h"
#include "xr/BannerLayout.h"
#include "xr/VrUi.h"

namespace tsv {
// WideGlyphs.cpp's log lines (the preview shows them).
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
namespace ba = tsv::bannerart;
namespace dp = tsv::debugpanel;
namespace ig = tsv::ingamemenu;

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

uint8_t Alpha(uint32_t px) { return static_cast<uint8_t>(px >> 24); }

void Kinds() {
    Check("kind: Ki", ba::Classify("Ki [###--] 3/5, next 25%") == ba::Kind::Ki);
    Check("kind: Resolve", ba::Classify("Resolve [###] 3.0") == ba::Kind::Resolve);
    Check("kind: an item", ba::Classify("Got: Traveler's Attire") == ba::Kind::Item);
    Check("kind: a tale", ba::Classify("Tale done: Komatsu Forge is free") == ba::Kind::Tale);
    Check("kind: a tale's end that names a raid", ba::Classify("Tale over: the raid on Hiyoshi came to nothing") == ba::Kind::Tale);
    Check("kind: tracking", ba::Classify("Tracking: Town") == ba::Kind::Tale);
    Check("kind: a fortress level",
          ba::Classify("Town: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it") == ba::Kind::Fortress);
    Check("kind: a garrison", ba::Classify("camp Farmstead: the Mongols' own garrison") == ba::Kind::Fortress);
    Check("kind: the war's raids", ba::Classify("The war: Resistance, a village is free: raids begin") == ba::Kind::Raid);
    Check("kind: a technique", ba::Classify("Chi-Homura: cooling down, 4 s") == ba::Kind::Ability &&
                                   ba::Classify("Hachiman's Fury: 3.8 Ki, you have 1 (+0.8)") == ba::Kind::Ability &&
                                   ba::Classify("Genjutsu") == ba::Kind::Ability &&
                                   ba::Classify("Shurado: the Shura kekkai opens") == ba::Kind::Ability);
    Check("kind: a warning", ba::Classify("LOW HEALTH\nGourd to your mouth, trigger: heal") == ba::Kind::Warning &&
                                 ba::Classify("DOWNED\nGourd to your mouth, trigger: get up (Resolve)") == ba::Kind::Warning);
    Check("kind: anything else", ba::Classify("Notice: the war table is ready") == ba::Kind::Notice);
    for (int k = 0; k < ba::kKinds; ++k) {
        const ba::Kind kind = static_cast<ba::Kind>(k);
        size_t at = 0;
        const std::string seal = ba::SealOf(kind);
        const uint32_t cp = dp::NextLetter(seal, &at);
        Check("kind: one kanji a seal", cp >= 0x4E00 && cp <= 0x9FFF && at == seal.size());
        Check("kind: a name and a title", std::string(ba::KindName(kind)).size() > 1 && std::string(ba::DefaultTitle(kind)).size() > 1);
    }
    Check("kind: danger in vermilion", ba::Danger(ba::Kind::Raid) && ba::Danger(ba::Kind::Warning) && !ba::Danger(ba::Kind::Tale));
}

void Parts() {
    ba::Parts p = ba::Split("Ki [###--] 3/5, next 25%  +1 Ki", ba::Kind::Ki);
    Check("split: a meter", p.title == "Ki" && p.meter == "###--" && p.paragraphs.size() == 1 &&
                                p.paragraphs[0] == "3/5, next 25% \xC2\xB7 +1 Ki");
    p = ba::Split("Resolve [###] 3.0", ba::Kind::Resolve);
    Check("split: Resolve's meter", p.title == "Resolve" && p.meter == "###" && p.paragraphs.size() == 1 && p.paragraphs[0] == "3.0");
    p = ba::Split("Town: stronghold (level 3): +6 Mongols", ba::Kind::Fortress);
    Check("split: the first colon", p.title == "Town" && p.paragraphs.size() == 1 && p.paragraphs[0] == "Stronghold (level 3): +6 Mongols");
    p = ba::Split("Got: Traveler's Attire", ba::Kind::Item);
    Check("split: an item", p.title == "Received" && p.paragraphs.size() == 1 && p.paragraphs[0] == "Traveler's Attire");
    p = ba::Split("Got: new item", ba::Kind::Item);
    Check("split: an unnamed item", p.title == "New item" && p.paragraphs.empty());
    p = ba::Split("LOW HEALTH\nGourd to your mouth, trigger: heal", ba::Kind::Warning);
    Check("split: rows of its own", p.title == "LOW HEALTH" && p.paragraphs.size() == 1 &&
                                        p.paragraphs[0] == "Gourd to your mouth, trigger: heal");
    p = ba::Split("Genjutsu", ba::Kind::Ability);
    Check("split: a title alone", p.title == "Genjutsu" && p.paragraphs.empty() && p.meter.empty());
    p = ba::Split("A very long sentence with no title in front of it at all, it goes on", ba::Kind::Notice);
    Check("split: a long head is detail", p.title == "Notice" && p.paragraphs.size() == 1);
    p = ba::Split("A heading far too long to be a title at all: then words", ba::Kind::Notice);
    Check("split: a long head before the colon is detail", p.title == "Notice" && p.paragraphs.size() == 1);
    p = ba::Split("\tTab\rand control\x01: x", ba::Kind::Notice);
    Check("split: control letters", p.title == "Tab and control" && p.paragraphs.size() == 1 && p.paragraphs[0] == "X");
    Check("upper: ASCII", ba::Upper("Chi-Homura") == "CHI-HOMURA");
    Check("upper: the o with its line", ba::Upper("onry\xC5\x8D") == "ONRY\xC5\x8C");
    Check("upper: kanji kept", ba::Upper("\xE6\xB0\x97") == "\xE6\xB0\x97");
}

// The layout with the 5x8 font (no face source): widths are the font's cells.
void Layout() {
    const ba::Metrics m = ba::StripMetrics();
    const int room = m.textRight - m.textX;
    const ba::Measure body = [&](const std::string& s) { return ba::TextWidth(ba::Face::Body, s, m.bodyCap, 0); };
    ba::Laid l = ba::Lay("Town: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it",
                         ba::Kind::Auto, m);
    Check("lay: the fortress", l.kind == ba::Kind::Fortress && l.title == "TOWN" && !l.rows.empty() &&
                                   static_cast<int>(l.rows.size()) <= ba::kMostRows);
    bool fits = true;
    for (const std::string& r : l.rows) fits = fits && body(r) <= room;
    Check("lay: rows within the column", fits);
    Check("lay: height by rows", l.height == ba::HeightPx(m, static_cast<int>(l.rows.size())));
    l = ba::Lay("Resolve [###] 3.0", ba::Kind::Auto, m);
    Check("lay: a short readout on one line", l.rows.empty() && l.inlineDetail == "3.0" && l.height == ba::HeightPx(m, 0));
    l = ba::Lay("Genjutsu", ba::Kind::Auto, m);
    Check("lay: a title alone", l.rows.empty() && l.inlineDetail.empty() && l.title == "GENJUTSU");
    l = ba::Lay("Notice: " + std::string(400, 'w'), ba::Kind::Notice, m);
    Check("lay: too long is cut", l.cut && static_cast<int>(l.rows.size()) == ba::kMostRows &&
                                      l.rows.back().size() >= 3 && l.rows.back().substr(l.rows.back().size() - 3) == "..." &&
                                      body(l.rows.back()) <= room);
    l = ba::Lay("Hachiman's Fury of the Long Name: 1 Ki", ba::Kind::Ability, m);
    Check("lay: a long title shrinks, then is cut", l.titleCap >= m.titleMinCap && l.titleCap <= m.titleCap &&
                                                        l.titleWidth <= room);
    // Wrapping.
    const ba::Measure cells = [](const std::string& s) { return static_cast<int>(ba::Letters(s)); };
    std::vector<std::string> rows = ba::WrapWidth("one two three four", 10, cells);
    Check("wrap: at spaces", rows.size() == 2 && rows[0] == "one two" && rows[1] == "three" + std::string(" four"));
    rows = ba::WrapWidth("abcdefghijkl", 5, cells);
    Check("wrap: a long word at letters", rows.size() == 3 && rows[0] == "abcde" && rows[2] == "kl");
    Check("cut: with dots", ba::CutToWidth("abcdefgh", 6, cells) == "abc...");
}

void Sizes() {
    const ba::Metrics m = ba::StripMetrics();
    const float wideDeg = vrui::AngleDeg(ba::kStripWidthM, dp::kBannerBaseDistance);
    const float ppd = static_cast<float>(ba::kStripWidthPx) / wideDeg;
    char line[200];
    std::snprintf(line, sizeof(line), "size: the strip is 23 deg wide at 32 px a degree (%.2f deg, %.2f px)", wideDeg, ppd);
    Check(line, std::fabs(wideDeg - 23.0f) < 0.05f && std::fabs(ppd - ba::kStripPxPerDeg) < 0.2f);
    const float title = static_cast<float>(m.titleCap) / ppd;
    std::snprintf(line, sizeof(line), "size: the title's capitals (its x-height) at least 1.2 deg (%.2f)", title);
    Check(line, title >= 1.2f);
    const float least = static_cast<float>(m.titleMinCap) / ppd;
    Check("size: a shrunk title at least 0.95 deg", least >= 0.95f);
    const float x = static_cast<float>(m.bodyCap) * ba::kBodyXRatio / ppd;
    std::snprintf(line, sizeof(line), "size: the detail's x-height at least 0.6 deg (%.2f)", x);
    Check(line, x >= vrui::kComfortLetterDeg);
    Check("size: banner_scale 0.5 still legible", 0.5f * x >= vrui::kLeastLetterDeg - 0.1f && 0.5f * title >= 0.6f);
    Check("size: rows grow the strip", ba::HeightPx(m, 0) < ba::HeightPx(m, 1) && ba::HeightPx(m, 1) < ba::HeightPx(m, 2) &&
                                           ba::HeightPx(m, 2) < ba::HeightPx(m, 3) && ba::HeightPx(m, 4) == ba::HeightPx(m, 3));
    Check("size: in the swapchain", ba::kTallestStrip.heightPx <= dp::kBannerMaxH && ba::kTallestStrip.widthPx <= dp::kBannerMaxW);
    Check("size: the style's height", ba::StripStyle(2).heightPx == ba::HeightPx(m, 2) && ba::StripStyle(2).rows == 3);
    Check("size: the seal fits a title-only strip", ba::HeightPx(m, 0) >= m.seal + m.padTop + m.padBottom);
    Check("size: the text right of the seal", m.textX > m.padLeft + m.seal && m.textRight < m.width && m.textRight - m.textX > 400);
    // The menu's confirmation.
    const ba::Metrics t = ig::ToastMetrics();
    Check("size: the toast at the menu's scale", static_cast<float>(t.titleCap) / 22.0f >= 1.2f && t.width == ig::kToastW);
    Check("size: the toast under the rows", ig::kToastBottom - ba::HeightPx(t, ig::kToastRows) >= ig::kRowsBottom &&
                                                ig::kToastBottom <= ig::kHeight && ig::kToastX >= 320 &&
                                                ig::kToastX + ig::kToastW <= ig::kWidth - 20);
    // The band: the ink strip's tallest still clear of the HUD's corners and the subtitles.
    const vrui::Settings v = vrui::Parse(true, "on");
    for (int rows = 0; rows <= ba::kMostRows; ++rows) {
        const bannerlayout::Placed p = bannerlayout::PlaceLeft(vrui::HudBase(v), v, ba::StripStyle(rows),
                                                               bannerlayout::kAssumedAspect, ba::kTallestStrip);
        std::snprintf(line, sizeof(line), "band: the ink strip clear (%d rows: %.1f deg left, %.1f..%.1f, %.1f..%.1f down)", rows,
                      p.yaw, p.box.right, p.box.left, -p.box.bottom, -p.box.top);
        Check(line, p.clear);
        if (rows == ba::kMostRows) std::printf("%s\n", line + 6);
    }
}

void Pixels() {
    const ba::Metrics m = ba::StripMetrics();
    const ba::Laid l = ba::Lay("Tale: drive the Mongols out of Komatsu Forge", ba::Kind::Auto, m);
    dp::Canvas c(dp::kBannerMaxW, dp::kBannerMaxH, false);
    ba::Painter painter;
    painter.Draw(&c, l, m);
    int outside = 0, inside = 0;
    for (int y = 0; y < c.height; ++y) {
        for (int x = 0; x < c.width; ++x) {
            const uint32_t px = c.pixels[static_cast<size_t>(y) * c.width + x];
            if (x >= m.width || y >= l.height) outside += px != 0;
            else inside += px != 0;
        }
    }
    Check("pixels: drawn in its rectangle only", inside > 0 && outside == 0);
    // Soft edges: the corners and the ends nearly clear, the middle dark and dense.
    const auto at = [&](int x, int y) { return c.pixels[static_cast<size_t>(y) * c.width + x]; };
    Check("pixels: soft corners", Alpha(at(0, 0)) < 20 && Alpha(at(m.width - 1, l.height - 1)) < 20 &&
                                      Alpha(at(0, l.height - 1)) < 20 && Alpha(at(m.width - 1, 0)) < 20);
    Check("pixels: a soft start", Alpha(at(1, l.height / 2)) < Alpha(at(30, l.height / 2)));
    Check("pixels: a frayed end", Alpha(at(m.width - 3, l.height / 2)) < 60);
    int strong = 0, measured = 0;
    for (int x = m.textX; x < m.textRight; x += 7) {
        ++measured;
        strong += Alpha(at(x, l.height / 2)) > 150 && Alpha(at(x, m.padTop + 4)) > 60;
    }
    Check("pixels: dense under the text", strong * 10 >= measured * 7);
    // The seal: vermilion in its middle's corner.
    const int sealY = m.padTop + (m.titleCap + m.ruleGap + m.ruleThick + m.bodyGap + m.bodyCap - m.seal) / 2;
    const uint32_t red = at(m.padLeft + m.seal / 6, sealY + m.seal / 6);
    Check("pixels: the seal is vermilion", (red & 0xFF) > 120 && ((red >> 8) & 0xFF) < 70 && ((red >> 16) & 0xFF) < 60);
    // The rule: gold under the title.
    const int ruleY = m.padTop + l.titleCap + m.ruleGap;
    bool gold = false;
    for (int dy = 0; dy <= m.ruleThick + 1 && !gold; ++dy) {
        const uint32_t g = at(m.textX + 40, ruleY + dy);
        gold = (g & 0xFF) > 150 && ((g >> 8) & 0xFF) > 110 && ((g >> 16) & 0xFF) < 110;
    }
    Check("pixels: a gold rule", gold);
    // The same every time (no shimmer when a readout is drawn again), with or without the kept wash.
    dp::Canvas again(dp::kBannerMaxW, dp::kBannerMaxH, false);
    ba::Draw(&again, l, m);
    Check("pixels: the same every time", again.pixels == c.pixels);
    painter.Draw(&again, l, m);  // over itself: not the same (an over), but the kept wash is reused
    // BGRA: red and blue swapped.
    dp::Canvas bgra(dp::kBannerMaxW, dp::kBannerMaxH, true);
    ba::Draw(&bgra, l, m);
    const uint32_t b = bgra.pixels[static_cast<size_t>(sealY + m.seal / 6) * bgra.width + m.padLeft + m.seal / 6];
    Check("pixels: BGRA swapped", ((b >> 16) & 0xFF) == (red & 0xFF) && (b & 0xFF) == ((red >> 16) & 0xFF));
    // A raid's rule in vermilion.
    const ba::Laid raid = ba::Lay("The war: Resistance, a village is free: raids begin", ba::Kind::Auto, m);
    dp::Canvas r(dp::kBannerMaxW, dp::kBannerMaxH, false);
    ba::Draw(&r, raid, m);
    bool vermilion = false;
    for (int dy = 0; dy <= m.ruleThick + 1 && !vermilion; ++dy) {
        const uint32_t g = r.pixels[static_cast<size_t>(m.padTop + raid.titleCap + m.ruleGap + dy) * r.width + m.textX + 40];
        vermilion = (g & 0xFF) > 150 && ((g >> 8) & 0xFF) < 100;
    }
    Check("pixels: a raid's rule in vermilion", vermilion);
}

void MotionChecks() {
    Check("motion: starts clear and out", ba::MotionAt(0, 3000).alpha == 0.0f &&
                                              std::fabs(ba::MotionAt(0, 3000).slideDeg - ba::kSlideInDeg) < 1e-4f);
    Check("motion: in after 250 ms", ba::MotionAt(ba::kFadeInMs, 3000).alpha == 1.0f && ba::MotionAt(ba::kFadeInMs, 3000).slideDeg == 0.0f);
    float last = -1.0f;
    bool rising = true;
    for (uint64_t t = 0; t <= ba::kFadeInMs; t += 10) {
        const float a = ba::MotionAt(t, 3000).alpha;
        rising = rising && a >= last;
        last = a;
    }
    Check("motion: fades in", rising);
    bool falling = true;
    last = 2.0f;
    for (uint64_t t = 3000 - ba::kFadeOutMs; t <= 3000; t += 10) {
        const float a = ba::MotionAt(t, 3000).alpha;
        falling = falling && a <= last;
        last = a;
    }
    Check("motion: fades out", falling && ba::MotionAt(3000, 3000).alpha == 0.0f && ba::MotionAt(4000, 3000).alpha == 0.0f &&
                                   ba::MotionAt(3000, 3000).slideDeg > 0.0f);
    Check("motion: whole in the middle", ba::MotionAt(1500, 3000).alpha == 1.0f);
    // A readout (Ki, Resolve: 600 ms a refresh, refreshed every 300): never in its fade-out.
    bool steady = true;
    for (uint64_t shown = ba::kFadeInMs; shown < 5000; shown += 300) {
        steady = steady && ba::MotionAt(shown + 300 - 16, shown + 600).alpha == 1.0f;
    }
    Check("motion: a refreshed readout does not dip", steady);
    Check("motion: steps", ba::AlphaStep(0.0f) == 0 && ba::AlphaStep(1.0f) == ba::kAlphaSteps && ba::AlphaStep(-1.0f) == 0 &&
                               ba::AlphaStep(2.0f) == ba::kAlphaSteps);
    dp::Canvas a(4, 1, false), b;
    a.pixels = {0xFF804020u, 0x80402010u, 0u, 0xFFFFFFFFu};
    ba::Faded(a, &b, ba::kAlphaSteps);
    Check("fade: whole is the same", b.pixels == a.pixels);
    ba::Faded(a, &b, 0);
    Check("fade: none is clear", b.pixels[0] == 0 && b.pixels[3] == 0);
    ba::Faded(a, &b, ba::kAlphaSteps / 2);
    Check("fade: half is half", (b.pixels[3] >> 24) >= 126 && (b.pixels[3] >> 24) <= 128 && (b.pixels[0] & 0xFF) == 0x10);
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

tsv::war::TableIn TalesIn() {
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
    return in;
}

ig::Machine TalesMachine(const ig::PageContent& page) {
    ig::Machine m;
    m.Open({"Inventory", "War table", "Equipment"});
    m.ShowPage(1);
    m.SetContent(page);
    return m;
}

void Tales() {
    const ig::PageContent page = tsv::war::TalesPage(TalesIn());
    int chosen = 0;
    for (const ig::PageRow& r : page.rows) chosen += r.chosen;
    Check("tales: one row chosen", chosen == 1 && page.rows[1].chosen && page.rows[1].ticked && page.rows[1].tag == "Tracked" &&
                                       page.rows[0].tag.empty() && !page.rows[0].chosen);
    Check("tales: the line says what is tracked", page.lines[0].find("Tracking: Town.") != std::string::npos);
    tsv::war::TableIn none = TalesIn();
    none.journal.tracked = 0;
    const ig::PageContent free = tsv::war::TalesPage(none);
    Check("tales: nothing tracked, nothing chosen", !free.rows[0].chosen && !free.rows[1].chosen &&
                                                        free.lines[0].find("Pick one to track.") != std::string::npos);
    tsv::war::TableIn ended = TalesIn();
    ended.journal.quests[1].state = tsv::quests::State::Done;
    const ig::PageContent over = tsv::war::TalesPage(ended);
    Check("tales: an ended tale is not chosen", !over.rows[1].chosen && over.rows[1].tag.empty());
    // The loadouts: the worn class chosen with its tag.
    tsv::war::TableIn loadouts;
    loadouts.sw.unlockAll = true;
    loadouts.worn = static_cast<tsv::war::Class>(1);
    const ig::PageContent lp = tsv::war::LoadoutPage(loadouts);
    Check("loadouts: the worn one chosen", lp.rows[1].chosen && lp.rows[1].tag == "Worn" && !lp.rows[0].chosen);

    // The picture: the chosen row's gold bar at its left, its tag at its right; the toast.
    ig::Machine m = TalesMachine(page);
    dp::Canvas c(ig::kWidth, ig::kHeight, false);
    ig::Hand hands[2];
    ig::Draw(&c, m, hands, true);
    const std::vector<ig::Button> buttons = m.Buttons();
    const ig::Button* row = nullptr;
    for (const ig::Button& b : buttons) {
        if (b.item == ig::Item::Row && b.index == 1) row = &b;
    }
    Check("tales: the chosen row is a button", row != nullptr);
    if (row) {
        const uint32_t bar = c.pixels[static_cast<size_t>((row->y0 + row->y1) / 2) * c.width + row->x0 + 3];
        Check("tales: a gold bar", (bar & 0xFF) > 200 && ((bar >> 8) & 0xFF) > 160 && ((bar >> 16) & 0xFF) < 150);
        int gold = 0;
        for (int x = row->x1 - 120; x < row->x1 - 12; ++x) {
            const uint32_t p = c.pixels[static_cast<size_t>((row->y0 + row->y1) / 2) * c.width + x];
            gold += (p & 0xFF) > 200 && ((p >> 8) & 0xFF) > 160 && ((p >> 16) & 0xFF) < 150;
        }
        Check("tales: the tag at the right", gold > 4);
        // A warmer red than a plain row (the Warcamp row under it), at the same height in each.
        const ig::Button* plain = nullptr;
        for (const ig::Button& b : buttons) {
            if (b.item == ig::Item::Row && b.index == 2) plain = &b;
        }
        const int mx = (row->x0 + row->x1) / 2 + 60;
        const uint32_t bg = c.pixels[static_cast<size_t>(row->y0 + 6) * c.width + mx];
        const uint32_t pl = plain ? c.pixels[static_cast<size_t>(plain->y0 + 6) * c.width + mx] : 0xFFFFFFFFu;
        Check("tales: a warmer red", (bg & 0xFF) > (pl & 0xFF));
    }
    // The toast: set, drawn over the panel's foot, gone after its time and on another page.
    m.SetToast("Tracking: Town", 1000);
    dp::Canvas art;
    ig::ToastArt(&art, m.toast(), false);
    Check("toast: its picture", art.width == ig::kToastW && art.height >= 60 && art.height <= ig::kToastBottom - ig::kRowsBottom);
    dp::Canvas with(ig::kWidth, ig::kHeight, false);
    ig::Draw(&with, m, hands, true, &art);
    int changed = 0, above = 0;
    for (int y = 0; y < ig::kHeight; ++y) {
        for (int x = 0; x < ig::kWidth; ++x) {
            const size_t i = static_cast<size_t>(y) * ig::kWidth + x;
            if (with.pixels[i] != c.pixels[i]) {
                ++changed;
                above += y < ig::kToastBottom - art.height;
            }
        }
    }
    Check("toast: drawn at the foot only", changed > 1000 && above == 0);
    Check("toast: not yet over", !m.ExpireToast(999) && !m.toast().empty());
    Check("toast: over in time", m.ExpireToast(1000) && m.toast().empty() && !m.ExpireToast(2000));
    m.SetToast("Tracking: Town", 5000);
    m.ShowPage(0);
    Check("toast: another page takes it down", m.toast().empty());
}

void Dump(const std::string& dir, const std::string& name, const dp::Canvas& c, int w, int h) {
    const std::string path = dir + "\\" + name + ".rgba";
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::printf("could not write %s\n", path.c_str());
        return;
    }
    std::fprintf(f, "%d %d\n", w, h);
    for (int y = 0; y < h; ++y) std::fwrite(&c.pixels[static_cast<size_t>(y) * c.width], 4, static_cast<size_t>(w), f);
    std::fclose(f);
}

// The pictures for tools/banner_image.py: every kind (with the system's fonts), the old look of
// the same words (before), the slide and fade's first frames, the Tales page tracked and just picked.
int Preview(const std::string& dir) {
    g_logToStdout = true;
    dp::wideglyphs::Install();
    const char* samples[][2] = {
        {"fortress", "Town: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it"},
        {"raid", "The war: Resistance, a village is free: raids begin"},
        {"tale", "Tale: drive the Mongols out of Komatsu Forge"},
        {"tracking", "Tracking: Town"},
        {"ki", "Ki [###--] 3/5, next 25%"},
        {"resolve", "Resolve [###] 3.0"},
        {"ability", "Hachiman's Fury: 3.8 Ki, you have 1 (+0.8)"},
        {"item", "Got: Traveler's Attire"},
        {"warning", "LOW HEALTH\nGourd to your mouth, trigger: heal"},
        {"notice", "Notice: the war table is ready"},
    };
    const ba::Metrics m = ba::StripMetrics();
    ba::Painter painter;
    for (const auto& s : samples) {
        const ba::Laid l = ba::Lay(s[1], ba::Kind::Auto, m);
        dp::Canvas c(m.width, l.height, false);
        painter.Draw(&c, l, m);
        Dump(dir, s[0], c, m.width, l.height);
        std::printf("%-9s %-8s %d row(s), title %d px%s: %s\n", s[0], ba::KindName(l.kind), static_cast<int>(l.rows.size()),
                    l.titleCap, l.cut ? " (cut)" : "", l.title.c_str());
        // Before: the shared look of the wrapped strip (vr_ui.txt style shared).
        const bannerlayout::Fit fit = bannerlayout::FitText(s[1]);
        const dp::BannerStyle style = dp::WrapStyle(static_cast<int>(fit.rows.size()));
        dp::Canvas old(dp::kBannerMaxW, dp::kBannerMaxH, false);
        dp::DrawBanner(&old, fit.Joined(), style, true);
        Dump(dir, std::string("before_") + s[0], old, style.widthPx, style.heightPx);
    }
    // The motion: the tracking banner's first 250 ms.
    {
        const ba::Laid l = ba::Lay("Tracking: Town", ba::Kind::Auto, m);
        dp::Canvas art(m.width, l.height, false), frame;
        painter.Draw(&art, l, m);
        for (uint64_t t : {0ull, 40ull, 80ull, 125ull, 175ull, 250ull}) {
            const ba::Motion mo = ba::MotionAt(t, 3500);
            ba::Faded(art, &frame, std::max(ba::AlphaStep(mo.alpha), t == 0 ? 1 : 0));
            char name[64];
            std::snprintf(name, sizeof(name), "motion_%03llu_%d", static_cast<unsigned long long>(t),
                          static_cast<int>(mo.slideDeg * ba::kStripPxPerDeg + 0.5f));
            Dump(dir, name, frame, m.width, l.height);
        }
    }
    // The Tales page: tracked; and just picked (the toast), the laser still on the picked row.
    ig::Machine menu = TalesMachine(tsv::war::TalesPage(TalesIn()));
    ig::Hand hands[2];
    for (const ig::Button& b : menu.Buttons()) {
        if (b.item != ig::Item::Row || b.index != 1) continue;
        hands[1].onPanel = true;
        hands[1].u = (static_cast<float>(b.x0) + 0.7f * static_cast<float>(b.x1 - b.x0)) / static_cast<float>(ig::kWidth);
        hands[1].v = 0.5f * static_cast<float>(b.y0 + b.y1) / static_cast<float>(ig::kHeight);
    }
    ig::Input hover;
    hover.hand[1] = hands[1];
    menu.Update(hover);  // the laser on it: lit, as it is the moment after the click
    dp::Canvas page(ig::kWidth, ig::kHeight, false);
    ig::Draw(&page, menu, hands, true);
    Dump(dir, "tales", page, ig::kWidth, ig::kHeight);
    menu.SetStatus("Tracking: Town");
    menu.SetToast("Tracking: Town", 3000);
    dp::Canvas toast;
    ig::ToastArt(&toast, menu.toast(), false);
    ig::Draw(&page, menu, hands, true, &toast);
    Dump(dir, "tales_picked", page, ig::kWidth, ig::kHeight);
    std::printf("preview written to %s\n", dir.c_str());
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 2 && std::string(argv[1]) == "--preview") return Preview(argv[2]);
    Kinds();
    Parts();
    Layout();
    Sizes();
    Pixels();
    MotionChecks();
    Tales();
    // The system's fonts, when there are some: a title letter comes back sized by its capitals.
    dp::wideglyphs::Install();
    const ba::FaceGlyphFn fn = ba::FaceSource().load();
    const dp::WideGlyph* h = fn ? fn(ba::Face::Title, 'H', 39) : nullptr;
    if (h) {
        Check("fonts: a capital H as tall as asked", h->h >= 37 && h->h <= 41 && h->top < 0 && h->advance > 20);
        const dp::WideGlyph* x = fn(ba::Face::Body, 'x', 29);
        Check("fonts: the detail's x-height about 0.7 of its capitals", x && x->h >= 18 && x->h <= 23);
    } else {
        std::printf("fonts: none of the banner faces on this system (the 5x8 font is used)\n");
    }
    std::printf("banner_art_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
