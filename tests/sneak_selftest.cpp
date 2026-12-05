// Offline checks for sneaking (src/game/Sneak.h): the game's crouch read from his hips, the crouch
// keeper, sneak.txt.
//
//   build\bin\sneak_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Sneak.h"

using namespace tsv::sneak;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.5f\n", name, value);
    }
}

constexpr float kDt = 1.0f / 60.0f;

bool Run(CrouchSense& s, float hips, float seconds, bool onFoot = true) {
    bool out = s.crouched();
    for (float t = 0.0f; t < seconds; t += kDt) out = s.Update(hips, onFoot, kDt);
    return out;
}

void TestSense() {
    CrouchSense s;
    Check("sense: standing at 95", !Run(s, 95.0f, 0.5f) && s.known());
    Check("sense: the crouch at 70", Run(s, 70.0f, 0.5f));
    // Bout 174: hips 69 to 71 in the crouch, read as starting and ending many times a second.
    bool steady = true;
    for (int i = 0; i < 600; ++i) {
        steady = steady && s.Update(69.0f + static_cast<float>(i % 3), true, kDt);
    }
    Check("sense: bout 174, hips 69 to 71 stay one crouch", steady);
    Check("sense: a moment at 90 is not standing", Run(s, 90.0f, 0.1f));
    Check("sense: standing once it lasts", !Run(s, 92.0f, 0.3f));
    Check("sense: 83 (between) keeps standing", !Run(s, 83.0f, 1.0f));
    Run(s, 70.0f, 0.5f);
    Check("sense: 83 keeps the crouch too", Run(s, 83.0f, 1.0f));
    Check("sense: a roll (30) keeps the crouch", Run(s, 30.0f, 1.0f));
    Check("sense: NAN keeps it", s.Update(NAN, true, kDt));
    Check("sense: off his feet is no crouch", !s.Update(70.0f, false, kDt));
    CrouchSense fresh;
    Check("sense: not known until a clear height", !Run(fresh, 83.0f, 1.0f) && !fresh.known());
}

void TestSettings() {
    const Settings d = Parse("");
    Check("settings: on by default", d.keep && d.body && d.bodyDrop == 25.0f && d.notice == 0.5f);
    const Settings s = Parse("keep 0\nbody=0\nbody_drop: 40\nnotice 0.3 # less noticing");
    Check("settings: read", !s.keep && !s.body && s.bodyDrop == 40.0f &&
                                std::fabs(s.notice - 0.3f) < 1e-6f);
    const Settings w = Parse("body_drop 500\nnotice 0");
    Check("settings: clamped", w.bodyDrop == 80.0f && w.notice == 0.1f);
}

// One step of the keeper; `since` is the time since the last button (s).
Why Step(Keeper& k, const Settings& s, bool crouched, float drop, float since = 9.0f,
         bool fight = false, bool known = true) {
    Input in;
    in.known = known;
    in.crouched = crouched;
    in.drop = drop;
    in.fight = fight;
    in.sinceButton = since;
    in.dt = kDt;
    return k.Update(s, in);
}

Why RunKeeper(Keeper& k, const Settings& s, float seconds, bool crouched, float drop,
              float since = 9.0f, bool fight = false, int* presses = nullptr) {
    Why last = Why::None;
    for (float t = 0.0f; t < seconds; t += kDt) {
        const Why w = Step(k, s, crouched, drop, since, fight);
        if (w != Why::None) {
            last = w;
            if (presses) ++*presses;
        }
    }
    return last;
}

