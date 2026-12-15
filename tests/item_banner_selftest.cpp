// Offline checks for a new item without a stop (src/game/ItemBanner.h): item_banner.txt, the
// banner's text, the pairing of a script's time stop, a reward screen and the HUD's card, the
// quick paths in PromptStop.h and Progression.h, and the banner's strip (debug/DebugPanel.h).
//   build\bin\item_banner_selftest.exe

#include <cstdio>
#include <string>

#include "debug/DebugPanel.h"
#include "game/ItemBanner.h"
#include "game/Progression.h"
#include "game/PromptStop.h"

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

using namespace tsv;
namespace ib = tsv::itembanner;

void TestParse() {
    const ib::Config none = ib::Parse(false, "");
    Check("parse: no file is off", !none.on);
    const ib::Config empty = ib::Parse(true, "");
    Check("parse: an empty file is on", empty.on && !empty.unknown);
    Check("parse: defaults", empty.seconds == 4.0f && empty.yawDeg == 20.0f && empty.pitchDeg == -30.0f);
    Check("parse: on", ib::Parse(true, "on\n").on);
    Check("parse: OFF", !ib::Parse(true, "OFF").on);
    const ib::Config c = ib::Parse(true, "on seconds 6 yaw 25 pitch -20 # a comment off\n");
    Check("parse: numbers", c.on && c.seconds == 6.0f && c.yawDeg == 25.0f && c.pitchDeg == -20.0f);
    Check("parse: the comment ignored", !c.unknown);
    Check("parse: seconds clamped", ib::Parse(true, "seconds 99").seconds == 15.0f &&
                                        ib::Parse(true, "seconds 0").seconds == 1.0f);
    Check("parse: pitch clamped", ib::Parse(true, "pitch -90").pitchDeg == -60.0f);
    Check("parse: a word not understood", ib::Parse(true, "on banana").unknown);
    Check("parse: a number's word with no number", ib::Parse(true, "seconds").unknown);
    Check("parse: a bad number", ib::Parse(true, "seconds x").unknown);
    Check("parse: game banners not by default", !empty.gameBanners);
    Check("parse: game", ib::Parse(true, "on game").gameBanners && !ib::Parse(true, "on game").unknown);
    // The banner only for the mod's loot (2026-12-11); the game's own items with `game`.
    ib::Verdict named;
    named.banner = true;
    named.source = ib::Source::Named;
    ib::Verdict stop;
    stop.banner = true;
    stop.source = ib::Source::PromptStop;
    ib::Verdict quiet;
    quiet.source = ib::Source::Named;
    Check("banner: the mod's loot", ib::ShowsBanner(named, empty));
    Check("banner: not the game's item", !ib::ShowsBanner(stop, empty));
    Check("banner: the game's item with game", ib::ShowsBanner(stop, ib::Parse(true, "game")));
    Check("banner: nothing asked", !ib::ShowsBanner(quiet, ib::Parse(true, "game")));
}

void TestText() {
    Check("text: generic", ib::BannerText("") == "Got: new item");
    Check("text: tool fallback", ib::BannerText("", ib::DefaultName(ib::Source::ToolCard)) == "Got: new tool");
    Check("text: a name", ib::BannerText("Traveler's Attire") == "Got: Traveler's Attire");
    Check("text: blanks run together", ib::BannerText("  Sticky \t Bomb \n") == "Got: Sticky Bomb");
    Check("text: unprintable dropped", ib::BannerText("Ka\x01ta\xC3\xA9na") == "Got: Katana");
    Check("text: only unprintable is the fallback", ib::BannerText("\x01\x02") == "Got: new item");
    const std::string longText =
        ib::BannerText("The Ghost Armor of the Long Winter Night, Worn by the Last Onryo of Tsushima");
    Check("text: cut to fit", static_cast<int>(longText.size()) <= ib::kMostChars &&
                                  longText.substr(longText.size() - 3) == "...");
    Check("text: fits the strip", ib::kMostChars <= debugpanel::BannerColumns(debugpanel::kWrapBanner) * 2);
    Check("text: a 40-letter name whole", ib::BannerText("The Ghost Armor of the Long Winter Night") ==
                                               "Got: The Ghost Armor of the Long Winter Night");
    Check("screens: 83 and 85 are items", ib::IsItemScreen(83) && ib::IsItemScreen(85) &&
                                              !ib::IsItemScreen(86) && !ib::IsItemScreen(56));
    Check("screens: 85 is a tool", ib::ScreenSource(85) == ib::Source::ToolCard &&
                                       ib::ScreenSource(83) == ib::Source::RewardCard);
}

