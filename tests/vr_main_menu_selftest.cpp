// Offline checks for the VR main menu (docs/VR-MAIN-MENU.md): the realm's constants and its CPU
// colour (render/MenuRealm.h); the panel's buttons, its place and the lasers' hits, and the
// menu's state machine (game/VrMainMenu.h, VrMainMenuPanel.h).
//
//   build/bin/vr_main_menu_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/VrMainMenu.h"
#include "game/VrMainMenuPanel.h"
#include "render/MenuRealm.h"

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

bool Near(float a, float b, float eps = 1.0e-4f) { return std::fabs(a - b) <= eps; }

// --- The realm ----------------------------------------------------------------------------

namespace mr = tsv::menurealm;

mr::Constants Eye(const float q[4], float floorY = -1.6f) {
    const float at[3] = {0.0f, 0.0f, 0.0f};
    mr::Anchor anchor;  // at the origin, facing -Z
    return mr::Pack(at, q, -1.0f, 1.0f, 1.0f, -1.0f, floorY, anchor, 3.0f, 1.0f);
}

float Light(const mr::cpu::Rgb& c) { return c.r + c.g + c.b; }

void TestRealmPack() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    Check("realm: identity: right is +X", Near(c.right[0], 1.0f) && Near(c.right[1], 0.0f) && Near(c.right[2], 0.0f));
    Check("realm: identity: up is +Y", Near(c.up[1], 1.0f));
    Check("realm: identity: back is +Z", Near(c.back[2], 1.0f));
    Check("realm: the pillar 25 m ahead (-Z)", Near(c.pillarX, 0.0f) && Near(c.pillarZ, -mr::kPillarAhead));
    // A quarter turn left (about +Y): forward becomes -X, back +X.
    const float s = std::sqrt(0.5f);
    const float left[4] = {0.0f, s, 0.0f, s};
    const mr::Constants l = Eye(left);
    Check("realm: turned left: back is +X", Near(l.back[0], 1.0f, 1e-3f) && Near(l.back[2], 0.0f, 1e-3f));
    Check("realm: turned left: right is -Z", Near(l.right[2], -1.0f, 1e-3f));
    // A quaternion not of unit length is normalised.
    const float big[4] = {0.0f, 0.0f, 0.0f, 3.0f};
    Check("realm: the orientation is normalised", Near(Eye(big).back[2], 1.0f));
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("realm: no orientation: straight ahead", Near(Eye(zero).back[2], 1.0f));
    Check("realm: the constants are the shader's 24 floats", sizeof(mr::Constants) == 24 * sizeof(float));
}

void TestRealmDirection() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    const mr::Constants c = Eye(identity);
    float d[3];
    mr::cpu::Direction(c, 0.5f, 0.5f, d);
    Check("realm: the middle pixel looks ahead (-Z)", Near(d[2], -1.0f) && Near(d[0], 0.0f) && Near(d[1], 0.0f));
    mr::cpu::Direction(c, 0.5f, 0.0f, d);
    Check("realm: the top row looks up", d[1] > 0.6f);
    mr::cpu::Direction(c, 0.0f, 0.5f, d);
    Check("realm: the left column looks left", d[0] < -0.6f);
}

