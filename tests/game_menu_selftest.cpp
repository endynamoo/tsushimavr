// Offline checks for the game menu probe (src/game/GameMenu.h, game_menu.txt; docs/GAME-MENU.md):
// its settings, the screens' names, the lit-row rule and the focus order.

#include <cstdio>
#include <string>
#include <vector>

#include "game/GameMenu.h"
#include "game/Progression.h"

using namespace tsv::gamemenu;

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

void Parsing() {
    Check("no text: off", !Parse("").probe);
    Check("probe", Parse("probe").probe);
    Check("on", Parse("on").probe);
    Check("probe then off", !Parse("probe off").probe);
    const Settings s = Parse("probe every 250 nodes 9000 text 0 hud");
    Check("every", s.everyMs == 250);
    Check("nodes", s.nodes == 9000);
    Check("text 0", !s.text);
    Check("hud", s.hud);
    Check("all known", !s.unknown);
    Check("defaults", Parse("probe").everyMs == 100 && Parse("probe").nodes == 4000 &&
                          Parse("probe").text && !Parse("probe").hud);
    Check("every out of range", Parse("probe every 5").unknown && Parse("probe every 5").everyMs == 100);
    Check("every not a number", Parse("probe every x").unknown);
    Check("every without a value", Parse("probe every").unknown);
    Check("unknown word", Parse("probe sideways").unknown && Parse("probe sideways").probe);
    Check("comment", !Parse("# probe\n").probe && !Parse("# probe\n").unknown);
    Check("comment after", Parse("probe # every 9").probe && Parse("probe # every 9").everyMs == 100);
}

void Screens() {
    Check("88 names", sizeof(kScreenNames) / sizeof(kScreenNames[0]) == 88);
    Check("0", std::string(ScreenName(0)) == "OverlayTitleE3");
    Check("16 Reticle", std::string(ScreenName(16)) == "Reticle");
    Check("31 GameMenu", std::string(ScreenName(31)) == "GameMenu");
    Check("35 Settings", std::string(ScreenName(35)) == "Settings");
    Check("57 PauseMenu", std::string(ScreenName(57)) == "PauseMenu");
    Check("63 StartupMenu", std::string(ScreenName(63)) == "StartupMenu");
    Check("79 PhotoMode", std::string(ScreenName(79)) == "PhotoMode");
    Check("82 ConfirmationPopup", std::string(ScreenName(82)) == "ConfirmationPopup");
    Check("83 RewardCelebration", std::string(ScreenName(83)) == "RewardCelebration");
    Check("85 ToolUnlockFullscreen", std::string(ScreenName(85)) == "ToolUnlockFullscreen");
    Check("87 last", std::string(ScreenName(87)) == "LegendsInvite");
    Check("out of range", std::string(ScreenName(88)) == "?" && std::string(ScreenName(-1)) == "?");
    Check("by name", ScreenId("WorldMap") == 36 && ScreenId("nope") == -1);
    for (int i = 0; i < kScreenCount; ++i) {
        if (ScreenId(kScreenNames[i]) != i) Check("names unique", false);
    }
    Check("HUD: reticle", IsHudScreen(16));
    Check("HUD: tool wheel", IsHudScreen(25));
    Check("not HUD: save notice", !IsHudScreen(29));
    Check("not HUD: game menu", !IsHudScreen(31));
    Check("not HUD: pause", !IsHudScreen(57));
    Check("labels", FindLabel(0xFD3923112661BFF4ull) &&
                        std::string(FindLabel(0xFD3923112661BFF4ull)->name) == "Gear");
    Check("label bar", std::string(FindLabel(0x1F9A2D81FC0749E6ull)->bar) == "options");
    Check("no label", FindLabel(1) == nullptr);
}

Box B(uintptr_t box, uintptr_t parent, uintptr_t list, uint32_t colour, uint64_t id = ~0ull) {
    Box b;
    b.box = box;
    b.parent = parent;
    b.list = list;
    b.colour = colour;
    b.textId = id;
    return b;
}

