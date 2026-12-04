// Offline checks for the VR menu (src/game/VrMenu.h, docs/VR-MENU.md): the prayer clap (its
// thresholds, its hold, what keeps it from firing: a sword, a bow, a two-handed grip), the
// menu's states (open, close by clap or B, what the game may not have), its tabs, where the
// panel goes, and its pages (render/VrMenuImage.h, made from launcher/ControlsTable.h by
// tools/vr_menu_image.py: still in step with the table).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/VrMenu.h"
#include "launcher/ControlsTable.h"
#include "render/VrMenuImage.h"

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

constexpr float kFrame = 1.0f / 90.0f;

// The head at 1.6 m, looking down -Z; the controllers 8 cm apart, side by side, 20 cm ahead,
// level with the chest's middle (30 cm under the eyes), all four pressed.
vrmenu::Hands Prayer() {
    vrmenu::Hands h;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[0] = 0.0f;
    h.head[1] = 1.6f;
    h.head[2] = 0.0f;
    const float at[2][3] = {{-0.04f, 1.30f, -0.20f}, {0.04f, 1.30f, -0.20f}};
    std::memcpy(h.at, at, sizeof(at));
    h.grip[0] = h.grip[1] = h.trigger[0] = h.trigger[1] = 1.0f;
    return h;
}

void Move(vrmenu::Hands* h, float dx, float dy, float dz) {
    for (int side = 0; side < 2; ++side) {
        h->at[side][0] += dx;
        h->at[side][1] += dy;
        h->at[side][2] += dz;
    }
}

void Apart(vrmenu::Hands* h, float metres) {
    h->at[0][0] = -0.5f * metres;
    h->at[1][0] = 0.5f * metres;
}