void TestRealmColours() {
    const float identity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    // Looking up (pitch +80 degrees about X): the sky overhead is near black.
    const float a = 80.0f * 3.14159265f / 180.0f;
    const float upQ[4] = {std::sin(a / 2.0f), 0.0f, 0.0f, std::cos(a / 2.0f)};
    const mr::cpu::Rgb sky = mr::cpu::Shade(Eye(upQ), 0.5f, 0.5f);
    Check("realm: overhead is dark", Light(sky) < 0.05f);
    // Straight ahead at the horizon: the pillar is there, bright red.
    const mr::cpu::Rgb ahead = mr::cpu::Shade(Eye(identity), 0.5f, 0.5f);
    Check("realm: the pillar ahead is bright", ahead.r > 0.5f);
    Check("realm: the pillar is red", ahead.r > 3.0f * ahead.g && ahead.r > 3.0f * ahead.b);
    // Behind (turned round): the horizon haze, no pillar.
    const float backQ[4] = {0.0f, 1.0f, 0.0f, 0.0f};
    const mr::cpu::Rgb behind = mr::cpu::Shade(Eye(backQ), 0.5f, 0.5f);
    Check("realm: behind is dimmer than the pillar", Light(behind) < Light(ahead));
    // Looking down (pitch -60): the ground, dark red.
    const float b = -60.0f * 3.14159265f / 180.0f;
    const float downQ[4] = {std::sin(b / 2.0f), 0.0f, 0.0f, std::cos(b / 2.0f)};
    const mr::cpu::Rgb ground = mr::cpu::Shade(Eye(downQ), 0.5f, 0.5f);
    Check("realm: the ground is reddish", ground.r >= ground.g && ground.r >= ground.b);
    Check("realm: the ground is not bright", Light(ground) < 1.0f);
    // Every pixel of a coarse grid, from a few headings: finite, never negative.
    bool finite = true;
    int flakes = 0;
    const float turns[3][4] = {{0, 0, 0, 1}, {0, 1, 0, 0}, {std::sin(a / 2.0f), 0, 0, std::cos(a / 2.0f)}};
    for (const auto& q : turns) {
        const mr::Constants c = Eye(q);
        for (int y = 0; y <= 40; ++y) {
            for (int x = 0; x <= 40; ++x) {
                const mr::cpu::Rgb p = mr::cpu::Shade(c, x / 40.0f, y / 40.0f);
                finite = finite && std::isfinite(p.r) && std::isfinite(p.g) && std::isfinite(p.b) && p.r >= 0.0f &&
                         p.g >= 0.0f && p.b >= 0.0f;
                if (p.r > 0.3f && p.r < 0.9f && p.g > 0.05f) ++flakes;
            }
        }
    }
    Check("realm: every pixel finite and not negative", finite);
    Check("realm: some paper flakes are seen", flakes > 0);
    // The eye under the floor (a bad floor): no ground, no fault.
    const mr::cpu::Rgb under = mr::cpu::Shade(Eye(downQ, 0.5f), 0.5f, 0.5f);
    Check("realm: an eye under the floor is still finite", std::isfinite(Light(under)));
}


// --- The panel: its buttons, its place and the lasers -------------------------------------

namespace vm = tsv::vrmainmenu;

int Find(const std::vector<vm::Button>& b, vm::Item item, int index = -1) {
    for (size_t i = 0; i < b.size(); ++i) {
        if (b[i].item == item && (index < 0 || b[i].index == index)) return static_cast<int>(i);
    }
    return -1;
}

// The middle of button `i` in the panel's uv.
void Middle(const vm::Button& b, float* u, float* v) {
    *u = (b.x0 + b.x1) * 0.5f / vm::kWidth;
    *v = (b.y0 + b.y1) * 0.5f / vm::kHeight;
}

