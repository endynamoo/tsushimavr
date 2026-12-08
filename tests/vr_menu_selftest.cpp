// Offline checks for the VR menu (src/game/VrMenu.h, docs/VR-MENU.md): the prayer clap (its
// thresholds, its hold, what keeps it from firing: a sword, a bow, a two-handed grip), the
// menu's states (open, close by clap or B, what the game may not have), its tabs, where the
// panel goes, pointing (the ray on the panel, the tab or Close under it, the trigger's click
// after a let-go, either hand), and its pages (render/VrMenuImage.h, made from launcher/ControlsTable.h by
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

// The menu's own clap (clapOpens): the tests of the clap opening it. The game no longer lets
// it open the menu (the seal stance has the clap); TestClapOff checks that.
vrmenu::Input Clapping() {
    vrmenu::Input in = Idle();
    in.hands = Prayer();
    in.clapOpens = true;
    return in;
}

// The game's input since the hand signs: the clap does not open the menu, and the menu keeps
// nothing from the game for it; a sign's ask opens it without the first opening's strip; an
// open menu still closes on the clap.
void TestClapOff() {
    vrmenu::Menu menu;
    vrmenu::Input clap = Idle();
    clap.hands = Prayer();
    Check("clap off: by default the clap does not open it", !clap.clapOpens);
    bool opened = false, closed = false;
    vrmenu::Output out = Run(&menu, clap, 1.0f, &opened);
    Check("clap off: held 1 s, the menu stays closed", !opened && !menu.open());
    Check("clap off: the hands reach the game (the stance keeps them itself)",
          !out.blockHands && !out.blockPad);
    Check("clap off: it still says it is a clap", out.why == vrmenu::Why::Clap);
    Run(&menu, Idle(), 0.1f);
    // A sign's ask, the grips still held: open, no strip, the grips kept until let go.
    vrmenu::Input ask = clap;
    ask.openAsk = true;
    out = Run(&menu, ask, kFrame, &opened);
    Check("ask: opens it", opened && menu.open() && !menu.first());
    ask.openAsk = false;
    out = Run(&menu, ask, 0.2f);
    Check("ask: the clap held on does not close it", menu.open() && out.blockHands);
    Run(&menu, Idle(), 0.1f);
    out = Run(&menu, clap, 0.4f, nullptr, &closed);
    Check("clap off: an open menu still closes on the clap", closed && !menu.open());
    out = Run(&menu, Idle(), 0.05f);
    Check("clap off: let go, the hands are the game's", !out.blockHands);
    // Out of play the ask does nothing.
    vrmenu::Input away = Idle();
    away.inPlay = false;
    away.openAsk = true;
    opened = false;
    Run(&menu, away, 0.1f, &opened);
    Check("ask: out of play it does not open", !opened && !menu.open());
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
    Check("pages: the guide has its own row", guide);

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

// The pointer's ray to a point on the panel at (u, v), from `from`.
vrmenu::Ray RayTo(const prompt::Panel& p, float u, float v, const float from[3]) {
    vrmenu::Ray ray;
    ray.valid = true;
    float at[3], length = 0.0f;
    for (int i = 0; i < 3; ++i) {
        at[i] = p.centre[i] + p.right[i] * (2.0f * u - 1.0f) + p.up[i] * (1.0f - 2.0f * v);
        ray.origin[i] = from[i];
        ray.dir[i] = at[i] - from[i];
        length += ray.dir[i] * ray.dir[i];
    }
    length = std::sqrt(length);
    for (int i = 0; i < 3; ++i) ray.dir[i] /= length;
    return ray;
}

float MidU(const vrmenu::TabBox& b) { return 0.5f * (b.u0 + b.u1); }
float MidV(const vrmenu::TabBox& b) { return 0.5f * (b.v0 + b.v1); }

vrmenu::Layout ImageLayout() {
    vrmenu::Layout layout = vrmenu::MakeLayout(
        vrmenuimage::kTabLeft, vrmenuimage::kTabRight, vrmenuimage::kTabTop,
        vrmenuimage::kTabBottom, vrmenuimage::kCloseLeft, vrmenuimage::kCloseRight,
        vrmenuimage::kCloseTop, vrmenuimage::kCloseBottom, vrmenuimage::kWidth,
        vrmenuimage::kPageHeight);
    layout.dontShow = vrmenu::TabUv(vrmenuimage::kDontLeft, vrmenuimage::kDontRight,
                                    vrmenuimage::kDontTop, vrmenuimage::kDontBottom,
                                    vrmenuimage::kWidth, vrmenuimage::kBannerHeight);
    return layout;
}

// The fingertips, about where they are when pointing from the chest.
constexpr float kLeftTip[3] = {-0.15f, 1.25f, -0.30f};
constexpr float kRightTip[3] = {0.15f, 1.25f, -0.30f};

void TestRay() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const prompt::Panel p = vrmenu::Menu::Place(head, q);
    float u = -1.0f, v = -1.0f, t = -1.0f;

    // Straight at its middle from 30 cm in front of the head.
    vrmenu::Ray ray;
    ray.valid = true;
    ray.origin[0] = 0.0f;
    ray.origin[1] = p.centre[1];
    ray.origin[2] = -0.3f;
    Check("ray: hits the middle", vrmenu::HitPanel(p, ray, &u, &v, &t));
    Check("ray: the middle is (0.5, 0.5)", std::fabs(u - 0.5f) < 1e-4f && std::fabs(v - 0.5f) < 1e-4f);
    Check("ray: 50 cm along", std::fabs(t - 0.5f) < 1e-4f);

    // Up and right of the middle: u grows to the right, v down.
    ray.origin[0] = 0.5f * vrmenu::Menu::kWidth * 0.5f;              // a quarter of the width right
    ray.origin[1] = p.centre[1] + 0.5f * vrmenu::Menu::kHeight * 0.5f;  // a quarter up
    vrmenu::HitPanel(p, ray, &u, &v, &t);
    Check("ray: right is a bigger u", std::fabs(u - 0.75f) < 1e-3f);
    Check("ray: up is a smaller v", std::fabs(v - 0.25f) < 1e-3f);

    // Misses.
    vrmenu::Ray away = ray;
    away.dir[2] = 1.0f;
    Check("ray: pointing away misses", !vrmenu::HitPanel(p, away, &u, &v, &t));
    vrmenu::Ray along = ray;
    along.dir[0] = 1.0f;
    along.dir[2] = 0.0f;
    Check("ray: along the panel misses", !vrmenu::HitPanel(p, along, &u, &v, &t));
    vrmenu::Ray beside = ray;
    beside.origin[0] = 0.5f;  // past its right edge (0.34)
    Check("ray: beside the panel misses", !vrmenu::HitPanel(p, beside, &u, &v, &t));
    vrmenu::Ray far = ray;
    far.origin[2] = 3.0f;  // 3.8 m away
    Check("ray: too far misses", !vrmenu::HitPanel(p, far, &u, &v, &t));
    vrmenu::Ray behind = ray;
    behind.origin[2] = -1.0f;  // past the panel, pointing on
    Check("ray: the panel behind the fingertip misses", !vrmenu::HitPanel(p, behind, &u, &v, &t));
    Check("ray: no pose, no hit", !vrmenu::HitPanel(p, vrmenu::Ray(), &u, &v, &t));

    // A slanted ray from the hand at the chest, to a known spot.
    const vrmenu::Ray slant = RayTo(p, 0.9f, 0.1f, kRightTip);
    Check("ray: slanted, from the chest", vrmenu::HitPanel(p, slant, &u, &v, &t) &&
                                              std::fabs(u - 0.9f) < 1e-3f && std::fabs(v - 0.1f) < 1e-3f);
    // A panel opened looking another way.
    const float yaw[4] = {0.0f, std::sin(0.6f), 0.0f, std::cos(0.6f)};
    const prompt::Panel turned = vrmenu::Menu::Place(head, yaw);
    const vrmenu::Ray atTurned = RayTo(turned, 0.2f, 0.7f, kLeftTip);
    Check("ray: a turned panel", vrmenu::HitPanel(turned, atTurned, &u, &v, &t) &&
                                     std::fabs(u - 0.2f) < 1e-3f && std::fabs(v - 0.7f) < 1e-3f);

    // From a pose: -Z is the pointing way; the origin moved to the fingertip.
    const float at[3] = {0.1f, 1.2f, -0.2f};
    const vrmenu::Ray straight = vrmenu::RayFromPose(at, q, vrmenu::kAimTip);
    Check("pose: points down -Z", straight.valid && std::fabs(straight.dir[2] + 1.0f) < 1e-5f);
    Check("pose: from the fingertip", std::fabs(straight.origin[2] - (-0.2f - vrmenu::kAimTip)) < 1e-5f &&
                                          std::fabs(straight.origin[0] - 0.1f) < 1e-5f);
    const float left90[4] = {0.0f, std::sqrt(0.5f), 0.0f, std::sqrt(0.5f)};  // turned left
    const vrmenu::Ray turnedRay = vrmenu::RayFromPose(at, left90, vrmenu::kGripTip);
    Check("pose: turned left points down -X", std::fabs(turnedRay.dir[0] + 1.0f) < 1e-4f &&
                                                  std::fabs(turnedRay.origin[0] - (0.1f - vrmenu::kGripTip)) < 1e-4f);
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("pose: a bad turn is no ray", !vrmenu::RayFromPose(at, zero, vrmenu::kAimTip).valid);

    // The ray's strip: top at the dot, bottom at the fingertip, thin, across the eye's view.
    prompt::Panel strip;
    const vrmenu::Ray down = RayTo(p, 0.5f, 0.5f, kRightTip);
    vrmenu::HitPanel(p, down, &u, &v, &t);
    Check("strip: made", vrmenu::RayStrip(down, t, head, &strip));
    float top[3], bottom[3], width = 0.0f, facing = 0.0f;
    for (int i = 0; i < 3; ++i) {
        top[i] = strip.centre[i] + strip.up[i];
        bottom[i] = strip.centre[i] - strip.up[i];
        width += 4.0f * strip.right[i] * strip.right[i];
        facing += strip.right[i] * (head[i] - strip.centre[i]);
    }
    Check("strip: its top at the dot", std::fabs(top[2] - p.centre[2]) < 1e-4f && std::fabs(top[0]) < 1e-4f);
    Check("strip: its bottom at the fingertip", std::fabs(bottom[0] - kRightTip[0]) < 1e-4f &&
                                                    std::fabs(bottom[2] - kRightTip[2]) < 1e-4f);
    Check("strip: 4 mm wide", std::fabs(std::sqrt(width) - vrmenu::kRayWidth) < 1e-5f);
    Check("strip: across the eye's view", std::fabs(facing) < 1e-5f);
    Check("strip: none without a ray", !vrmenu::RayStrip(vrmenu::Ray(), 0.5f, head, &strip));
}