void TestTracker() {
    // The log's case (13:18:47): the stop, then the HUD's card 14 ms later.
    {
        ib::Tracker t;
        const ib::Verdict stop = t.NoteStop(1000);
        Check("stop: no banner on its own", !stop.banner && !stop.hideCard);
        const ib::Verdict card = t.HudCard(true, 1014);
        Check("stop then card: card kept off", card.hideCard && card.cardHidden);
        Check("stop then card: one banner", card.banner && card.text == "Got: new item" &&
                                                card.source == ib::Source::PromptStop);
        const ib::Verdict next = t.HudCard(true, 1030);
        Check("card held: still off, no new banner", next.hideCard && !next.banner && !next.cardHidden);
        const ib::Verdict later = t.HudCard(true, 14000);
        Check("card held 13 s: still off", later.hideCard && !later.banner);
        const ib::Verdict gone = t.HudCard(false, 14100);
        Check("card gone: logged", gone.cardBack && !gone.hideCard);
        Check("card gone: not hiding", !t.Hiding());
    }
    // The card first, the stop a moment later (the XR thread saw it first).
    {
        ib::Tracker t;
        const ib::Verdict card = t.HudCard(true, 5000);
        Check("card alone: shown", !card.hideCard && !card.banner);
        const ib::Verdict stop = t.NoteStop(5100);
        Check("card then stop: kept off", stop.hideCard && stop.cardHidden && stop.banner);
        Check("card then stop: next frame off", t.HudCard(true, 5110).hideCard);
    }
    // A fight's tutorial stop, no card: no banner, nothing hidden; a card long after is shown.
    {
        ib::Tracker t;
        t.NoteStop(1000);
        const ib::Verdict card = t.HudCard(true, 1000 + ib::kPairMs + 500);
        Check("late card: shown", !card.hideCard && !card.banner);
    }
    // A card with nothing near it (a level-up's or a map card): never hidden.
    {
        ib::Tracker t;
        Check("lone card: shown", !t.HudCard(true, 100).hideCard);
        Check("lone card: still shown", !t.HudCard(true, 5000).hideCard);
    }
    // A reward screen: its banner at once; its HUD card kept off without a second banner.
    {
        ib::Tracker t;
        const ib::Verdict screen = t.NoteScreen(85, 2000);
        Check("tool screen: banner", screen.banner && screen.text == "Got: new tool" &&
                                         screen.source == ib::Source::ToolCard);
        const ib::Verdict card = t.HudCard(true, 2050);
        Check("tool screen's card: off, no second banner", card.hideCard && !card.banner);
        t.NoteStop(2100);
        Check("its stop too: still one banner", !t.HudCard(true, 2110).banner);
    }
    {
        ib::Tracker t;
        Check("reward screen: new item", t.NoteScreen(83, 10).text == "Got: new item");
        Check("other screen: nothing", !t.NoteScreen(86, 20).banner);
    }
    // Two items a few seconds apart (bout 250's two batches): a banner each.
    {
        ib::Tracker t;
        t.NoteStop(1000);
        Check("batch 1: banner", t.HudCard(true, 1010).banner);
        t.HudCard(false, 4000);
        t.NoteStop(9000);
        Check("batch 2: banner", t.HudCard(true, 9010).banner);
    }
    // A name from an equipment system.
    {
        ib::Tracker t;
        const ib::Verdict v = t.NoteNamed("Kunai", 1);
        Check("named: banner", v.banner && v.text == "Got: Kunai" && v.source == ib::Source::Named);
    }
}