void TestButtons() {
    vm::View view;
    view.hasSave = false;
    std::vector<vm::Button> b = vm::Buttons(view);
    Check("buttons: the main page has eight", b.size() == 8);
    Check("buttons: no save: Continue greyed", !b[static_cast<size_t>(Find(b, vm::Item::Continue))].enabled);
    Check("buttons: no save: Load greyed", !b[static_cast<size_t>(Find(b, vm::Item::Load))].enabled);
    Check("buttons: New game lit", b[static_cast<size_t>(Find(b, vm::Item::NewGame))].enabled);
    Check("buttons: Practice yard greyed (coming)", !b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    view.hasSave = true;
    b = vm::Buttons(view);
    Check("buttons: a save: Continue lit", b[static_cast<size_t>(Find(b, vm::Item::Continue))].enabled);
    Check("buttons: a save: Practice yard still greyed",
          !b[static_cast<size_t>(Find(b, vm::Item::PracticeYard))].enabled);
    // Every button inside the panel, none overlapping, rows at least 16 px (mm) apart vertically
    // or side by side.
    bool inside = true, apart = true;
    for (size_t i = 0; i < b.size(); ++i) {
        inside = inside && b[i].x0 >= 0 && b[i].y0 >= 0 && b[i].x1 <= vm::kWidth && b[i].y1 <= vm::kHeight &&
                 b[i].x1 - b[i].x0 >= 60 && b[i].y1 - b[i].y0 >= 60;
        for (size_t j = i + 1; j < b.size(); ++j) {
            const bool sideBySide = b[i].x1 + 16 <= b[j].x0 || b[j].x1 + 16 <= b[i].x0;
            const bool stacked = b[i].y1 + 16 <= b[j].y0 || b[j].y1 + 16 <= b[i].y0;
            apart = apart && (sideBySide || stacked);
        }
    }
    Check("buttons: inside the panel, 60 mm or more", inside);
    Check("buttons: 16 mm apart", apart);
    view.page = vm::Page::Load;
    view.saves = 9;
    b = vm::Buttons(view);
    Check("buttons: the load page: the newest six and Back", b.size() == 7 && Find(b, vm::Item::Back) == 6);
    view.page = vm::Page::ConfirmNew;
    b = vm::Buttons(view);
    Check("buttons: new game? Yes and No", b.size() == 2 && Find(b, vm::Item::Yes) == 0 && Find(b, vm::Item::No) == 1);
    view.page = vm::Page::Busy;
    Check("buttons: busy: none", vm::Buttons(view).empty());
}

void TestHitButton() {
    vm::View view;
    view.hasSave = true;
    const std::vector<vm::Button> b = vm::Buttons(view);
    float u = 0, v = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        Middle(b[i], &u, &v);
        Check("hit: each button's middle hits it", vm::HitButton(b, u, v) == static_cast<int>(i));
    }
    Check("hit: the title's corner hits nothing", vm::HitButton(b, 0.01f, 0.01f) == -1);
    Check("hit: off the panel hits nothing", vm::HitButton(b, -0.1f, 0.5f) == -1 && vm::HitButton(b, 0.5f, 1.2f) == -1);
    Check("hit: NaN hits nothing", vm::HitButton(b, std::nanf(""), 0.5f) == -1);
}

void TestPlace() {
    const float head[3] = {0.2f, 1.7f, -0.3f};
    const tsv::prompt::Panel p = vm::Place(head, 0.0f, -1.0f);
    Check("place: 1.2 m ahead", Near(p.centre[2], -0.3f - vm::kDistance) && Near(p.centre[0], 0.2f));
    Check("place: 10 cm under the eyes", Near(p.centre[1], 1.6f));
    Check("place: 0.96 x 0.64 m", Near(p.right[0] * 2.0f, vm::kWidthM) && Near(p.up[1] * 2.0f, vm::kHeightM));
    float fx = 0, fz = 0;
    vm::PanelForward(p, &fx, &fz);
    Check("place: its heading is the head's", Near(fx, 0.0f) && Near(fz, -1.0f));
    // Turned: facing +X.
    const tsv::prompt::Panel q = vm::Place(head, 1.0f, 0.0f);
    vm::PanelForward(q, &fx, &fz);
    Check("place: turned: its heading follows", Near(fx, 1.0f) && Near(fz, 0.0f));
    Check("place: turned: right of +X is +Z", Near(q.right[2], vm::kWidthM * 0.5f));
    // A head looking straight down still gets a heading.
    const float s = std::sqrt(0.5f);
    const float down[4] = {-s, 0.0f, 0.0f, s};
    vm::LevelForward(down, &fx, &fz);
    Check("place: looking straight down: a heading all the same", std::isfinite(fx) && std::isfinite(fz) &&
                                                                       Near(fx * fx + fz * fz, 1.0f, 1e-3f));
}

