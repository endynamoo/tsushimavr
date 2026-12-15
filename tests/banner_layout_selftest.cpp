// Offline checks for the mod's own text in the headset (src/xr/BannerLayout.h): a banner's text
// fitted to its strip (wrap, a title and the detail, the cut), the queue that decides who has the
// strip (one-shots wait, a prompt holds it, readouts only take it free, nothing up past its
// most), and the bands (the left band clear of the HUD's bottom-left content, the subtitles and
// the top left; the debug panel clear of it; letters at least 0.6 deg).
//
//   build\bin\banner_layout_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "xr/BannerLayout.h"
#include "xr/HudLayout.h"
#include "xr/VrUi.h"

using namespace tsv;
namespace bl = tsv::bannerlayout;
namespace dp = tsv::debugpanel;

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

bool RowsFit(const bl::Fit& f, int cols, int rows) {
    if (static_cast<int>(f.rows.size()) > rows || f.rows.empty()) return false;
    for (const std::string& r : f.rows) {
        if (static_cast<int>(r.size()) > cols) return false;
    }
    return true;
}

void Fit() {
    // Today's long lines (tsushimavr*.log, 2026-12-15).
    const bl::Fit town = bl::FitText("Town: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it");
    Check("fit: the stronghold line in rows", RowsFit(town, bl::kCols, bl::kRows));
    Check("fit: the stronghold line whole", !town.cut);
    Check("fit: its title", town.titled && town.rows[0] == "Town: stronghold (level 3)");
    Check("fit: its detail wrapped at words",
          town.rows.size() == 3 && town.rows[1] == "+6 Mongols, 2 Oni, a counter wave," &&
              town.rows[2] == "the fallen around it");

    const bl::Fit war = bl::FitText("The war: Resistance, a village is free: raids begin");
    Check("fit: the war line in rows", RowsFit(war, bl::kCols, bl::kRows) && !war.cut);
    Check("fit: the war line's title is the longest that fits (38 letters do not)",
          war.titled && war.rows[0] == "The war");
    Check("fit: the war title fits a row", static_cast<int>(war.rows[0].size()) <= bl::kCols);

    const bl::Fit fury = bl::FitText("Hachiman's Fury: 3.8 Ki, you have 1 (+0.8)");
    Check("fit: an ability's cost", fury.titled && fury.rows.size() == 2 && fury.rows[0] == "Hachiman's Fury" &&
                                        fury.rows[1] == "3.8 Ki, you have 1 (+0.8)");

    const bl::Fit ki = bl::FitText("Ki [###--] 3/5, next 25%  +1 Ki");
    Check("fit: the Ki line one row, nothing lost", ki.rows.size() == 1 && ki.rows[0].find("+1 Ki") != std::string::npos);

    const bl::Fit item = bl::FitText("Got: new item");
    Check("fit: a short line as it is", item.rows.size() == 1 && item.rows[0] == "Got: new item" && !item.titled);

    // The caller's rows stay rows (the prompt words, VrUi.h PromptText).
    const bl::Fit downed = bl::FitText(vrui::PromptText(true));
    Check("fit: DOWNED's rows", RowsFit(downed, bl::kCols, bl::kRows) && !downed.cut && downed.rows[0] == "DOWNED");
    const bl::Fit low = bl::FitText(vrui::PromptText(false));
    Check("fit: LOW HEALTH's rows", RowsFit(low, bl::kCols, bl::kRows) && !low.cut && low.rows[0] == "LOW HEALTH");

    // Too long: cut, and the cut is marked.
    std::string longText = "Title: ";
    for (int i = 0; i < 40; ++i) longText += "word ";
    const bl::Fit cut = bl::FitText(longText);
    Check("fit: too long is cut to the rows", RowsFit(cut, bl::kCols, bl::kRows) && cut.cut);
    Check("fit: the cut ends in ...", cut.rows.back().size() >= 3 &&
                                          cut.rows.back().substr(cut.rows.back().size() - 3) == "...");
    // A word longer than a row.
    const bl::Fit word = bl::FitText(std::string(120, 'x'));
    Check("fit: a long word is broken", RowsFit(word, bl::kCols, bl::kRows) && word.cut);
    // The coach's strip: two rows of 48.
    const int coachCols = dp::BannerColumns(dp::kTwoRowBanner);
    const bl::Fit coach = bl::FitText("Block: raise the sword across you\nThen strike when the enemy opens up", coachCols, 2);
    Check("fit: the coach's two rows kept", coach.rows.size() == 2 && !coach.cut);
    const bl::Fit coach3 = bl::FitText("one\ntwo\nthree", coachCols, 2);
    Check("fit: a third row cut", coach3.rows.size() == 2 && coach3.cut);
    // Control letters.
    const bl::Fit tabs = bl::FitText("a\tb\rc\x01");
    Check("fit: tabs and CRs as blanks, controls dropped", tabs.rows.size() == 1 && tabs.rows[0] == "a b c");
    Check("fit: empty", bl::FitText("").rows.size() == 1);
    Check("fit: joined", town.Joined() == town.rows[0] + "\n" + town.rows[1] + "\n" + town.rows[2]);
}

