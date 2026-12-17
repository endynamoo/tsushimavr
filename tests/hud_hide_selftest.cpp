// Offline checks for hud_hide.txt (src/game/HudHide.h) and hud_style.txt (src/game/HudStyle.h): the
// words and the defaults, the limits on the mod's held RT and RB (the root of the game's wheels
// opening), the screens' openings, the getters' answers and bytes.
//
//   build\bin\hud_hide_selftest.exe

#include <cstdio>
#include <cstring>
#include <string>

#include "game/HudHide.h"
#include "game/HudStyle.h"

using namespace tsv;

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

bool OnlyDefaults(const hudhide::Settings& s) {
    int n = 0;
    for (int id : hudhide::kDefaultScreens) n += s.hide[id] ? 1 : 0;
    return n == 8 && s.Count() == 8;
}

void TestDefaults() {
    using namespace hudhide;
    Check("defaults: the six screens of the research's step 2 and the bow's two bars", sizeof(kDefaultScreens) / sizeof(int) == 8);
    const char* names[] = {"StanceSelect", "ToolSelect", "HeroStanceIcon", "HeroQuickFireIcon", "QuickFire",
                           "HitMarker", "BowHudSelect", "ArrowHudSelect"};
    for (int i = 0; i < 8; ++i) {
        Check("defaults: by the game's names", std::strcmp(gamemenu::ScreenName(kDefaultScreens[i]), names[i]) == 0);
        Check("defaults: all HUD screens", Hideable(kDefaultScreens[i]));
    }
    Check("defaults: health is not hidden", !Parse("").hide[6]);
    Check("hideable: the stance wheel", Hideable(24));
    Check("hideable: never a menu, a card or the letterbox",
          !Hideable(31) && !Hideable(57) && !Hideable(83) && !Hideable(14) && !Hideable(15) && !Hideable(-1) &&
              !Hideable(88));
}

void TestParse() {
    using namespace hudhide;
    const Settings none = Parse("");
    Check("parse: no text: the defaults", OnlyDefaults(none));
    Check("parse: no text: RT and RB at most 150 ms", none.holdRtMs == 150 && none.holdRbMs == 150);
    Check("parse: comments only: the defaults", OnlyDefaults(Parse("# StanceSelect\n# none\n")));
    const Settings one = Parse("StanceSelect\n");
    Check("parse: a name replaces the defaults", one.hide[24] && one.Count() == 1);
    const Settings two = Parse("stanceselect, 25");
    Check("parse: case not minded, and numbers", two.hide[24] && two.hide[25] && two.Count() == 2);
    const Settings plus = Parse("defaults Reticle");
    Check("parse: defaults and one more", plus.hide[16] && plus.Count() == 9);
    const Settings nothing = Parse("none\n");
    Check("parse: none hides nothing", nothing.Count() == 0);
    Check("parse: none keeps the limits", nothing.holdRtMs == 150 && nothing.holdRbMs == 150);
    const Settings off = Parse("off\n");
    Check("parse: off: nothing hidden and no limits", off.Count() == 0 && off.holdRtMs == 0 && off.holdRbMs == 0);
    const Settings holds = Parse("hold_rt 80\nhold_rb 0\n");
    Check("parse: the limits alone keep the defaults", OnlyDefaults(holds));
    Check("parse: the limits", holds.holdRtMs == 80 && holds.holdRbMs == 0);
    const Settings bad = Parse("hold_rt abc maybe");
    Check("parse: a bad number is said and kept", bad.holdRtMs == 150 && bad.unknown == "hold_rt abc maybe");
    Check("parse: a bad word leaves the defaults", OnlyDefaults(bad));
    Check("parse: too long a limit is said", !Parse("hold_rb 9000").unknown.empty() &&
                                                 Parse("hold_rb 9000").holdRbMs == 150);
    const Settings menu = Parse("PauseMenu");
    Check("parse: a menu is refused, said", menu.Count() == 0 && menu.refused == "PauseMenu");
    Check("parse: a comment after a name", Parse("ToolSelect # StanceSelect\n").Count() == 1);
    Check("parse: the same text is the same", Parse("") == Parse("\n") && Parse("") != Parse("none"));
    Check("screen: by number", ScreenOf("24") == 24 && ScreenOf("88") == -1 && ScreenOf("1000") == -1 &&
                                   ScreenOf("") == -1 && ScreenOf("Nothing") == -1);
    Check("text: the screens", ScreensText(one) == "StanceSelect (24)" && ScreensText(nothing) == "none");
    Check("text: the limits", HoldText(150) == "at most 150 ms" && HoldText(0) == "as long as the mod holds it");
}

