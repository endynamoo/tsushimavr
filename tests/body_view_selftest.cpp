// Offline checks for other people's bodies against the view (src/game/BodyView.h, 2026-12-10):
// 1. head_view.txt's bodies words, and the head view's parser skipping them.
// 2. The capsule: the distance to a segment, inside and outside, the way out.
// 3. One person: the torso and the head, which piece is nearest and which are near.
// 4. The push: none far off, the margin's worth near, out of two bodies, limited.
// 5. The ease: quick in, slow out, no snap, the same image twice.
// 6. The hide: by mode, in a pair move and in free play, and its edge.

#include <cmath>
#include <cstdio>

#include "game/BodyView.h"
#include "game/Headwear.h"

using namespace tsv::bodyview;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}

bool Close(float a, float b, float tolerance = 0.05f) {
    return std::fabs(a - b) <= tolerance;
}

// A man standing at (x, y) on the ground: hips 100 cm up, neck 150, head joint 160.
Joints Man(float x, float y) {
    Joints j;
    j.hips[0] = x; j.hips[1] = y; j.hips[2] = 100.0f;
    j.neck[0] = x; j.neck[1] = y; j.neck[2] = 150.0f;
    j.head[0] = x; j.head[1] = y; j.head[2] = 160.0f;
    j.headKnown = true;
    return j;
}

void Words() {
    Settings d = Parse("");
    Check("default both", d.mode == Mode::Both && d.pushes() && d.hides());
    Check("default margin", d.marginCm == kDefaultMarginCm && d.hideCm == kDefaultHideCm &&
                                d.mostPushCm == kDefaultMostPushCm);
    Check("default pair push", d.pairPushCm == kDefaultPairPushCm && d.pairPushCm > 0.0f &&
                                   d.pairPushCm < d.mostPushCm && d.hideCm > 16.5f);
    Check("pair push word", Parse("body_pair_push 0").pairPushCm == 0.0f &&
                                Parse("body_pair_push 18").pairPushCm == 18.0f &&
                                Parse("body_pair_push 41").pairPushCm == kDefaultPairPushCm &&
                                IsWord("body_pair_push"));
    int bad = 0;
    Settings s = Parse("on\nbodies push\nbody_margin 8 # comment\nbody_hide 20\nbody_push_most 30",
                       &bad);
    Check("push words", s.mode == Mode::Push && s.marginCm == 8.0f && s.hideCm == 20.0f &&
                            s.mostPushCm == 30.0f && bad == 0);
    Check("push only", s.pushes() && !s.hides());
    Check("hide", Parse("bodies hide").mode == Mode::Hide);
    Check("off", Parse("BODIES OFF").mode == Mode::Off && !Parse("bodies off").pushes());
    Check("on means both", Parse("bodies on").mode == Mode::Both);
    s = Parse("bodies sideways body_margin 99 body_hide x", &bad);
    Check("bad values keep the defaults", s.mode == Mode::Both && s.marginCm == kDefaultMarginCm &&
                                              s.hideCm == kDefaultHideCm && bad == 3);
    Check("a comment hides the word", Parse("# bodies off").mode == Mode::Both);
    Check("IsWord", IsWord("bodies") && IsWord("body_margin") && !IsWord("radius"));
    // The head view's own parser skips them, values included ("off" here is the bodies').
    const tsv::headwear::HeadView hv =
        tsv::headwear::ParseHeadView(
            "on\nbodies off\nbody_margin 8\nbody_hide 20\nbody_push_most 30\nbody_pair_push 5\n");
    Check("head view skips the bodies words", hv.on && hv.unknown == 0);
    Check("head view still reads its own", !tsv::headwear::ParseHeadView("off bodies both").on);
}

