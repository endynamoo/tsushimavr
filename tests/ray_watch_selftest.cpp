// Offline checks for bout 234's two fixes:
// - RayWatch.h: the verdict that says why the mod's world rays found nothing (the camera's
//   thread could not cast for twelve minutes: drops at his feet' height, hands in rocks);
// - NativeDrop.h PartAim: the force pull aims at the whole loose thing, not only its handle
//   (eight presses refused at 55 to 75 degrees off the handle of a sword 1.4 to 2.2 m away).
//
//   build\bin\ray_watch_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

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

void TestVerdicts() {
    using raywatch::Counts;
    using raywatch::Judge;
    using raywatch::Verdict;
    Counts before;
    Counts c;
    c.cameraCasts = true;
    Check("the camera casts: fine", Judge(c, before) == Verdict::Fine);

    // Bout 234 as the log showed it: refused on the camera's thread, nothing answered.
    c = Counts{};
    c.refused = 500;
    Check("no game ray at all", Judge(c, before) == Verdict::NoGameRays);
    c.gameRays = 9000;
    c.gameThreads = 3;
    Check("game rays but no start hook", Judge(c, before) == Verdict::NoStartHook);
    c.startOnGame = 9000;
    Check("the hook ran but answered nothing", Judge(c, before) == Verdict::HookSilent);
    c.hookAnswers = 40;
    Check("the hook answered the drops", Judge(c, before) == Verdict::HookAnswers);
    c.refused = 0;
    Check("nothing waited: the hands only", Judge(c, before) == Verdict::CameraNoRays);

    // Only what changed since the last line counts.
    Counts later = c;
    later.refused = 10;
    Check("old rays do not count", Judge(later, c) == Verdict::NoGameRays);
    later.gameRays = c.gameRays + 1;
    Check("old hook runs do not count", Judge(later, c) == Verdict::NoStartHook);

    Check("often while wrong", raywatch::Interval(Verdict::NoGameRays) == 10000);
    Check("once a minute when fine", raywatch::Interval(Verdict::Fine) == 60000);

    char text[640];
    raywatch::Text(c, before, 10.0, text, sizeof(text));
    Check("the text says the camera's thread has not cast",
          std::strstr(text, "has NOT cast") != nullptr);
    Check("the text gives the counts", std::strstr(text, "the game's rays 9000 (on 3 threads") !=
                                           nullptr);
}

// A thing lying flat along world +X, its handle's end at `origin`: Z (its length) along +X.
void Lying(const float origin[3], float place[16]) {
    const float rows[16] = {0, 1, 0, 0,  0, 0, 1, 0,  1, 0, 0, 0,
                            origin[0], origin[1], origin[2], 1};
    std::memcpy(place, rows, sizeof(rows));
}

float Degrees(float cosine) {
    return std::acos(std::fmax(-1.0f, std::fmin(1.0f, cosine))) * 57.2957795f;
}

void Unit(float v[3]) {
    const float n = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    for (int i = 0; i < 3; ++i) v[i] /= n;
}

void TestAim() {
    // The katana on the ground 150 cm ahead and 120 cm down, lying across: its handle
    // (-23.7 to 0) to the left of where the hand points, its blade going right.
    const float origin[3] = {-60.0f, 150.0f, -120.0f};
    float place[16];
    Lying(origin, place);
    const float hand[3] = {0.0f, 0.0f, 0.0f};
    // Pointing near the tip (Z 80 cm): about 0 degrees off the whole sword.
    float way[3] = {origin[0] + 80.0f, origin[1], origin[2]};
    Unit(way);
    const float whole = nativedrop::PartAim(place, hand, nativedrop::kKatana.all, way);
    Check("at the blade: on it", Degrees(whole) < 1.5f);
    // The handle alone is far off that way: the old measure.
    const float handle = nativedrop::PartAim(place, hand, nativedrop::kHandle, way);
    Check("at the blade: the handle alone is well off", Degrees(handle) > 15.0f);
    Check("the whole is never worse than the handle", whole >= handle);

    // The old measure, PartWay to the handle's nearest place, agrees with PartAim on the
    // handle for a way straight at the handle.
    float toHandle[3];
    Check("PartWay reads", nativedrop::PartWay(place, hand, nativedrop::kHandle, toHandle));
    const float onHandle = nativedrop::PartAim(place, hand, nativedrop::kHandle, toHandle);
    Check("straight at the handle: on it", Degrees(onHandle) < 1.0f);

    // Pointing well away (90 degrees left): still refused by a 45 degree cone.
    float away[3] = {-1.0f, 0.0f, 0.0f};
    const float wide = nativedrop::PartAim(place, hand, nativedrop::kKatana.all, away);
    Check("pointing away stays wide", Degrees(wide) > 45.0f);

    // The hand on the thing: on it.
    const float onIt[3] = {origin[0] + 10.0f, origin[1], origin[2]};
    Check("the hand on it", nativedrop::PartAim(place, onIt, nativedrop::kKatana.all, away) == 1.0f);

    // Nothing readable: below -1.
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("a point not known", nativedrop::PartAim(place, bad, nativedrop::kKatana.all, way) < -1.0f);
    const float zero[16] = {};
    Check("a place not known", nativedrop::PartAim(zero, hand, nativedrop::kKatana.all, way) < -1.0f);

    // Sampling: between samples it is within a degree of the true best at 1 m or more.
    float worst = 0.0f;
    for (int i = 0; i <= 200; ++i) {
        const float z = -23.7f + (85.6f + 23.7f) * static_cast<float>(i) / 200.0f;
        float at[3] = {origin[0] + z, origin[1], origin[2]};
        Unit(at);
        worst = std::fmax(worst, Degrees(nativedrop::PartAim(place, hand, nativedrop::kKatana.all, at)));
    }
    Check("within a degree between samples", worst < 1.0f);
}

}  // namespace

int main() {
    TestVerdicts();
    TestAim();
    std::printf("ray_watch_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