bl::Item Once(const char* text, uint64_t ms = 5000) {
    bl::Item i;
    i.text = text;
    i.ms = ms;
    i.kind = bl::Kind::Once;
    return i;
}
bl::Item Live(const char* text, uint64_t ms = 600, int tag = 0) {
    bl::Item i;
    i.text = text;
    i.ms = ms;
    i.kind = bl::Kind::Live;
    i.tag = tag;
    return i;
}
bl::Item Prompt(const char* text) {
    bl::Item i;
    i.text = text;
    i.ms = 700;
    i.kind = bl::Kind::Prompt;
    return i;
}

void Queue() {
    using V = bl::Verdict;
    {
        bl::Queue q;
        Check("queue: a free strip shows", q.Ask(Once("Town: alerted"), 1000) == V::Show);
        Check("queue: a second one-shot waits", q.Ask(Once("Roadblock: alerted"), 1100) == V::Queued);
        Check("queue: the same text is dropped", q.Ask(Once("Roadblock: alerted"), 1200) == V::Duplicate &&
                                                     q.Ask(Once("Town: alerted"), 1200) == V::Duplicate);
        Check("queue: one waiting", q.Waiting() == 1);
        Check("queue: the first keeps its least time", !q.Pump(1000 + bl::kLeastShowMs - 1));
        Check("queue: then the next is up", q.Pump(1000 + bl::kLeastShowMs) && q.Current().text == "Roadblock: alerted");
        Check("queue: none left", q.Waiting() == 0 && !q.Pump(1000 + bl::kLeastShowMs + 10));
        Check("queue: a readout waits for the one-shot", q.Ask(Live("Ki 3/5"), 4000) == V::Refused);
        const uint64_t until = q.Until();
        Check("queue: the strip frees at its time", q.Up(until - 1) && !q.Up(until));
        Check("queue: a readout on a free strip", q.Ask(Live("Ki 3/5"), until) == V::Show);
        Check("queue: its next text is the same banner", q.Ask(Live("Ki 4/5"), until + 100) == V::Same);
        Check("queue: another place is a new banner", q.Ask(Live("coach", 600, 1), until + 200) == V::Show);
        Check("queue: a one-shot takes a readout's strip", q.Ask(Once("Got: new item"), until + 300) == V::Show);
    }
    {
        // Nothing up past kMostShowMs.
        bl::Queue q;
        q.Ask(Once("long", 60000), 0);
        Check("queue: at most kMostShowMs", q.Until() == bl::kMostShowMs);
        bl::Queue z;
        z.Ask(Once("zero", 0), 10);
        Check("queue: a zero time is not forever", z.Until() == 11);
    }
    {
        // The flicker of 2026-12-15 13:21: LOW HEALTH 4 times a second, Ki between them.
        bl::Queue q;
        int swaps = 0;
        std::string last;
        for (uint64_t t = 0; t < 3000; t += 50) {
            if (t % 250 == 0 && q.Ask(Prompt("LOW HEALTH"), t) == V::Show && last != "LOW HEALTH") ++swaps, last = "LOW HEALTH";
            if (t % 100 == 0) {
                const V v = q.Ask(Live("Ki [####-] 4/5"), t);
                if ((v == V::Show || v == V::Same) && last != "Ki") ++swaps, last = "Ki";
            }
        }
        Check("queue: the prompt holds the strip (no swaps with Ki)", swaps == 1);
        // The prompt gone (no ask for 700 ms): Ki comes back.
        Check("queue: Ki after the prompt", q.Ask(Live("Ki [####-] 4/5"), 2750 + 700) == V::Show);
    }
    {
        // A prompt over a one-shot: the one-shot comes back after it.
        bl::Queue q;
        q.Ask(Once("Got: new item", 4000), 0);
        Check("queue: a prompt takes a one-shot's strip", q.Ask(Prompt("LOW HEALTH"), 1000) == V::Show);
        Check("queue: the one-shot waits", q.Waiting() == 1);
        Check("queue: a one-shot waits for the prompt", q.Ask(Once("Town: alerted"), 1100) == V::Queued);
        Check("queue: not while the prompt is asked", !q.Pump(1500));
        Check("queue: the item back after the prompt", q.Pump(1700) && q.Current().text == "Got: new item");
        Check("queue: with what it had left", q.Until() == 1700 + 3000);
        Check("queue: then the next", q.Pump(1700 + bl::kLeastShowMs) && q.Current().text == "Town: alerted");
    }
    {
        // Never piling up: at most kMostWaiting, and none older than kMostWaitMs.
        bl::Queue q;
        q.Ask(Once("first"), 0);
        const char* more[] = {"a", "b", "c", "d", "e", "f"};
        for (const char* m : more) q.Ask(Once(m), 10);
        Check("queue: at most kMostWaiting wait", q.Waiting() == bl::kMostWaiting && q.Dropped() == 2);
        bl::Queue old;
        old.Ask(Prompt("DOWNED"), 0);
        old.Ask(Once("Town: alerted"), 0);
        for (uint64_t t = 0; t <= bl::kMostWaitMs + 500; t += 250) old.Ask(Prompt("DOWNED"), t);
        old.Pump(bl::kMostWaitMs + 600);
        Check("queue: a one-shot waiting too long is dropped", old.Waiting() == 0 && old.Dropped() == 1 &&
                                                                   old.Current().text == "DOWNED");
        q.Clear();
        Check("queue: cleared", q.Waiting() == 0 && !q.Up(20));
    }
}