void TestShape() {
    using vrmenu::Why;
    vrmenu::Hands h = Prayer();
    Check("shape: the prayer clap", vrmenu::Shape(h) == Why::Clap);

    // The buttons: all four, each at least half way.
    for (int k = 0; k < 4; ++k) {
        vrmenu::Hands b = Prayer();
        float* value = k < 2 ? &b.grip[k] : &b.trigger[k - 2];
        *value = 0.4f;
        Check("shape: a grip or trigger under half is no clap", vrmenu::Shape(b) == Why::Buttons);
        *value = 0.5f;
        Check("shape: half way is pressed", vrmenu::Shape(b) == Why::Clap);
    }
    {
        vrmenu::Hands g = Prayer();
        g.trigger[0] = g.trigger[1] = 0.0f;  // the grips alone: a grab, not a clap
        Check("shape: grips alone are no clap", vrmenu::Shape(g) == Why::Buttons);
    }

    // Tracking.
    {
        vrmenu::Hands t = Prayer();
        t.valid[1] = false;
        Check("shape: a controller not tracked", vrmenu::Shape(t) == Why::Tracking);
        t = Prayer();
        t.headValid = false;
        Check("shape: the head not tracked", vrmenu::Shape(t) == Why::Tracking);
    }

    // How far apart: about 12 cm.
    {
        vrmenu::Hands a = Prayer();
        Apart(&a, 0.115f);
        Check("apart: 11.5 cm is together", vrmenu::Shape(a) == Why::Clap);
        Apart(&a, 0.125f);
        Check("apart: 12.5 cm is apart", vrmenu::Shape(a) == Why::Apart);
        Apart(&a, 0.30f);
        Check("apart: 30 cm is apart", vrmenu::Shape(a) == Why::Apart);
        Apart(&a, 0.045f);
        Check("apart: touching, 4.5 cm, is together", vrmenu::Shape(a) == Why::Clap);
    }

    // At the chest: about 25 cm in front of it (30 from the eyes' plane), not at the belly or
    // the face, not off to a side.
    {
        vrmenu::Hands c = Prayer();
        Move(&c, 0.0f, 0.0f, -0.09f);  // 29 cm ahead
        Check("chest: 29 cm ahead is at the chest", vrmenu::Shape(c) == Why::Clap);
        Move(&c, 0.0f, 0.0f, -0.03f);  // 32 cm
        Check("chest: 32 cm ahead is too far", vrmenu::Shape(c) == Why::NotAtChest);
        c = Prayer();
        Move(&c, 0.0f, 0.0f, 0.24f);  // 4 cm behind the eyes' plane: against the chest
        Check("chest: against the chest", vrmenu::Shape(c) == Why::Clap);
        Move(&c, 0.0f, 0.0f, 0.03f);  // 7 cm behind
        Check("chest: behind it is no clap", vrmenu::Shape(c) == Why::NotAtChest);
        c = Prayer();
        Move(&c, 0.0f, -0.25f, 0.0f);  // at the belly
        Check("chest: at the belly is no clap", vrmenu::Shape(c) == Why::NotAtChest);
        c = Prayer();
        Move(&c, 0.0f, 0.20f, 0.0f);  // at the chin
        Check("chest: at the face is no clap", vrmenu::Shape(c) == Why::NotAtChest);
        c = Prayer();
        Move(&c, 0.12f, 0.0f, 0.0f);
        Check("chest: 12 cm to a side is still the chest", vrmenu::Shape(c) == Why::Clap);
        Move(&c, 0.08f, 0.0f, 0.0f);
        Check("chest: 20 cm to a side is not", vrmenu::Shape(c) == Why::NotAtChest);
    }

    // Side by side, not stacked: a two-handed katana grip (right hand at the guard, the left
    // at the pommel, 10 cm along the hilt held up and forward) is no clap, with every button
    // pressed and the sword's state unknown.
    {
        vrmenu::Hands s = Prayer();
        const float right[3] = {0.0f, 1.32f, -0.28f};
        const float left[3] = {0.01f, 1.25f, -0.21f};
        std::memcpy(s.at[1], right, sizeof(right));
        std::memcpy(s.at[0], left, sizeof(left));
        Check("grip: a two-handed sword grip is no clap", vrmenu::Shape(s) == Why::Stacked);
        // Held level across the body (the blade sideways): the hands are side by side but
        // 10 cm along the hilt is still a clap's width; low at the belly, it is no clap.
        const float lowRight[3] = {0.05f, 1.05f, -0.30f};
        const float lowLeft[3] = {-0.05f, 1.05f, -0.30f};
        std::memcpy(s.at[1], lowRight, sizeof(lowRight));
        std::memcpy(s.at[0], lowLeft, sizeof(lowLeft));
        Check("grip: a low two-handed guard is no clap", vrmenu::Shape(s) != Why::Clap);
        // Crossed: the left hand right of the right one.
        s = Prayer();
        s.at[0][0] = 0.04f;
        s.at[1][0] = -0.04f;
        Check("grip: crossed hands are no clap", vrmenu::Shape(s) == Why::Stacked);
        // One over the other, close.
        s = Prayer();
        s.at[0][0] = 0.0f;
        s.at[1][0] = 0.01f;
        s.at[1][1] += 0.06f;
        Check("grip: one hand over the other is no clap", vrmenu::Shape(s) == Why::Stacked);
    }

    // The head turned: the chest turns with it (yaw 90 degrees left: ahead is -X, right -Z).
    {
        vrmenu::Hands r = Prayer();
        const float s45 = std::sqrt(0.5f);
        r.headQ[0] = 0.0f;
        r.headQ[1] = s45;
        r.headQ[2] = 0.0f;
        r.headQ[3] = s45;
        const float left[3] = {-0.20f, 1.30f, 0.04f};
        const float right[3] = {-0.20f, 1.30f, -0.04f};
        std::memcpy(r.at[0], left, sizeof(left));
        std::memcpy(r.at[1], right, sizeof(right));
        Check("turned: the clap in front of a turned head", vrmenu::Shape(r) == Why::Clap);
        vrmenu::Hands old = Prayer();
        old.headQ[1] = s45;
        old.headQ[3] = s45;
        Check("turned: hands where ahead was are not at the chest", vrmenu::Shape(old) != Why::Clap);
        // Looking down at the hands still finds them.
        vrmenu::Hands down = Prayer();
        const float half = 0.5f * 1.0472f;  // 60 degrees down (about +X)
        down.headQ[0] = -std::sin(half);
        down.headQ[3] = std::cos(half);
        Check("turned: looking down at the hands", vrmenu::Shape(down) == Why::Clap);
    }
}

