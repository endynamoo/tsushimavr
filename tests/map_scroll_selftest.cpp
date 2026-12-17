// Offline checks for map_scroll.txt (src/game/MapScroll.h): the file's words, the scroll's place
// on the right forearm mirrored from the kunai's on the left, the left grip's take and let-go and
// what each presses for the map, the way to the map (START, then LB to the game menu's Map tab:
// MapOpener), and the thumb rest at the quiver (only the thumb; any press cancels it until the
// thumb is lifted). Also its mesh (render/GadgetMeshData.h kScroll), and the focus grip at the ears
// (src/game/FocusGrip.h): its zones against the shoulder spots, its hold and its end.

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "game/FocusGrip.h"
#include "game/MapScroll.h"
#include "game/ThumbSense.h"
#include "render/GadgetMeshData.h"

namespace ms = tsv::mapscroll;
namespace tg = tsv::torsogadgets;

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

bool Near(float a, float b, float tolerance = 0.05f) { return std::fabs(a - b) <= tolerance; }

void TestParse() {
    Check("parse: no file is off", ms::Parse(false, "forearm").mode == ms::Mode::Off);
    Check("parse: empty file is the hip", ms::Parse(true, "").mode == ms::Mode::Hip);
    Check("parse: forearm", ms::Parse(true, "forearm\n").mode == ms::Mode::Forearm);
    Check("parse: quiver", ms::Parse(true, "  Quiver\r\n").mode == ms::Mode::Quiver);
    Check("parse: off", ms::Parse(true, "off\n").mode == ms::Mode::Off);
    Check("parse: a comment only", ms::Parse(true, "# note\n").mode == ms::Mode::Hip);
    Check("parse: unknown is the hip", ms::Parse(true, "banana").mode == ms::Mode::Hip);
    Check("parse: unknown is said", ms::Parse(true, "banana").unknown);
    // The focus grip's words: on with no file, no word, or `on`.
    const ms::Settings none = ms::Parse(false, "");
    Check("focus: no file is on, tap", none.focusGrip && none.focusEnd == ms::FocusEnd::Tap);
    Check("focus: the scroll's words leave it on", ms::Parse(true, "quiver\n").focusGrip);
    const ms::Settings both = ms::Parse(true, "forearm\nfocus_grip off\n");
    Check("focus: off with the forearm", both.mode == ms::Mode::Forearm && !both.focusGrip && !both.unknown);
    const ms::Settings alone = ms::Parse(true, "focus_grip off\n");
    Check("focus: off alone: the scroll as with no mode word", alone.mode == ms::Mode::Hip && !alone.focusGrip);
    const ms::Settings rel = ms::Parse(true, "Quiver focus_end release");
    Check("focus: focus_end release", rel.mode == ms::Mode::Quiver && rel.focusEnd == ms::FocusEnd::Release);
    const ms::Settings note = ms::Parse(true, "off # focus_grip off\n");
    Check("focus: a comment's words are not read", note.mode == ms::Mode::Off && note.focusGrip && !note.unknown);
    const ms::Settings on = ms::Parse(true, "off\nfocus_grip on\nfocus_end tap\n");
    Check("focus: on, tap, with the scroll off", on.mode == ms::Mode::Off && on.focusGrip &&
                                                     on.focusEnd == ms::FocusEnd::Tap && !on.unknown);
    Check("focus: a word without its value is not understood", ms::Parse(true, "focus_grip maybe").unknown);
    Check("focus: the mode after the focus words", ms::Parse(true, "focus_grip 0 quiver").mode == ms::Mode::Quiver);
}