void Lighting() {
    // The title (bout 190): eight rows of one list, the highlighted one black.
    std::vector<Box> title;
    for (int i = 0; i < 8; ++i) {
        title.push_back(B(0x1000 + i * 0x100, 0x2000 + i * 0x100, 0x9000, i == 3 ? 0xFF000000u : 0xFFD4D9D2u));
    }
    std::vector<size_t> lit = Lit(title);
    Check("title: one lit", lit.size() == 1 && lit[0] == 3);
    // Nothing differs: none lit.
    title[3].colour = 0xFFD4D9D2u;
    Check("title: none lit", Lit(title).empty());
    // Two lists: the tab bar and a list of rows, each with its own lit box.
    std::vector<Box> two;
    const uint64_t tabs[] = {0x493A7ABD1845E903ull, 0xC83EE0348AC55DD8ull, 0xFD3923112661BFF4ull,
                             0x113439B29E483399ull};
    for (int i = 0; i < 4; ++i) two.push_back(B(0x100 + i, 0x200 + i, 0xA000, i == 2 ? 0xFFFFFFFFu : 0xFF808080u, tabs[i]));
    for (int i = 0; i < 5; ++i) two.push_back(B(0x300 + i, 0x400 + i, 0xB000, i == 0 ? 0xFF000000u : 0xFFD4D9D2u));
    lit = Lit(two);
    Check("two lists: two lit", lit.size() == 2);
    const KnownLabel* tab = LitLabel(two, lit, "tabs");
    Check("the lit tab is Gear", tab && std::string(tab->name) == "Gear");
    Check("no options page lit", LitLabel(two, lit, "options") == nullptr);
    // Too small a list, or all different: nothing.
    std::vector<Box> small = {B(1, 2, 3, 1), B(4, 5, 3, 2)};
    Check("two boxes: none", Lit(small).empty());
    std::vector<Box> mixed = {B(1, 2, 3, 1), B(4, 5, 3, 2), B(6, 7, 3, 3)};
    Check("all different: none", Lit(mixed).empty());
    // A box with no list falls back to its parent.
    std::vector<Box> flat = {B(1, 9, 0, 5), B(2, 9, 0, 5), B(3, 9, 0, 6)};
    lit = Lit(flat);
    Check("parent as the list", lit.size() == 1 && lit[0] == 2);
}

void Focusing() {
    FocusOrder f;
    bool active[kScreenCount] = {};
    Check("none at first", f.Focus() == -1 && !f.Update(active, kScreenCount));
    active[31] = true;
    Check("game menu: focus", f.Update(active, kScreenCount) && f.Focus() == 31);
    Check("no change", !f.Update(active, kScreenCount));
    active[82] = true;
    Check("popup on top", f.Update(active, kScreenCount) && f.Focus() == 82);
    Check("order", f.Order().size() == 2 && f.Order()[0] == 82 && f.Order()[1] == 31);
    active[82] = false;
    Check("popup gone: back", f.Update(active, kScreenCount) && f.Focus() == 31);
    active[31] = false;
    Check("all gone", f.Update(active, kScreenCount) && f.Focus() == -1);
}

