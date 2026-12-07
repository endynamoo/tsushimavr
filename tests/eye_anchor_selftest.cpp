// Offline checks for the eye anchor: the camera's one resolver (src/game/EyeAnchor.h,
// docs/EYE-ANCHOR.md).
//
//   build\bin\eye_anchor_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/EyeAnchor.h"

using namespace tsv::eyeanchor;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        if (g_failures <= 30) {
            std::printf("FAIL %s value=%.5f\n", name, value);
        }
    }
}

const float kRoot[3] = {1000.0f, -500.0f, 20.0f};

Proposal At(Mode mode, float x, float y, float z, float weight = 1.0f) {
    const float offset[3] = {x, y, z};
    return Proposal::Make(mode, offset, weight);
}

// The blend: priority first, weights inside a priority, the rest to the next one down.
void TestBlend() {
    {
        Resolver r;
        Proposal list[] = {At(Mode::OnFoot, 0, 0, 160), At(Mode::Riding, 10, 0, 200)};
        float out[3];
        const Result res = r.Update(list, 2, kRoot, 0.0f, out);
        Check("blend: the higher priority wins", res.winner == Mode::Riding);
        Check("blend: all of it", std::fabs(res.share[static_cast<int>(Mode::Riding)] - 1.0f) < 1e-5f);
        Check("blend: the first image is on the target", std::fabs(out[2] - (kRoot[2] + 200.0f)) < 1e-3f, out[2]);
        Check("blend: both proposed", res.proposing == ((1u << int(Mode::OnFoot)) | (1u << int(Mode::Riding))));
    }
    {
        // A move at a weight of 0.3: 30 % its, 70 % on foot's.
        Resolver r;
        Proposal list[] = {At(Mode::OnFoot, 0, 0, 100), At(Mode::Move, 0, 0, 200, 0.3f)};
        float out[3];
        const Result res = r.Update(list, 2, kRoot, 0.0f, out);
        Check("blend: a weight leaves the rest to the next", std::fabs(res.target[2] - (kRoot[2] + 130.0f)) < 1e-3f, res.target[2]);
        Check("blend: the larger share wins", res.winner == Mode::OnFoot);
    }
    {
        // Two below 1 at the same priority share by weight; nothing else: scaled up to 1.
        float share[kModes];
        int winner = -1;
        Proposal a = At(Mode::OnFoot, 0, 0, 0, 0.2f);
        Proposal b = At(Mode::Climbing, 0, 0, 0, 0.2f);
        b.priority = a.priority;
        Proposal list[] = {a, b};
        Check("blend: something", Blend(list, 2, share, &winner));
        Check("blend: equal shares", std::fabs(share[int(Mode::OnFoot)] - 0.5f) < 1e-5f &&
                                         std::fabs(share[int(Mode::Climbing)] - 0.5f) < 1e-5f);
        Check("blend: a tie goes to the later mode", winner == int(Mode::Climbing));
    }
    {
        // Nothing proposes: no blend, the anchor stays.
        float share[kModes];
        int winner = 7;
        Proposal p = At(Mode::OnFoot, 0, 0, 0, 0.0f);
        Check("blend: a weight of 0 is not a proposal", !Blend(&p, 1, share, &winner) && winner == -1);
        Resolver r;
        float out[3] = {};
        const Result res = r.Update(&p, 1, kRoot, 0.016f, out);
        Check("blend: nothing valid", !res.valid && res.proposing == 0);
    }
    {
        // A cutscene outranks everything and is on its target at once.
        Resolver r;
        Proposal list[] = {At(Mode::OnFoot, 0, 0, 160), At(Mode::Move, 0, 0, 150),
                           At(Mode::Cutscene, 5, 5, 170)};
        float out[3];
        r.Update(list, 2, kRoot, 0.0f, out);
        const Result res = r.Update(list, 3, kRoot, 0.016f, out);
        Check("blend: the cutscene wins", res.winner == Mode::Cutscene);
        Check("blend: and has it at once", std::fabs(out[2] - (kRoot[2] + 170.0f)) < 1e-3f, out[2]);
        Check("blend: no auto-centre in a cutscene", !res.centre);
    }
    {
        // Priorities in the order of the design.
        const Mode order[] = {Mode::OnFoot, Mode::RoomStep, Mode::Crouch, Mode::Riding,
                              Mode::Climbing, Mode::Standoff, Mode::Move, Mode::Cutscene};
        for (int i = 1; i < 8; ++i) {
            Check("blend: priorities rise", Defaults(order[i]).priority > Defaults(order[i - 1]).priority);
        }
    }
}