void TestBody() {
    const Settings s;
    Keeper k;
    Check("body: standing, nothing", RunKeeper(k, s, 1.0f, false, 0.0f) == Why::None);
    Check("body: a quick duck is nothing", RunKeeper(k, s, 0.2f, false, 40.0f) == Why::None);
    RunKeeper(k, s, 0.5f, false, 0.0f);
    Check("body: down for real crouches him", RunKeeper(k, s, 0.4f, false, 40.0f) == Why::Body);
    Check("body: and then nothing more", RunKeeper(k, s, 2.0f, true, 40.0f) == Why::None);
    Check("body: up again stands him", RunKeeper(k, s, 1.5f, true, 0.0f) == Why::BodyUp);
    Check("body: then nothing", RunKeeper(k, s, 2.0f, false, 0.0f) == Why::None);

    // A crouch of the button's is not stood up by the player standing.
    Keeper own;
    RunKeeper(own, s, 1.0f, true, 0.0f);
    RunKeeper(own, s, 1.0f, true, 40.0f);
    Check("body: the button's crouch is the player's", RunKeeper(own, s, 2.0f, true, 0.0f) == Why::None);

    // The player stands Jin up with B while down: their choice holds until they stand.
    Keeper veto;
    RunKeeper(veto, s, 0.5f, false, 40.0f);  // Body
    RunKeeper(veto, s, 1.5f, true, 40.0f);
    Step(veto, s, false, 40.0f, 0.05f);  // B, and he stands
    Check("body: the player's B wins while they stay down",
          RunKeeper(veto, s, 3.0f, false, 40.0f) == Why::None);
    RunKeeper(veto, s, 1.0f, false, 0.0f);
    Check("body: down again crouches him again", RunKeeper(veto, s, 1.5f, false, 40.0f) == Why::Body);

    Settings off;
    off.body = false;
    Keeper none;
    Check("body: body = 0 does nothing", RunKeeper(none, off, 2.0f, false, 40.0f) == Why::None);
}

void TestRestore() {
    const Settings s;
    Keeper k;
    RunKeeper(k, s, 2.0f, true, 0.0f);
    Check("restore: a crouch that ends with no button is put back",
          RunKeeper(k, s, 0.5f, false, 0.0f) == Why::Restore);
    Check("restore: once", RunKeeper(k, s, 2.0f, false, 0.0f) == Why::None);

    Keeper b;
    RunKeeper(b, s, 2.0f, true, 0.0f);
    Step(b, s, false, 0.0f, 0.1f);  // a button stood him up
    Check("restore: not after a button", RunKeeper(b, s, 3.0f, false, 0.0f, 9.0f) == Why::None);

    Keeper fight;
    RunKeeper(fight, s, 2.0f, true, 0.0f);
    Check("restore: never in a fight (B is the dodge)",
          RunKeeper(fight, s, 2.0f, false, 0.0f, 9.0f, true) == Why::None);
    Check("restore: nor after it", RunKeeper(fight, s, 2.0f, false, 0.0f) == Why::None);
    Check("body: never in a fight", RunKeeper(fight, s, 2.0f, false, 40.0f, 9.0f, true) == Why::None);

    Keeper scene;
    RunKeeper(scene, s, 2.0f, true, 0.0f);
    for (int i = 0; i < 60; ++i) Step(scene, s, false, 0.0f, 9.0f, false, false);  // a scene
    Check("restore: not after a scene stood him up", RunKeeper(scene, s, 2.0f, false, 0.0f) == Why::None);

    Settings off;
    off.keep = false;
    Keeper none;
    RunKeeper(none, off, 2.0f, true, 0.0f);
    Check("restore: keep = 0 does nothing", RunKeeper(none, off, 2.0f, false, 0.0f) == Why::None);
}

void TestGiveUp() {
    const Settings s;
    Keeper k;
    int presses = 0;
    // The player stays down; B never takes (an area where he cannot crouch).
    RunKeeper(k, s, 10.0f, false, 40.0f, 9.0f, false, &presses);
    Check("give up: after 3 presses", presses == kMostTries && k.gaveUp(), static_cast<float>(presses));
    RunKeeper(k, s, 2.5f, false, 0.0f);  // stands up for 2 s
    Check("give up: standing up starts again", !k.gaveUp());
    presses = 0;
    RunKeeper(k, s, 1.2f, false, 40.0f, 9.0f, false, &presses);
    Check("give up: one press a second at most", presses == 1, static_cast<float>(presses));
}

}  // namespace

int main() {
    TestSense();
    TestSettings();
    TestBody();
    TestRestore();
    TestGiveUp();
    std::printf("sneak: self-test %s checks=%d failures=%d\n", g_failures ? "FAILED" : "PASSED",
                g_checks, g_failures);
    return g_failures ? 1 : 0;
}