void TestQuadPose() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    float pos[3], q[4], size[2];
    vm::QuadPose(vm::Place(head, 0.0f, -1.0f), pos, q, size);
    Check("quad: facing the player: no turn", Near(q[3] * q[3], 1.0f, 1e-4f));
    Check("quad: its size", Near(size[0], vm::kWidthM) && Near(size[1], vm::kHeightM));
    vm::QuadPose(vm::Place(head, 1.0f, 0.0f), pos, q, size);
    const float x[3] = {1.0f, 0.0f, 0.0f}, z[3] = {0.0f, 0.0f, 1.0f};
    float rx[3], rz[3];
    tsv::menurealm::Rotate(q, x, rx);
    tsv::menurealm::Rotate(q, z, rz);
    Check("quad: turned: its X is the panel's right (+Z)", Near(rx[2], 1.0f, 1e-3f));
    Check("quad: turned: it faces the player (-X)", Near(rz[0], -1.0f, 1e-3f));
    // A laser strip: its quad's Y along the ray.
    tsv::vrmenu::Ray ray;
    ray.valid = true;
    ray.origin[0] = 0.2f;
    ray.origin[1] = 1.2f;
    ray.origin[2] = -0.3f;
    ray.dir[0] = 0.0f;
    ray.dir[1] = 0.0f;
    ray.dir[2] = -1.0f;
    tsv::prompt::Panel strip;
    Check("quad: a laser strip", tsv::vrmenu::RayStrip(ray, 1.0f, head, &strip));
    vm::QuadPose(strip, pos, q, size);
    const float y[3] = {0.0f, 1.0f, 0.0f};
    float ry[3];
    tsv::menurealm::Rotate(q, y, ry);
    Check("quad: the laser's Y is the ray", Near(ry[2], -1.0f, 1e-3f) && Near(size[1], 1.0f, 1e-4f));
    Check("quad: the laser is thin", size[0] < 0.01f);
}

tsv::vrmenu::Ray RayAt(const float from[3], const float to[3]) {
    tsv::vrmenu::Ray r;
    float d[3], l = 0.0f;
    for (int i = 0; i < 3; ++i) {
        d[i] = to[i] - from[i];
        l += d[i] * d[i];
    }
    l = std::sqrt(l);
    for (int i = 0; i < 3; ++i) {
        r.origin[i] = from[i];
        r.dir[i] = d[i] / l;
    }
    r.valid = true;
    return r;
}

// The panel's point at (u, v).
void PanelPoint(const tsv::prompt::Panel& p, float u, float v, float out[3]) {
    for (int i = 0; i < 3; ++i) out[i] = p.centre[i] + p.right[i] * (2.0f * u - 1.0f) + p.up[i] * (1.0f - 2.0f * v);
}