// Jin's arms held out in front, palms down: the left forearm and the right one mirror each other
// across his middle (Y 0). The kunai sits on the left at kPlaces; the scroll on the right must be
// its mirror (Y flipped), 5 cm further up the arm.
void TestPlace() {
    // Right arm: elbow at (20, -20, 120), wrist 24 cm forward, palm down: fingers +X, thumb to
    // his left (+Y), so the back of the hand is up.
    const float rWrist[3] = {44.0f, -20.0f, 120.0f}, rElbow[3] = {20.0f, -20.0f, 120.0f};
    const float fingers[3] = {1.0f, 0.0f, 0.0f}, rThumb[3] = {0.0f, 1.0f, 0.0f};
    const tg::Body right = ms::RightForearm(rWrist, rElbow, true, fingers, rThumb);
    Check("place: back of the right hand up", right.wristUpKnown && Near(right.wristUp[2], 1.0f));
    tg::Pose pose;
    Check("place: posed", ms::WornPose(right, &pose));
    // The left arm, mirrored, as TorsoGadgets places the kunai.
    tg::Body left;
    left.wristKnown = left.elbowKnown = left.wristUpKnown = true;
    const float lWrist[3] = {44.0f, 20.0f, 120.0f}, lElbow[3] = {20.0f, 20.0f, 120.0f};
    for (int i = 0; i < 3; ++i) {
        left.wrist[i] = lWrist[i];
        left.elbow[i] = lElbow[i];
        left.wristForward[i] = fingers[i];
        left.wristUp[i] = i == 2 ? 1.0f : 0.0f;
    }
    float kunai[3];
    const tg::Place& k = tg::kPlaces[static_cast<int>(tg::Item::Kunai)];
    Check("place: the kunai placed", tg::PlacePoint(left, k, kunai));
    Check("place: mirrored across his middle", Near(pose.at[1], -kunai[1]));
    Check("place: same height", Near(pose.at[2], kunai[2]));
    Check("place: 5 cm further up the arm", Near(pose.at[0], kunai[0] - 5.0f));
    Check("place: on the outside of the right arm", pose.at[1] < rWrist[1]);
    const float off = std::hypot(pose.at[1] - rWrist[1], pose.at[2] - rWrist[2]);
    Check("place: 6.5 cm from the forearm's line", Near(off, 6.5f, 0.1f));
    Check("place: along the forearm toward the elbow", Near(pose.z[0], -1.0f));
    const float dx = pose.x[0] * pose.z[0] + pose.x[1] * pose.z[1] + pose.x[2] * pose.z[2];
    const float dy = pose.y[0] * pose.z[0] + pose.y[1] * pose.z[1] + pose.y[2] * pose.z[2];
    Check("place: axes square", Near(dx, 0.0f, 1e-3f) && Near(dy, 0.0f, 1e-3f));
    // The grip anywhere along it.
    const float end[3] = {pose.at[0] - 4.0f, pose.at[1], pose.at[2] + 2.0f};
    Check("reach: along it", Near(ms::GripDistance(pose, end), 2.0f));
    const float past[3] = {pose.at[0] + ms::kHalfLength + 3.0f, pose.at[1], pose.at[2]};
    Check("reach: past its end", Near(ms::GripDistance(pose, past), 3.0f));
    // The arm turned palm up: the scroll rolls with it (now below the forearm).
    const float up[3] = {0.0f, -1.0f, 0.0f};  // thumb to his right: palm up
    tg::Pose turned;
    Check("place: rolls with the arm",
          ms::WornPose(ms::RightForearm(rWrist, rElbow, true, fingers, up), &turned) &&
              turned.at[2] < rWrist[2]);
    // fix/forearm-kunai-twist: with the forearm's own top as posed, the scroll rides the sleeve,
    // not the hand: the hand turned palm up, the sleeve's top still up, the scroll stays on top.
    const float sleeveTop[3] = {0.0f, 0.0f, 1.0f};
    const tg::Body sleeve = ms::RightForearm(rWrist, rElbow, true, fingers, up, sleeveTop);
    tg::Pose onSleeve;
    Check("place: the sleeve's top known", sleeve.forearmTopKnown);
    Check("place: rides the sleeve, not the hand",
          ms::WornPose(sleeve, &onSleeve) && Near(onSleeve.at[0], pose.at[0]) &&
              Near(onSleeve.at[1], pose.at[1]) && Near(onSleeve.at[2], pose.at[2]));
    Check("place: no elbow, no sleeve's top",
          !ms::RightForearm(rWrist, rElbow, false, fingers, up, sleeveTop).forearmTopKnown);
    // Unknown wrist: nothing.
    const float nan[3] = {NAN, 0.0f, 0.0f};
    tg::Pose none;
    Check("place: no wrist, no scroll",
          !ms::WornPose(ms::RightForearm(nan, rElbow, true, fingers, rThumb), &none));
}