void Capsule() {
    const float a[3] = {0, 0, 0}, b[3] = {0, 0, 100};
    const float fb[3] = {-1, 0, 0};
    float out[3], t = 0.0f;
    const float eye[3] = {30, 0, 50};
    Check("outside", Close(CapsuleSurface(eye, a, b, 10.0f, fb, out, &t), 20.0f));
    Check("way out", Close(out[0], 1.0f) && Close(out[1], 0.0f) && Close(out[2], 0.0f) && Close(t, 0.5f));
    const float in[3] = {0, 5, 20};
    Check("inside is negative", Close(CapsuleSurface(in, a, b, 10.0f, fb, out, &t), -5.0f));
    Check("inside's way out", Close(out[1], 1.0f));
    const float above[3] = {0, 0, 130};
    Check("past the end, round", Close(CapsuleSurface(above, a, b, 10.0f, fb, out, &t), 20.0f) &&
                                     Close(out[2], 1.0f) && Close(t, 1.0f));
    const float axis[3] = {0, 0, 40};
    Check("on the axis: the fallback", Close(CapsuleSurface(axis, a, b, 10.0f, fb, out, &t), -10.0f) &&
                                           Close(out[0], -1.0f));
    const float same[3] = {5, 5, 5};
    float c[3];
    ClosestOnSegment(same, a, a, c, &t);
    Check("a point segment", Close(c[0], 0.0f) && Close(t, 0.0f));
}

void Person() {
    const Joints man = Man(0, 0);
    const float back[3] = {-1, 0, 0};
    const float chest[3] = {-25, 0, 140};
    Near n = Measure(chest, man, back, 15.0f);
    Check("chest valid", n.valid && n.piece == Piece::Chest);
    Check("chest distance", Close(n.surface, 25.0f - kTorsoRadiusCm));
    Check("chest near, not head", n.chest && !n.head);
    const float face[3] = {-15, 0, 170};
    n = Measure(face, man, back, 15.0f);
    Check("head nearest", n.piece == Piece::Head && Close(n.surface, 15.0f - kHeadRadiusCm));
    Check("head and chest near", n.head && n.chest);
    const float belly[3] = {-20, 0, 102};
    n = Measure(belly, man, back, 10.0f);
    Check("hips", n.piece == Piece::Hips && n.hips && !n.head);
    const float far[3] = {-300, 0, 150};
    n = Measure(far, man, back, 15.0f);
    Check("far: nothing near", n.valid && !n.hips && !n.chest && !n.head && n.surface > 200.0f);
    Joints noHead = man;
    noHead.headKnown = false;
    n = Measure(face, noHead, back, 15.0f);
    Check("no head joint: the torso only", n.piece != Piece::Head && !n.head);
    Joints broken = man;
    broken.neck[2] = NAN;
    Check("a broken joint is not a body", !Measure(chest, broken, back, 15.0f).valid);
    char name[8];
    std::snprintf(name, sizeof(name), "%s", PieceName(Piece::Head));
    Check("piece names", PieceName(Piece::Chest)[0] == 'h' && name[0] == 'h');
}

void Push() {
    const float back[3] = {-1, 0, 0};
    Near bodies[2];
    float goal[3];
    bool capped = true;
    const float far[3] = {-60, 0, 150};
    bodies[0] = Measure(far, Man(0, 0), back, 15.0f);
    Check("far: no push", PushGoal(bodies, 1, 12.0f, 25.0f, goal, &capped) == 0.0f && !capped &&
                              goal[0] == 0.0f);
    const float close[3] = {-20, 0, 140};  // 5 cm from his chest
    bodies[0] = Measure(close, Man(0, 0), back, 15.0f);
    const float size = PushGoal(bodies, 1, 12.0f, 25.0f, goal, &capped);
    Check("close: the margin's worth", Close(size, 7.0f) && Close(goal[0], -7.0f) && !capped);
    Check("no margin: no push", PushGoal(bodies, 1, 0.0f, 25.0f, goal, &capped) == 0.0f);
    // Between two men facing each other 50 cm apart: their pushes cancel across, nothing goes up.
    const float between[3] = {25, 0, 140};
    bodies[0] = Measure(between, Man(0, 0), back, 15.0f);
    bodies[1] = Measure(between, Man(50, 0), back, 15.0f);
    PushGoal(bodies, 2, 12.0f, 25.0f, goal, &capped);
    Check("between two: cancelled", Close(goal[0], 0.0f) && Close(goal[2], 0.0f));
    // Deep inside: limited, and said so.
    const float inside[3] = {-1, 0, 125};
    bodies[0] = Measure(inside, Man(0, 0), back, 15.0f);
    const float deep = PushGoal(bodies, 1, 12.0f, 25.0f, goal, &capped);
    Check("inside: capped", deep > 25.0f && capped &&
                                Close(std::sqrt(goal[0] * goal[0] + goal[1] * goal[1] + goal[2] * goal[2]), 25.0f));
    Check("inside: out the near side", goal[0] < 0.0f);
    Near invalid;
    Check("an invalid body pushes nothing", PushGoal(&invalid, 1, 12.0f, 25.0f, goal, &capped) == 0.0f);
}