void TestLaser() {
    const float head[3] = {0.0f, 1.6f, 0.0f};
    const tsv::prompt::Panel p = vm::Place(head, 0.0f, -1.0f);
    const float hand[3] = {0.25f, 1.2f, -0.35f};
    vm::View view;
    view.hasSave = true;
    const std::vector<vm::Button> b = vm::Buttons(view);
    for (vm::Item item : {vm::Item::Continue, vm::Item::Quit, vm::Item::AutoLoad, vm::Item::NewGame}) {
        float u = 0, v = 0, at[3];
        Middle(b[static_cast<size_t>(Find(b, item))], &u, &v);
        PanelPoint(p, u, v, at);
        float distance = 0.0f;
        const vm::Hand h = vm::Aim(p, RayAt(hand, at), 0.0f, &distance);
        Check("laser: aimed at a button hits the panel there", h.onPanel && Near(h.u, u, 1e-3f) && Near(h.v, v, 1e-3f));
        Check("laser: and that button", vm::HitButton(b, h.u, h.v) == Find(b, item));
        Check("laser: its length is the way to the panel", distance > 0.5f && distance < 1.5f);
    }
    // The left hand, from the other side.
    const float left[3] = {-0.3f, 1.1f, -0.2f};
    float at[3];
    PanelPoint(p, 0.5f, 0.5f, at);
    Check("laser: the left hand hits too", vm::Aim(p, RayAt(left, at), 0.0f, nullptr).onPanel);
    // Pointing away, down, or the panel behind the hand: no hit.
    float away[3] = {hand[0], hand[1], hand[2] + 1.0f};
    Check("laser: pointing back misses", !vm::Aim(p, RayAt(hand, away), 0.0f, nullptr).onPanel);
    float floor[3] = {hand[0], 0.0f, hand[2]};
    Check("laser: pointing at the floor misses", !vm::Aim(p, RayAt(hand, floor), 0.0f, nullptr).onPanel);
    const float past[3] = {0.0f, 1.5f, -1.5f};  // behind the panel
    float far[3] = {0.0f, 1.5f, -3.0f};
    Check("laser: from behind the panel, aimed further, misses", !vm::Aim(p, RayAt(past, far), 0.0f, nullptr).onPanel);
    float wide[3];
    PanelPoint(p, 1.3f, 0.5f, wide);
    Check("laser: past the panel's edge misses", !vm::Aim(p, RayAt(hand, wide), 0.0f, nullptr).onPanel);
    Check("laser: a hand with no pose misses", !vm::Aim(p, tsv::vrmenu::Ray(), 1.0f, nullptr).onPanel);
}

void TestFollow() {
    vm::Follow f;
    Check("follow: looking at it: stays", !f.Update(0.0f, -1.0f, 0.0f, -1.0f, 2.0f));
    Check("follow: 45 degrees away: stays", !f.Update(0.7071f, -0.7071f, 0.0f, -1.0f, 2.0f));
    Check("follow: 90 degrees away, half a second: stays", !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.5f));
    Check("follow: a second: comes round", f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.6f));
    Check("follow: then it starts again", !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.5f));
    Check("follow: looking back resets it", !f.Update(0.0f, -1.0f, 0.0f, -1.0f, 0.1f) &&
                                                  !f.Update(1.0f, 0.0f, 0.0f, -1.0f, 0.9f));
}

// --- The menu's state machine --------------------------------------------------------------

std::vector<vm::SaveEntry> Saves() {
    std::vector<vm::SaveFile> files = {{"backup_03.sav", 900}, {"auto.sav", 500}, {"manual_0002.sav", 700},
                                       {"user.sav", 999}, {"auto_old.sav", 950}};
    return vm::SaveList(files);
}

// One frame: the right hand's laser at `item` (or nowhere) with its trigger.
vm::Output Frame(vm::Machine& m, vm::Item item, float trigger, int index = -1, int hand = 1) {
    vm::Input in;
    const std::vector<vm::Button> b = vm::Buttons(m.view());
    const int at = item == vm::Item::None ? -1 : Find(b, item, index);
    if (at >= 0) {
        in.hand[hand].onPanel = true;
        Middle(b[static_cast<size_t>(at)], &in.hand[hand].u, &in.hand[hand].v);
    }
    in.hand[hand].trigger = trigger;
    return m.Update(in);
}

vm::Output Click(vm::Machine& m, vm::Item item, int index = -1, int hand = 1) {
    Frame(m, item, 0.0f, index, hand);
    return Frame(m, item, 1.0f, index, hand);
}

void TestMachineTrigger() {
    vm::Machine m;
    m.Open(true, false, Saves());
    // The trigger held when it opens never clicks.
    vm::Output o = Frame(m, vm::Item::Quit, 1.0f);
    Check("machine: a trigger held at the opening does not click", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 1.0f);
    Check("machine: nor while held on", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 0.0f);
    o = Frame(m, vm::Item::Quit, 0.4f);
    Check("machine: between let go and pulled: nothing", o.action == vm::Action::None);
    o = Frame(m, vm::Item::Quit, 0.6f);
    Check("machine: let go, then pulled: Quit", o.action == vm::Action::Quit && o.clickHand == 1);
    Check("machine: Quit: busy", m.page() == vm::Page::Busy);
    // The left hand clicks too.
    vm::Machine l;
    l.Open(true, false, Saves());
    o = Click(l, vm::Item::Settings, -1, 0);
    Check("machine: the left hand's laser clicks", o.action == vm::Action::Settings && o.clickHand == 0);
}

