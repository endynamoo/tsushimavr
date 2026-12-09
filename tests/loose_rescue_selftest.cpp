// Offline checks for bout 239 (2026-12-08): "Weapons can end up beneath the ground, and it's
// blocking me from picking up the katana I dropped."
// - RayWatch.h MayCast: the camera's thread casts once its scratch stack is there, without
//   waiting for a game ray (the game cast none through +0x5950E0 for minutes);
// - LooseRescue.h: a loose thing that rests under the ground is put on it, or at Jin's feet
//   when no ray answers;
// - NativeDrop.h Fallen::MoveTo: it stays loose and resting where it is put;
// - ForcePull.h: a loose thing far below the hand is still pulled (no height refusal).
//
//   build\bin\loose_rescue_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/ForcePull.h"
#include "game/LooseRescue.h"
#include "game/NativeDrop.h"
#include "game/RayWatch.h"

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

void TestMayCast() {
    using raywatch::MayCast;
    using raywatch::Route;
    raywatch::Scratch none;
    raywatch::Scratch ready;
    ready.known = true;
    ready.tlsReady = true;
    ready.stack = 0x7FF600001000ull;
    Check("a game ray on the thread: casts", MayCast(true, false, none) == Route::GameCast);
    Check("game ray first, even on the camera's", MayCast(true, true, ready) == Route::GameCast);
    // Bout 239: the camera's thread, no game ray in 176 s, its scratch stack there.
    Check("the camera's thread with its scratch: casts",
          MayCast(false, true, ready) == Route::OwnScratch);
    Check("a worker thread with a scratch: still waits", MayCast(false, false, ready) == Route::None);
    raywatch::Scratch noStack = ready;
    noStack.stack = 0;
    Check("no scratch stack: waits", MayCast(false, true, noStack) == Route::None);
    raywatch::Scratch noTls = ready;
    noTls.tlsReady = false;
    Check("TLS not set up: waits", MayCast(false, true, noTls) == Route::None);
    raywatch::Scratch unknown = ready;
    unknown.known = false;
    Check("Ray's code not as expected: waits", MayCast(false, true, unknown) == Route::None);

    // The heartbeat: the camera's own route is fine, and says so.
    raywatch::Counts before, now;
    now.cameraCasts = true;
    now.cameraOwn = true;
    Check("own scratch is fine", raywatch::Judge(now, before) == raywatch::Verdict::Fine);
    char text[640];
    raywatch::Text(now, before, 60.0, text, sizeof(text));
    Check("the line says it casts on its own scratch", std::strstr(text, "its own scratch") != nullptr);
}

looserescue::Seen Resting(float z, float feetZ) {
    looserescue::Seen s;
    s.resting = true;
    s.at[0] = 100.0f;
    s.at[1] = 50.0f;
    s.at[2] = z;
    s.feetKnown = true;
    s.feet[0] = 0.0f;
    s.feet[1] = 0.0f;
    s.feet[2] = feetZ;
    s.standing = true;
    return s;
}