// mainmenu::GameMenuUp's decision (bout 254): the menu screens, never the camera or the time
// scale; the options pause count only when the screens cannot be read.
void Deciding() {
    Screen hidden;
    hidden.present = true;
    hidden.menu = true;
    hidden.options = true;
    hidden.pauseKind = 9;
    // The New game's opening: every menu hidden and inactive while the options pause count is 1.
    Check("intro: pause menu hidden", !MenuScreenUp(57, hidden));
    Check("intro: decision off with options count 1", !GameMenuDecision(true, 0, 1));
    // The pause menu up: "hidden, active, menu ACTIVE" (bout 254, 16:11:59).
    Screen pause = hidden;
    pause.active = true;
    pause.menuActive = true;
    pause.input = true;
    Check("pause menu up", MenuScreenUp(57, pause));
    Check("game menu up", MenuScreenUp(31, pause));
    // A page shown and active (Settings: no menu of its own).
    Screen page;
    page.present = true;
    page.shown = true;
    page.active = true;
    Check("settings page up", MenuScreenUp(35, page));
    Check("map up", MenuScreenUp(36, page));
    Check("photo mode up", MenuScreenUp(79, page));
    Check("confirmation up", MenuScreenUp(82, page));
    Check("title up", MenuScreenUp(64, page));
    // Shown but not active: not up.
    Screen notActive = page;
    notActive.active = false;
    Check("shown, not active", !MenuScreenUp(35, notActive));
    // Not menus: the HUD, the cards, the cutscene's screens, the in-world choices.
    Check("hud reticle", !MenuScreenUp(16, page));
    Check("letterbox", !MenuScreenUp(14, page));
    Check("save card", !MenuScreenUp(29, page));
    Check("skip cutscene", !MenuScreenUp(81, page));
    Check("black screen", !MenuScreenUp(84, page));
    Check("movie text", !MenuScreenUp(80, page));
    Check("haiku", !MenuScreenUp(73, page));
    Check("player choice", !MenuScreenUp(74, page));
    Check("not registered", !MenuScreenUp(57, Screen{}));
    Check("out of range", !IsMenuScreen(-1) && !IsMenuScreen(88));
    // The decision.
    Check("screens: one up", GameMenuDecision(true, 1, 0));
    Check("screens: none, pauses 2", !GameMenuDecision(true, 0, 2));
    Check("not read: pause count 1", GameMenuDecision(false, 0, 1));
    Check("not read: pause count 0", !GameMenuDecision(false, 0, 0));
    Check("not read: pause count unknown", !GameMenuDecision(false, 0, -1));
}

void Describing() {
    Screen s;
    Check("not registered", Describe(s) == "not registered");
    s.present = true;
    s.shown = true;
    s.menu = true;
    s.menuActive = true;
    s.options = true;
    s.pauseKind = 9;
    Check("a menu", Describe(s) == "SHOWN, menu ACTIVE, options pause, pause kind 9");
    Screen t = s;
    Check("equal", t == s);
    t.menuActive = false;
    Check("differs", t != s);
    Pauses p{2, 0, 1, 1};
    Check("pauses", Describe(p) == "pauses 2 (reason 1: 0, reason 2: 1, options menus: 1)");
    Check("clean", Clean("a\nb") == "a b");
    Check("clean cut", Clean(std::string(100, 'x'), 10) == std::string(10, 'x') + "...");
    // A cut never splits a UTF-8 character ("é" is two bytes).
    const std::string accents = "\xC3\xA9\xC3\xA9\xC3\xA9";
    Check("clean utf-8", Clean(accents, 3) == "\xC3\xA9...");
}

