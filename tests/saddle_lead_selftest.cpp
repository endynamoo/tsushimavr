// Offline checks for room scale in the saddle (SaddleLead.h): the box's numbers in
// room_scale.txt, the mount and dismount edges, the settle time, the excess past the box and
// the zero. Run: build\bin\saddle_lead_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/SaddleLead.h"

using namespace tsv::saddlelead;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failures += ok ? 0 : 1;
}

bool Near(float a, float b, float tol = 1e-3f) { return std::fabs(a - b) <= tol; }

void TestParse() {
    Axes a = ParseAxes("");
    Check("parse: defaults 15 10 12", a.forward == 15.0f && a.back == 10.0f && a.side == 12.0f);
    a = ParseAxes("strict\nlead 12\nsaddle 20 8 14\r\n");
    Check("parse: the saddle line", a.forward == 20.0f && a.back == 8.0f && a.side == 14.0f);
    a = ParseAxes("SADDLE: 18");
    Check("parse: only forward", a.forward == 18.0f && a.back == 10.0f && a.side == 12.0f);
    a = ParseAxes("saddle 100 1 nan");
    Check("parse: clamped", a.forward == 40.0f && a.back == 4.0f && a.side == 12.0f);
    a = ParseAxes("# saddle 30 30 30\nsaddle");
    Check("parse: a comment and a bare word change nothing", a.forward == 15.0f && a.side == 12.0f);
    const tsv::roomfollow::Settings room = tsv::roomfollow::Parse("lead 14\nsaddle 20 8 14\n");
    Check("parse: the room's own reader ignores the line", room.strict && Near(room.lead, 14.0f));
}

void TestRide() {
    Ride r;
    Check("ride: the first state is no edge", r.Update(1, 100) == Edge::None && r.riding());
    Check("ride: settled after 1 s", !r.Settled(1099) && r.Settled(1100));
    Check("ride: unknown is kept", r.Update(-1, 1200) == Edge::None && r.riding());
    Check("ride: dismount", r.Update(0, 2000) == Edge::Dismounted && !r.riding() && !r.Settled(9000));
    Check("ride: on foot stays", r.Update(0, 2100) == Edge::None);
    Check("ride: mount", r.Update(1, 3000) == Edge::Mounted && !r.Settled(3500) && r.Settled(4000));
    Check("ride: an unknown during the ride does not restart it",
          r.Update(-1, 3200) == Edge::None && r.Update(1, 3300) == Edge::None && r.Settled(4000));
    Ride foot;
    Check("ride: first seen on foot", foot.Update(0, 0) == Edge::None && !foot.Settled(5000));
    Check("ride: names", std::string(EdgeName(Edge::Mounted)) == "he got on the horse" &&
                             std::string(EdgeName(Edge::Dismounted)) == "he got off");
}

void TestExcess() {
    const Axes box;
    float out[2];
    const float inside[2] = {10.0f, 5.0f};
    Check("box: inside, nothing", !Excess(inside, 0.0f, box, out) && out[0] == 0.0f && out[1] == 0.0f);
    const float ahead[2] = {25.0f, 0.0f};
    Check("box: ahead, onto 15 cm", Excess(ahead, 0.0f, box, out) && Near(out[0], 10.0f) && Near(out[1], 0.0f));
    const float back[2] = {-16.0f, 0.0f};
    Check("box: behind, onto 10 cm", Excess(back, 0.0f, box, out) && Near(out[0], -6.0f));
    const float side[2] = {0.0f, 20.0f};
    Check("box: to the side, onto 12 cm", Excess(side, 0.0f, box, out) && Near(out[1], 8.0f));
    // The horse heads +Y (90 degrees): a lean along +Y is ahead.
    const float north[2] = {0.0f, 25.0f};
    Check("box: in his heading", Excess(north, 1.5707964f, box, out) && Near(out[1], 10.0f) &&
                                     Near(out[0], 0.0f));
    const float nan[2] = {NAN, 0.0f};
    Check("box: NaN is nothing", !Excess(nan, 0.0f, box, out) && out[0] == 0.0f);
    const float jump[2] = {300.0f, 0.0f};
    Check("box: a jump is kept", !Excess(jump, 0.0f, box, out) && out[0] == 0.0f);
    // After the drop the lead is on the box's edge: no more excess.
    const float onEdge[2] = {ahead[0] - 10.0f, 0.0f};
    Check("box: dropped once, then still", !Excess(onEdge, 0.0f, box, out));
}

void TestZero() {
    float out[2];
    const float lead[2] = {12.0f, -7.0f};
    Check("zero: all of the lead", Zero(lead, out) && out[0] == 12.0f && out[1] == -7.0f);
    const float none[2] = {0.0f, 0.0f};
    Check("zero: nothing to drop", !Zero(none, out));
    const float nan[2] = {NAN, 1.0f};
    Check("zero: NaN", !Zero(nan, out) && out[0] == 0.0f && out[1] == 0.0f);
    const float jump[2] = {0.0f, 250.0f};
    Check("zero: a jump is kept", !Zero(jump, out));
}

}  // namespace

int main() {
    {
        using tsv::saddlelead::ParseAxes;
        Check("saddle_eye: 8 cm by default, its word, held in range, the box kept", ParseAxes("").eyeBack == 8.0f && ParseAxes("saddle_eye 12").eyeBack == 12.0f &&
              ParseAxes("saddle_eye 90").eyeBack == 30.0f && ParseAxes("saddle_eye 0").eyeBack == 0.0f && ParseAxes("saddle_eye 12").forward == 15.0f);
    }
    TestParse();
    TestRide();
    TestExcess();
    TestZero();
    std::printf("saddle_lead: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