void Layout() {
    const vrui::Settings v = vrui::Parse(true, "on");
    const hud::Settings h = vrui::HudBase(v);
    const hud::Part* parts = hud::Parts();
    for (float aspect : {0.5625f, 0.9f, bl::kAssumedAspect, 1.25f}) {
        char name[160];
        const bl::Box corner = bl::PartBox(h, parts[0], aspect, bl::kCornerContentV, parts[0].v1);
        const bl::Box top = bl::PartBox(h, parts[2], aspect, parts[2].v0, parts[2].v1);
        const bl::Box subs = bl::SubtitlesBox(h, v, aspect);
        float yaw = -1.0f;
        for (int rows = 1; rows <= bl::kRows; ++rows) {
            const bl::Placed p = bl::PlaceLeft(h, v, dp::WrapStyle(rows), aspect);
            std::snprintf(name, sizeof(name), "layout: left band clear (aspect %.2f, %d rows)", aspect, rows);
            Check(name, p.clear && !bl::Overlap(p.box, corner) && !bl::Overlap(p.box, top) && !bl::Overlap(p.box, subs));
            std::snprintf(name, sizeof(name), "layout: left band comfortable (aspect %.2f, %d rows)", aspect, rows);
            Check(name, p.box.left <= bl::kMostOutDeg + 0.01f && p.box.bottom >= bl::kLowestDeg && p.box.top < 0.0f &&
                            p.box.right > 0.0f);
            std::snprintf(name, sizeof(name), "layout: left band's yaw the same for any rows (aspect %.2f)", aspect);
            if (yaw >= 0.0f) Check(name, std::fabs(yaw - p.yaw) < 0.01f);
            yaw = p.yaw;
            std::snprintf(name, sizeof(name), "layout: left band sits on the corner's content (aspect %.2f)", aspect);
            Check(name, std::fabs(p.box.bottom - (corner.top + bl::kGap)) < 0.01f);
        }
        // The old place (20 left, 26 down) covered the HUD's bottom-left content.
        float w = 0, hh = 0;
        bl::StripDegrees(dp::kItemBanner, 1.0f, &w, &hh);
        std::snprintf(name, sizeof(name), "layout: the old place was on the HUD's corner (aspect %.2f)", aspect);
        Check(name, bl::Overlap(bl::Centred(20.0f, -30.0f, w, hh), corner));
        // The debug panel at its default place: kept clear of the band.
        const dp::Settings panel;
        const bl::Box band = bl::LeftBandBox(h, v, aspect);
        const float pitch = bl::PanelPitch(panel, band);
        const float pw = vrui::AngleDeg(dp::kWidthM, panel.distance), ph = vrui::AngleDeg(dp::kHeightM, panel.distance);
        std::snprintf(name, sizeof(name), "layout: the debug panel clear of the band (aspect %.2f)", aspect);
        Check(name, !bl::Overlap(bl::Centred(panel.yawDeg, pitch, pw, ph), band));
    }
    // With the subtitles in the HUD's row, nothing pushes the band out: over the corner's middle.
    const vrui::Settings row = vrui::Parse(true, "subtitles row");
    const bl::Placed r = bl::PlaceLeft(vrui::HudBase(row), row, dp::WrapStyle(1));
    const bl::Box corner = bl::PartBox(vrui::HudBase(row), hud::Parts()[0], bl::kAssumedAspect, bl::kCornerContentV, 1.0f);
    Check("layout: subtitles in the row: the band over the corner", std::fabs(r.yaw - corner.Yaw()) < 0.01f && r.clear);
    // A panel moved by debug_panel.txt stays where it was put.
    dp::Settings moved;
    moved.yawDeg = -35.0f;
    Check("layout: a moved panel is not the default", !bl::PanelAtDefault(moved) && bl::PanelAtDefault(dp::Settings{}));
    Check("layout: a panel away from the band keeps its pitch",
          bl::PanelPitch(moved, bl::LeftBandBox(vrui::HudBase(vrui::Parse(true, "on")), vrui::Parse(true, "on"))) ==
              moved.pitchDeg);
    // Boxes.
    Check("box: overlap", bl::Overlap(bl::Centred(0, 0, 2, 2), bl::Centred(1, 1, 2, 2)));
    Check("box: apart", !bl::Overlap(bl::Centred(0, 0, 2, 2), bl::Centred(3, 0, 2, 2)));
    Check("box: touching is apart", !bl::Overlap(bl::Centred(0, 0, 2, 2), bl::Centred(2, 0, 2, 2)));
    Check("box: the gap counts", bl::Overlap(bl::Centred(0, 0, 2, 2), bl::Centred(2.5f, 0, 2, 2), 1.0f));
}

