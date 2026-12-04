// Offline checks for the launcher's Controls page (src/launcher/ControlsTable.h): the table
// (no label twice, every row in one of the page's contexts and with a gesture, its setting one
// of the launcher's, the lines short enough for their column) and the controls_seen flag that
// opens the page once, before the first Play (its round trip through the State file), and the
// cards' clips (ControlClips.h): the names, where they are looked for, the card grid, the GIF
// frame delays and their playback.

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>
#include <vector>

#include "launcher/ControlClips.h"
#include "launcher/ControlsTable.h"
#include "launcher/LauncherCore.h"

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

bool Filled(const wchar_t* text) { return text && text[0] != L'\0'; }

int Words(const wchar_t* text) {
    int words = 0;
    bool in = false;
    for (const wchar_t* c = text; *c; ++c) {
        const bool letter = *c != L' ';
        if (letter && !in) ++words;
        in = letter;
    }
    return words;
}

void TestTable() {
    using namespace controls;
    Check("table: rows", kControlCount > 40);
    std::set<std::wstring> labels;
    int perContext[static_cast<int>(Context::Count)] = {};
    for (const Control& c : kControls) {
        Check("table: each label once", labels.insert(c.label).second);
        Check("table: a label", Filled(c.label));
        Check("table: a gesture", Filled(c.how));
        Check("table: what it replaces", Filled(c.replaces));
        const Context context = ContextOf(c.group);
        Check("table: a context", context != Context::Count && Filled(ContextName(context)));
        Check("table: a group", c.group != Group::Count && Filled(GroupName(c.group)));
        if (context != Context::Count) ++perContext[static_cast<int>(context)];
        // A word or three (LAUNCHER-DESIGN.md "Words"), and lines that fit their column.
        Check("table: label a word or three", Words(c.label) >= 1 && Words(c.label) <= 3);
        Check("table: label short", std::wcslen(c.label) <= 17);
        Check("table: gesture one short line", std::wcslen(c.how) <= 30 && !std::wcschr(c.how, L'\n'));
        Check("table: no parentheses", !std::wcschr(c.label, L'(') && !std::wcschr(c.how, L'('));
        // Something to do it with: a controller part, or the body's own motion.
        Check("table: a part or a motion", c.part != Part::None || c.motion != Motion::None);
        Check("table: a part needs a hand", c.part == Part::None || c.hand != Hand::None);
        // The setting behind it is one the launcher writes.
        if (c.file) {
            bool known = false;
            for (const launcher::Setting& s : launcher::Settings()) {
                known = known || std::wcscmp(s.file, c.file) == 0;
            }
            Check("table: its setting is the launcher's", known);
        }
    }
    for (int i = 0; i < static_cast<int>(Context::Count); ++i) {
        Check("table: every tab has rows", perContext[i] > 0);
    }
    // A group's rows are together, so its heading is shown once.
    std::set<int> done;
    Group last = Group::Count;
    for (const Control& c : kControls) {
        if (c.group != last) {
            Check("table: a group's rows together", done.insert(static_cast<int>(c.group)).second);
            last = c.group;
        }
    }
    // The owner's decisions (docs/CONTROLS.md): no grip guards, standoffs marked changing.
    for (const Control& c : kControls) {
        Check("decisions: no guard by grip", std::wcscmp(c.label, L"Guard") != 0);
        if (c.group == Group::Standoffs) Check("decisions: standoffs are changing", c.status == Status::Changing);
        if (std::wcscmp(c.label, L"Start standoff") == 0) {
            Check("decisions: the standoff starts with the thumb rest", c.part == Part::ThumbRest);
        }
    }
    // The five tabs.
    Check("contexts: names", std::wcscmp(ContextName(Context::OnFoot), L"On foot") == 0 &&
                                 std::wcscmp(ContextName(Context::Riding), L"Riding") == 0 &&
                                 ContextName(Context::Count)[0] == L'\0');
    Check("contexts: horse is riding", ContextOf(Group::Horse) == Context::Riding);
    Check("contexts: bow and gadgets together",
          ContextOf(Group::Bow) == Context::BowGadgets && ContextOf(Group::Gadgets) == Context::BowGadgets);
    Check("contexts: defence is the sword's", ContextOf(Group::Defence) == Context::Sword);
}