void TestJudge() {
    using looserescue::Act;
    using looserescue::Judge;
    // The ground found 60 cm above it: on the ground there.
    looserescue::Seen s = Resting(1000.0f, 1000.0f);
    s.groundKnown = true;
    s.groundAt[0] = 100.0f;
    s.groundAt[1] = 50.0f;
    s.ground = 1060.0f;
    looserescue::Plan p = Judge(s);
    Check("under the found ground: lifted onto it", p.act == Act::ToGround);
    Check("onto it, its thickness above", std::fabs(p.to[2] - 1063.0f) < 0.01f);
    Check("where it lay", p.to[0] == 100.0f && p.to[1] == 50.0f);
    // A few cm in (stuck, or lying in grass): kept.
    s.ground = 1010.0f;
    Check("stuck a little in: kept", Judge(s).act == Act::Keep);
    // A ditch: the ground found is its own, below his feet: kept.
    s = Resting(800.0f, 1000.0f);
    s.groundKnown = true;
    s.groundAt[0] = 100.0f;
    s.groundAt[1] = 50.0f;
    s.ground = 797.0f;
    s.waited = 5.0f;
    Check("in a ditch on its ground: kept", Judge(s).act == Act::Keep);
    // A ray for another place does not count.
    s.groundAt[0] = 300.0f;
    Check("a ray elsewhere: no ground, waited: at his feet", Judge(s).act == Act::ToFeet);

    // No rays (bout 239): 1.5 m below his feet, near him, a second without an answer.
    s = Resting(850.0f, 1000.0f);
    s.waited = 0.5f;
    Check("no answer yet: waits for the ray", Judge(s).act == Act::Keep);
    s.waited = 1.2f;
    p = Judge(s);
    Check("no rays, below his feet: at his feet", p.act == Act::ToFeet);
    Check("at his feet, its thickness up", p.to[0] == 0.0f && p.to[1] == 0.0f &&
                                               std::fabs(p.to[2] - 1003.0f) < 0.01f);
    s.at[2] = 980.0f;
    Check("a little below his feet: kept", Judge(s).act == Act::Keep);
    s.at[2] = 850.0f;
    s.at[0] = 900.0f;
    Check("far from him: kept until he comes", Judge(s).act == Act::Keep);
    s.at[0] = 100.0f;
    s.standing = false;
    Check("riding or in the air: kept", Judge(s).act == Act::Keep);
    s.standing = true;
    s.resting = false;
    Check("in flight: never moved", Judge(s).act == Act::Keep);
    s.resting = true;
    s.at[2] = std::nanf("");
    Check("a place that is not a number: at his feet", Judge(s).act == Act::ToFeet);

    float from[3];
    s = Resting(850.0f, 1000.0f);
    looserescue::RayFrom(s, from);
    Check("the ray starts above his feet", from[2] == 1000.0f + looserescue::kRayAbove);
    s = Resting(1300.0f, 1000.0f);
    looserescue::RayFrom(s, from);
    Check("or above it, if higher", from[2] == 1300.0f + looserescue::kRayAbove);
    Check("straight above it", from[0] == 100.0f && from[1] == 50.0f);
}

void TestMoveTo() {
    nativedrop::Fallen f;
    const float place[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 100, 50, 1000, 1};
    const float still[3] = {0.0f, 0.0f, 0.0f};
    const float to[3] = {100.0f, 50.0f, 1063.0f};
    Check("not resting: not moved", !f.MoveTo(to));
    Check("it falls", f.Drop(place, still, 850.0f));
    Check("in flight: not moved", !f.MoveTo(to));
    for (int i = 0; i < 400 && !f.resting(); ++i) {
        f.Update(0.02f);
    }
    Check("it rests at the old floor", f.resting() && f.place()[14] < 870.0f);
    Check("moved once it rests", f.MoveTo(to));
    Check("where it was put", std::fabs(f.place()[14] - 1063.0f) < 0.01f &&
                                  f.place()[12] == 100.0f && f.place()[13] == 50.0f);
    Check("still loose and resting", f.active() && f.resting());
    f.Update(0.5f);
    Check("it stays there", std::fabs(f.place()[14] - 1063.0f) < 0.01f);
    const float bad[3] = {std::nanf(""), 0.0f, 0.0f};
    Check("not to a place that is not a number", !f.MoveTo(bad));
}

void TestPullIgnoresHeight() {
    namespace w = tsv::weapon;
    w::PullItem t;
    t.name = "the katana";
    t.loose = true;
    t.distance = 200.0f;  // mostly straight down: under the ground, below the hand
    t.aim = std::cos(10.0f / 57.29578f);
    w::PullGate g;
    g.open = true;
    float score = 0.0f;
    Check("loose and aimed at, far below: pulled", w::Judge(t, g, &score) == w::Why::Target);
}

}  // namespace

int main() {
    TestMayCast();
    TestJudge();
    TestMoveTo();
    TestPullIgnoresHeight();
    std::printf("loose_rescue_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