void Cards() {
    namespace pg = tsv::progression;
    Check("progression: no file stamps out", pg::Parse("").mode == pg::Mode::StampOut);
    Check("progression: on", pg::Parse("on").mode == pg::Mode::Game);
    Check("progression: probe", pg::Parse("# x\nprobe").mode == pg::Mode::Probe);
    Check("progression: off", pg::Parse("on off").mode == pg::Mode::StampOut);
    Check("progression: unknown", pg::Parse("what").unknown);

    // Bout 266: 85 up as a pausing menu counts as a game menu now.
    Screen card;
    card.present = card.shown = card.active = card.menu = card.menuActive = card.options = true;
    card.object = 0x1000;
    Check("card 85 is a menu up", MenuScreenUp(85, card));
    Screen toast;
    toast.present = toast.shown = toast.active = true;
    Check("card 83 not pausing is not a menu", !MenuScreenUp(83, toast));

    Screen screens[kScreenCount];
    for (auto& s : screens) s.present = true;
    screens[85] = card;
    pg::Watch w;
    pg::Decision d = w.Update(screens, kScreenCount, 1000, pg::Mode::StampOut);
    Check("card seen", d.seen == 85 && d.tapFor < 0);
    int taps = 0, hides = 0, offs = 0;
    for (uint64_t t = 1100; t <= 6000; t += 100) {
        d = w.Update(screens, kScreenCount, t, pg::Mode::StampOut);
        if (d.tapFor == 85) ++taps;
        if (d.hide == 85) {
            ++hides;
            screens[85].shown = false;  // Hide cleared it; the menu stays active
            Check("hidden after the taps", t >= 1000 + pg::kHideMs);
        }
        if (d.deactivate == 85) {
            ++offs;
            screens[85].menuActive = false;
            screens[85].active = false;
        }
    }
    Check("five taps", taps == pg::kMostTaps);
    Check("one hide", hides == 1);
    Check("then SetActive(0)", offs == 1);
    d = w.Update(screens, kScreenCount, 6100, pg::Mode::StampOut);
    Check("gone", !w.Tracking(85));

    // The game's own: nothing done.
    pg::Watch g;
    Screen s2[kScreenCount];
    s2[85] = card;
    g.Update(s2, kScreenCount, 1000, pg::Mode::Game);
    bool acted = false;
    for (uint64_t t = 1100; t <= 6000; t += 100) {
        const pg::Decision e = g.Update(s2, kScreenCount, t, pg::Mode::Game);
        acted = acted || e.tapFor >= 0 || e.hide >= 0 || e.deactivate >= 0;
    }
    Check("on: the game's card left", !acted);

    // 56 inside the game menu is the player's Techniques tab; alone it is a card, never tapped.
    Screen s3[kScreenCount];
    s3[56] = card;
    s3[31] = card;
    pg::Watch h;
    bool any = false;
    for (uint64_t t = 1000; t <= 6000; t += 100) {
        const pg::Decision e = h.Update(s3, kScreenCount, t, pg::Mode::StampOut);
        any = any || e.seen >= 0;
    }
    Check("techniques tab left alone", !any);
    s3[31] = Screen{};
    bool tapped = false, hid = false;
    for (uint64_t t = 7000; t <= 12000; t += 100) {
        const pg::Decision e = h.Update(s3, kScreenCount, t, pg::Mode::StampOut);
        tapped = tapped || e.tapFor >= 0;
        hid = hid || e.hide == 56;
    }
    Check("techniques card: no A, hidden", !tapped && hid);

    // A card that will not close: given up after kMostCloses, once.
    Screen s4[kScreenCount];
    s4[85] = card;
    pg::Watch k;
    int closes = 0, given = 0;
    for (uint64_t t = 1000; t <= 20000; t += 100) {
        const pg::Decision e = k.Update(s4, kScreenCount, t, pg::Mode::StampOut);
        closes += (e.hide >= 0 || e.deactivate >= 0) ? 1 : 0;
        given += e.givenUp >= 0 ? 1 : 0;
    }
    Check("closes capped", closes == pg::kMostCloses);
    Check("given up once", given == 1);

    // 2026-12-15 (a kill's reward card, item_banner.txt off): 83 shown, active, no menu: closed at
    // kQuickCloseMs, no A, and Closing() so the floating screen never takes the headset for it.
    {
        Screen s5[kScreenCount];
        s5[83] = toast;
        s5[83].object = 0x2000;
        pg::Watch r;
        pg::Decision e = r.Update(s5, kScreenCount, 1000, pg::Mode::StampOut, false);
        Check("reward card seen", e.seen == 83);
        Check("reward card: closing from the first sight", r.Closing(83));
        uint64_t hidAt = 0;
        bool tappedR = false;
        for (uint64_t t = 1050; t <= 3000 && !hidAt; t += 50) {
            e = r.Update(s5, kScreenCount, t, pg::Mode::StampOut, false);
            tappedR = tappedR || e.tapFor >= 0;
            if (e.hide == 83) hidAt = t;
        }
        Check("reward card: no A", !tappedR);
        Check("reward card: hidden at the quick time, not 1.5 s",
              hidAt >= 1000 + pg::kQuickCloseMs && hidAt < 1000 + pg::kQuietHideMs);
        s5[83].shown = false;
        s5[83].active = false;
        r.Update(s5, kScreenCount, hidAt + 50, pg::Mode::StampOut, false);
        Check("reward card: gone, not closing", !r.Closing(83));
        // A pausing 85 with the banner off keeps the A route, and is no Closing card.
        Screen s6[kScreenCount];
        s6[85] = card;
        pg::Watch p;
        p.Update(s6, kScreenCount, 1000, pg::Mode::StampOut, false);
        Check("pausing card, banner off: not closing at once", !p.Closing(85));
        // With the banner on it is.
        pg::Watch q;
        q.Update(s6, kScreenCount, 1000, pg::Mode::StampOut, true);
        Check("pausing card, banner on: closing at once", q.Closing(85));
        // progression.txt on: the game's card, never Closing.
        pg::Watch o;
        o.Update(s5, kScreenCount, 1000, pg::Mode::Game, true);
        s5[83] = toast;
        o.Update(s5, kScreenCount, 1000, pg::Mode::Game, true);
        Check("progression on: the game's card, not closing", !o.Closing(83));
    }
}

}  // namespace