void TestMachineHover() {
    vm::Machine m;
    m.Open(false, false, {});
    vm::Output o = Frame(m, vm::Item::NewGame, 0.0f);
    Check("machine: onto a lit button: a tick", o.hoverTick[1] && !o.hoverTick[0]);
    o = Frame(m, vm::Item::NewGame, 0.0f);
    Check("machine: staying on it: no tick", !o.hoverTick[1]);
    o = Frame(m, vm::Item::Continue, 0.0f);
    Check("machine: onto a greyed button: no tick", !o.hoverTick[1]);
    o = Frame(m, vm::Item::Continue, 1.0f);
    Check("machine: a greyed button refuses", o.refused && o.action == vm::Action::None && o.clicked == vm::Item::Continue);
    Check("machine: and the page stays", m.page() == vm::Page::Main);
    o = Click(m, vm::Item::PracticeYard);
    Check("machine: Practice yard is coming: refused", o.refused && o.action == vm::Action::None);
}

void TestMachineContinueLoad() {
    vm::Machine m;
    const std::vector<vm::SaveEntry> saves = Saves();
    Check("saves: four saves, user.sav and copies left out", saves.size() == 3);
    Check("saves: newest first", saves[0].slot == 1 + 3 && saves[1].slot == 11 + 2 && saves[2].slot == 0);
    m.Open(true, false, saves);
    vm::Output o = Click(m, vm::Item::Continue);
    Check("machine: Continue: the newest that is not a backup", o.action == vm::Action::Continue && o.slot == 13);
    Check("machine: Continue: busy, loading", m.page() == vm::Page::Busy && !m.status().empty());
    m.Open(true, false, saves);
    o = Click(m, vm::Item::Load);
    Check("machine: Load opens the list", m.page() == vm::Page::Load && o.action == vm::Action::None);
    o = Click(m, vm::Item::Save, 2);
    Check("machine: a row of the list loads its slot", o.action == vm::Action::LoadSlot && o.slot == 0);
    m.Open(true, false, saves);
    Click(m, vm::Item::Load);
    o = Click(m, vm::Item::Back);
    Check("machine: Back from the list", m.page() == vm::Page::Main && o.action == vm::Action::None);
    m.Refuse("the game is busy");
    Check("machine: a refusal: the main page and its line", m.page() == vm::Page::Main && m.status() == "the game is busy");
}

void TestMachineNewGame() {
    vm::Machine m;
    m.Open(false, false, {});
    vm::Output o = Click(m, vm::Item::NewGame);
    Check("machine: New game asks first", m.page() == vm::Page::ConfirmNew && o.action == vm::Action::None);
    o = Click(m, vm::Item::No);
    Check("machine: No: back", m.page() == vm::Page::Main && o.action == vm::Action::None);
    Click(m, vm::Item::NewGame);
    o = Click(m, vm::Item::Yes);
    Check("machine: Yes: New game", o.action == vm::Action::NewGame && m.page() == vm::Page::Busy);
}

void TestMachineAutoLoadAndFresh() {
    vm::Machine m;
    m.Open(true, false, Saves());
    vm::Output o = Click(m, vm::Item::AutoLoad);
    Check("machine: the box ticks Auto load", o.action == vm::Action::AutoLoadOn && m.autoLoad());
    o = Click(m, vm::Item::AutoLoad);
    Check("machine: and unticks it", o.action == vm::Action::AutoLoadOff && !m.autoLoad());
    Check("machine: the box stays on the main page", m.page() == vm::Page::Main);
    o = Click(m, vm::Item::StartFresh);
    Check("machine: Start fresh asks the game side", o.action == vm::Action::StartFresh && m.page() == vm::Page::Main);
}