void TestHoldGuard() {
    using namespace hudhide;
    // The mount's RT (250 ms, Interaction.h): its press reaches the game, its hold is cut at 150.
    HoldGuard g;
    HoldGuard::Out o = g.Step(true, false, false, false, 1000, 150, 150);
    Check("guard: a press reaches the game", o.rt && !o.rtCutNow);
    o = g.Step(true, false, false, false, 1100, 150, 150);
    Check("guard: held under the limit", o.rt && o.rtHeldMs == 100);
    o = g.Step(true, false, false, false, 1150, 150, 150);
    Check("guard: at the limit it is let up", !o.rt && o.rtCutNow && g.RtCut());
    o = g.Step(true, false, false, false, 1250, 150, 150);
    Check("guard: and stays up while the mod holds it", !o.rt && !o.rtCutNow && g.RtCut());
    o = g.Step(false, false, false, false, 1260, 150, 150);
    Check("guard: let go", !o.rt && !g.RtCut() && g.RtSince() == 0);
    o = g.Step(true, false, false, false, 1300, 150, 150);
    Check("guard: a new press reaches the game", o.rt && g.RtSince() == 1300);
    // A gadget's throw (RB 90 ms) is never cut.
    HoldGuard t;
    bool all = true;
    for (uint64_t ms = 0; ms <= 90; ms += 10) all = all && t.Step(false, true, false, false, 5000 + ms, 150, 150).rb;
    Check("guard: a throw's 90 ms RB whole", all && !t.RbCut());
    o = t.Step(false, true, false, false, 5150, 150, 150);
    Check("guard: a held RB let up at 150 (the tool wheel)", !o.rb && o.rbCutNow);
    // The bow: RT held while LT aims is never cut; the limit runs from the aim's end.
    HoldGuard b;
    all = true;
    for (uint64_t ms = 0; ms <= 3000; ms += 100) all = all && b.Step(true, false, true, false, 10000 + ms, 150, 150).rt;
    Check("guard: the bow's draw (LT down) whole", all);
    o = b.Step(true, false, false, false, 13100, 150, 150);
    Check("guard: the aim ended: counted from there", o.rt);
    o = b.Step(true, false, false, false, 13250, 150, 150);
    Check("guard: then cut", !o.rt && o.rtCutNow);
    // A game menu: neither is cut.
    HoldGuard m;
    m.Step(true, true, false, true, 0, 150, 150);
    o = m.Step(true, true, false, true, 2000, 150, 150);
    Check("guard: in a menu nothing is cut", o.rt && o.rb);
    // No limit.
    HoldGuard n;
    n.Step(true, true, false, false, 0, 0, 0);
    o = n.Step(true, true, false, false, 60000, 0, 0);
    Check("guard: limit 0: never cut", o.rt && o.rb && !n.RtCut() && !n.RbCut());
    // The player's own trigger with a sword (Chi-Homura's 0.5 s): the press, then cut.
    HoldGuard c;
    c.Step(true, false, false, false, 0, 150, 150);
    o = c.Step(true, false, false, false, 500, 150, 150);
    Check("guard: a half-second trigger is cut", !o.rt && o.rtHeldMs == 500);
}

void TestWatch() {
    using namespace hudhide;
    ScreenWatch w;
    Check("watch: the first show is an opening", w.Update(true, true, 1000));
    Check("watch: shown again next image: the same opening", !w.Update(true, true, 1016));
    Check("watch: hidden", !w.Update(false, false, 1032));
    Check("watch: back within the gap: the same opening", !w.Update(true, true, 1400));
    Check("watch: back after the gap: a new one", w.Update(true, true, 1400 + kOpeningGapMs));
    int openings = 0, hides = 0;
    w.Take(&openings, &hides);
    Check("watch: the counts", openings == 2 && hides == 4);
    w.Take(&openings, &hides);
    Check("watch: taken", openings == 0 && hides == 0 && w.AllOpenings() == 2 && w.AllHides() == 4);
    const std::string pad = PadText(320, true, 0, false, false, 150, 150);
    Check("pad: said", pad == "RT down 320 ms (let up for the game at 150 ms), RB up, LT up");
    Check("pad: RB held", PadText(0, false, 90, false, true, 150, 150) == "RT up, RB down 90 ms, LT down");
}

void TestStyle() {
    using namespace hudstyle;
    const Settings none = Parse("");
    Check("style: no text: the game's own, no hook", none.style == kOwn && none.arrow == kOwn && !none.Any());
    Check("style: minimal", Parse("minimal\n").style == kMinimal && Parse("Expert").style == kMinimal);
    Check("style: standard", Parse("standard").style == kStandard);
    Check("style: arrow_indicator 0", Parse("arrow_indicator 0").arrow == 0 && Parse("arrow_indicator 0").Any());
    Check("style: arrow_indicator 1", Parse("ARROW_INDICATOR 1").arrow == 1);
    const Settings bad = Parse("arrow_indicator 2 loud");
    Check("style: a bad value is said", bad.arrow == kOwn && bad.unknown == "arrow_indicator 2 loud");
    Check("style: own undoes both", !Parse("minimal arrow_indicator 0 own").Any());
    Check("style: a comment", !Parse("# minimal\n").Any());
    Check("answer: the game's own", Answer(kOwn, 1) == 1 && Answer(kOwn, 0) == 0);
    Check("answer: the mod's", Answer(kMinimal, 0) == 1 && Answer(0, 1) == 0);
    // The getters' bytes: their rip-relative loads read the fields the research named.
    int32_t d = 0;
    std::memcpy(&d, kStyleGetterBytes + 2, 4);
    Check("bytes: the HUD style's load reads +0x1CF52F8", FieldOf(kStyleGetter, 6, d) == 0x1CF52F8);
    std::memcpy(&d, kArrowGetterBytes + 3, 4);
    Check("bytes: the arrow indicator's load reads +0x1CF534E", FieldOf(kArrowGetter, 7, d) == 0x1CF534E);
    Check("bytes: both end in ret", kStyleGetterBytes[6] == 0xC3 && kArrowGetterBytes[7] == 0xC3);
    Check("names", std::strcmp(StyleName(kMinimal), "Minimal") == 0 && std::strcmp(ArrowName(0), "off") == 0);
}

}  // namespace

int main() {
    TestDefaults();
    TestParse();
    TestHoldGuard();
    TestWatch();
    TestStyle();
    std::printf("hud_hide_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