// PromptStop.h: with item_banner.txt on, the game side asks Release at kStopReleaseMs (no A).
void TestPromptStopQuick() {
    promptstop::Entry e;
    e.entity = 0;
    e.id = 7;
    e.factor = 0.0f;
    e.hold = 3.4e38f;
    {
        promptstop::Watch w;
        promptstop::Decision d = w.Update(&e, 1, true, 1000, promptstop::Mode::Release, ib::kStopReleaseMs);
        Check("quick stop: nothing at first sight", d.removeCount == 0 && !d.tapA);
        d = w.Update(&e, 1, true, 1000 + ib::kStopReleaseMs, promptstop::Mode::Release, ib::kStopReleaseMs);
        Check("quick stop: taken away at kStopReleaseMs, no A", d.removeCount == 1 && d.remove[0] == 7 && !d.tapA);
    }
    {
        promptstop::Watch w;
        w.Update(&e, 1, true, 1000, promptstop::Mode::Release);
        const promptstop::Decision d = w.Update(&e, 1, true, 1000 + ib::kStopReleaseMs, promptstop::Mode::Release);
        Check("release default: still kSettleMs", d.removeCount == 0);
    }
    {
        promptstop::Watch w;
        w.Update(&e, 1, false, 1000, promptstop::Mode::Release, ib::kStopReleaseMs);
        const promptstop::Decision d =
            w.Update(&e, 1, false, 5000, promptstop::Mode::Release, ib::kStopReleaseMs);
        Check("quick stop: never out of play", d.removeCount == 0);
    }
}

gamemenu::Screen Pausing() {
    gamemenu::Screen s;
    s.present = true;
    s.shown = true;
    s.active = true;
    s.menu = true;
    s.menuActive = true;
    return s;
}

// Progression.h: with `quick`, 83 and 85 get no A and close at kQuickCloseMs.
void TestProgressionQuick() {
    gamemenu::Screen screens[progression::kScreens] = {};
    screens[85] = Pausing();
    {
        progression::Watch w;
        progression::Decision d = w.Update(screens, progression::kScreens, 1000, progression::Mode::StampOut, true);
        Check("quick card: seen", d.seen == 85);
        d = w.Update(screens, progression::kScreens, 1000 + progression::kFirstTapMs, progression::Mode::StampOut, true);
        Check("quick card: no A", d.tapFor < 0);
        Check("quick card: hidden by then", d.hide == 85);
        screens[85].shown = false;  // hidden, the menu still active: SetActive(0) next
        d = w.Update(screens, progression::kScreens, 1000 + progression::kFirstTapMs + 50,
                     progression::Mode::StampOut, true);
        Check("quick card: not again before the retry", d.deactivate < 0 && d.hide < 0);
        d = w.Update(screens, progression::kScreens, 1000 + progression::kFirstTapMs + progression::kQuickRetryMs,
                     progression::Mode::StampOut, true);
        Check("quick card: SetActive(0) at the retry", d.deactivate == 85);
    }
    screens[85] = Pausing();
    {
        progression::Watch w;
        w.Update(screens, progression::kScreens, 1000, progression::Mode::StampOut, false);
        const progression::Decision d =
            w.Update(screens, progression::kScreens, 1000 + progression::kFirstTapMs, progression::Mode::StampOut, false);
        Check("old card: A first", d.tapFor == 85 && d.hide < 0);
    }
    screens[85] = gamemenu::Screen{};
    screens[86] = Pausing();
    {
        progression::Watch w;
        w.Update(screens, progression::kScreens, 1000, progression::Mode::StampOut, true);
        const progression::Decision d =
            w.Update(screens, progression::kScreens, 1000 + progression::kFirstTapMs, progression::Mode::StampOut, true);
        Check("the upsell: not an item, A as before", d.tapFor == 86);
    }
    screens[86] = gamemenu::Screen{};
    screens[83] = Pausing();
    {
        progression::Watch w;
        w.Update(screens, progression::kScreens, 1000, progression::Mode::Game, true);
        const progression::Decision d =
            w.Update(screens, progression::kScreens, 1000 + progression::kQuickCloseMs, progression::Mode::Game, true);
        Check("progression on: the game's card left alone", d.tapFor < 0 && d.hide < 0 && d.deactivate < 0);
    }
}