void TestBusy() {
    using vrmenu::Why;
    const vrmenu::Hands h = Prayer();
    vrmenu::Busy busy;
    Check("busy: free hands clap", vrmenu::Check(h, busy) == Why::Clap);
    busy.sword = true;
    Check("busy: the sword in hand", vrmenu::Check(h, busy) == Why::Sword);
    busy = vrmenu::Busy();
    busy.bow = true;
    Check("busy: the bow up", vrmenu::Check(h, busy) == Why::Bow);
    busy = vrmenu::Busy();
    busy.gadget = true;
    Check("busy: a gadget in hand", vrmenu::Check(h, busy) == Why::Gadget);
    busy = vrmenu::Busy();
    busy.reins = true;
    Check("busy: on the reins", vrmenu::Check(h, busy) == Why::Reins);
    busy = vrmenu::Busy();
    busy.standoff = true;
    Check("busy: a standoff", vrmenu::Check(h, busy) == Why::Standoff);
    busy = vrmenu::Busy();
    busy.skip = true;
    Check("busy: a cutscene skip", vrmenu::Check(h, busy) == Why::Skip);
    // The shape is told first: a sword grip with the sword says why by the shape.
    vrmenu::Hands apart = Prayer();
    Apart(&apart, 0.3f);
    busy = vrmenu::Busy();
    busy.sword = true;
    Check("busy: the shape first", vrmenu::Check(apart, busy) == Why::Apart);
    for (int w = 0; w <= static_cast<int>(Why::Skip); ++w) {
        Check("busy: every reason has a name", vrmenu::WhyName(static_cast<Why>(w))[0] != '\0');
    }
}

void TestHold() {
    vrmenu::Clap clap;
    int frames = 0;
    bool fired = false;
    while (!fired && frames < 200) {
        fired = clap.Update(true, true, kFrame);
        ++frames;
    }
    const float held = frames * kFrame;
    Check("hold: fires after about 0.3 s", fired && held >= vrmenu::kHoldS - 0.001f && held < vrmenu::kHoldS + 0.02f);
    Check("hold: then latched", clap.Latched());
    bool again = false;
    for (int i = 0; i < 90; ++i) again = again || clap.Update(true, true, kFrame);
    Check("hold: held on, it does not fire again", !again && clap.Latched());
    clap.Update(false, true, kFrame);
    Check("hold: a grip still pressed keeps the latch", clap.Latched());
    clap.Update(false, false, kFrame);
    Check("hold: all let go ends it", !clap.Latched());

    // A short clap (a grab and a block pass through it): no fire.
    clap.Reset();
    bool shortFired = false;
    for (int i = 0; i < 25; ++i) shortFired = shortFired || clap.Update(true, true, kFrame);  // 0.28 s
    shortFired = shortFired || clap.Update(false, true, kFrame);
    for (int i = 0; i < 25; ++i) shortFired = shortFired || clap.Update(true, true, kFrame);
    Check("hold: two short claps are not one long one", !shortFired);
    Check("hold: building while held", clap.Building());

    // A hitch is not a hold.
    clap.Reset();
    Check("hold: one long frame does not fire", !clap.Update(true, true, 0.5f));
    Check("hold: nor a bad one", !clap.Update(true, true, NAN) && !clap.Update(true, true, -1.0f));
}