void TestGrab() {
    ms::Grab g;
    ms::GrabInput in;
    in.distance = 5.0f;
    ms::GrabOutput o = g.Update(in);
    Check("grab: near, free", o.nearby && !o.took);
    in.grip = true;
    o = g.Update(in);
    Check("grab: the grip closes on it", o.took && o.held);
    in.distance = 40.0f;  // the hand moves away with it
    o = g.Update(in);
    Check("grab: held anywhere", o.held && !o.took && !o.letGo);
    in.grip = false;
    o = g.Update(in);
    Check("grab: let go", o.letGo && !o.held);
    // A grip closed elsewhere, brought to it: nothing.
    ms::Grab h;
    in = ms::GrabInput();
    in.grip = true;
    in.distance = 30.0f;
    h.Update(in);
    in.distance = 3.0f;
    o = h.Update(in);
    Check("grab: a grip already closed takes nothing", !o.took && !o.held);
    // Out of reach, busy, or a gadget nearer.
    ms::Grab a, b, c, d;
    in = ms::GrabInput();
    in.grip = true;
    in.distance = 11.0f;
    Check("grab: out of reach", !a.Update(in).took);
    in.distance = 5.0f;
    in.busy = true;
    Check("grab: the hand is busy", !b.Update(in).took);
    in.busy = false;
    in.gadgetCm = 4.0f;
    Check("grab: a gadget nearer wins", !c.Update(in).took);
    in.gadgetCm = 8.0f;
    Check("grab: the scroll nearer wins", d.Update(in).took);
    in.distance = -1.0f;
    in.gadgetCm = -1.0f;
    ms::Grab e;
    Check("grab: not measured", !e.Update(in).took);
}

void TestPresses() {
    Check("map: taken in play opens it", ms::OnTake(0) == ms::MapPress::Map);
    Check("map: taken, screens not read: opens it", ms::OnTake(-1) == ms::MapPress::Map);
    Check("map: taken with a screen up: nothing", ms::OnTake(1) == ms::MapPress::None);
    Check("map: let go with it up: B", ms::OnLetGo(1, true) == ms::MapPress::B);
    Check("map: let go, closed already: nothing", ms::OnLetGo(0, true) == ms::MapPress::None);
    Check("map: let go, not read, opened: B", ms::OnLetGo(-1, true) == ms::MapPress::B);
    Check("map: let go, not read, not opened: nothing (B is the crouch)",
          ms::OnLetGo(-1, false) == ms::MapPress::None);
    Check("rest: opens", ms::OnRest(0) == ms::MapPress::Map);
    Check("rest: closes", ms::OnRest(2) == ms::MapPress::B);
}

void TestRest() {
    ms::RestBeat r;
    ms::RestInput in;
    in.inZone = true;
    in.rest = 1;
    in.now = 1000;
    ms::RestOutput o = r.Update(in);
    Check("rest: counting", o.resting && !o.fire);
    in.now = 1299;
    Check("rest: not yet", !r.Update(in).fire);
    in.now = 1300;
    Check("rest: 0.3 s fires", r.Update(in).fire);
    in.now = 2000;
    Check("rest: once per rest", !r.Update(in).fire);
    in.rest = 0;
    in.now = 2010;
    r.Update(in);
    in.rest = 1;
    in.now = 2020;
    r.Update(in);
    in.now = 2320;
    Check("rest: again after a lift", r.Update(in).fire);
    // The trigger cancels, and it waits for the thumb to be lifted.
    ms::RestBeat t;
    in = ms::RestInput();
    in.inZone = true;
    in.rest = 1;
    in.now = 100;
    t.Update(in);
    in.now = 200;
    in.trigger = true;
    o = t.Update(in);
    Check("rest: the trigger cancels", o.cancelled && !o.fire);
    in.trigger = false;
    in.now = 900;
    Check("rest: still blocked with the thumb down", !t.Update(in).fire && !t.Update(in).resting);
    in.rest = 0;
    in.now = 950;
    t.Update(in);
    in.rest = 1;
    in.now = 1000;
    t.Update(in);
    in.now = 1300;
    Check("rest: after the lift it counts again", t.Update(in).fire);
    // Grip, buttons; out of the zone; no sensor.
    ms::RestBeat g, b, z, n;
    in = ms::RestInput();
    in.inZone = true;
    in.rest = 1;
    in.grip = true;
    in.now = 10;
    g.Update(in);
    in.now = 1000;
    Check("rest: a grip never fires (an arrow's grab)", !g.Update(in).fire);
    in.grip = false;
    in.buttons = true;
    in.now = 10;
    b.Update(in);
    in.now = 1000;
    Check("rest: a button never fires", !b.Update(in).fire);
    in.buttons = false;
    in.inZone = false;
    in.now = 10;
    z.Update(in);
    in.now = 1000;
    Check("rest: away from the quiver, nothing", !z.Update(in).fire);
    in.inZone = true;
    in.rest = -1;
    in.now = 10;
    n.Update(in);
    in.now = 1000;
    Check("rest: no thumb-rest sensor, nothing", !n.Update(in).fire);
}