void TestDraw() {
    namespace dp = tsv::debugpanel;
    dp::Canvas c(dp::kWidth, dp::kBannerH, false);
    dp::DrawBanner(&c, "Got: new item");
    Check("draw: the strip see-through", ((c.At(dp::kWidth - 2, 2) >> 24) & 0xFF) > 150 &&
                                             ((c.At(dp::kWidth - 2, 2) >> 24) & 0xFF) < 255);
    Check("draw: the gold bar solid", (c.At(2, dp::kBannerH / 2) >> 24) == 255);
    bool text = false;
    for (int x = dp::kMargin + 8; x < dp::kMargin + 8 + 40; ++x) {
        for (int y = 0; y < dp::kBannerH; ++y) text = text || c.At(x, y) == c.Pack(dp::kWhite);
    }
    Check("draw: the text drawn", text);
    Check("draw: one line fits", dp::kGlyphH * dp::kBannerTextScale <= dp::kBannerH);
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const dp::Settings s = dp::BannerSettings(20.0f, -30.0f);
    const dp::Pose p = dp::PlaceBanner(head, s.yawDeg * dp::kDeg, s.pitchDeg * dp::kDeg, s);
    Check("place: left of the view", p.position[0] < 0.0f);
    Check("place: below the eyes", p.position[1] < head[1]);
    Check("place: ahead", p.position[2] < 0.0f);
    Check("place: the strip's shape", std::fabs(p.width / p.height - static_cast<float>(dp::kWidth) / dp::kBannerH) < 0.01f);
    // The item's size as a style draws as before (the item notices keep their strip).
    {
        dp::Canvas a(dp::kWidth, dp::kBannerH, false), b(dp::kBannerMaxW, dp::kBannerMaxH, false);
        dp::DrawBanner(&a, "Got: new item");
        dp::DrawBanner(&b, "Got: new item", dp::kItemBanner);
        bool same = true;
        for (int y = 0; y < dp::kBannerH; ++y) {
            for (int x = 0; x < dp::kWidth; ++x) same = same && a.At(x, y) == b.At(x, y);
        }
        Check("style: the item's strip as before", same && dp::BannerColumns(dp::kItemBanner) == dp::kBannerColumns);
        const dp::Pose q = dp::PlaceBanner(head, 0.0f, 0.0f, s, dp::kItemBanner);
        Check("style: the item's size as before", q.width == dp::kBannerWidthM && std::fabs(q.height - dp::kBannerHeightM) < 1e-6f);
    }
    // The two-row strip (the training yard's coach, 2026-12-14): 2 rows of 48 letters, its
    // letters about as big in the headset as the item's, in the swapchain's banner area.
    {
        const dp::BannerStyle& t = dp::kTwoRowBanner;
        Check("two rows: 48 letters a row", dp::BannerColumns(t) == 48);
        Check("two rows: both rows fit", t.rows * dp::kGlyphH * t.textScale + dp::kBannerRowGap <= t.heightPx &&
                                             t.heightPx <= dp::kBannerMaxH && t.widthPx <= dp::kBannerMaxW);
        const float column = t.widthM * dp::kCellW * t.textScale / t.widthPx;
        const float itemColumn = dp::kBannerWidthM * dp::kCellW * dp::kBannerTextScale / dp::kWidth;
        Check("two rows: letters within 10% of the item's", std::fabs(column - itemColumn) < 0.1f * itemColumn);
        dp::Canvas c2(dp::kBannerMaxW, dp::kBannerMaxH, false);
        dp::DrawBanner(&c2, "first row\nsecond row\nthird row", t);
        const auto rowHasText = [&](int y0, int y1) {
            for (int y = y0; y < y1; ++y) {
                for (int x = dp::kMargin + 8; x < dp::kMargin + 8 + 60; ++x) {
                    if (c2.At(x, y) == c2.Pack(dp::kWhite)) return true;
                }
            }
            return false;
        };
        const int mid = t.heightPx / 2;
        Check("two rows: both drawn", rowHasText(0, mid) && rowHasText(mid, t.heightPx));
        Check("two rows: nothing under the strip", !rowHasText(t.heightPx, dp::kBannerMaxH) &&
                                                       (c2.At(2, t.heightPx / 2) >> 24) == 255);
        const dp::Pose q = dp::PlaceBanner(head, 0.0f, 0.0f, s, t);
        Check("two rows: the strip's shape", std::fabs(q.width / q.height - static_cast<float>(t.widthPx) / t.heightPx) < 0.01f);
    }
}

}  // namespace

int main() {
    TestParse();
    TestText();
    TestTracker();
    TestPromptStopQuick();
    TestProgressionQuick();
    TestDraw();
    std::printf("item_banner_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
