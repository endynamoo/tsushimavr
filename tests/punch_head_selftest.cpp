// Offline checks for where a punch met him (src/game/PunchHead.h, hand_to_hand.txt head_joint,
// head_reach, head_at): his neck joint first, else the height line, and the height handed on to
// the rest of the hit pipeline. The heights are the live test's (2026-12-10, 14:10 to 14:12).
//
//   build\bin\punch_head_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/HeadKnock.h"
#include "game/HeadLaunch.h"
#include "game/PunchHead.h"
#include "game/Unarmed.h"

using namespace tsv;
namespace ph = tsv::punchhead;
using damage::Part;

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

bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

// His feet at the origin, his neck joint 150 cm up (a short enemy).
const float kNeck[3] = {0.0f, 0.0f, 150.0f};
const float kNone[3] = {NAN, NAN, NAN};

ph::Where At(const ph::Settings& s, float x, float y, float z, bool neckKnown = true) {
    const float at[3] = {x, y, z};
    return ph::Decide(s, z, at, neckKnown ? kNeck : kNone, neckKnown);
}

void TestJoint() {
    const ph::Settings s;
    Check("defaults: by joint, 18 cm, else from 140", s.joint && Near(s.reach, 18.0f) && Near(s.at, 140.0f));
    const ph::Where jaw = At(s, 10.0f, 0.0f, 155.0f);
    Check("a fist on his jaw, 11 cm from the neck joint, is the HEAD",
          jaw.part == Part::Head && jaw.rule == ph::Rule::Joint && Near(jaw.distance, std::sqrt(125.0f)));
    Check("at 138 cm, 12 cm under his neck joint: the head (the live test's misses)",
          At(s, 0.0f, 0.0f, 138.0f).part == Part::Head);
    Check("the top of his skull, 22 cm above the joint: the head", At(s, 5.0f, 0.0f, 172.0f).part == Part::Head);
    Check("above the joint but far on the flat (a raised arm): not the head",
          At(s, 40.0f, 0.0f, 160.0f).part == Part::Body);
    Check("his chest, 25 cm under the joint: the body", At(s, 8.0f, 0.0f, 125.0f).part == Part::Body);
    Check("his shoulder, 22 cm to the side: the body", At(s, 0.0f, 22.0f, 145.0f).part == Part::Body);
    Check("the legs stay the legs", At(s, 0.0f, 0.0f, 60.0f).part == Part::Legs);
    ph::Settings wide = s;
    wide.reach = 30.0f;
    Check("head_reach 30 takes the shoulder", At(wide, 0.0f, 22.0f, 145.0f).part == Part::Head);
}

void TestHeight() {
    const ph::Settings s;
    const ph::Where w = At(s, 0.0f, 0.0f, 147.0f, false);
    Check("no joint: 147 cm is the head (from 140)", w.part == Part::Head && w.rule == ph::Rule::Height);
    Check("no joint: 129 cm is the body", At(s, 0.0f, 0.0f, 129.0f, false).part == Part::Body);
    Check("no joint: 60 cm the legs", At(s, 0.0f, 0.0f, 60.0f, false).part == Part::Legs);
    const float at[3] = {0.0f, 0.0f, 150.0f};
    Check("no height: the body", ph::Decide(s, NAN, at, kNone, false).part == Part::Body);
    ph::Settings off = s;
    off.joint = false;
    const ph::Where o = At(off, 0.0f, 0.0f, 138.0f);
    Check("head_joint off: the height line even with the joint", o.rule == ph::Rule::Height && o.part == Part::Body);
    const float bad[3] = {NAN, 0.0f, 150.0f};
    Check("an unreadable neck falls back to the height",
          ph::Decide(s, 145.0f, at, bad, true).rule == ph::Rule::Height);
}

void TestPipeline() {
    Check("a head at 138 cm reads as the head downstream",
          damage::PartAt(ph::PipelineHeight(Part::Head, 138.0f)) == Part::Head);
    Check("a head at 172 cm keeps its height", Near(ph::PipelineHeight(Part::Head, 172.0f), 172.0f));
    Check("a body hit met at 165 cm (beside his head) reads as the body",
          damage::PartAt(ph::PipelineHeight(Part::Body, 165.0f)) == Part::Body);
    Check("the body keeps its height", Near(ph::PipelineHeight(Part::Body, 120.0f), 120.0f));
    Check("the legs read as the legs", damage::PartAt(ph::PipelineHeight(Part::Legs, NAN)) == Part::Legs);
    Check("an unknown body height reads as the body", damage::PartAt(ph::PipelineHeight(Part::Body, NAN)) == Part::Body);
    // Downstream: the head knock-down and the launch see the head.
    const unarmed::Config c = unarmed::Parse(true, "");
    const float h = ph::PipelineHeight(Part::Head, 138.0f);
    Check("the head knock-down sees it",
          headknock::Decide(c.head, h, 400.0f, eliteboss::Rank::Normal, false, false) == headknock::Result::Knock);
    headlaunch::Punch p;
    p.speed = 900.0f;
    p.height = h;
    Check("the head launch sees it", headlaunch::Decide(c.headLaunch, p) == headlaunch::Result::Launch);
}

void TestParse() {
    const unarmed::Config plain = unarmed::Parse(true, "damage 0.65\nwear 0.2");
    Check("parse: defaults", plain.headPart.joint && Near(plain.headPart.reach, 18.0f) && Near(plain.headPart.at, 140.0f));
    const unarmed::Config c = unarmed::Parse(true, "head_at 150 head_reach 25 head_joint off");
    Check("parse: head_at 150 head_reach 25 head_joint off (the file stays on)",
          c.on && !c.headPart.joint && Near(c.headPart.at, 150.0f) && Near(c.headPart.reach, 25.0f));
    Check("parse: head_joint on", unarmed::Parse(true, "head_joint off head_joint on").headPart.joint);
    Check("parse: out of range keeps the defaults",
          Near(unarmed::Parse(true, "head_at 90 head_reach 60").headPart.at, 140.0f) &&
              Near(unarmed::Parse(true, "head_at 90 head_reach 60").headPart.reach, 18.0f));
    Check("parse: the blade's lines are untouched", Near(damage::kHeadAbove, 160.0f));
}

}  // namespace

int main() {
    TestJoint();
    TestHeight();
    TestPipeline();
    TestParse();
    std::printf("punch_head_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