// Follows his root at once (it moves him), the offset smoothed.
void TestRootAtOnce() {
    Resolver r;
    Proposal p = At(Mode::OnFoot, 0, 0, 160);
    float out[3];
    r.Update(&p, 1, kRoot, 0.0f, out);
    const float moved[3] = {kRoot[0] + 300.0f, kRoot[1], kRoot[2]};
    r.Update(&p, 1, moved, 0.011f, out);
    Check("root: a run moves the anchor with him at once", std::fabs(out[0] - moved[0]) < 1e-3f, out[0]);
    Resolver gap;
    gap.Update(&p, 1, kRoot, 0.0f, out);
    Proposal q = At(Mode::OnFoot, 0, 0, 100);
    const Result res = gap.Update(&q, 1, kRoot, 2.0f, out);
    Check("root: after a gap it starts again on the target", res.snapped && std::fabs(out[2] - (kRoot[2] + 100.0f)) < 1e-3f);
    // Seeded from the legacy view: no jump on the switch.
    Resolver seeded;
    const float legacy[3] = {kRoot[0] + 3.0f, kRoot[1], kRoot[2] + 150.0f};
    seeded.Seed(legacy, kRoot);
    seeded.Update(&p, 1, kRoot, 0.011f, out);
    Check("root: seeded, it goes on from there", std::fabs(out[2] - legacy[2]) < 2.0f && out[2] > legacy[2], out[2]);
}