void TestTargets() {
    using vrmenu::Target;
    const vrmenu::Layout layout = ImageLayout();
    int tab = -2;
    for (int i = 0; i < vrmenu::kTabs; ++i) {
        const vrmenu::TabBox& b = layout.tabs[i];
        Check("targets: a tab's middle is that tab",
              vrmenu::TargetAt(layout, MidU(b), MidV(b), &tab) == Target::Tab && tab == i);
        Check("targets: just inside its corner too",
              vrmenu::TargetAt(layout, b.u0 + 0.003f, b.v1 - 0.003f, &tab) == Target::Tab && tab == i);
    }
    Check("targets: Settings (coming) is a tab",
          vrmenu::TargetAt(layout, MidU(layout.tabs[vrmenu::kSettingsTab]),
                           MidV(layout.tabs[vrmenu::kSettingsTab]), &tab) == Target::Tab &&
              tab == vrmenu::kSettingsTab);
    Check("targets: the Close button",
          vrmenu::TargetAt(layout, MidU(layout.close), MidV(layout.close), &tab) == Target::Close && tab == -1);
    Check("targets: Close at the top right, above the tabs",
          layout.close.u1 <= 1.0f && layout.close.u0 > 0.75f && layout.close.v1 < layout.tabs[0].v0);
    Check("targets: the gap between two tabs is nothing",
          vrmenu::TargetAt(layout, 0.5f * (layout.tabs[0].u1 + layout.tabs[1].u0), MidV(layout.tabs[0]), &tab) ==
              Target::None);
    Check("targets: the page's text is nothing", vrmenu::TargetAt(layout, 0.5f, 0.6f, &tab) == Target::None);
    Check("targets: the title is nothing", vrmenu::TargetAt(layout, 0.2f, 0.05f, &tab) == Target::None);
    Check("targets: an empty layout has none",
          vrmenu::TargetAt(vrmenu::Layout(), 0.5f, 0.5f, &tab) == Target::None);

    // Through the panel: a ray to the Close button's middle.
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const float q[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const prompt::Panel p = vrmenu::Menu::Place(head, q);
    const vrmenu::Aim aim = vrmenu::AimAt(p, layout, RayTo(p, MidU(layout.close), MidV(layout.close), kRightTip));
    Check("aim: on the panel, at Close", aim.onPanel && aim.target == Target::Close);
    const vrmenu::Aim tab3 = vrmenu::AimAt(p, layout, RayTo(p, MidU(layout.tabs[3]), MidV(layout.tabs[3]), kLeftTip));
    Check("aim: the left hand at the fourth tab", tab3.onPanel && tab3.target == Target::Tab && tab3.tab == 3);
    const vrmenu::Aim off = vrmenu::AimAt(p, layout, vrmenu::Ray());
    Check("aim: no ray, no dot", !off.onPanel && off.target == Target::None);

    // The image has a Close button where the box is.
    std::vector<uint8_t> image(static_cast<size_t>(vrmenuimage::kWidth) * vrmenuimage::kHeight);
    vrmenuimage::Decode(image.data());
    const size_t page = static_cast<size_t>(vrmenuimage::kWidth) * vrmenuimage::kPageHeight;
    for (int pg = 0; pg < vrmenuimage::kPages; ++pg) {
        int ink = 0;
        for (int y = vrmenuimage::kCloseTop + 4; y < vrmenuimage::kCloseBottom - 4; ++y) {
            for (int x = vrmenuimage::kCloseLeft + 4; x < vrmenuimage::kCloseRight - 4; ++x) {
                ink += image[pg * page + static_cast<size_t>(y) * vrmenuimage::kWidth + x] > 128;
            }
        }
        Check("image: the Close button on each page", ink > 300);
    }
}

// The menu open on tab 0 with the image's layout, the hands let go after the clap.
void OpenMenu(vrmenu::Menu* menu) {
    menu->SetLayout(ImageLayout());
    Run(menu, Idle(), 0.1f);
    bool opened = false;
    Run(menu, Clapping(), 0.4f, &opened);
    Check("point: opened", opened && menu->open());
    Run(menu, Idle(), 0.1f);
}

// One hand pointing at a tab, Close, or (Target::None) the page's text, its trigger at `trigger`.
vrmenu::Input Pointing(const vrmenu::Menu& menu, int hand, vrmenu::Target target, int tab, float trigger) {
    vrmenu::Input in = Idle();
    const vrmenu::Layout& layout = menu.layout();
    const vrmenu::TabBox& box = target == vrmenu::Target::Close ? layout.close : layout.tabs[tab];
    const float u = target == vrmenu::Target::None ? 0.5f : MidU(box);
    const float v = target == vrmenu::Target::None ? 0.6f : MidV(box);
    in.ray[hand] = RayTo(menu.panel(), u, v, hand == 0 ? kLeftTip : kRightTip);
    in.hands.trigger[hand] = trigger;
    return in;
}

void TestPointing() {
    using vrmenu::Target;
    // The clap's own trigger pull never clicks: the triggers still held from it, pointed at a tab.
    {
        vrmenu::Menu menu;
        menu.SetLayout(ImageLayout());
        Run(&menu, Idle(), 0.1f);
        Run(&menu, Clapping(), 0.4f);
        const int before = menu.tab();
        vrmenu::Input held = Pointing(menu, 1, Target::Tab, 3, 1.0f);
        held.hands.trigger[0] = 1.0f;
        held.hands.grip[0] = held.hands.grip[1] = 1.0f;
        vrmenu::Output out = Run(&menu, held, 0.3f);
        Check("click: the opening clap's trigger does not click", menu.tab() == before && out.clickHand < 0);
        Check("click: but the ray is on the tab already",
              menu.aim(1).onPanel && menu.aim(1).target == Target::Tab && menu.aim(1).tab == 3);
        // Let the trigger go, pull it again: a click.
        Run(&menu, Pointing(menu, 1, Target::Tab, 3, 0.1f), 0.05f);
        out = Run(&menu, Pointing(menu, 1, Target::Tab, 3, 0.9f), kFrame);
        Check("click: let go, then pulled: the tab",
              menu.tab() == 3 && out.event == vrmenu::Event::Tab && out.clickHand == 1);
        // Held on, moved to another tab: no more clicks.
        out = Run(&menu, Pointing(menu, 1, Target::Tab, 4, 0.9f), 0.3f);
        Check("click: a trigger held on clicks once", menu.tab() == 3 && out.clickHand < 0);
        Check("click: the menu stays open", menu.open());
    }
    // Either hand: the left one too.
    {
        vrmenu::Menu menu;
        OpenMenu(&menu);
        Run(&menu, Pointing(menu, 0, Target::Tab, 2, 0.0f), 0.05f);
        const vrmenu::Output out = Run(&menu, Pointing(menu, 0, Target::Tab, 2, 1.0f), kFrame);
        Check("hands: the left hand clicks a tab", menu.tab() == 2 && out.clickHand == 0);
        Run(&menu, Pointing(menu, 1, Target::Tab, 5, 0.0f), 0.05f);
        const vrmenu::Output right = Run(&menu, Pointing(menu, 1, Target::Tab, 5, 1.0f), kFrame);
        Check("hands: the right hand clicks Settings (coming)",
              menu.tab() == vrmenu::kSettingsTab && right.clickHand == 1);
        // Both rays at once: each its own dot.
        vrmenu::Input both = Pointing(menu, 0, Target::Tab, 1, 0.0f);
        both.ray[1] = Pointing(menu, 1, Target::Close, 0, 0.0f).ray[1];
        Run(&menu, both, 0.05f);
        Check("hands: two dots", menu.aim(0).onPanel && menu.aim(1).onPanel &&
                                     menu.aim(0).target == Target::Tab && menu.aim(1).target == Target::Close);
        // The left trigger pulled with the right ray on Close: only the left hand's target.
        vrmenu::Input leftPull = both;
        leftPull.hands.trigger[0] = 1.0f;
        const vrmenu::Output l = Run(&menu, leftPull, kFrame);
        Check("hands: a trigger clicks its own hand's target", menu.open() && menu.tab() == 1 && l.clickHand == 0);
    }
    // A pull on the page's text, or off the panel: nothing.
    {
        vrmenu::Menu menu;
        OpenMenu(&menu);
        Run(&menu, Pointing(menu, 1, Target::None, 0, 0.0f), 0.05f);
        vrmenu::Output out = Run(&menu, Pointing(menu, 1, Target::None, 0, 1.0f), 0.1f);
        Check("click: on the text, nothing", menu.open() && menu.tab() == 0 && out.clickHand < 0);
        Check("click: but a dot there", menu.aim(1).onPanel && menu.aim(1).target == Target::None);
        Run(&menu, Idle(), 0.05f);
        vrmenu::Input away = Idle();
        away.ray[1].valid = true;
        away.ray[1].origin[1] = 1.2f;
        away.ray[1].dir[2] = 1.0f;  // behind the player
        Run(&menu, away, 0.05f);
        away.hands.trigger[1] = 1.0f;
        out = Run(&menu, away, 0.1f);
        Check("click: off the panel, nothing", menu.open() && out.clickHand < 0 && !menu.aim(1).onPanel);
    }
    // The hover tick: once when a ray comes onto a tab or button, not while it stays, not off.
    {
        vrmenu::Menu menu;
        OpenMenu(&menu);
        vrmenu::Output out = Run(&menu, Pointing(menu, 1, Target::None, 0, 0.0f), kFrame);
        Check("hover: onto the text, no tick", !out.hoverTick[1]);
        out = Run(&menu, Pointing(menu, 1, Target::Tab, 1, 0.0f), kFrame);
        Check("hover: onto a tab, a tick", out.hoverTick[1] && !out.hoverTick[0]);
        out = Run(&menu, Pointing(menu, 1, Target::Tab, 1, 0.0f), kFrame);
        Check("hover: staying, no tick", !out.hoverTick[1]);
        out = Run(&menu, Pointing(menu, 1, Target::Tab, 2, 0.0f), kFrame);
        Check("hover: the next tab, a tick", out.hoverTick[1]);
        out = Run(&menu, Pointing(menu, 1, Target::Close, 0, 0.0f), kFrame);
        Check("hover: onto Close, a tick", out.hoverTick[1]);
        out = Run(&menu, Pointing(menu, 0, Target::Close, 0, 0.0f), kFrame);
        Check("hover: the left hand, its own tick", out.hoverTick[0]);
    }
    // Close: closes it; the trigger that did is kept from the game until let go.
    {
        vrmenu::Menu menu;
        OpenMenu(&menu);
        Run(&menu, Pointing(menu, 1, Target::Close, 0, 0.0f), 0.05f);
        bool closed = false;
        vrmenu::Output out = Run(&menu, Pointing(menu, 1, Target::Close, 0, 1.0f), kFrame, nullptr, &closed);
        Check("close: the Close button closes it", closed && !menu.open());
        Check("close: by the pointer, with that hand",
              out.closedBy == vrmenu::CloseBy::Pointer && out.clickHand == 1);
        out = Run(&menu, Pointing(menu, 1, Target::Close, 0, 1.0f), 0.2f);
        Check("close: the trigger still held is not the game's", out.blockHands && !out.blockPad);
        Check("close: no dots once closed", !menu.aim(1).onPanel);
        out = Run(&menu, Idle(), kFrame);
        Check("close: let go, the game has it again", !out.blockHands);
        // Opened again with the right ray on Close: the clap's trigger does not close it.
        Run(&menu, Clapping(), 0.4f);
        vrmenu::Input held = Clapping();
        held.ray[1] = Pointing(menu, 1, Target::Close, 0, 1.0f).ray[1];
        Run(&menu, held, 0.2f);
        Check("close: reopened, the clap's trigger on Close does not close it", menu.open());
        // The left hand closes it too.
        Run(&menu, Pointing(menu, 0, Target::Close, 0, 0.0f), 0.05f);
        closed = false;
        out = Run(&menu, Pointing(menu, 0, Target::Close, 0, 1.0f), kFrame, nullptr, &closed);
        Check("close: the left hand on Close", closed && out.clickHand == 0);
        Run(&menu, Idle(), 0.3f);
    }
    // The stick and B still work with a ray on the panel.
    {
        vrmenu::Menu menu;
        OpenMenu(&menu);
        vrmenu::Input in = Pointing(menu, 1, Target::Tab, 4, 0.0f);
        Run(&menu, in, 0.05f);
        in.stickX = 0.9f;
        Run(&menu, in, 0.05f);
        Check("stick: still moves a tab while pointing", menu.tab() == 1);
        in.stickX = 0.0f;
        in.b = true;
        bool closed = false;
        const vrmenu::Output out = Run(&menu, in, kFrame, nullptr, &closed);
        Check("B: still closes it while pointing", closed && out.closedBy == vrmenu::CloseBy::B);
    }
    // Without a layout (the panel not made), nothing can be clicked; the rays still dot it.
    {
        vrmenu::Menu menu;
        Run(&menu, Idle(), 0.1f);
        Run(&menu, Clapping(), 0.4f);
        Run(&menu, Idle(), 0.1f);
        vrmenu::Input in = Idle();
        in.ray[1] = RayTo(menu.panel(), 0.9f, 0.05f, kRightTip);
        Run(&menu, in, 0.05f);
        in.hands.trigger[1] = 1.0f;
        const vrmenu::Output out = Run(&menu, in, 0.05f);
        Check("layout: none, no click", menu.open() && out.clickHand < 0 && menu.aim(1).onPanel);
    }
    // The click edge itself.
    vrmenu::Click click;
    Check("edge: not armed at first", !click.Update(1.0f));
    Check("edge: half let go is still held", !click.Update(0.4f) && !click.armed());
    Check("edge: let go arms it", !click.Update(0.1f) && click.armed());
    Check("edge: a light touch is no click", !click.Update(0.4f));
    Check("edge: a pull clicks", click.Update(0.6f));
    Check("edge: once", !click.Update(1.0f));
    click.Update(0.0f);
    click.Disarm();
    Check("edge: disarmed, no click", !click.Update(1.0f));
}

}  // namespace