void TestSeen() {
    using namespace controls;
    // The round trip through the State file, as SaveState writes it and LoadState reads it.
    for (const bool seen : {false, true}) {
        const std::string line = SeenLine(seen);
        Check("seen: a line of its own", !line.empty() && line.back() == '\n');
        Check("seen: the key", line.rfind(std::string(kSeenKey) + "=", 0) == 0);
        Check("seen: the line round trip", SeenFromLine(line.c_str()) == seen);
        const std::string text = "# TsushimaVR launcher.\nvr_profile=x\nskip_launcher=0\n" + line + "original.a=1\n";
        Check("seen: the file round trip", SeenFromText(text) == seen);
        std::string crlf;
        for (const char c : text) {
            if (c == '\n') crlf += '\r';
            crlf += c;
        }
        Check("seen: CRLF", SeenFromText(crlf) == seen);
    }
    Check("seen: missing is not seen", !SeenFromText("vr_profile=x\nskip_launcher=1\n") && !SeenFromText(""));
    Check("seen: other values", !SeenFromLine("controls_seen=0") && !SeenFromLine("controls_seen=") &&
                                    !SeenFromLine("controls_seen=10") && !SeenFromLine("controls_seen"));
    Check("seen: other keys", !SeenFromLine("controls_seen_x=1") && !SeenFromLine("xcontrols_seen=1") &&
                                  !SeenFromLine("skip_launcher=1"));
    Check("seen: last line without a newline", SeenFromText("a=1\ncontrols_seen=1"));
    // When the page opens by itself.
    Check("start: first time", ShowOnStart(false, false, false));
    Check("start: once only", !ShowOnStart(true, false, false));
    Check("start: not while Skip launcher counts down", !ShowOnStart(false, false, true));
    Check("start: asked for", ShowOnStart(true, true, false) && ShowOnStart(true, true, true));
    // The first view: the start line, Got it and Don't show again, when it opened by itself.
    Check("first view: opened by itself, not seen", FirstView(false, true));
    Check("first view: not when asked for", !FirstView(false, false));
    Check("first view: not once seen", !FirstView(true, true) && !FirstView(true, false));
    // Got it without the tick: it opens first on every start.
    {
        bool seen = false;
        int firsts = 0;
        for (int start = 0; start < 3; ++start) {
            const bool opens = ShowOnStart(seen, false, false);
            if (opens && FirstView(seen, opens)) ++firsts;
            seen = SeenAfterFirstView(false);
        }
        Check("first view: unticked, every start", firsts == 3);
    }
    // With the tick: saved, and it never opens first again.
    {
        bool seen = false;
        int firsts = 0;
        for (int start = 0; start < 3; ++start) {
            const bool opens = ShowOnStart(seen, false, false);
            if (opens && FirstView(seen, opens)) {
                ++firsts;
                seen = SeenAfterFirstView(true);
            }
        }
        Check("first view: ticked, only once", firsts == 1 && seen);
        const std::string saved = SeenLine(seen);
        Check("first view: ticked, saved", SeenFromText(saved) && !ShowOnStart(SeenFromText(saved), false, false));
    }
    Check("first view: the start line", std::wcsstr(kStartLine, L"Start here:") == kStartLine &&
                                            std::wcsstr(kStartLine, L"Settings > Controls.") != nullptr);
    Check("first view: Got it", std::wcscmp(kGotIt, L"Got it") == 0 &&
                                    std::wcscmp(kDontShow, L"Don't show again") == 0);
    // The page is a section of Settings that players see.
    Check("page: Controls is 7", static_cast<int>(launcher::Page::Controls) == 7);
    Check("page: players see it", launcher::PageShown(launcher::Page::Controls, false) &&
                                      launcher::OpenPage(7, false) == launcher::Page::Controls);
    Check("page: first in Settings", launcher::SettingsPages(false).front() == launcher::Page::Controls);
}