// The game's crouch: the anchor follows his head down over about 0.25 s, without overshoot,
// and back up when he stands.
void TestCrouch() {
    const float dts[] = {1.0f / 60.0f, 1.0f / 90.0f, 1.0f / 144.0f, 1.0f / 30.0f};
    for (float dt : dts) {
        Resolver r;
        CrouchGate gate;
        float out[3];
        Proposal stand = At(Mode::OnFoot, 0, 0, 165);
        r.Update(&stand, 1, kRoot, 0.0f, out);
        for (int i = 0; i < 30; ++i) {
            r.Update(&stand, 1, kRoot, dt, out);
        }
        // The button: his head goes to 125 cm (a step; the game's own is slower).
        float lowest = 1e9f, previous = out[2];
        bool monotone = true;
        float at250 = 0.0f;
        int steps = static_cast<int>(1.0f / dt);
        for (int i = 0; i < steps; ++i) {
            Proposal list[] = {At(Mode::OnFoot, 0, 0, 125), At(Mode::Crouch, 0, 0, 125)};
            const bool active = gate.Update(true, dt);
            const Result res = r.Update(list, active ? 2 : 1, kRoot, dt, out);
            Check("crouch: the crouch wins", res.winner == Mode::Crouch);
            Check("crouch: auto-centre keeps running", res.centre);
            lowest = std::fmin(lowest, out[2]);
            monotone = monotone && out[2] <= previous + 1e-4f;
            previous = out[2];
            if (std::fabs((i + 1) * dt - 0.25f) < dt * 0.5f + 1e-6f || (at250 == 0.0f && (i + 1) * dt >= 0.25f)) {
                at250 = out[2] - kRoot[2];
            }
        }
        Check("crouch: never under his head (no overshoot)", lowest >= kRoot[2] + 125.0f - 1e-3f, lowest - kRoot[2]);
        Check("crouch: only down", monotone);
        Check("crouch: most of the way in 0.25 s", at250 < 125.0f + 40.0f * 0.12f, at250);
        Check("crouch: not at once", at250 > 125.0f + 0.01f, at250);
        Check("crouch: on it in a second", std::fabs(out[2] - (kRoot[2] + 125.0f)) < 0.1f, out[2] - kRoot[2]);
        // He stands: the gate holds the crouch's pace for the rise.
        float highest = -1e9f;
        previous = out[2];
        monotone = true;
        float at300 = 0.0f;
        for (int i = 0; i < steps; ++i) {
            const bool active = gate.Update(false, dt);
            Proposal list[] = {At(Mode::OnFoot, 0, 0, 165), At(Mode::Crouch, 0, 0, 165)};
            const Result res = r.Update(list, active ? 2 : 1, kRoot, dt, out);
            Check("crouch: auto-centre on the way up too", res.centre);
            highest = std::fmax(highest, out[2]);
            monotone = monotone && out[2] >= previous - 1e-4f;
            previous = out[2];
            if (at300 == 0.0f && (i + 1) * dt >= 0.3f) {
                at300 = out[2] - kRoot[2];
            }
        }
        Check("crouch: up again, no overshoot", highest <= kRoot[2] + 165.0f + 1e-3f, highest - kRoot[2]);
        Check("crouch: only up", monotone);
        Check("crouch: risen at the crouch's pace", at300 > 165.0f - 40.0f * 0.1f, at300);
        Check("crouch: the gate lets go", !gate.active());
    }
    // A slow game crouch (a ramp over 0.4 s, then held): still never under his head.
    {
        Resolver r;
        float out[3];
        Proposal stand = At(Mode::OnFoot, 0, 0, 165);
        r.Update(&stand, 1, kRoot, 0.0f, out);
        float lowest = 1e9f;
        for (int i = 0; i < 120; ++i) {
            const float t = i / 90.0f;
            const float head = 165.0f - 45.0f * std::fmin(1.0f, t / 0.4f);
            Proposal list[] = {At(Mode::OnFoot, 0, 0, head), At(Mode::Crouch, 0, 0, head)};
            r.Update(list, 2, kRoot, 1.0f / 90.0f, out);
            lowest = std::fmin(lowest, out[2] - kRoot[2]);
            Check("crouch ramp: above his head", out[2] - kRoot[2] >= head - 1e-3f, out[2] - kRoot[2] - head);
        }
        Check("crouch ramp: never under the floor of it", lowest >= 120.0f - 1e-3f, lowest);
    }
    // The height it follows.
    Check("crouch height: standing, his head", CrouchHeight(170.0f, 95.0f, 170.0f, true, true, 60.0f) == 170.0f);
    Check("crouch height: crouched, his head", CrouchHeight(125.0f, 55.0f, 170.0f, true, true, 60.0f) == 125.0f);
    Check("crouch height: no more than the drop", CrouchHeight(100.0f, 55.0f, 170.0f, true, true, 30.0f) == 140.0f);
    Check("crouch height: 8cdded3's hold is a drop of 0", CrouchHeight(125.0f, 55.0f, 170.0f, true, true, 0.0f) == 170.0f);
    Check("crouch height: a roll is not a crouch", CrouchHeight(60.0f, 30.0f, 170.0f, true, true, 0.0f) == 60.0f);
    Check("crouch height: nor riding", CrouchHeight(125.0f, 55.0f, 170.0f, true, false, 0.0f) == 125.0f);
    Check("crouch height: not before a standing head is known", CrouchHeight(125.0f, 55.0f, 0.0f, false, true, 0.0f) == 125.0f);
    Check("crouch: the button's hips", GameCrouch(55.0f, true) && !GameCrouch(95.0f, true) &&
                                          !GameCrouch(30.0f, true) && !GameCrouch(55.0f, false) &&
                                          !GameCrouch(NAN, true));
}

// The auto-centre: the crouch never turns it off.
void TestCentre() {
    Check("centre: crouched hips keep it", CentreGate(55.0f, 1.0f, false));
    Check("centre: standing", CentreGate(95.0f, 1.0f, false));
    Check("centre: not in a roll", !CentreGate(55.0f, 1.0f, true) && !CentreGate(30.0f, 1.0f, false));
    Check("centre: not tipped over", !CentreGate(95.0f, 0.5f, false));
    Check("centre: the modes", CentreAllowed(Mode::OnFoot) && CentreAllowed(Mode::Crouch) &&
                                   CentreAllowed(Mode::Riding) && CentreAllowed(Mode::RoomStep) &&
                                   CentreAllowed(Mode::Standoff) && !CentreAllowed(Mode::Move) &&
                                   !CentreAllowed(Mode::Climbing) && !CentreAllowed(Mode::Cutscene));
    // A crouch over room scale and on foot: still centred.
    Resolver r;
    float out[3];
    Proposal list[] = {At(Mode::OnFoot, 0, 0, 125), At(Mode::RoomStep, 0, 0, 125),
                       At(Mode::Crouch, 0, 0, 125)};
    const Result res = r.Update(list, 3, kRoot, 0.0f, out);
    Check("centre: a crouch over a step still centres", res.winner == Mode::Crouch && res.centre);
}

