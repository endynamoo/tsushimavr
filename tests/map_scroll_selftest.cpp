// Offline checks for map_scroll.txt (src/game/MapScroll.h): the file's words, the scroll's place
// on the right forearm mirrored from the kunai's on the left, the left grip's take and let-go and
// what each presses for the map, and the thumb rest at the quiver (only the thumb; any press
// cancels it until the thumb is lifted). Also its mesh (render/GadgetMeshData.h kScroll).

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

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
    Check("parse: empty file is the forearm", ms::Parse(true, "").mode == ms::Mode::Forearm);
    Check("parse: forearm", ms::Parse(true, "forearm\n").mode == ms::Mode::Forearm);
    Check("parse: quiver", ms::Parse(true, "  Quiver\r\n").mode == ms::Mode::Quiver);
    Check("parse: off", ms::Parse(true, "off\n").mode == ms::Mode::Off);
    Check("parse: a comment only", ms::Parse(true, "# note\n").mode == ms::Mode::Forearm);
    Check("parse: unknown is the forearm", ms::Parse(true, "banana").mode == ms::Mode::Forearm);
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
    const float end[3] = {pose.at[0] - 6.0f, pose.at[1], pose.at[2] + 2.0f};
    Check("reach: along it", Near(ms::GripDistance(pose, end), 2.0f));
    const float past[3] = {pose.at[0] + 10.0f, pose.at[1], pose.at[2]};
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
    Check("map: taken in play opens it", ms::OnTake(0) == ms::MapPress::Back);
    Check("map: taken, screens not read: opens it", ms::OnTake(-1) == ms::MapPress::Back);
    Check("map: taken with a screen up: nothing", ms::OnTake(1) == ms::MapPress::None);
    Check("map: let go with it up: B", ms::OnLetGo(1, true) == ms::MapPress::B);
    Check("map: let go, closed already: nothing", ms::OnLetGo(0, true) == ms::MapPress::None);
    Check("map: let go, not read, opened: B", ms::OnLetGo(-1, true) == ms::MapPress::B);
    Check("map: let go, not read, not opened: nothing (B is the crouch)",
          ms::OnLetGo(-1, false) == ms::MapPress::None);
    Check("rest: opens", ms::OnRest(0) == ms::MapPress::Back);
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
    Check("mesh: about 17 cm long, centred", Near(lo, -8.4f, 0.01f) && Near(hi, 8.4f, 0.01f));
    Check("mesh: about 4 cm across", wide > 1.6f && wide < 2.1f);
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

int main() {
    TestParse();
    TestPlace();
    TestGrab();
    TestPresses();
    TestRest();
    TestRestOnStick();
    TestMesh();
    std::printf("map_scroll_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