void TestClips() {
    using namespace controls;
    // Every row's clip: none, or a plain unique .gif; most controls have one.
    std::set<std::wstring> names;
    int with = 0;
    for (const Control& c : kControls) {
        if (!c.clip) continue;
        ++with;
        Check("clips: a plain .gif name", clips::ClipNameOk(c.clip));
        Check("clips: each clip once", names.insert(c.clip).second);
    }
    Check("clips: most controls have one", with >= kControlCount * 3 / 4);
    for (const Control& c : kControls) {
        if (c.group == Group::Menus) Check("clips: menus show the controller", c.clip == nullptr);
        if (std::wcscmp(c.label, L"Draw sword") == 0) {
            Check("clips: draw sword", c.clip && std::wcscmp(c.clip, L"draw-sword.gif") == 0);
        }
        // Without a clip, the drawing needs something to show.
        if (!c.clip) Check("clips: a drawing instead", c.part != Part::None || c.motion != Motion::None);
    }
    Check("names: good", clips::ClipNameOk(L"a.gif") && clips::ClipNameOk(L"jump-climb.gif") &&
                             clips::ClipNameOk(L"r3.gif"));
    Check("names: bad", !clips::ClipNameOk(nullptr) && !clips::ClipNameOk(L"") && !clips::ClipNameOk(L".gif") &&
                            !clips::ClipNameOk(L"Draw.gif") && !clips::ClipNameOk(L"draw sword.gif") &&
                            !clips::ClipNameOk(L"draw.png") && !clips::ClipNameOk(L"..\\x.gif") &&
                            !clips::ClipNameOk(L"a/b.gif") && !clips::ClipNameOk(L"-a.gif") &&
                            !clips::ClipNameOk(L"a-.gif") && !clips::ClipNameOk(L"a--b.gif") &&
                            !clips::ClipNameOk(L"abcdefghijabcdefghijabcdefghijabcdefg.gif"));

    // Where they are looked for: beside the launcher, the game folder's, then build\clips_controls.
    {
        const auto f = clips::ClipFolders(L"C:\\Game\\", L"D:\\Other\\");
        Check("folders: three", f.size() == 3);
        Check("folders: beside the launcher first", f.size() == 3 && f[0] == L"C:\\Game\\TsushimaVR\\clips\\");
        Check("folders: the game's", f.size() == 3 && f[1] == L"D:\\Other\\TsushimaVR\\clips\\");
        Check("folders: the build's", f.size() == 3 && f[2] == L"C:\\Game\\..\\clips_controls\\");
        Check("folders: the same game folder once", clips::ClipFolders(L"C:\\Game\\", L"c:/game/").size() == 2);
        Check("folders: no game yet", clips::ClipFolders(L"C:\\Game\\", L"").size() == 2);
    }

    // The card grid, at 100% (the panel 728 wide less a 17 px scroll bar) and 150%.
    {
        const clips::Grid g = clips::CardGrid(711, 200, 16, 68);
        Check("grid: three columns", g.columns == 3);
        Check("grid: cards fill the width", g.columns * g.cardWidth + (g.columns - 1) * g.gap <= 711 &&
                                                g.columns * g.cardWidth + (g.columns - 1) * g.gap > 711 - g.columns);
        Check("grid: 16:9 clips", g.clipHeight == g.cardWidth * 9 / 16);
        Check("grid: text under the clip", g.cardHeight == g.clipHeight + 68);
        Check("grid: about the clips' width", g.cardWidth >= 200 && g.cardWidth <= 240);
        const clips::Grid big = clips::CardGrid(1066, 300, 24, 102);
        Check("grid: the same at 150%", big.columns == 3 && big.cardWidth >= 300);
        Check("grid: narrow is one column", clips::CardGrid(150, 200, 16, 68).columns == 1 &&
                                                clips::CardGrid(150, 200, 16, 68).cardWidth == 150);
        Check("grid: two columns", clips::CardGrid(500, 200, 16, 68).columns == 2);
        Check("grid: no zero sizes", clips::CardGrid(0, 0, -5, -1).cardWidth >= 1);
    }
    // The places: a heading on a row of its own across the width, the cards in rows under it.
    {
        const clips::Grid g = clips::CardGrid(711, 200, 16, 68);
        int height = 0;
        // Heading, 4 cards, heading, 2 cards.
        const std::vector<bool> items = {true, false, false, false, false, true, false, false};
        const auto p = clips::PlaceItems(g, items, 34, &height);
        const int row = g.cardHeight + g.gap;
        Check("places: one each", p.size() == items.size());
        if (p.size() == items.size()) {
            Check("places: heading across", p[0].x == 0 && p[0].y == 0 && p[0].h == 34 &&
                                                p[0].w == 3 * g.cardWidth + 2 * g.gap);
            Check("places: first row", p[1].y == 34 && p[2].y == 34 && p[3].y == 34 && p[1].x == 0 &&
                                           p[2].x == g.cardWidth + g.gap && p[3].x == 2 * (g.cardWidth + g.gap));
            Check("places: wraps", p[4].y == 34 + row && p[4].x == 0);
            Check("places: a heading starts a new row", p[5].y == 34 + 2 * row && p[5].x == 0);
            Check("places: cards after it", p[6].y == p[5].y + 34 && p[7].y == p[6].y && p[7].x > p[6].x);
            Check("places: the height", height == p[6].y + g.cardHeight);
        }
        int one = 0;
        clips::PlaceItems(g, {false}, 34, &one);
        Check("places: one card", one == g.cardHeight);
        int none = -1;
        Check("places: nothing", clips::PlaceItems(g, {}, 34, &none).empty() && none == 0);
        int three = 0;
        clips::PlaceItems(g, {false, false, false}, 34, &three);
        Check("places: a full row, no gap under it", three == g.cardHeight);
        // Every tab's cards fit side by side without overlapping.
        for (int t = 0; t < static_cast<int>(Context::Count); ++t) {
            std::vector<bool> tab;
            for (const Control& c : kControls) {
                if (ContextOf(c.group) == static_cast<Context>(t)) tab.push_back(false);
            }
            int h = 0;
            const auto q = clips::PlaceItems(g, tab, 34, &h);
            bool apart = true;
            for (size_t i = 0; i < q.size(); ++i) {
                for (size_t j = i + 1; j < q.size(); ++j) {
                    const bool overlap = q[i].x < q[j].x + q[j].w && q[j].x < q[i].x + q[i].w &&
                                         q[i].y < q[j].y + q[j].h && q[j].y < q[i].y + q[i].h;
                    apart = apart && !overlap;
                }
            }
            Check("places: no overlap", apart && h > 0);
        }
    }
    // The clip in its box, keeping its shape.
    {
        const clips::Place box{10, 20, 224, 126};
        const clips::Place a = clips::Fit(240, 135, box);
        Check("fit: 16:9 fills", a.x == 10 && a.y == 20 && a.w == 224 && a.h == 126);
        const clips::Place b = clips::Fit(240, 240, box);
        Check("fit: square, centred", b.h == 126 && b.w == 126 && b.x == 10 + (224 - 126) / 2 && b.y == 20);
        const clips::Place c = clips::Fit(400, 100, box);
        Check("fit: wide, centred", c.w == 224 && c.h == 56 && c.y == 20 + (126 - 56) / 2);
        const clips::Place d = clips::Fit(0, 0, box);
        Check("fit: no size, the box", d.w == 224 && d.h == 126);
    }

    // The frame delays, as GDI+ gives them (PropertyTagFrameDelay: hundredths, little-endian).
    {
        const uint8_t v[] = {7, 0, 0, 0, 6, 0, 0, 0, 0, 0, 0, 0, 0x2C, 0x01, 0, 0};  // 7, 6, 0, 300
        const auto d = clips::FrameDelaysMs(v, sizeof(v), 4);
        Check("delays: four", d.size() == 4);
        Check("delays: in ms", d.size() == 4 && d[0] == 70 && d[1] == 60 && d[3] == 3000);
        Check("delays: 0 is 1/10 s", d.size() == 4 && d[2] == 100);
        const uint8_t one[] = {1, 0, 0, 0};
        Check("delays: 1/100 s is 1/10 s", clips::FrameDelaysMs(one, 4, 1) == std::vector<int>{100});
        const auto partial = clips::FrameDelaysMs(v, 8, 4);
        Check("delays: missing ones as the last", partial == (std::vector<int>{70, 60, 60, 60}));
        Check("delays: none at all", clips::FrameDelaysMs(nullptr, 0, 3) == (std::vector<int>{100, 100, 100}));
        Check("delays: no frames", clips::FrameDelaysMs(v, sizeof(v), 0).empty());
        const uint8_t huge[] = {0xFF, 0xFF, 0xFF, 0xFF};
        Check("delays: capped", clips::FrameDelaysMs(huge, 4, 1) == std::vector<int>{60000});
    }
    // Playback: the frames on time, looping; a still picture never moves; after a stall it
    // carries on from now.
    {
        const std::vector<int> d = {70, 60, 70};
        clips::Playback p;
        Check("play: starts", !clips::Step(p, d, 1000) && p.frame == 0 && p.due == 1070);
        Check("play: not yet", !clips::Step(p, d, 1069) && p.frame == 0);
        Check("play: next", clips::Step(p, d, 1070) && p.frame == 1 && p.due == 1130);
        Check("play: two due at once", clips::Step(p, d, 1200) && p.frame == 0 && p.due == 1270);
        Check("play: loops", clips::Step(p, d, 1270) && p.frame == 1);
        Check("play: after a stall", clips::Step(p, d, 9000) && p.frame == 2 && p.due == 9070);
        clips::Playback still;
        Check("play: one frame never moves", !clips::Step(still, {100}, 5000) && !clips::Step(still, {100}, 9000) &&
                                                 still.frame == 0);
        clips::Playback wild;
        wild.frame = 9;
        clips::Step(wild, d, 10);
        Check("play: a frame past the end", wild.frame == 2);
    }
}

}  // namespace

int main() {
    TestTable();
    TestSeen();
    TestClips();
    std::printf("controls_guide_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