// The game's moves are on his head nearly at once; the ride's height is smoothed against the
// horse.
void TestModes() {
    Resolver r;
    float out[3];
    Proposal foot = At(Mode::OnFoot, 0, 0, 160);
    r.Update(&foot, 1, kRoot, 0.0f, out);
    Proposal list[] = {foot, At(Mode::Move, 40, 0, 150)};
    for (int i = 0; i < 9; ++i) {  // 0.1 s
        r.Update(list, 2, kRoot, 1.0f / 90.0f, out);
    }
    Check("move: on his head within 0.1 s", std::fabs(out[0] - (kRoot[0] + 40.0f)) < 1.0f, out[0] - kRoot[0]);
    // Riding: the horse's root carries a slope at once.
    Resolver ride;
    Proposal p = At(Mode::Riding, 0, 0, 230);
    p.horse = kRoot[2];
    ride.Update(&p, 1, kRoot, 0.0f, out);
    for (int i = 0; i < 30; ++i) {
        ride.Update(&p, 1, kRoot, 1.0f / 90.0f, out);
    }
    Check("ride: on the saddle's height", std::fabs(out[2] - (kRoot[2] + 230.0f)) < 0.5f, out[2] - kRoot[2]);
    const float up[3] = {kRoot[0], kRoot[1], kRoot[2] + 50.0f};
    p.horse = up[2];
    ride.Update(&p, 1, up, 1.0f / 90.0f, out);
    Check("ride: a slope comes through at once", std::fabs(out[2] - (up[2] + 230.0f)) < 0.5f, out[2] - up[2]);
}

// camera_legacy.txt and eye_anchor.txt.
void TestToggle() {
    Check("toggle: the anchor is the default", kDefaultPath == Path::Anchor && Route(false) == Path::Anchor);
    Check("toggle: camera_legacy.txt gives the old camera", Route(true) == Path::Legacy);
    Check("toggle: names", std::strstr(PathName(Path::Legacy), "camera_legacy.txt") != nullptr);
    const Settings none = ParseSettings("");
    Check("settings: defaults", none.crouchTime == kCrouchTime && none.crouchDrop == kCrouchDrop &&
                                    none.radius == kRadius && none.margin == kMargin);
    const Settings some = ParseSettings("0.2 30");
    Check("settings: the first two", some.crouchTime == 0.2f && some.crouchDrop == 30.0f && some.radius == kRadius);
    const Settings bad = ParseSettings("5 -1 12 2");
    Check("settings: out of range keeps the default", bad.crouchTime == kCrouchTime &&
                                                          bad.crouchDrop == kCrouchDrop &&
                                                          bad.radius == 12.0f && bad.margin == 2.0f);
    Check("settings: null", ParseSettings(nullptr).radius == kRadius);
}