// 2026-12-17: at the right hip above the gourd, the right hand's; `forearm` is the old place.
void TestHip() {
    const ms::Settings d = ms::Parse(true, "");
    Check("hip: an empty file", d.mode == ms::Mode::Hip && !d.unknown && ms::TakingHand(d.mode) == 1);
    Check("hip: the forearm is the left hand's", ms::TakingHand(ms::Mode::Forearm) == 0);
    Check("hip: worn, the quiver's way is not", ms::Worn(ms::Mode::Hip) && ms::Worn(ms::Mode::Forearm) && !ms::Worn(ms::Mode::Quiver));
    const ms::Settings p = ms::Parse(true, "hip\nhip_place 1 -20.5 9 focus_grip off");
    Check("hip: hip_place read", p.hipPlace[0] == 1.0f && p.hipPlace[1] == -20.5f && p.hipPlace[2] == 9.0f && !p.unknown && !p.focusGrip);
    Check("hip: hip_place short or too far is not understood", ms::Parse(true, "hip_place 1 2").unknown && ms::Parse(true, "hip_place 1 2 90").unknown);
    const tg::Body body = tg::RestBody();
    tg::Pose pose;
    Check("hip: posed", ms::HipPose(body, d.hipPlace, &pose));
    float gourd[3];
    Check("hip: the gourd placed", tg::PlacePoint(body, tg::kPlaces[static_cast<int>(tg::Item::Gourd)], gourd));
    Check("hip: on his right, the gourd's side", pose.at[1] < -10.0f && gourd[1] < -10.0f);
    float smoke[3];
    Check("hip: over the smoke bomb, clear of its reach and the gourd's",
          tg::PlacePoint(body, tg::kPlaces[static_cast<int>(tg::Item::Smoke)], smoke) && pose.at[2] > smoke[2] + 20.0f &&
              pose.at[2] > gourd[2] + 20.0f);
    Check("hip: not with a weapon in a hand, nor in a fight",
          ms::MayTake(false, false) && !ms::MayTake(true, false) && !ms::MayTake(false, true));
    tg::Body high = body;
    high.beltLift = 8.0f;
    tg::Pose up;
    Check("hip: it rises with the belt", ms::HipPose(high, d.hipPlace, &up) && Near(up.at[2], pose.at[2] + 8.0f));
}

void TestMesh() {
    std::vector<tsv::gadgetmesh::Vertex> v;
    tsv::gadgetmesh::Range r[tsv::gadgetmesh::kShapes];
    tsv::gadgetmesh::Build(&v, r);
    const tsv::gadgetmesh::Range s = r[tsv::gadgetmesh::kScroll];
    float lo = 1e9f, hi = -1e9f, wide = 0.0f;
    for (uint32_t i = s.first; i < s.first + s.count; ++i) {
        lo = std::fmin(lo, v[i].p[2]);
        hi = std::fmax(hi, v[i].p[2]);
        wide = std::fmax(wide, std::hypot(v[i].p[0], v[i].p[1]));
    }
    Check("mesh: built", s.count >= 30 && s.count % 3 == 0);
    Check("mesh: about 10 cm long, centred", Near(lo, -8.4f * ms::kScale, 0.01f) && Near(hi, 8.4f * ms::kScale, 0.01f));
    Check("mesh: about 2.5 cm across", wide > 0.9f && wide < 1.3f);
    Check("mesh: a file may replace it (before the occluders)",
          tsv::gadgetmesh::kScroll < tsv::gadgetmesh::kFirstOccluder);
}

}  // namespace