// Runs the menu for `seconds` with the same input.
vrmenu::Output Run(vrmenu::Menu* menu, const vrmenu::Input& in, float seconds, bool* opened = nullptr,
                   bool* closed = nullptr) {
    vrmenu::Input step = in;
    step.dt = kFrame;
    vrmenu::Output out;
    const int frames = static_cast<int>(seconds / kFrame + 0.5f);
    for (int i = 0; i < frames; ++i) {
        out = menu->Update(step);
        if (opened && out.event == vrmenu::Event::Opened) *opened = true;
        if (closed && out.event == vrmenu::Event::Closed) *closed = true;
    }
    return out;
}

vrmenu::Input Idle() {
    vrmenu::Input in;
    in.inPlay = true;
    in.hands = Prayer();
    in.hands.grip[0] = in.hands.grip[1] = in.hands.trigger[0] = in.hands.trigger[1] = 0.0f;
    return in;
}

vrmenu::Input Clapping() {
    vrmenu::Input in = Idle();
    in.hands = Prayer();
    return in;
}

void TestMenu() {
    vrmenu::Menu menu;
    bool opened = false, closed = false;
    vrmenu::Output out = Run(&menu, Idle(), 0.5f);
    Check("menu: closed at first", !menu.open() && !out.blockPad && !out.blockHands && !out.blockB);

    // Building the clap keeps the grips and triggers from the game, not the rest.
    out = Run(&menu, Clapping(), 0.15f, &opened);
    Check("menu: not open after 0.15 s", !opened && !menu.open());
    Check("menu: the hands are kept while the clap builds", out.blockHands && !out.blockPad);
    out = Run(&menu, Clapping(), 0.2f, &opened);
    Check("menu: open after 0.35 s", opened && menu.open());
    Check("menu: open, the pad is neutral", out.blockPad && out.blockHands && out.blockB);
    Check("menu: on the first tab", menu.tab() == 0);
    Check("menu: the panel in front of the head",
          std::fabs(menu.panel().centre[2] + vrmenu::Menu::kDistance) < 1e-4f &&
              std::fabs(menu.panel().centre[0]) < 1e-4f);
    // Held on: it does not close.
    closed = false;
    Run(&menu, Clapping(), 1.0f, nullptr, &closed);
    Check("menu: the clap held on does not close it", !closed && menu.open());
    Check("menu: faded in", menu.alpha() == 1.0f);

    // The right stick: one flick, one tab; round and round.
    vrmenu::Input stick = Idle();
    Run(&menu, stick, 0.1f);
    stick.stickX = 0.9f;
    out = Run(&menu, stick, 0.5f);
    Check("tabs: a flick right is the next tab", menu.tab() == 1);
    stick.stickX = 0.0f;
    Run(&menu, stick, 0.05f);
    stick.stickX = 0.9f;
    Run(&menu, stick, 0.05f);
    Check("tabs: another flick, another tab", menu.tab() == 2);
    stick.stickX = 0.45f;  // between rest and flick: still held
    Run(&menu, stick, 0.05f);
    stick.stickX = 0.9f;
    Run(&menu, stick, 0.05f);
    Check("tabs: not back at rest, no tab", menu.tab() == 2);
    for (int i = 0; i < 3; ++i) {
        stick.stickX = 0.0f;
        Run(&menu, stick, 0.05f);
        stick.stickX = -0.9f;
        Run(&menu, stick, 0.05f);
    }
    Check("tabs: three flicks left", menu.tab() == vrmenu::kTabs - 1);
    Check("tabs: round to Settings", menu.tab() == vrmenu::kSettingsTab);
    stick.stickX = 0.0f;
    Run(&menu, stick, 0.05f);
    stick.stickX = 0.9f;
    Run(&menu, stick, 0.05f);
    Check("tabs: right from Settings is the first", menu.tab() == 0);
    stick.stickX = 0.0f;
    Run(&menu, stick, 0.05f);
    stick.stickX = -0.9f;
    Run(&menu, stick, 0.05f);
    Check("tabs: left from the first is Settings", menu.tab() == vrmenu::kSettingsTab);

    // B closes it; the B is the menu's until let go.
    vrmenu::Input b = Idle();
    b.b = true;
    closed = false;
    out = Run(&menu, b, 0.2f, nullptr, &closed);
    Check("close: B closes it", closed && !menu.open());
    Check("close: B held is kept from the game", out.blockB && !out.blockPad);
    out = Run(&menu, Idle(), 0.05f);
    Check("close: B let go reaches the game again", !out.blockB);
    Run(&menu, Idle(), 0.3f);
    Check("close: faded out", menu.alpha() == 0.0f);

    // It opens on the tab it was left on.
    opened = false;
    Run(&menu, Clapping(), 0.4f, &opened);
    Check("open: again by a clap", opened && menu.open());
    Check("open: on the tab it was left on", menu.tab() == vrmenu::kSettingsTab);

    // The same clap closes it, after the hands were let go.
    Run(&menu, Idle(), 0.1f);
    closed = false;
    out = Run(&menu, Clapping(), 0.35f, nullptr, &closed);
    Check("close: a second clap closes it", closed && !menu.open());
    Check("close: the hands stay kept from the game until let go", out.blockHands);
    vrmenu::Input looser = Clapping();
    looser.hands.trigger[0] = looser.hands.trigger[1] = 0.0f;  // the grips still held
    out = Run(&menu, looser, 0.1f);
    Check("close: still kept while a grip is held", out.blockHands);
    out = Run(&menu, Idle(), 0.05f);
    Check("close: let go, the game has them again", !out.blockHands && !out.blockPad);

    // While open, a busy hand does not keep the clap from closing it (the pad is neutral).
    opened = false;
    Run(&menu, Clapping(), 0.4f, &opened);
    Run(&menu, Idle(), 0.1f);
    vrmenu::Input busy = Clapping();
    busy.busy.sword = true;
    closed = false;
    Run(&menu, busy, 0.4f, nullptr, &closed);
    Check("close: a clap closes it whatever the game says of the hands", opened && closed);
    Run(&menu, Idle(), 0.1f);

    // Leaving play (a cutscene, the map) closes it; out of play it does not open.
    Run(&menu, Clapping(), 0.4f);
    Run(&menu, Idle(), 0.1f);
    vrmenu::Input away = Idle();
    away.inPlay = false;
    closed = false;
    out = Run(&menu, away, 0.1f, nullptr, &closed);
    Check("play: leaving play closes it", closed && !menu.open());
    vrmenu::Input awayClap = Clapping();
    awayClap.inPlay = false;
    opened = false;
    out = Run(&menu, awayClap, 0.6f, &opened);
    Check("play: out of play no clap opens it", !opened && !out.blockHands);
    Run(&menu, Idle(), 0.1f);

    // no_vr_menu.txt: never opens, and nothing is kept from the game.
    vrmenu::Input off = Clapping();
    off.enabled = false;
    opened = false;
    out = Run(&menu, off, 0.6f, &opened);
    Check("off: never opens", !opened && !menu.open());
    Check("off: nothing kept from the game", !out.blockHands && !out.blockPad && !out.blockB);

    // Sword in hand: a clap never opens it, and never keeps the grips from the game.
    vrmenu::Input sword = Clapping();
    sword.busy.sword = true;
    opened = false;
    out = Run(&menu, sword, 1.0f, &opened);
    Check("sword: no menu with the sword in hand", !opened && !menu.open());
    Check("sword: the grips reach the game", !out.blockHands);
    Check("sword: and it says why", out.why == vrmenu::Why::Sword);
    // A two-handed grip with the sword's state unknown: no menu either.
    vrmenu::Input grip = Clapping();
    const float right[3] = {0.0f, 1.32f, -0.28f};
    const float left[3] = {0.01f, 1.25f, -0.21f};
    std::memcpy(grip.hands.at[1], right, sizeof(right));
    std::memcpy(grip.hands.at[0], left, sizeof(left));
    opened = false;
    out = Run(&menu, grip, 1.0f, &opened);
    Check("sword: a two-handed grip never opens it", !opened && !out.blockHands);
    // The sword put away mid-clap: the clap starts from then.
    Run(&menu, Idle(), 0.1f);
    Run(&menu, sword, 0.2f);
    opened = false;
    Run(&menu, Clapping(), 0.2f, &opened);
    Check("sword: the hold starts once the hands are free", !opened);
    Run(&menu, Clapping(), 0.15f, &opened);
    Check("sword: then it opens", opened);
}