// The experience stopped (ProgressionXp.h): the words, the decision and the log's rate.
void Experience() {
    namespace pg = tsv::progression;
    namespace px = tsv::progressionxp;
    Check("xp: no file stops it", pg::XpMode(pg::Parse("")) == px::Mode::Block);
    Check("xp: off stops it", pg::XpMode(pg::Parse("off")) == px::Mode::Block);
    Check("xp: on is the game's", pg::XpMode(pg::Parse("on")) == px::Mode::Allow);
    Check("xp: probe logs", pg::XpMode(pg::Parse("probe")) == px::Mode::Probe);
    Check("xp: on noxp", pg::XpMode(pg::Parse("on noxp")) == px::Mode::Block &&
                             pg::Parse("on noxp").mode == pg::Mode::Game);
    Check("xp: off xp", pg::XpMode(pg::Parse("off, XP")) == px::Mode::Allow &&
                            pg::Parse("off xp").mode == pg::Mode::StampOut);
    Check("xp: xpprobe", pg::XpMode(pg::Parse("xpprobe # note")) == px::Mode::Probe);
    Check("xp: words known", !pg::Parse("noxp xpoff xpon xp xpprobe").unknown);
    Check("xp: last word wins", pg::XpMode(pg::Parse("noxp\nxp")) == px::Mode::Allow);

    Check("xp: sources", px::SourceOf(0x6BCB5F, true) == px::Source::RewardItem &&
                             px::SourceOf(0x9712C6, true) == px::Source::Table &&
                             px::SourceOf(0x97148F, true) == px::Source::Loadout &&
                             px::SourceOf(0x97148F, false) == px::Source::Unknown &&
                             px::SourceOf(0x123, true) == px::Source::Unknown);
    Check("xp: source names", std::string(px::SourceName(px::Source::Unknown)) == "another caller" &&
                                  std::string(px::SourceName(px::Source::Table)) == "the XP table");

    px::Write grant;
    grant.track = 0;
    grant.delta = 150;
    grant.source = px::Source::RewardItem;
    Check("xp: a grant is blocked", px::Decide(px::Mode::Block, grant) == px::Verdict::Block);
    Check("xp: allowed", px::Decide(px::Mode::Allow, grant) == px::Verdict::Pass);
    Check("xp: probe logs it", px::Decide(px::Mode::Probe, grant) == px::Verdict::Log);
    px::Write iki = grant;
    iki.track = 1;
    iki.source = px::Source::Unknown;
    Check("xp: track 1, any caller, blocked", px::Decide(px::Mode::Block, iki) == px::Verdict::Block);
    px::Write spend = grant;
    spend.delta = -40;
    Check("xp: a spend passes", px::Decide(px::Mode::Block, spend) == px::Verdict::Pass);
    Check("xp: probe logs a spend", px::Decide(px::Mode::Probe, spend) == px::Verdict::Log);
    px::Write zero = grant;
    zero.delta = 0;
    Check("xp: zero passes", px::Decide(px::Mode::Probe, zero) == px::Verdict::Pass);
    px::Write counter = grant;
    counter.track = 8;
    counter.delta = 1;
    counter.source = px::Source::CountA;
    Check("xp: a counter track passes", px::Decide(px::Mode::Block, counter) == px::Verdict::Pass);
    px::Write loadout = grant;
    loadout.source = px::Source::Loadout;
    Check("xp: the loadout passes", px::Decide(px::Mode::Block, loadout) == px::Verdict::Pass);
    px::Write loadoutElsewhere = grant;
    loadoutElsewhere.source = px::Source::Unknown;
    loadoutElsewhere.flag = 1;
    loadoutElsewhere.context = ~0ull;
    Check("xp: a loadout by its flags passes",
          px::Decide(px::Mode::Block, loadoutElsewhere) == px::Verdict::Pass);
    loadoutElsewhere.context = 0x6A2ACA8;
    Check("xp: flag 1 alone is a grant",
          px::Decide(px::Mode::Block, loadoutElsewhere) == px::Verdict::Block);

    px::LogGate gate;
    uint32_t quiet = 99;
    int taken = 0;
    for (int i = 0; i < px::kFree; ++i) taken += gate.Take(1000, &quiet) ? 1 : 0;
    Check("xp log: the first lines all", taken == px::kFree && quiet == 0);
    Check("xp log: then one a second", !gate.Take(1500, &quiet));
    Check("xp log: with the quiet count", gate.Take(2000, &quiet) && quiet == 1);
    int more = 0;
    for (uint64_t t = 3000; t < 3000 + 1000ull * px::kMost; t += 1000) more += gate.Take(t, &quiet) ? 1 : 0;
    Check("xp log: a session's most", gate.Lines() == px::kMost && more == px::kMost - px::kFree - 1);
}