// The first opening (docs/FIRST-RUN-PLAN.md step 2): the wait for play, once a start, the
// state file, the menu opened by itself with its strip, and Don't show again.
void TestFirstOpening() {
    using vrmenu::FirstOpen;
    // Not during the prologue: 20 minutes of play in all, over starts, cutscenes not counted.
    {
        FirstOpen first;
        bool fired = false;
        for (int i = 0; i < static_cast<int>(19.0f * 60.0f / kFrame); ++i) {
            fired = fired || first.Update(false, true, true, kFrame);
            if (i % 600 == 0) fired = fired || first.Update(false, false, true, kFrame);  // cutscenes
        }
        Check("prologue: not in its first 19 minutes", !fired && !first.pastPrologue());
        for (int i = 0; i < static_cast<int>(61.0f / kFrame); ++i) fired = fired || first.Update(false, true, true, kFrame);
        Check("prologue: after 20 minutes of play in all", fired && first.pastPrologue());
        // Over starts: 12 minutes, quit, 8 more.
        std::string file;
        FirstOpen one;
        one.Start(vrmenu::PlayedFromText(file));
        fired = false;
        for (int i = 0; i < static_cast<int>(12.0f * 60.0f / kFrame); ++i) {
            fired = one.Update(false, true, true, kFrame) || fired;
            const float save = one.ToSave();
            if (save >= 0.0f) file = vrmenu::WithPlayed(file, save);
        }
        Check("prologue: not in the first start", !fired);
        Check("prologue: the minutes saved", vrmenu::PlayedFromText(file) >= 11.0f * 60.0f &&
                                                 vrmenu::PlayedFromText(file) <= 12.0f * 60.0f);
        FirstOpen two;
        two.Start(vrmenu::PlayedFromText(file));
        fired = false;
        for (int i = 0; i < static_cast<int>(9.5f * 60.0f / kFrame) && !fired; ++i) {
            fired = two.Update(false, true, true, kFrame);
            const float save = two.ToSave();
            if (save >= 0.0f) file = vrmenu::WithPlayed(file, save);
        }
        Check("prologue: opens in the second start, past 20 minutes in all",
              fired && two.total() >= vrmenu::kPrologueS && two.total() <= vrmenu::kPrologueS + 61.0f);
        Check("prologue: saved as it opens", vrmenu::PlayedFromText(file) >= vrmenu::kPrologueS - 1.0f);
        // The state file's played_s=.
        Check("played: none is 0", vrmenu::PlayedFromText("") == 0.0f && vrmenu::PlayedFromText("guide_seen=1\n") == 0.0f);
        Check("played: read", vrmenu::PlayedFromText("a=1\r\nplayed_s=754\r\n") == 754.0f);
        Check("played: junk is 0", vrmenu::PlayedFromText("played_s=x\n") == 0.0f &&
                                       vrmenu::PlayedFromText("played_s=-5\n") == 0.0f &&
                                       vrmenu::PlayedFromText("played_s=12x\n") == 0.0f);
        const std::string both = vrmenu::WithPlayed(vrmenu::WithGuideSeen("played_s=3\n"), 90.7f);
        Check("played: one line, the others kept", both == "guide_seen=1\nplayed_s=90\n" &&
                                                       vrmenu::GuideSeenFromText(both));
        FirstOpen junk;
        junk.Start(-3.0f);
        Check("played: a bad number starts at 0", junk.total() == 0.0f);
    }
    // The wait past the prologue: 5 s of continuous play, the hands free.
    {
        FirstOpen first;
        first.Start(vrmenu::kPrologueS);  // past the prologue
        bool fired = false;
        for (int i = 0; i < static_cast<int>(4.9f / kFrame); ++i) fired = fired || first.Update(false, true, true, kFrame);
        Check("first: not before 5 s of play", !fired);
        for (int i = 0; i < static_cast<int>(0.2f / kFrame); ++i) fired = fired || first.Update(false, true, true, kFrame);
        Check("first: after 5 s of play", fired && first.done());
        int more = 0;
        for (int i = 0; i < 2000; ++i) more += first.Update(false, true, true, kFrame) ? 1 : 0;
        Check("first: once a start", more == 0);
    }
    // A cutscene or the loading camera starts the wait again.
    {
        FirstOpen first;
        first.Start(vrmenu::kPrologueS);  // past the prologue
        bool fired = false;
        for (int round = 0; round < 3; ++round) {
            for (int i = 0; i < static_cast<int>(4.0f / kFrame); ++i) fired = fired || first.Update(false, true, true, kFrame);
            fired = fired || first.Update(false, false, true, kFrame);  // a cutscene
        }
        Check("first: 3 x 4 s cut by cutscenes is not 5 s", !fired && first.played() == 0.0f);
        for (int i = 0; i < static_cast<int>(5.1f / kFrame); ++i) fired = fired || first.Update(false, true, true, kFrame);
        Check("first: then 5 s straight", fired);
    }
    // A hitch (a load) is not play.
    {
        FirstOpen first;
        first.Start(vrmenu::kPrologueS);  // past the prologue
        Check("first: a 10 s frame counts 0.1 s", !first.Update(false, true, true, 10.0f) && first.played() < 0.11f);
    }
    // Busy hands: it waits past 5 s until they are free.
    {
        FirstOpen first;
        first.Start(vrmenu::kPrologueS);  // past the prologue
        bool fired = false;
        for (int i = 0; i < static_cast<int>(8.0f / kFrame); ++i) fired = fired || first.Update(false, true, false, kFrame);
        Check("first: not while the hands are busy", !fired);
        Check("first: at once when they are free", first.Update(false, true, true, kFrame));
    }
    // Seen: never; opened by clap first: not again this start.
    {
        FirstOpen first;
        first.Start(vrmenu::kPrologueS);  // past the prologue
        bool fired = false;
        for (int i = 0; i < static_cast<int>(10.0f / kFrame); ++i) fired = fired || first.Update(true, true, true, kFrame);
        Check("first: guide_seen=1, never", !fired);
        FirstOpen clapped;
        clapped.Start(vrmenu::kPrologueS);  // past the prologue
        clapped.Shown();
        for (int i = 0; i < static_cast<int>(10.0f / kFrame); ++i) fired = fired || clapped.Update(false, true, true, kFrame);
        Check("first: opened by clap first, not by itself too", !fired);
    }
    // The state file.
    {
        using vrmenu::GuideSeenFromText;
        using vrmenu::WithGuideSeen;
        Check("state: no file, not seen", !GuideSeenFromText(""));
        Check("state: seen", GuideSeenFromText("guide_seen=1\n") && GuideSeenFromText("a=2\r\nguide_seen=1"));
        Check("state: other values", !GuideSeenFromText("guide_seen=0\n") && !GuideSeenFromText("guide_seen=10\n") &&
                                         !GuideSeenFromText("xguide_seen=1\n"));
        Check("state: saved from nothing", WithGuideSeen("") == "guide_seen=1\n");
        const std::string kept = WithGuideSeen("a=2\r\nguide_seen=0\nb=3");
        Check("state: other lines kept, one guide_seen", kept == "a=2\nb=3\nguide_seen=1\n" && GuideSeenFromText(kept));
        Check("state: saved twice is the same", WithGuideSeen(kept) == kept);
    }
    // The strip: just over the panel, its width, the image's shape.
    {
        const prompt::Panel panel = vrmenu::Menu::Place(Prayer().head, Prayer().headQ);
        const prompt::Panel strip = vrmenu::BannerOf(panel);
        const float top = panel.centre[1] + panel.up[1];
        const float stripBottom = strip.centre[1] - strip.up[1];
        Check("strip: over the panel, a small gap", stripBottom > top && stripBottom - top < 0.02f);
        Check("strip: the panel's width", std::fabs(strip.right[0] - panel.right[0]) < 1e-6f &&
                                              std::fabs(strip.centre[0] - panel.centre[0]) < 1e-6f &&
                                              std::fabs(strip.centre[2] - panel.centre[2]) < 1e-6f);
        Check("strip: its rows' share", std::fabs(strip.up[1] / panel.up[1] - 96.0f / 896.0f) < 1e-5f);
        Check("strip: the image's rows", vrmenuimage::kBannerHeight == static_cast<int>(vrmenu::kBannerRows) &&
                                             vrmenuimage::kPageHeight == static_cast<int>(vrmenu::kPageRows) &&
                                             vrmenuimage::kBannerTop % vrmenuimage::kBannerHeight == 0 &&
                                             vrmenuimage::kHeight == vrmenuimage::kBannerTop + vrmenuimage::kBannerHeight);
        std::vector<uint8_t> image(static_cast<size_t>(vrmenuimage::kWidth) * vrmenuimage::kHeight);
        vrmenuimage::Decode(image.data());
        auto inked = [&](int x0, int y0, int x1, int y1) {
            int count = 0;
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    count += image[static_cast<size_t>(vrmenuimage::kBannerTop + y) * vrmenuimage::kWidth + x] > 128;
            return count;
        };
        Check("strip: the line is drawn", inked(40, 0, vrmenuimage::kDontLeft - 20, vrmenuimage::kBannerHeight) > 2000);
        Check("strip: the button is drawn", inked(vrmenuimage::kDontLeft, vrmenuimage::kDontTop, vrmenuimage::kDontRight,
                                                  vrmenuimage::kDontBottom) > 800);
    }
    // The menu opened by itself: On foot, the strip up; closed the usual ways.
    using vrmenu::Target;
    auto openByItself = [](vrmenu::Menu* menu) {
        menu->SetLayout(ImageLayout());
        Run(menu, Idle(), 0.1f);
        vrmenu::Input in = Idle();
        in.openGuide = true;
        const vrmenu::Output out = menu->Update(in);
        return out.event == vrmenu::Event::Opened;
    };
    {
        vrmenu::Menu menu;
        menu.SetLayout(ImageLayout());
        Run(&menu, Clapping(), 0.4f);
        Run(&menu, Idle(), 0.1f);
        Run(&menu, Pointing(menu, 1, Target::Tab, 2, 0.0f), 0.05f);
        Run(&menu, Pointing(menu, 1, Target::Tab, 2, 1.0f), kFrame);
        Run(&menu, Clapping(), 0.4f);  // closed, on tab 2
        Run(&menu, Idle(), 0.3f);
        vrmenu::Input in = Idle();
        in.openGuide = true;
        const vrmenu::Output out = menu.Update(in);
        Check("by itself: opens", out.event == vrmenu::Event::Opened && menu.open());
        Check("by itself: on the On foot tab, its strip up", menu.tab() == 0 && menu.first());
        Check("by itself: the pad is neutral", out.blockPad);
    }
    {
        vrmenu::Menu menu;
        vrmenu::Input in = Idle();
        in.openGuide = true;
        in.inPlay = false;
        Check("by itself: not out of play", menu.Update(in).event == vrmenu::Event::None && !menu.open());
        in.inPlay = true;
        in.enabled = false;
        Check("by itself: not with no_vr_menu.txt", menu.Update(in).event == vrmenu::Event::None && !menu.open());
    }
    {
        vrmenu::Menu menu;
        Check("close: opened", openByItself(&menu));
        Run(&menu, Idle(), 0.3f);  // faded in
        vrmenu::Input b = Idle();
        b.b = true;
        vrmenu::Output out = Run(&menu, b, kFrame);
        Check("close: B, without Don't show again", !menu.open() && out.closedBy == vrmenu::CloseBy::B);
        Check("close: the strip fades with the panel", menu.first() && menu.alpha() > 0.0f);
        Run(&menu, Idle(), 0.3f);
        bool opened = false;
        Run(&menu, Clapping(), 0.4f, &opened);
        Check("close: the clap opens it, without the strip", opened && menu.open() && !menu.first());
    }
    {
        vrmenu::Menu menu;
        openByItself(&menu);
        bool closed = false;
        Run(&menu, Clapping(), 0.4f, nullptr, &closed);
        Check("close: a clap", closed && !menu.open());
    }
    {
        vrmenu::Menu menu;
        openByItself(&menu);
        Run(&menu, Pointing(menu, 1, Target::Close, 0, 0.0f), 0.05f);
        const vrmenu::Output out = Run(&menu, Pointing(menu, 1, Target::Close, 0, 1.0f), kFrame);
        Check("close: pointed at Close", !menu.open() && out.closedBy == vrmenu::CloseBy::Pointer);
    }
    // Don't show again: pointed at on the strip, the trigger pulled.
    {
        vrmenu::Menu menu;
        openByItself(&menu);
        const prompt::Panel strip = vrmenu::BannerOf(menu.panel());
        const vrmenu::TabBox& box = menu.layout().dontShow;
        vrmenu::Input in = Idle();
        in.ray[0] = RayTo(strip, MidU(box), MidV(box), kLeftTip);
        Run(&menu, in, 0.05f);
        Check("don't show: the ray on the button", menu.aim(0).onPanel && menu.aim(0).banner &&
                                                       menu.aim(0).target == Target::DontShow);
        in.hands.trigger[0] = 1.0f;
        const vrmenu::Output out = Run(&menu, in, kFrame);
        Check("don't show: clicked, closed", !menu.open() && out.event == vrmenu::Event::Closed &&
                                                 out.closedBy == vrmenu::CloseBy::DontShow && out.clickHand == 0);
        Check("don't show: its trigger is not the game's", out.blockHands);
        // On the strip's line, not the button: nothing.
        vrmenu::Menu other;
        openByItself(&other);
        vrmenu::Input text = Idle();
        text.ray[1] = RayTo(vrmenu::BannerOf(other.panel()), 0.2f, 0.5f, kRightTip);
        Run(&other, text, 0.05f);
        text.hands.trigger[1] = 1.0f;
        const vrmenu::Output none = Run(&other, text, kFrame);
        Check("don't show: the line is not the button", other.open() && none.clickHand < 0 &&
                                                            other.aim(1).banner && other.aim(1).target == Target::None);
        // Opened by the clap: no strip, so nothing to point at over the panel.
        vrmenu::Menu clapped;
        OpenMenu(&clapped);
        vrmenu::Input over = Idle();
        over.ray[0] = RayTo(vrmenu::BannerOf(clapped.panel()), MidU(box), MidV(box), kLeftTip);
        Run(&clapped, over, 0.05f);
        Check("don't show: no strip after a clap", !clapped.aim(0).onPanel && clapped.aim(0).target == Target::None);
    }
    // Over starts: closed without it, it opens again next start; with it, never.
    {
        for (const bool dontShow : {false, true}) {
            std::string file;  // tsushimavr_state.txt
            int openings = 0;
            for (int start = 0; start < 3; ++start) {
                FirstOpen first;
                first.Start(vrmenu::kPrologueS);  // past the prologue
                const bool seen = vrmenu::GuideSeenFromText(file);
                bool fired = false;
                for (int i = 0; i < static_cast<int>(6.0f / kFrame); ++i) fired = fired || first.Update(seen, true, true, kFrame);
                if (!fired) continue;
                ++openings;
                if (dontShow) file = vrmenu::WithGuideSeen(file);
            }
            Check(dontShow ? "starts: Don't show again, once" : "starts: closed without it, every start",
                  openings == (dontShow ? 1 : 3));
        }
    }
}

int main() {
    TestShape();
    TestBusy();
    TestHold();
    TestMenu();
    TestClapOff();
    TestPanel();
    TestPages();
    TestRay();
    TestTargets();
    TestPointing();
    TestFirstOpening();
    std::printf("vr_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
