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

int main() {
    Parsing();
    Screens();
    Lighting();
    Focusing();
    Describing();
    Deciding();
    Cards();
    Experience();
    std::printf("game_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