// The stuck "NEW GHOST WEAPON AVAILABLE" HUD notice (owner 2026-12-10): its text, the screens
// looked through and the widget hidden.
void Notices() {
    Check("notice: the title", StuckNoticeText("NEW GHOST WEAPON AVAILABLE"));
    Check("notice: mixed case", StuckNoticeText("New Ghost Weapon Available"));
    Check("notice: the second line", StuckNoticeText("OPEN THE MENU TO UNLOCK"));
    Check("notice: not the prompt", !StuckNoticeText("PRESS TO VIEW"));
    Check("notice: not other text", !StuckNoticeText("Pin (760 m)") && !StuckNoticeText(""));
    Check("keep_notice", Parse("keep_notice").keepNotice && !Parse("probe").keepNotice &&
                             !Parse("keep_notice").unknown && !Parse("keep_notice").probe);

    Screen hud;
    hud.present = true;
    hud.shown = true;
    Check("notice: a shown HUD screen is looked through", NoticeScreen(8, hud));
    Screen hidden = hud;
    hidden.shown = false;
    Check("notice: not a hidden one", !NoticeScreen(8, hidden));
    Check("notice: not the game menu's pages", !NoticeScreen(32, hud) && !NoticeScreen(31, hud));
    Check("notice: not the cards", !NoticeScreen(85, hud) && !NoticeScreen(86, hud));
    Screen menu = hud;
    menu.menu = true;
    Check("notice: not a CMenu", !NoticeScreen(73, menu));

    // A HUD screen: health (3 boxes), then the notice's widget (a CUi with an image, a group of
    // its two lines, and the prompt), then the objective.
    auto node = [](int depth, bool ui, bool box = false, bool text = false, bool notice = false) {
        NoticeNode n;
        n.depth = depth;
        n.ui = ui;
        n.box = box;
        n.text = text;
        n.notice = notice;
        return n;
    };
    std::vector<NoticeNode> tree = {
        node(0, true),                          // 0 the screen
        node(1, true),                          // 1 health
        node(2, false, true, true),             // 2
        node(2, false, true, true),             // 3
        node(2, false, true, true),             // 4
        node(1, true),                          // 5 the notice's widget
        node(2, false),                         // 6 its image
        node(2, true),                          // 7 its lines (a CUi)
        node(3, false, true, true, true),       // 8 NEW GHOST WEAPON AVAILABLE
        node(3, false, true, true, true),       // 9 OPEN THE MENU TO UNLOCK
        node(2, false, true, true),             // 10 PRESS (>) TO VIEW
        node(1, true),                          // 11 the objective
        node(2, false, true, true),             // 12
    };
    Check("notice: the widget, not the lines or the screen", NoticeTarget(tree, 8) == 5);
    Check("notice: from the second line too", NoticeTarget(tree, 9) == 5);
    Check("notice: not a text box that is not the notice", NoticeTarget(tree, 10) == -1);
    Check("notice: out of range", NoticeTarget(tree, -1) == -1 && NoticeTarget(tree, 99) == -1);

    // The notice alone on its screen: the screen itself.
    std::vector<NoticeNode> alone = {node(0, true), node(1, false), node(1, false, true, true, true),
                                     node(1, false, true, true)};
    Check("notice: alone on its screen: the screen", NoticeTarget(alone, 2) == 0);

    // Its widget is not a CUi and the screen holds more: nothing to hide (the text faded).
    std::vector<NoticeNode> bare = tree;
    bare[5].ui = false;
    bare[7].ui = false;
    Check("notice: no CUi of its own: none", NoticeTarget(bare, 8) == -1);
    bare[7].ui = true;
    Check("notice: only the lines' CUi: the lines", NoticeTarget(bare, 8) == 7);

    // A big widget (many texts) is never taken.
    std::vector<NoticeNode> big = {node(0, true), node(1, true)};
    big.push_back(node(2, false, true, true, true));
    for (int i = 0; i < kNoticeOtherTexts + 1; ++i) big.push_back(node(2, false, true, true));
    Check("notice: a widget with more text than the notice's: none", NoticeTarget(big, 2) == -1);
}