void Letters() {
    for (int rows = 1; rows <= bl::kRows; ++rows) {
        Check("letters: the wrapped strip at least 0.6 deg", bl::LetterDeg(dp::WrapStyle(rows), 1.0f) >= vrui::kComfortLetterDeg);
    }
    Check("letters: the coach's strip at least 0.6 deg", bl::LetterDeg(dp::kTwoRowBanner, 1.0f) >= vrui::kComfortLetterDeg);
    Check("letters: the item strip at least 0.6 deg", bl::LetterDeg(dp::kItemBanner, 1.0f) >= vrui::kComfortLetterDeg);
    Check("letters: the least banner_scale still legible", bl::LetterDeg(dp::kWrapBanner, 0.5f) >= vrui::kLeastLetterDeg - 0.05f);
    // The strip's image.
    Check("strip: 36 columns", bl::kCols == 36);
    Check("strip: rows grow its height", dp::WrapStyle(1).heightPx < dp::WrapStyle(2).heightPx &&
                                             dp::WrapStyle(2).heightPx < dp::WrapStyle(3).heightPx);
    Check("strip: clamped rows", dp::WrapStyle(0).rows == 1 && dp::WrapStyle(9).rows == bl::kRows);
    Check("strip: fits the swapchain", dp::kWrapBanner.widthPx <= dp::kBannerMaxW && dp::kWrapBanner.heightPx <= dp::kBannerMaxH);
    // Three rows drawn, nothing under them.
    dp::Canvas c(dp::kBannerMaxW, dp::kBannerMaxH, false);
    dp::DrawBanner(&c, bl::FitText("Town: stronghold (level 3): +6 Mongols, 2 Oni, a counter wave, the fallen around it").Joined(),
                   dp::kWrapBanner, true);
    int drawnBelow = 0, drawnIn = 0;
    for (int y = 0; y < dp::kBannerMaxH; ++y) {
        for (int x = 0; x < dp::kBannerMaxW; ++x) {
            const uint32_t px = c.pixels[static_cast<size_t>(y) * dp::kBannerMaxW + x];
            if (y >= dp::kWrapBanner.heightPx || x >= dp::kWrapBanner.widthPx) drawnBelow += px != 0;
            else drawnIn += px != 0;
        }
    }
    Check("strip: drawn in its rectangle only", drawnIn > 0 && drawnBelow == 0);
}

}  // namespace

int main() {
    Fit();
    Queue();
    Layout();
    Letters();
    {
        const vrui::Settings v = vrui::Parse(true, "on");
        const bl::Placed p1 = bl::PlaceLeft(vrui::HudBase(v), v, dp::WrapStyle(1));
        const bl::Placed p3 = bl::PlaceLeft(vrui::HudBase(v), v, dp::WrapStyle(3));
        std::printf("left band (vr_ui.txt defaults, aspect %.2f): %.1f deg left (%.1f to %.1f), %.1f to %.1f deg down "
                    "(1 row to %.1f); letters %.2f deg; debug panel pitch %.1f\n",
                    bl::kAssumedAspect, p1.yaw, p1.box.right, p1.box.left, -p1.box.bottom, -p3.box.top, -p1.box.top,
                    bl::LetterDeg(dp::kWrapBanner, 1.0f), bl::PanelPitch(dp::Settings{}, p3.box));
    }
    std::printf("banner_layout_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