vm::Output Stick(vm::Machine& m, float y, bool a = false, bool b = false) {
    vm::Input in;
    in.stickY = y;
    in.a = a;
    in.b = b;
    return m.Update(in);
}

void TestMachineSticks() {
    vm::Machine m;
    m.Open(false, false, {});
    const std::vector<vm::Button> b = vm::Buttons(m.view());
    Check("sticks: the highlight starts on the first lit row (New game)", m.focus() == Find(b, vm::Item::NewGame));
    Stick(m, 0.0f);
    Stick(m, -1.0f);  // down
    Check("sticks: down: Start fresh", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, -1.0f);
    Check("sticks: held down: one row only", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, 0.0f);
    Stick(m, -1.0f);
    Check("sticks: down again: past the greyed Practice yard to Settings", m.focus() == Find(b, vm::Item::Settings));
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Check("sticks: up: back to Start fresh", m.focus() == Find(b, vm::Item::StartFresh));
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Stick(m, 0.0f);
    Stick(m, 1.0f);
    Check("sticks: up past the top wraps to Auto load", m.focus() == Find(b, vm::Item::AutoLoad));
    vm::Output o = Stick(m, 0.0f, true);
    Check("sticks: A clicks the highlighted row", o.action == vm::Action::AutoLoadOn && o.clickHand == 2);
    o = Stick(m, 0.0f, true);
    Check("sticks: A held: once", o.action == vm::Action::None);
    Stick(m, 0.0f, false);
    o = Stick(m, 0.0f, true);
    Check("sticks: A again: unticked", o.action == vm::Action::AutoLoadOff);
    vm::Machine held;
    held.Open(false, false, {});
    o = Stick(held, 0.0f, true);
    Check("sticks: A held when it opens does not click", o.action == vm::Action::None && o.clicked == vm::Item::None);
    // B goes back from the list.
    vm::Machine l;
    l.Open(true, false, Saves());
    Click(l, vm::Item::Load);
    Stick(l, 0.0f, false, false);
    Stick(l, 0.0f, false, true);
    Check("sticks: B goes back from the list", l.page() == vm::Page::Main);
    // The laser moves the highlight.
    vm::Machine p;
    p.Open(true, false, Saves());
    Frame(p, vm::Item::Quit, 0.0f);
    Check("sticks: the laser's button is the highlight", p.focus() == Find(vm::Buttons(p.view()), vm::Item::Quit));
}

void TestDraw() {
    vm::Machine m;
    std::vector<vm::SaveEntry> saves = Saves();
    saves[0].label = "Backup 3  2026-12-09 21:14";
    m.Open(true, true, saves);
    tsv::debugpanel::Canvas c(vm::kWidth, vm::kHeight, false);
    vm::Hand hands[2];
    hands[1].onPanel = true;
    hands[1].u = 0.5f;
    hands[1].v = 0.9f;
    vm::Draw(&c, m, hands);
    const uint32_t middle = c.At(vm::kWidth / 2, static_cast<int>(0.9f * vm::kHeight));
    Check("draw: the laser's dot is drawn where it hits", middle == c.Pack(vm::kDot));
    Check("draw: the panel is not see-through", (c.At(5, 300) >> 24) > 200);
    Click(m, vm::Item::Load);
    vm::Draw(&c, m, hands);
    Click(m, vm::Item::Back);
    Click(m, vm::Item::NewGame);
    vm::Draw(&c, m, hands);
    Check("draw: every page draws", true);
}

}  // namespace

int main() {
    TestRealmPack();
    TestRealmDirection();
    TestRealmColours();
    TestButtons();
    TestHitButton();
    TestPlace();
    TestQuadPose();
    TestLaser();
    TestFollow();
    TestMachineTrigger();
    TestMachineHover();
    TestMachineContinueLoad();
    TestMachineNewGame();
    TestMachineAutoLoadAndFresh();
    TestMachineSticks();
    TestDraw();
    std::printf("vr_main_menu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