// Controllers without a thumb rest (ThumbSense.h): the right thumb resting on the stick at the
// quiver, through the same beat; a pushed stick never counts.
void TestRestOnStick() {
    namespace ts = tsv::thumbsense;
    ts::Hand hand;
    const ts::Mode mode = ts::Decide(ts::Pick::No, 1);
    ms::RestBeat r;
    ms::RestInput in;
    in.inZone = true;
    bool fired = false;
    for (uint64_t t = 1000; t <= 2000; t += 20) {
        const ts::Reading s = hand.Update(mode, {t, -1, 1, 0.5f, false});
        in.now = t;
        in.rest = ts::DownOf(s.state);
        fired = fired || r.Update(in).fire;
    }
    Check("stick: pushed at the quiver: nothing", !fired);
    uint64_t at = 0;
    for (uint64_t t = 2000; t <= 3000 && !at; t += 20) {
        const ts::Reading s = hand.Update(mode, {t, -1, 1, 0.0f, false});
        in.now = t;
        in.rest = ts::DownOf(s.state);
        if (r.Update(in).fire) at = t;
    }
    Check("stick: resting at the quiver opens after the settle and the beat",
          at >= 2000 + ts::kSettleMs + ms::kRestMs && at <= 2000 + ts::kSettleMs + ms::kRestMs + 40);
}

// The way to the map: START (the caller), the menu up, then LB every kStepMs until the map's
// screen is up.
void TestOpener() {
    ms::MapOpener o;
    ms::OpenerIn in;
    Check("opener: idle at first", !o.Busy() && o.Update(in).event == ms::OpenerEvent::None);
    o.Begin(1000);
    Check("opener: busy after START", o.Busy() && o.Walking());
    in.now = 1100;
    in.screensUp = 0;
    ms::OpenerOut out = o.Update(in);
    Check("opener: waits for the menu", out.event == ms::OpenerEvent::None && !out.pressLb);
    in.now = 1300;
    in.screensUp = 3;  // GameMenu, PauseMenu, its last tab (the Journal)
    out = o.Update(in);
    Check("opener: the menu up", out.event == ms::OpenerEvent::MenuUp && !out.pressLb);
    in.now = 1300 + ms::kSettleMs - 1;
    Check("opener: settles first", !o.Update(in).pressLb);
    in.now = 1300 + ms::kSettleMs;
    out = o.Update(in);
    Check("opener: no map: LB", out.pressLb && out.event == ms::OpenerEvent::Stepped && out.steps == 1);
    in.now += ms::kStepMs - 1;
    Check("opener: one LB per step", !o.Update(in).pressLb);
    in.now += 1;
    out = o.Update(in);
    Check("opener: LB again", out.pressLb && out.steps == 2);
    in.now += 100;
    in.mapUp = true;
    out = o.Update(in);
    Check("opener: the map is up: done", out.event == ms::OpenerEvent::MapUp && !out.pressLb && !o.Busy());
    Check("opener: its time since START", out.ms == in.now - 1000);
    in.mapUp = false;
    Check("opener: done stays done", o.Update(in).event == ms::OpenerEvent::None);

    // The menu opens on the Map tab: no LB at all.
    ms::MapOpener m;
    m.Begin(0);
    in.now = 200;
    in.screensUp = 2;
    in.mapUp = true;
    out = m.Update(in);
    Check("opener: opened on the map: no LB", out.event == ms::OpenerEvent::MapUp && !out.pressLb && !m.Busy());

    // No menu comes.
    ms::MapOpener n;
    n.Begin(0);
    in.mapUp = false;
    in.screensUp = 0;
    in.now = ms::kMenuWaitMs - 1;
    Check("opener: still waiting", n.Update(in).event == ms::OpenerEvent::None && n.Busy());
    in.now = ms::kMenuWaitMs;
    Check("opener: no menu came", n.Update(in).event == ms::OpenerEvent::NoMenu && !n.Busy());

    // The screens cannot be read: START alone.
    ms::MapOpener r;
    r.Begin(0);
    in.now = 50;
    in.screensUp = -1;
    Check("opener: not read: START alone", r.Update(in).event == ms::OpenerEvent::NotRead && !r.Busy());

    // Every tab and still no map: it gives up after kMaxSteps.
    ms::MapOpener g;
    g.Begin(0);
    in.screensUp = 2;
    in.now = 10;
    g.Update(in);  // the menu up
    int lbs = 0;
    ms::OpenerEvent last = ms::OpenerEvent::None;
    for (uint64_t t = 10; t < 10000 && g.Busy(); t += 10) {
        in.now = t;
        out = g.Update(in);
        lbs += out.pressLb ? 1 : 0;
        last = out.event;
    }
    Check("opener: kMaxSteps LB at most", lbs == ms::kMaxSteps);
    Check("opener: then gives up", last == ms::OpenerEvent::GaveUp);

    // The player closes the menu in the middle.
    ms::MapOpener c;
    c.Begin(0);
    in.now = 100;
    in.screensUp = 2;
    c.Update(in);
    in.now = 100 + ms::kSettleMs;
    c.Update(in);  // LB
    in.screensUp = 0;
    in.now += 10;
    Check("opener: the menu went", c.Update(in).event == ms::OpenerEvent::MenuGone && !c.Busy());

    // Let go before the menu came: B once it comes.
    ms::MapOpener l;
    l.Begin(0);
    in.now = 100;
    in.screensUp = 0;
    l.Update(in);
    Check("opener: let go early: nothing yet", l.LetGo(200, 0, true) == ms::MapPress::None && l.Busy());
    Check("opener: closing is not walking (the Gear tab is the inventory's again)", !l.Walking());
    in.now = 300;
    Check("opener: still no menu: no B", !l.Update(in).pressB);
    in.now = 400;
    in.screensUp = 2;
    out = l.Update(in);
    Check("opener: the menu came: B", out.pressB && out.event == ms::OpenerEvent::ClosedLate && !l.Busy());
    // Let go early and it never came.
    ms::MapOpener v;
    v.Begin(0);
    v.LetGo(100, 0, true);
    in.screensUp = 0;
    in.now = 100 + ms::kMenuWaitMs;
    out = v.Update(in);
    Check("opener: let go early, never came: no B", !out.pressB && out.event == ms::OpenerEvent::NoMenu && !v.Busy());
    // Let go with the map up: B now.
    ms::MapOpener u;
    u.Begin(0);
    in.now = 100;
    in.screensUp = 2;
    u.Update(in);
    Check("opener: let go in the menu: B", u.LetGo(500, 2, true) == ms::MapPress::B && !u.Busy());
    // Let go with nothing opened by the take (a screen was up already): as OnLetGo.
    ms::MapOpener w;
    Check("opener: let go, the take opened nothing, menu up: B", w.LetGo(0, 1, false) == ms::MapPress::B);
    Check("opener: let go, nothing up: nothing", w.LetGo(0, 0, false) == ms::MapPress::None && !w.Busy());
}