void Ease() {
    PushEase e;
    const float goal[3] = {-10, 0, 0}, zero[3] = {0, 0, 0};
    e.Update(zero, 0.011f);  // the first image takes its goal
    const float* v = e.Update(goal, 0.011f);
    const float firstIn = -v[0];
    Check("in: partway, no snap", v[0] < -1.0f && v[0] > -10.0f);
    for (int i = 0; i < 30; ++i) v = e.Update(goal, 0.011f);
    Check("in: there within a third of a second", Close(v[0], -10.0f, 0.1f));
    v = e.Update(zero, 0.011f);
    const float firstOut = v[0] - (-10.0f);
    Check("out: slower than in", firstOut > 0.0f && firstOut < firstIn);
    Check("out: a small step", v[0] < -9.0f);
    const float before = v[0];
    v = e.Update(zero, 0.0f);
    Check("the other eye: the same", v[0] == before);
    for (int i = 0; i < 200; ++i) v = e.Update(zero, 0.011f);
    Check("out: gone in time", Close(v[0], 0.0f, 0.01f));
    PushEase f, g;
    f.Update(zero, 0.011f);
    g.Update(zero, 0.011f);
    const float* fv = f.Update(goal, 0.011f);
    const float* gv = g.Update(goal, 0.011f, kPairEaseInS);
    Check("pair: eased in slower", gv[0] < 0.0f && gv[0] > fv[0]);
    e.Update(goal, 1.0f);
    Check("a long gap takes the goal", Close(e.value()[0], -10.0f));
    e.Reset();
    Check("reset", e.value()[0] == 0.0f);
}

void Hides() {
    Settings both;
    Check("pair: near hides", Hide(both, true, 10.0f, 10.0f, false) == HideWhy::PairMove);
    Check("pair: a face 20 cm out hides (the 2026-12-11 reach)",
          Hide(both, true, 20.0f, 20.0f, false) == HideWhy::PairMove);
    Check("pair: far shows", Hide(both, true, 30.0f, 30.0f, false) == HideWhy::None);
    Check("pair: hidden is held to the move's end",
          Hide(both, true, 50.0f, 50.0f, true) == HideWhy::PairMove &&
              Hide(both, true, 50.0f, 50.0f, false) == HideWhy::None);
    Check("pair: held only so far",
          Hide(both, true, kDefaultHideCm + kPairHoldCm + 1.0f, 99.0f, true) == HideWhy::None);
    Check("pair over: the free-play rule shows him",
          Hide(both, false, 20.0f, 20.0f, true) == HideWhy::None);
    Check("free: pushed out, shown", Hide(both, false, 5.0f, 12.0f, false) == HideWhy::None);
    Check("free: still inside, hidden", Hide(both, false, -20.0f, -5.0f, false) == HideWhy::PushShort);
    Check("free: its edge", Hide(both, false, -5.0f, 1.0f, true) == HideWhy::PushShort &&
                                Hide(both, false, -5.0f, 4.0f, true) == HideWhy::None);
    Settings push;
    push.mode = Mode::Push;
    Check("push: never hides", Hide(push, true, -10.0f, -10.0f, false) == HideWhy::None);
    Settings hide;
    hide.mode = Mode::Hide;
    Check("hide: in free play too", Hide(hide, false, 10.0f, 10.0f, false) == HideWhy::HideOnly);
    Settings off;
    off.mode = Mode::Off;
    Check("off: never", Hide(off, true, -10.0f, -10.0f, true) == HideWhy::None);
    Check("why names", HideWhyName(HideWhy::PairMove)[0] == 'p');
    Check("mode names", ModeName(Mode::Both)[0] == 'b' && ModeName(Mode::Off)[1] == 'f');
}

}  // namespace

int main() {
    Words();
    Capsule();
    Person();
    Push();
    Ease();
    Hides();
    std::printf("body_view_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