void TestPanel() {
    const float head[3] = {1.0f, 1.7f, 2.0f};
    const float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const prompt::Panel p = vrmenu::Menu::Place(head, q);
    Check("panel: 0.8 m ahead", std::fabs(p.centre[2] - (2.0f - 0.8f)) < 1e-4f && std::fabs(p.centre[0] - 1.0f) < 1e-4f);
    Check("panel: a little under the eyes", std::fabs(p.centre[1] - (1.7f - vrmenu::Menu::kBelow)) < 1e-4f);
    Check("panel: level and upright", p.right[1] == 0.0f && p.up[0] == 0.0f && p.up[2] == 0.0f);
    Check("panel: the pages' shape", std::fabs(p.right[0] / p.up[1] -
                                               static_cast<float>(vrmenuimage::kWidth) / vrmenuimage::kPageHeight) < 1e-3f);
    // Seen from the head: in front, in the view, top left up and left.
    prompt::Eye eye;
    std::memcpy(eye.position, head, sizeof(head));
    float corners[4][4];
    prompt::Corners(p, eye, corners);
    bool inView = true;
    for (int c = 0; c < 4; ++c) {
        inView = inView && corners[c][3] > 0.0f && std::fabs(corners[c][0] / corners[c][3]) < 1.0f &&
                 std::fabs(corners[c][1] / corners[c][3]) < 1.0f;
    }
    Check("panel: in a 90 degree view", inView);
    Check("panel: top left is up and left", corners[0][0] < 0.0f && corners[0][1] > 0.0f);
    Check("panel: readable size, about 46 degrees across",
          std::fabs(2.0f * std::atan(vrmenu::Menu::kWidth * 0.5f / vrmenu::Menu::kDistance) * 57.2958f - 46.0f) < 3.0f);
    // Looking down when it opens: still level, still ahead.
    float down[4] = {-std::sin(0.4f), 0.0f, 0.0f, std::cos(0.4f)};
    const prompt::Panel d = vrmenu::Menu::Place(head, down);
    Check("panel: looking down, it stays level ahead", std::fabs(d.centre[2] - (2.0f - 0.8f)) < 1e-4f && d.up[2] == 0.0f);
}