void Reminders() {
    using namespace tsv::gamemenu::reminder;
    Check("reminder: kind 42's row", kManager + RowAt(kKind) == 0x3490168);
    Check("reminder: letterbox 18's slot", kManager + SlotAt(18) == 0x348FB98 + 18 * 0x18);
    Check("reminder: letterboxes 0..19", IsLetterbox(0) && IsLetterbox(19) && !IsLetterbox(20) &&
                                             !IsLetterbox(-1) && !IsLetterbox(0x7FFFFFFF));
    Check("reminder: names", std::string(LetterboxName(18)) == "Secondary" &&
                                 std::string(LetterboxName(0)) == "Alert" &&
                                 std::string(LetterboxName(-1)) == "none");

    uint8_t row[0x18] = {};
    Check("reminder: an all-zero row is not filled", ReadRow(row, sizeof(row)) == Row::Empty);
    row[4] = 0x40;  // time set, letterbox 0
    Check("reminder: letterbox 0 with the rest filled is routed", ReadRow(row, sizeof(row)) == Row::Routed);
    row[0] = 18;
    Check("reminder: letterbox 18 routed", ReadRow(row, sizeof(row)) == Row::Routed);
    row[0] = row[1] = row[2] = row[3] = 0xFF;
    Check("reminder: -1 is off", ReadRow(row, sizeof(row)) == Row::Off);
    row[0] = 20;
    row[1] = row[2] = row[3] = 0;
    Check("reminder: 20 is off", ReadRow(row, sizeof(row)) == Row::Off);
    uint8_t only[0x18] = {18};
    Check("reminder: only the id set: routed", ReadRow(only, sizeof(only)) == Row::Routed);

    int write = 99;
    Check("reminder: routed, not kept: -1", NextRow(Row::Routed, 18, 18, false, &write) && write == -1);
    write = 99;
    Check("reminder: routed, kept: no write", !NextRow(Row::Routed, 18, 18, true, &write) && write == 99);
    Check("reminder: off, not kept: no write", !NextRow(Row::Off, -1, 18, false, &write));
    Check("reminder: empty: no write", !NextRow(Row::Empty, 0, 18, false, &write) &&
                                           !NextRow(Row::Empty, 0, 18, true, &write));
    Check("reminder: kept after ours: back to 18", NextRow(Row::Off, -1, 18, true, &write) && write == 18);
    Check("reminder: kept, never routed: no write", !NextRow(Row::Off, -1, -1, true, &write));
    Check("reminder: kept, the game's own other value: no write", !NextRow(Row::Off, 25, 18, true, &write));

    Check("reminder: counts", CountOk(0) && CountOk(kMostEntries) && !CountOk(-1) &&
                                  !CountOk(kMostEntries + 1));
    std::vector<Entry> entries = {
        {0x1000, 42, 42, true},   // the reminder
        {0x2000, 41, 41, true},   // SecondaryGeneric: never touched
        {0x1000, 42, 42, true},   // the same message twice: once
        {0x3000, 42, 43, true},   // the message says another kind: left
        {0x4000, 42, 42, false},  // in another letterbox: left (DEQUEUE looks in msg+0x48)
        {0, 42, 42, true},        // no message
        {0x5000, 42, 42, true},   // a second reminder
    };
    const std::vector<uintptr_t> out = ToRemove(entries);
    Check("reminder: only kind 42 in this letterbox, each once",
          out.size() == 2 && out[0] == 0x1000 && out[1] == 0x5000);
    Check("reminder: none queued: none", ToRemove({}).empty());
}