namespace fg = tsv::focusgrip;

// A head at 1.6 m, looking down -Z (OpenXR's forward), no turn.
const float kHead[3] = {0.0f, 1.6f, 0.0f};
const float kStraight[4] = {0.0f, 0.0f, 0.0f, 1.0f};

// The grip `x` right, `y` up and `z` back of the eyes (cm), with the head straight.
fg::Zone At(float x, float y, float z, const float* q = kStraight) {
    const float grip[3] = {kHead[0] + x / 100.0f, kHead[1] + y / 100.0f, kHead[2] + z / 100.0f};
    return fg::Measure(kHead, q, grip);
}

void TestFocusZones() {
    const fg::Zone left = At(-13.0f, -3.0f, 7.0f);
    Check("focus zone: a hand cupped at the left ear", left.in() && left.ear == 0 && left.cm < 7.0f);
    const fg::Zone right = At(13.0f, -3.0f, 8.0f);
    Check("focus zone: a hand cupped at the right ear", right.in() && right.ear == 1);
    Check("focus zone: out, up, back from the ear", Near(left.out, 5.5f) && Near(left.up, 1.0f) && Near(left.back, -2.0f));
    Check("focus zone: at the temple", At(11.0f, 1.0f, 3.0f).in());
    Check("focus zone: in front of the face", At(3.0f, -2.0f, 0.0f).where == fg::Where::Middle);
    Check("focus zone: the visor is not an ear", !At(0.0f, 0.0f, -8.0f).in());
    Check("focus zone: at arm's length to the side", At(35.0f, -4.0f, 9.0f).where == fg::Where::Far);
    Check("focus zone: under the ear (the neck and the shoulder)", At(-10.0f, -16.0f, 5.0f).where == fg::Where::Low);
    Check("focus zone: over the head", At(-8.0f, 8.0f, 5.0f).where == fg::Where::High);
    // The spots reached over the shoulders, put in the head's frame with the eyes 55 cm over the
    // chest joint and 8 cm in front of it (the bubble's 37 to 41 cm from the neck base, the neck
    // 15 over the chest joint): forward f, left l, up u of the chest is x -l, y u - 55, z -f + 8.
    const auto chest = [](float f, float l, float u) { return At(-l, u - 55.0f, -f + 8.0f); };
    // The back slot (BackSlot.h kSpot, behind the right shoulder): far from the right ear.
    Check("focus zone: the back slot is not the right ear", !chest(-12.0f, -15.0f, 28.0f).in());
    // A reach over the left shoulder for the bow, behind the head: not the ear.
    const fg::Zone bowReach = chest(-10.0f, 13.0f, 54.0f);
    Check("focus zone: reaching back over the left shoulder (the bow): behind the ear",
          bowReach.where == fg::Where::Behind);
    // The shoulder quiver (BowGrips.h kShoulderQuiver) and the top of the shoulders: low and far.
    Check("focus zone: the shoulder quiver is not the right ear", !chest(-3.0f, -16.0f, 18.0f).in());
    Check("focus zone: the top of the left shoulder", !chest(0.0f, 18.0f, 30.0f).in());
    // The bow's own spot (BowGrips.h kBowSpot) is at the left side of the head: it IS at the left
    // ear's edge, so the bow decides first (FocusGrip.h): a left grip it took is busy.
    const fg::Zone bowSpot = chest(-5.0f, 15.0f, 48.0f);
    Check("focus zone: the bow's spot at the left ear (the bow decides first)", bowSpot.ear == 0 && bowSpot.cm < fg::kReachCm);
    // The head turned 90 degrees to the left (about +Y): the right ear is toward -Z now.
    const float s = std::sqrt(0.5f);
    const float turned[4] = {0.0f, s, 0.0f, s};
    const fg::Zone t = At(0.0f, -3.0f, -13.0f, turned);
    Check("focus zone: the right ear follows the head's turn", t.in() && t.ear == 1);
    Check("focus zone: the old right ear's place is behind the head now",
          At(16.0f, -3.0f, 0.0f, turned).where == fg::Where::Middle);
    // Tilted to the left by 30 degrees (about +Z, the right ear up): the ear moves with it.
    const float tilt[4] = {0.0f, 0.0f, std::sin(0.2618f), std::cos(0.2618f)};
    const float earX = 7.5f * std::cos(0.5236f) + 4.0f * std::sin(0.5236f);
    const float earY = 7.5f * std::sin(0.5236f) - 4.0f * std::cos(0.5236f);
    const fg::Zone tl = At(earX + 4.0f, earY + 1.0f, 8.0f, tilt);
    Check("focus zone: a tilted head's right ear", tl.in() && tl.ear == 1);
    // Not known.
    const float zero[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    Check("focus zone: no head turn known", At(13.0f, -3.0f, 8.0f, zero).where == fg::Where::Unknown);
}

void TestFocusGrip() {
    fg::Grip g;
    fg::Input in;
    in.inPlay = true;
    in.zone[1] = At(13.0f, -3.0f, 8.0f);     // the right hand cupped at the right ear
    in.zone[0] = At(-35.0f, -40.0f, -10.0f);  // the left hand down at the side
    in.now = 1000;
    fg::Output o = g.Update(in);
    Check("focus grip: open hands: nothing", o.start < 0 && o.hand < 0);
    in.grip[1] = true;
    in.now = 1010;
    o = g.Update(in);
    Check("focus grip: the right grip closes at the right ear: start", o.start == 1 && o.hand == 1 && o.keep[1]);
    in.now = 1500;
    o = g.Update(in);
    Check("focus grip: held: no second start, kept", o.start < 0 && o.hand == 1 && o.keep[1] && !o.keep[0]);
    // The left hand closing at its ear meanwhile: one focus only.
    in.zone[0] = At(-13.0f, -3.0f, 7.0f);
    in.grip[0] = true;
    in.now = 1600;
    o = g.Update(in);
    Check("focus grip: one focus at a time", o.start < 0 && o.hand == 1 && !o.keep[0]);
    in.grip[1] = false;
    in.now = 3010;
    o = g.Update(in);
    Check("focus grip: let go: the end, after 2 s", o.end == 1 && o.heldMs == 2000 && o.hand < 0 && !o.keep[1]);
    in.now = 3020;
    o = g.Update(in);
    Check("focus grip: the left grip already closed starts nothing", o.start < 0 && o.hand < 0);
    in.grip[0] = false;
    g.Update(in);
    // The owner, 2026-12-16 ~15:45: the right ear only, for now: the left ear refuses.
    in.grip[0] = true;
    in.now = 3500;
    o = g.Update(in);
    Check("focus grip: the left ear: refused, the right ear only", fg::kRightEarOnly ? (o.start < 0 && o.refused == 0 &&
                                                                                       o.why == fg::Refusal::LeftEar)
                                                                                    : o.start == 0);
    in.grip[0] = false;
    g.Update(in);

    // A grip closed elsewhere and brought to the ear: nothing.
    fg::Grip h;
    fg::Input m;
    m.inPlay = true;
    m.grip[1] = true;
    m.zone[1] = At(35.0f, -40.0f, -10.0f);
    h.Update(m);
    m.zone[1] = At(13.0f, -3.0f, 8.0f);
    Check("focus grip: a grip brought closed to the ear: nothing", h.Update(m).start < 0);

    // Busy, not in play, off.
    fg::Grip b;
    fg::Input n;
    n.inPlay = true;
    n.zone[1] = At(13.0f, -3.0f, 8.0f);
    n.busy[1] = true;
    b.Update(n);
    n.grip[1] = true;
    o = b.Update(n);
    Check("focus grip: a busy hand is refused", o.start < 0 && o.refused == 1 && o.why == fg::Refusal::Busy);
    fg::Grip p;
    n.busy[1] = false;
    n.inPlay = false;
    n.grip[1] = false;
    p.Update(n);
    n.grip[1] = true;
    o = p.Update(n);
    Check("focus grip: not in play is refused", o.start < 0 && o.refused == 1 && o.why == fg::Refusal::NotInPlay);
    fg::Grip q;
    n.inPlay = true;
    n.on = false;
    n.grip[1] = false;
    q.Update(n);
    n.grip[1] = true;
    o = q.Update(n);
    Check("focus grip: off: nothing, nothing refused", o.start < 0 && o.refused < 0);
    // Turned off while held: it ends.
    fg::Grip r;
    n.on = true;
    n.grip[1] = false;
    r.Update(n);
    n.grip[1] = true;
    n.now = 100;
    Check("focus grip: the right grip at the right ear", r.Update(n).start == 1);
    n.on = false;
    n.now = 400;
    o = r.Update(n);
    Check("focus grip: turned off while held: the end", o.end == 1 && o.heldMs == 300);
    // A grip outside the zone (behind the ear, toward the bow): nothing at all.
    fg::Grip s;
    fg::Input k;
    k.inPlay = true;
    k.zone[0] = At(-15.0f, -2.0f, 17.0f);
    s.Update(k);
    k.grip[0] = true;
    o = s.Update(k);
    Check("focus grip: behind the ear: no start, no refusal", o.start < 0 && o.refused < 0);

    // The end's tap.
    Check("focus end: tap in play", fg::TapsAtEnd(ms::FocusEnd::Tap, 0));
    Check("focus end: tap, screens not read", fg::TapsAtEnd(ms::FocusEnd::Tap, -1));
    Check("focus end: no tap in a menu", !fg::TapsAtEnd(ms::FocusEnd::Tap, 1));
    Check("focus end: release never taps", !fg::TapsAtEnd(ms::FocusEnd::Release, 0));
}

int main() {
    TestParse();
    TestPlace();
    TestGrab();
    TestPresses();
    TestOpener();
    TestFocusZones();
    TestFocusGrip();
    TestRest();
    TestRestOnStick();
    TestHip();
    TestMesh();
    std::printf("map_scroll_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
