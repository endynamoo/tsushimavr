// Offline checks for the launcher's Controls page (src/launcher/ControlsTable.h): the table
// (no label twice, every row in one of the page's contexts and with a gesture, its setting one
// of the launcher's, the lines short enough for their column) and the controls_seen flag that
// opens the page once, before the first Play (its round trip through the State file), and the
// cards' clips (ControlClips.h): the names, where they are looked for, the card grid, the GIF
// frame delays and their playback; and each card's picture (ControlArt.h): the parts it lights
// on which hand, the let-go mark, both hands always drawn, and where it all goes.
//
//   build\bin\controls_guide_selftest.exe [--art <folder> <height>]
//
// With --art, it writes each row's picture (the headset guide's size: `height` pixels, white on
// black, a .pgm named by the row's index) and art.txt (per row: the index, body or hands, and
// whether the left and the right are used) for tools/vr_menu_image.py, and runs no checks.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <set>
#include <string>
#include <vector>

#include "launcher/ControlArt.h"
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
    // The owner's decisions (docs/CONTROLS.md): no grip guards, the challenge marked changing.
    for (const Control& c : kControls) {
        Check("decisions: no guard by grip", std::wcscmp(c.label, L"Guard") != 0);
        // 2026-12-14: an empty right grip is no RB (it threw a kunai at every press).
        Check("decisions: no empty right grip RB", std::wcscmp(c.label, L"Chosen tool") != 0 &&
                                                       std::wcscmp(c.how, L"Empty right grip") != 0);
        if (c.group == Group::Standoffs) Check("decisions: the challenge is changing", c.status == Status::Changing);
        if (std::wcscmp(c.label, L"Start challenge") == 0) {
            Check("decisions: the challenge starts with the thumb rest", c.part == Part::ThumbRest);
        }
    }
    // The five tabs.
    Check("contexts: names", std::wcscmp(ContextName(Context::OnFoot), L"Movement") == 0 &&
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
    // One word a button (the owner, 2026-12-16; the VR guide's strip says "Understood" too).
    Check("first view: Understood", std::wcscmp(kGotIt, L"Understood") == 0 &&
                                        std::wcscmp(kDontShow, L"Don't show again") == 0);
    Check("first view: the intro line", kIntroLine && std::wcslen(kIntroLine) > 20 && !std::wcsstr(kIntroLine, L"Jin"));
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
        // The menus' plain buttons show the controller; the motion guide and the cutscene skip
        // were recorded (build\clips_controls).
        if (c.group == Group::Menus && c.clip) {
            Check("clips: menus show the controller, but the guide and the skip",
                  std::wcscmp(c.clip, L"motion-guide.gif") == 0 || std::wcscmp(c.clip, L"skip-cutscene.gif") == 0);
        }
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

const controls::Control& Row(const wchar_t* label) {
    for (const controls::Control& c : controls::kControls) {
        if (std::wcscmp(c.label, label) == 0) return c;
    }
    std::printf("FAIL no row %ls\n", label);
    return controls::kControls[0];
}

uint16_t LitOn(const wchar_t* label, int side) { return controlart::ArtOf(Row(label)).hands[side].parts; }


void TestArt() {
    using namespace controls;
    using namespace controlart;
    namespace co = controlleroverlay;
    // Build still makes the shapes in the order ControlArt.h names them.
    {
        co::Shape shapes[co::kMaxShapes];
        co::Box box{0.0f, 0.0f, 1.0f};
        Check("art: Build's left has 12 shapes", co::Build(co::Hand{}, 0, box, true, shapes) == kBuiltLeft);
        Check("art: Build's right has 11", co::Build(co::Hand{}, 1, box, true, shapes) == kBuiltLeft - 1);
        co::Hand menu;
        menu.menu = true;
        co::Build(menu, 0, box, true, shapes);
        Check("art: the menu is the last shape", shapes[kMenuShape].fill[3] > 0.9f && shapes[kMenuShape].hx < 5.0f);
        co::Hand grip;
        grip.grip = 1.0f;
        co::Build(grip, 0, box, true, shapes);
        Check("art: the grip shape", shapes[kGripShape].fill[3] > 0.9f && shapes[kGripShape].level == 1.0f);
    }
    // Every row: a body figure, or both controllers with at least one hand lit; tags short.
    for (const Control& c : kControls) {
        const Art a = ArtOf(c);
        if (c.hand == Hand::None || c.part == Part::None) {
            Check("art: a motion of the body is a figure", a.body && !a.hands[0].used && !a.hands[1].used);
        } else {
            Check("art: a controller row lights a hand", !a.body && (a.hands[0].used || a.hands[1].used));
            Check("art: a used hand has a part", (!a.hands[0].used || a.hands[0].parts) &&
                                                     (!a.hands[1].used || a.hands[1].parts));
        }
        Check("art: an action tag", a.actionTag && Words(a.actionTag) >= 1 && Words(a.actionTag) <= 3);
        if (a.spotTag) Check("art: a spot tag is a word", Words(a.spotTag) == 1);
        Check("art: a spot has a tag", (c.spot == Spot::None) == (a.spotTag == nullptr));
        // The let-go mark exactly on the let-go rows.
        Check("art: let go is a drop", a.letGo == (c.motion == Motion::Drop && !a.body));
        // Both controllers drawn, the left on the left, never overlapping.
        const ArtPlace p = PlaceArt(a.body, {0, 0, 360, 200}, 14, 18, 96);
        Check("art: placed", p.draw);
        Check("art: left then right", p.boxes[0].x + p.boxes[0].width() <= p.boxes[1].x);
        // Drawn: the shapes fit their array.
        co::Shape shapes[kMaxShapes];
        const int n = BuildArt(a, p, shapes);
        Check("art: shapes", n > 0 && n <= kMaxShapes);
    }
    // The rows the review named.
    Check("art: jump is A on the right", LitOn(L"Jump, climb", 1) == kPrimary && LitOn(L"Jump, climb", 0) == 0);
    Check("art: interact is Y on the left", LitOn(L"Interact", 0) == kSecondary && LitOn(L"Interact", 1) == 0);
    Check("art: X, Y lights both", LitOn(L"X, Y", 0) == (kPrimary | kSecondary));
    Check("art: dodge is B", LitOn(L"Dodge, roll", 1) == kSecondary);
    Check("art: pause is the left menu", LitOn(L"VR menu, pause", 0) == kMenu && LitOn(L"VR menu, pause", 1) == 0);
    Check("art: the D-pad: right in, left pushed", LitOn(L"D-pad", 1) == kStickClick && LitOn(L"D-pad", 0) == kStick);
    Check("art: run is the left stick in", LitOn(L"Run", 0) == kStickClick);
    Check("art: move tilts the left stick", LitOn(L"Move", 0) == kStick && ArtOf(Row(L"Move")).hands[0].stickY > 0.5f);
    Check("art: turn tilts the right stick", LitOn(L"Turn", 1) == kStick);
    Check("art: stick back up points back", ArtOf(Row(L"Stick back up")).hands[0].stickY < -0.5f);
    Check("art: wipe is the left trigger", LitOn(L"Wipe blade", 0) == kTrigger && LitOn(L"Wipe blade", 1) == 0);
    Check("art: heal is the right trigger", LitOn(L"Heal", 1) == kTrigger);
    Check("art: the triggers row lights both", LitOn(L"Triggers", 0) == kTrigger && LitOn(L"Triggers", 1) == kTrigger);
    Check("art: the guide opens by itself, B closes it (no clap lit)",
          LitOn(L"Motion guide", 1) == kSecondary && LitOn(L"Motion guide", 0) == 0);
    Check("art: the challenge's thumb rest", LitOn(L"Start challenge", 0) == kRest);
    Check("art: draw sword is the right grip", LitOn(L"Draw sword", 1) == kGrip && LitOn(L"Draw sword", 0) == 0);
    Check("art: two hands lights both grips", LitOn(L"Two hands", 0) == kGrip && LitOn(L"Two hands", 1) == kGrip);
    Check("art: either hand lights both", LitOn(L"Call horse", 0) == kRest && LitOn(L"Call horse", 1) == kRest);
    Check("art: skip is A", LitOn(L"Skip cutscene", 1) == kPrimary);
    for (const wchar_t* label : {L"Drop sword", L"Shoot", L"Put back", L"Put bow away", L"Let go"}) {
        Check("art: let go rows", ArtOf(Row(label)).letGo);
    }
    for (const wchar_t* label : {L"Draw sword", L"Block", L"Take bow", L"VR menu, pause"}) {
        Check("art: press rows", !ArtOf(Row(label)).letGo);
    }
    for (const wchar_t* label : {L"Walk", L"Crouch", L"Calibrate"}) {
        Check("art: body rows", ArtOf(Row(label)).body);
    }
    // Look-alike grips told apart by where.
    Check("art: hip, back, waist, scabbard",
          std::wcscmp(ArtOf(Row(L"Take arrow")).spotTag, L"hip") == 0 &&
              std::wcscmp(ArtOf(Row(L"Take bow")).spotTag, L"back") == 0 &&
              std::wcscmp(ArtOf(Row(L"Sticky bomb")).spotTag, L"waist") == 0 &&
              std::wcscmp(ArtOf(Row(L"Hold scabbard")).spotTag, L"scabbard") == 0);
    Check("art: swing and thrust differ", std::wcscmp(ArtOf(Row(L"Light attack")).actionTag,
                                                      ArtOf(Row(L"Stab")).actionTag) != 0);
    Check("art: a let-go row says so", std::wcscmp(ArtOf(Row(L"Shoot")).actionTag, L"let go") == 0);

    // Drawn: a pressed part is filled white and ringed amber; let go, an amber outline, no
    // fill, and an arrow; the unused hand is outlines only, dim.
    {
        const ArtPlace p = PlaceArt(false, {0, 0, 400, 220}, 14, 18, 96);
        co::Shape shapes[kMaxShapes];
        const Art press = ArtOf(Row(L"Draw sword"));
        const int n = BuildArt(press, p, shapes);
        const co::Shape& rightGrip = shapes[kBuiltLeft + kGripShape];
        Check("draw: pressed is filled", rightGrip.fill[3] > 0.9f && rightGrip.level == 1.0f);
        Check("draw: pressed has a ring", n == kBuiltLeft + (kBuiltLeft - 1) + 1 && shapes[n - 1].fill[3] == 0.0f &&
                                              shapes[n - 1].line[0] == kAmber[0] && shapes[n - 1].hx > rightGrip.hx);
        Check("draw: the unused hand is dim", shapes[kHandle].line[3] < co::kLineAlpha &&
                                                  shapes[kGripShape].fill[3] == 0.0f);
        const Art drop = ArtOf(Row(L"Drop sword"));
        const int m = BuildArt(drop, p, shapes);
        const co::Shape& out = shapes[kBuiltLeft + kGripShape];
        Check("draw: let go is not filled", out.fill[3] == 0.0f || out.level == 0.0f);
        Check("draw: let go is outlined amber", out.line[0] == kAmber[0] && out.line[2] == kAmber[2] && out.stroke > 0.0f);
        Check("draw: let go has the arrow", m == kBuiltLeft + (kBuiltLeft - 1) + 3);
        // The arrow points up: its tip above its foot, inside the right controller's box.
        const co::Shape& shaft = shapes[m - 3];
        Check("draw: the arrow is upright", std::fabs(std::sin(shaft.angle)) < 0.01f && shaft.hy > shaft.hx);
        Check("draw: the arrow in its box", shaft.cx >= p.boxes[1].x && shaft.cx <= p.boxes[1].x + p.boxes[1].width());
        // The menu button, lit, is bigger than the overlay's and ringed twice as far.
        const Art pause = ArtOf(Row(L"VR menu, pause"));
        BuildArt(pause, p, shapes);
        co::Shape plain[co::kMaxShapes];
        co::Build(co::Hand{}, 0, p.boxes[0], true, plain);
        Check("draw: the menu mark is larger", shapes[kMenuShape].hx > plain[kMenuShape].hx * 1.5f);
    }
    // Pixels: the CPU copy lights the pressed grip white and leaves an idle one dark.
    {
        const int w = 240, h = 160;
        const ArtPlace p = PlaceArt(false, {0, 0, static_cast<float>(w), static_cast<float>(h)}, 12, 16, 80);
        co::Shape shapes[kMaxShapes];
        const int n = BuildArt(ArtOf(Row(L"Two hands")), p, shapes);
        std::vector<float> rgb(static_cast<size_t>(w) * h * 3);
        const float under[3] = {0.14f, 0.15f, 0.17f};
        Rasterize(shapes, n, w, h, under, rgb.data());
        const auto at = [&](float x, float y) {
            return rgb[(static_cast<size_t>(y) * w + static_cast<size_t>(x)) * 3 + 2];
        };
        const co::Shape& left = shapes[kGripShape];
        const co::Shape& right = shapes[kBuiltLeft + 1 + kGripShape];  // after the left's ring
        Check("pixels: both grips white", at(left.cx, left.cy) > 0.8f && at(right.cx, right.cy) > 0.8f);
        const int k = BuildArt(ArtOf(Row(L"Jump, climb")), p, shapes);
        Rasterize(shapes, k, w, h, under, rgb.data());
        Check("pixels: an idle grip dark", at(left.cx, left.cy) < 0.3f);
        Check("pixels: the corner is the card", std::fabs(rgb[0] - under[0]) < 0.01f);
    }

    // Where: a wide strip has the tags beside the picture, a tall box under it; the letters
    // under their controller; nothing overlaps or leaves the area.
    for (const bool body : {false, true}) {
        for (const Rect area : {Rect{0, 190, 224, 64}, Rect{0, 0, 224, 190}, Rect{10, 20, 396, 128},
                                Rect{0, 0, 396, 350}, Rect{0, 0, 100, 44}}) {
            const ArtPlace p = PlaceArt(body, area, 12, 16, 80);
            Check("place: drawn", p.draw);
            Check("place: beside when wide", p.beside == (area.w >= 2.6f * area.h));
            if (body) {
                Check("place: the figure inside", Inside(p.figure, area));
                Check("place: the tags clear the figure", !Overlap(p.figure, p.tags) || p.tags.w <= 0);
            } else {
                for (int s = 0; s < 2; ++s) {
                    Check("place: a controller inside", Inside(BoxRect(p.boxes[s]), area));
                    Check("place: its letter under it", p.letters[s].y >= p.boxes[s].y + p.boxes[s].height() - 0.5f &&
                                                            Inside(p.letters[s], area));
                    Check("place: the tags clear it", !Overlap(BoxRect(p.boxes[s]), p.tags) &&
                                                          !Overlap(p.letters[s], p.tags));
                }
                Check("place: the hands apart", !Overlap(BoxRect(p.boxes[0]), BoxRect(p.boxes[1])));
                Check("place: the same size", p.boxes[0].scale == p.boxes[1].scale);
            }
            Check("place: the tags inside", p.tags.w <= 0 || Inside(p.tags, area));
        }
    }
    Check("place: nothing in nothing", !PlaceArt(false, {0, 0, 0, 0}, 12, 16, 80).draw);

    // The card: with a clip, the clip at its own size on top and the picture under it; without,
    // the picture in the whole top.
    {
        const clips::Grid g = clips::CardGrid(711, 200, 16, 58, 64);
        Check("card: the strip in the card", g.cardHeight == g.clipHeight + 64 + 58 && g.mediaHeight() == g.clipHeight + 64);
        const clips::Place box{0, 0, 396, 223 + 64};
        const clips::Media m = clips::LayOutMedia(box, 223, 240, 135);
        Check("card: the clip at its size", m.clip && m.clipAt.w == 240 && m.clipAt.h == 135);
        Check("card: the clip centred", m.clipAt.x == (396 - 240) / 2 && m.clipAt.y == (223 - 135) / 2);
        Check("card: the picture under the clip", m.art.y == 223 && m.art.h == 64 && m.art.w == 396);
        const clips::Media small = clips::LayOutMedia({0, 0, 224, 126 + 64}, 126, 240, 135);
        Check("card: smaller only when it does not fit", small.clipAt.w == 224 && small.clipAt.h == 126);
        const clips::Media none = clips::LayOutMedia(box, 223, 0, 0);
        Check("card: no clip, the picture in the whole top", !none.clip && none.art.h == box.h && none.art.y == 0);
        const clips::Place n = clips::Native(100, 50, {10, 10, 200, 100});
        Check("native: centred", n.x == 60 && n.y == 35 && n.w == 100 && n.h == 50);
        const clips::Place twice = clips::Native(180, 102, {0, 0, 396, 223}, 2);
        Check("native: whole pixels at 200%", twice.w == 360 && twice.h == 204);
        const clips::Place once = clips::Native(240, 135, {0, 0, 396, 223}, 2);
        Check("native: once when twice does not fit", once.w == 240 && once.h == 135);
        Check("native: the card at 200%", clips::LayOutMedia({0, 0, 396, 223 + 168}, 223, 180, 102, 2).clipAt.w == 360);
    }
}

// --art <folder> <height>: each row's picture for the headset guide, white on black.
int WriteArt(const char* folder, int height) {
    using namespace controlart;
    namespace co = controlleroverlay;
    const int h = std::max(16, height);
    const int w = static_cast<int>(std::ceil(h * co::kUnitsW * (2.0f + kHandGap) / co::kUnitsH)) + 2;
    std::string list;
    for (int i = 0; i < controls::kControlCount; ++i) {
        const Art a = ArtOf(controls::kControls[i]);
        // The letters go beside the pair in the headset (no room under a row), so none here.
        ArtPlace p = PlaceArt(a.body, {0, 0, static_cast<float>(w), static_cast<float>(h)}, 0, 0, 0);
        if (p.beside || a.body) {  // the picture alone, as large as the row
            p = PlaceArt(a.body, {0, 0, static_cast<float>(w), static_cast<float>(h) * 3.0f}, 0, 0, 0);
            const float scale = (h - 2.0f) / co::kUnitsH;
            for (int s = 0; s < 2; ++s) {
                p.boxes[s].scale = scale;
                p.boxes[s].x = 1.0f + s * co::kUnitsW * (1.0f + kHandGap) * scale;
                p.boxes[s].y = 1.0f;
            }
            p.figure = {(w - (h - 2.0f)) * 0.5f, 1.0f, h - 2.0f, h - 2.0f};
        }
        co::Shape shapes[kMaxShapes];
        const int n = BuildArt(a, p, shapes);
        std::vector<float> rgb(static_cast<size_t>(w) * h * 3);
        const float black[3] = {0, 0, 0};
        Rasterize(shapes, n, w, h, black, rgb.data());
        const std::string path = std::string(folder) + "\\" + std::to_string(i) + ".pgm";
        FILE* f = nullptr;
        if (fopen_s(&f, path.c_str(), "wb") != 0) f = nullptr;
        if (!f) return 1;
        std::fprintf(f, "P5\n%d %d\n255\n", w, h);
        for (size_t k = 0; k < static_cast<size_t>(w) * h; ++k) {
            const float* c = &rgb[k * 3];
            const float v = std::max(c[0], std::max(c[1], c[2]));  // amber stays bright
            std::fputc(static_cast<int>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)), f);
        }
        std::fclose(f);
        list += std::to_string(i) + " " + (a.body ? "body" : "hands") + " " + std::to_string(a.hands[0].used) + " " +
                std::to_string(a.hands[1].used) + "\n";
    }
    FILE* f = nullptr;
    if (fopen_s(&f, (std::string(folder) + "\\art.txt").c_str(), "wb") != 0 || !f) return 1;
    std::fputs(list.c_str(), f);
    std::fclose(f);
    std::printf("controls_guide_selftest: %d pictures, %d x %d, in %s\n", controls::kControlCount, w, h, folder);
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc >= 4 && std::strcmp(argv[1], "--art") == 0) return WriteArt(argv[2], std::atoi(argv[3]));
    TestTable();
    TestSeen();
    TestClips();
    TestArt();
    std::printf("controls_guide_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