// Crash 2026-12-11 15:14: the fail screen's time stops are the game's own (GameMenu.h FailHold).
void FailScreen() {
    Screen fail;
    fail.present = true;
    fail.shown = true;
    fail.active = true;
    fail.menu = true;
    fail.menuActive = true;
    fail.options = true;
    fail.pauseKind = 9;
    Check("fail: MissionFail as logged at 15:14:41 is up", FailScreenUp(kMissionFailScreen, fail));
    Check("fail: not a menu screen (the menus' sign unchanged)", !IsMenuScreen(kMissionFailScreen));
    Check("fail: another screen with the same state is not the fail", !FailScreenUp(57, fail));
    Screen hiddenMenu = fail;
    hiddenMenu.shown = false;
    Check("fail: hidden with its menu active is up", FailScreenUp(kMissionFailScreen, hiddenMenu));
    Screen gone;
    gone.present = true;
    gone.menu = true;
    Check("fail: hidden, menu inactive is not up", !FailScreenUp(kMissionFailScreen, gone));
    Check("fail: not registered is not up", !FailScreenUp(kMissionFailScreen, Screen{}));

    FailHold hold;
    Check("fail hold: never seen, not held", !hold.Held(0) && !hold.Held(100000));
    hold.Update(false, 1000);
    Check("fail hold: no screen, not held", !hold.Held(1000));
    hold.Update(true, 2000);
    Check("fail hold: the screen up, held", hold.Held(2000));
    hold.Update(true, 2700);  // 15:14:41.98: the tutorial unfreeze's moment
    Check("fail hold: 0.8 s into the screen, held", hold.Held(2781));
    hold.Update(false, 3000);
    Check("fail hold: just gone, held", hold.Held(3000));
    Check("fail hold: gone 4.9 s, held", hold.Held(2700 + kFailHoldMs - 1));
    Check("fail hold: gone the whole hold, let go", !hold.Held(2700 + kFailHoldMs));
    hold.Update(true, 20000);
    Check("fail hold: a second death holds again", hold.Held(20000) && hold.Held(20000 + kFailHoldMs - 1));
}

int main() {
    Parsing();
    Screens();
    Lighting();
    Focusing();
    Describing();
    Deciding();
    Cards();
    Experience();
    Notices();
    Reminders();
    FailScreen();
    std::printf("game_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