void TestPages() {
    using namespace controls;
    Check("pages: one per tab", vrmenuimage::kPages == vrmenu::kTabs);
    Check("pages: a tab per context, then Settings", vrmenu::kGuideTabs == static_cast<int>(Context::Count));
    // Made from today's table (run tools/vr_menu_image.py after ControlsTable.h changes).
    Check("pages: every row of the table", vrmenuimage::kRows == kControlCount);
    int perContext[static_cast<int>(Context::Count)] = {};
    for (const Control& c : kControls) ++perContext[static_cast<int>(ContextOf(c.group))];
    for (int i = 0; i < static_cast<int>(Context::Count); ++i) {
        Check("pages: each tab has its context's rows", vrmenuimage::kRowsOnPage[i] == perContext[i]);
    }
    Check("pages: Settings has none", vrmenuimage::kRowsOnPage[vrmenu::kSettingsTab] == 0);
    bool guide = false;
    for (const Control& c : kControls) {
        guide = guide || (std::wstring(c.label) == L"Motion guide" && c.file &&
                          std::wstring(c.file) == L"no_vr_menu.txt" && c.group == Group::Menus);
    }
    Check("pages: the guide names its own clap", guide);

    // The tabs' boxes: in a row, in the image, the same height.
    bool ordered = true;
    for (int i = 0; i < vrmenuimage::kPages; ++i) {
        ordered = ordered && vrmenuimage::kTabLeft[i] < vrmenuimage::kTabRight[i] &&
                  vrmenuimage::kTabLeft[i] >= 0 && vrmenuimage::kTabRight[i] <= vrmenuimage::kWidth;
        if (i > 0) ordered = ordered && vrmenuimage::kTabLeft[i] > vrmenuimage::kTabRight[i - 1];
        const vrmenu::TabBox box = vrmenu::TabUv(vrmenuimage::kTabLeft[i], vrmenuimage::kTabRight[i],
                                                 vrmenuimage::kTabTop, vrmenuimage::kTabBottom,
                                                 vrmenuimage::kWidth, vrmenuimage::kPageHeight);
        ordered = ordered && box.u0 >= 0.0f && box.u1 <= 1.0f && box.u0 < box.u1 && box.v0 < box.v1 &&
                  box.v1 < 0.25f;
    }
    Check("pages: the tabs in a row at the top", ordered);

    // The image: decodes, and each page has its title, tabs and rows; no two the same.
    std::vector<uint8_t> image(static_cast<size_t>(vrmenuimage::kWidth) * vrmenuimage::kHeight);
    Check("image: decodes", vrmenuimage::Decode(image.data()));
    const size_t page = static_cast<size_t>(vrmenuimage::kWidth) * vrmenuimage::kPageHeight;
    auto inked = [&](int p, int x0, int y0, int x1, int y1) {
        int count = 0;
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                count += image[p * page + static_cast<size_t>(y) * vrmenuimage::kWidth + x] > 128;
            }
        }
        return count;
    };
    for (int p = 0; p < vrmenuimage::kPages; ++p) {
        Check("image: a title on each page", inked(p, 40, 20, 480, 80) > 1000);
        Check("image: the tabs on each page", inked(p, 40, vrmenuimage::kTabTop, 984, vrmenuimage::kTabBottom) > 500);
        Check("image: the page's own text", inked(p, 40, 170, 984, 840) > 3000);
        Check("image: the edge is empty", inked(p, 0, 0, 1024, 6) == 0 && inked(p, 0, 0, 6, vrmenuimage::kPageHeight) == 0);
        for (int other = 0; other < p; ++other) {
            Check("image: no two pages the same",
                  std::memcmp(&image[p * page], &image[other * page], page) != 0);
        }
    }
    // The chosen tab is bright (white words on the accent); the others dim, in a frame.
    for (int p = 0; p < vrmenuimage::kPages; ++p) {
        int brightest = 0, brightestOther = 0;
        for (int t = 0; t < vrmenuimage::kPages; ++t) {
            int most = 0;
            for (int y = vrmenuimage::kTabTop + 6; y < vrmenuimage::kTabBottom - 6; ++y) {
                for (int x = vrmenuimage::kTabLeft[t] + 6; x < vrmenuimage::kTabRight[t] - 6; ++x) {
                    const int v = image[p * page + static_cast<size_t>(y) * vrmenuimage::kWidth + x];
                    most = v > most ? v : most;
                }
            }
            if (t == p) brightest = most;
            else brightestOther = most > brightestOther ? most : brightestOther;
        }
        Check("image: the chosen tab's words are the brightest", brightest > brightestOther);
    }
}

}  // namespace

int main() {
    TestShape();
    TestBusy();
    TestHold();
    TestMenu();
    TestPanel();
    TestPages();
    std::printf("vr_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