// Gear near the eyes: only the head joints whose parts reach into the sphere go.
void TestSphereHide() {
    constexpr uint32_t kCount = 655;
    std::vector<float> joints(kCount * 16, 0.0f);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = joints.data() + j * 16;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        m[12] = 100.0f;  // far
    }
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    joints[30 * 16 + 12] = 3.0f;   // a face joint at the eye
    joints[200 * 16 + 12] = 17.0f; // within 8 + 4 + 6
    joints[400 * 16 + 12] = 25.0f; // a helmet brim, out of it
    joints[17 * 16 + 12] = 40.0f;  // the skull, far, but it goes with the face
    joints[10 * 16 + 12] = 0.0f;   // the chest is not the head block
    SphereHide hide;
    Check("sphere: applied", hide.Apply(joints.data(), kCount, eye, kRadius, kMargin));
    Check("sphere: in it", hide.hidden(30) && hide.hidden(200));
    Check("sphere: out of it, shown", !hide.hidden(400) && !hide.hidden(300));
    Check("sphere: the skull with the face", hide.hidden(17));
    Check("sphere: only the head block", !hide.hidden(10) && joints[10 * 16] == 1.0f);
    Check("sphere: shrunk", std::fabs(joints[30 * 16]) < 1e-3f && joints[400 * 16] == 1.0f);
    Check("sphere: counted", hide.count() == 3, static_cast<float>(hide.count()));
    // A little further: still hidden (no flicker); further: shown.
    std::vector<float> again(joints);
    for (uint32_t j = 0; j < kCount; ++j) {
        float* m = again.data() + j * 16;
        m[0] = m[5] = m[10] = 1.0f;
    }
    again[200 * 16 + 12] = 19.0f;
    hide.Apply(again.data(), kCount, eye, kRadius, kMargin);
    Check("sphere: kept at the edge", hide.hidden(200));
    again[200 * 16 + 12] = 22.0f;
    again[30 * 16 + 12] = 50.0f;
    hide.Apply(again.data(), kCount, eye, kRadius, kMargin);
    Check("sphere: shown further out", !hide.hidden(200) && !hide.hidden(30));
    Check("sphere: nothing in it, the skull stays", !hide.hidden(17) && hide.count() == 0);
    Check("sphere: inside", SphereHide::Inside(17.9f, 8.0f, 4.0f) && !SphereHide::Inside(18.1f, 8.0f, 4.0f));
    Check("sphere: a radius of 0 hides nothing", !hide.Apply(again.data(), kCount, eye, 0.0f, kMargin) && hide.count() == 0);
}

void TestSummary() {
    Summary s;
    char line[256];
    Check("log: nothing to say", !s.Take(line, sizeof(line)));
    Resolver r;
    float out[3];
    Proposal list[] = {At(Mode::OnFoot, 0, 0, 160), At(Mode::Crouch, 0, 0, 120)};
    s.Add(r.Update(list, 2, kRoot, 0.0f, out), out);
    s.Add(r.Update(list, 1, kRoot, 0.011f, out), out);
    Check("log: a line", s.Take(line, sizeof(line)));
    Check("log: who proposed", std::strstr(line, "proposing foot crouch") != nullptr);
    Check("log: the winner", std::strstr(line, "winner foot") != nullptr && std::strstr(line, "crouch 1") != nullptr);
    Check("log: the auto-centre", std::strstr(line, "auto-centre 2/2") != nullptr);
    Check("log: then empty", !s.Take(line, sizeof(line)));
    char tiny[8];
    s.Add(r.Update(list, 2, kRoot, 0.011f, out), out);
    Check("log: a short buffer is safe", s.Take(tiny, sizeof(tiny)) && std::strlen(tiny) < sizeof(tiny));
}

}  // namespace

// The owner, 2026-12-06: "Mushin still has too much jank, check log. For all jank." Running, his
// hips sit at 81 to 82 cm (bout 223 21:26:58 to 21:27:00: 9 crouch starts in 3 s of Mushin's
// run); the latch holds no crouch there, and the button's crouch (67 to 71) still is one.
void TestCrouchLatch() {
    CrouchLatch run;
    int starts = 0;
    bool was = false;
    for (int i = 0; i < 360; ++i) {
        const float hips = 81.5f + 1.5f * std::sin(i * 0.7f);  // 80 to 83 cm, a run's bob
        const bool now = run.Update(hips, true);
        starts += now && !was ? 1 : 0;
        was = now;
    }
    Check("crouch latch: a run's hips at 80 to 83 are no crouch", starts == 0);
    Check("crouch latch: the old line read them as one", GameCrouch(81.0f, true) && GameCrouch(82.0f, true));
    CrouchLatch button;
    Check("crouch latch: the button's crouch is one", button.Update(70.0f, true));
    Check("crouch latch: held as he bobs in it", button.Update(79.0f, true) && button.Update(82.0f, true));
    Check("crouch latch: standing ends it", !button.Update(90.0f, true));
    Check("crouch latch: not again at 80", !button.Update(80.0f, true));
    button.Update(68.0f, true);
    Check("crouch latch: a roll ends it", !button.Update(30.0f, true));
    button.Update(68.0f, true);
    Check("crouch latch: riding ends it", !button.Update(68.0f, false) && !button.on());
}

int main() {
    TestBlend();
    TestRootAtOnce();
    TestCrouch();
    TestCrouchLatch();
    TestCentre();
    TestModes();
    TestToggle();
    TestSphereHide();
    TestSummary();
    std::printf("eye_anchor_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
