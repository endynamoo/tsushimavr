// Offline checks for the dropped-weapon finder (src/game/WeaponFinder.h): weapon_finder.txt's
// words, the marker's nearly constant angular size between its least and most, its lift above
// the thing, its diamond in one image and the same place in both eyes, its strength (dim far
// away, brighter and pulsing within reach, nothing when off), the highlight's two levels, and
// when a thing is marked, taken, or out of the loaded scene.
//
//   build\bin\weapon_finder_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/WeaponFinder.h"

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

bool Close(float a, float b, float within) { return std::fabs(a - b) <= within; }

constexpr float kRad = finder::kPi / 180.0f;
constexpr float kReach = 200.0f;  // NativeDrop.h kPullReach

// A camera at `eye` looking along +X of the world (rows forward, left, up, position).
void Camera(const float eye[3], float out[16]) {
    const float c[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, eye[0], eye[1], eye[2], 1};
    std::memcpy(out, c, sizeof(c));
}

void TestParse() {
    finder::Config c = finder::Parse(false, "");
    Check("parse: no file is on, size 1, the default dim",
          c.on && c.size == 1.0f && !c.reachOnly && c.dim == finder::kDefaultDim);
    c = finder::Parse(true, "");
    Check("parse: an empty file is the defaults", c.on && c.size == 1.0f && !c.reachOnly);
    Check("parse: off", !finder::Parse(true, "off\r\n").on);
    Check("parse: OFF in capitals", !finder::Parse(true, "OFF").on);
    c = finder::Parse(true, "size 2\r\nreach_only\r\ndim 0.6\r\n");
    Check("parse: size", c.size == 2.0f);
    Check("parse: reach_only", c.reachOnly && c.on);
    Check("parse: dim", Close(c.dim, 0.6f, 1e-6f));
    Check("parse: a size out of range is 1", finder::Parse(true, "size 9").size == 1.0f &&
                                                 finder::Parse(true, "size 0.1").size == 1.0f);
    Check("parse: a dim out of range is the default",
          finder::Parse(true, "dim 1.5").dim == finder::kDefaultDim &&
              finder::Parse(true, "dim -1").dim == finder::kDefaultDim);
    Check("parse: a word that is not a number is ignored",
          finder::Parse(true, "size big dim").size == 1.0f);
    Check("parse: dim 0 and dim 1 are kept",
          finder::Parse(true, "dim 0").dim == 0.0f && finder::Parse(true, "dim 1").dim == 1.0f);
    Check("parse: unknown words change nothing", finder::Parse(true, "hello world").on);
}

void TestSizing() {
    // Constant angular size: between the least and the most, at every distance.
    bool within = true;
    for (float d = 1.0f; d <= 200000.0f; d *= 1.5f) {
        const float a = finder::MarkerAngle(d, 1.0f);
        within = within && a >= finder::kMinDegrees * kRad * 0.999f &&
                 a <= finder::kMaxDegrees * kRad * 1.001f;
    }
    Check("size: always between the least and the most", within);
    Check("size: near, the most", Close(finder::MarkerAngle(50.0f, 1.0f), finder::kMaxDegrees * kRad, 1e-6f));
    Check("size: far, the least", Close(finder::MarkerAngle(10000.0f, 1.0f), finder::kMinDegrees * kRad, 1e-6f));
    Check("size: never bigger when further",
          finder::MarkerAngle(300.0f, 1.0f) >= finder::MarkerAngle(400.0f, 1.0f));
    Check("size: `size` scales it", Close(finder::MarkerAngle(10000.0f, 2.0f),
                                          2.0f * finder::MarkerAngle(10000.0f, 1.0f), 1e-6f));
    Check("size: an unreadable distance is the most",
          Close(finder::MarkerAngle(NAN, 1.0f), finder::kMaxDegrees * kRad, 1e-6f) &&
              Close(finder::MarkerAngle(-5.0f, 1.0f), finder::kMaxDegrees * kRad, 1e-6f));
    Check("size: the least is a dot you can see, the most not a disc",
          finder::kMinDegrees >= 0.3f && finder::kMaxDegrees <= 1.5f);
    // Lift: a little above, and further above when far so it never sits on the thing.
    Check("lift: near, kLiftCm", finder::LiftCm(150.0f, finder::MarkerAngle(150.0f, 1.0f)) == finder::kLiftCm);
    const float far = 20000.0f, a = finder::MarkerAngle(far, 1.0f);
    Check("lift: far, above its own size", finder::LiftCm(far, a) >= finder::kLiftRadii * far * std::tan(a) * 0.999f &&
                                              finder::LiftCm(far, a) > finder::kLiftCm);
}

void TestProject() {
    const float eye[3] = {0.0f, 0.0f, 170.0f};
    float camera[16];
    Camera(eye, camera);
    const float tanH = 1.2f, tanV = 1.0f;
    glow::Glow g;
    // 10 m ahead, on the ground.
    const float at[3] = {1000.0f, 0.0f, 0.0f};
    Check("project: shown", finder::ProjectMarker(at, 0.8f, 1.0f, camera, tanH, tanV, &g));
    Check("project: filled, as a dot", g.fill == 1.0f);
    Check("project: its strength", Close(g.strength, 0.8f, 1e-6f));
    Check("project: the aspect", Close(g.aspect, 1.2f, 1e-6f));
    // The middle point is the diamond's middle: straight ahead, below the eye but above the
    // thing (its lift).
    const float* mid = g.point[glow::kPoints / 2];
    const float thing = (0.0f - 170.0f) / (1000.0f * tanV);
    Check("project: ahead", Close(mid[0], 0.0f, 1e-5f));
    Check("project: above the thing", mid[1] > thing);
    Check("project: lifted by kLiftCm", Close(mid[1], (finder::kLiftCm - 170.0f) / (1000.0f * tanV), 1e-3f));
    // Its radius in the image is its angle's, whatever the distance (in the middle of the view).
    const float r10 = mid[2];
    const float at100[3] = {10000.0f, 0.0f, 170.0f};
    glow::Glow far;
    finder::ProjectMarker(at100, 0.8f, 1.0f, camera, tanH, tanV, &far);
    const float rFar = far.point[glow::kPoints / 2][2];
    Check("project: at 10 m, its angle in the image",
          Close(r10, std::tan(finder::MarkerAngle(1000.0f, 1.0f)) / tanV, 0.05f * r10));
    Check("project: 100 m, the least angle in the image",
          Close(rFar, std::tan(finder::kMinDegrees * kRad) / tanV, 0.05f * rFar));
    Check("project: far is never smaller than the least", rFar >= 0.95f * std::tan(finder::kMinDegrees * kRad) / tanV);
    // An upright diamond: widest in its middle, its tips small, top and bottom about it.
    bool diamond = true;
    for (int i = 0; i < glow::kPoints; ++i) {
        diamond = diamond && g.point[i][2] <= mid[2] + 1e-7f && g.point[i][2] > 0.0f &&
                  g.point[i][3] == 1.0f && g.point[i][0] == mid[0];
    }
    Check("project: a diamond, widest in its middle", diamond);
    Check("project: its tips small",
          Close(g.point[0][2], finder::kTip * mid[2], 1e-6f) &&
              Close(g.point[glow::kPoints - 1][2], finder::kTip * mid[2], 1e-6f));
    Check("project: upright, top above", g.point[0][1] > mid[1] && g.point[glow::kPoints - 1][1] < mid[1]);
    Check("project: as tall as kTall radii", Close(g.point[0][1] - mid[1], finder::kTall * mid[2], 1e-5f));
    // Nothing behind, off, or with no frustum.
    const float behind[3] = {-500.0f, 0.0f, 0.0f};
    Check("project: nothing behind", !finder::ProjectMarker(behind, 1.0f, 1.0f, camera, tanH, tanV, &g) &&
                                         g.strength == 0.0f);
    Check("project: off is off", !finder::ProjectMarker(at, 0.0f, 1.0f, camera, tanH, tanV, &g));
    Check("project: no frustum", !finder::ProjectMarker(at, 1.0f, 1.0f, camera, 0.0f, 0.0f, &g));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("project: an unreadable place is not shown", !finder::ProjectMarker(bad, 1.0f, 1.0f, camera, tanH, tanV, &g));
    Check("project: strength at most 1", finder::ProjectMarker(at, 3.0f, 1.0f, camera, tanH, tanV, &g) &&
                                             g.strength == 1.0f);
    // Both eyes: 6.4 cm apart, the same thing; the marker is at the same depth in each (its
    // shift between them is the eyes' parallax at its distance), and the same size.
    float left[16], right[16];
    const float eyeL[3] = {0.0f, 3.2f, 170.0f}, eyeR[3] = {0.0f, -3.2f, 170.0f};
    Camera(eyeL, left);
    Camera(eyeR, right);
    glow::Glow gl, gr;
    finder::ProjectMarker(at, 1.0f, 1.0f, left, tanH, tanV, &gl);
    finder::ProjectMarker(at, 1.0f, 1.0f, right, tanH, tanV, &gr);
    const float* ml = gl.point[glow::kPoints / 2];
    const float* mr = gr.point[glow::kPoints / 2];
    Check("eyes: the same height and size", Close(ml[1], mr[1], 1e-5f) && Close(ml[2], mr[2], 1e-4f));
    Check("eyes: apart by the parallax at its distance", Close(ml[0] - mr[0], 6.4f / (1000.0f * tanV), 1e-4f));
}

void TestLevels() {
    finder::Config c;
    Check("level: not in the scene is hidden", finder::LevelOf(c, false, 50.0f, kReach) == finder::Level::Hidden);
    Check("level: within reach is near", finder::LevelOf(c, true, 150.0f, kReach) == finder::Level::Near);
    Check("level: at reach is near", finder::LevelOf(c, true, kReach, kReach) == finder::Level::Near);
    Check("level: beyond reach is far", finder::LevelOf(c, true, 900.0f, kReach) == finder::Level::Far);
    Check("level: no hand known is far", finder::LevelOf(c, true, -1.0f, kReach) == finder::Level::Far);
    finder::Config reach;
    reach.reachOnly = true;
    Check("level: reach_only hides it beyond", finder::LevelOf(reach, true, 900.0f, kReach) == finder::Level::Hidden &&
                                                  finder::LevelOf(reach, true, 100.0f, kReach) == finder::Level::Near);
    finder::Config off;
    off.on = false;
    Check("level: off is as before, within reach only",
          finder::LevelOf(off, true, 900.0f, kReach) == finder::Level::Hidden &&
              finder::LevelOf(off, true, 100.0f, kReach) == finder::Level::Near);
    // The highlight: strong within reach, dimmer beyond.
    Check("highlight: strong within reach", finder::HighlightStrength(c, finder::Level::Near) == 1.0f);
    Check("highlight: dim beyond", finder::HighlightStrength(c, finder::Level::Far) == finder::kDefaultDim);
    Check("highlight: dim is dimmer", finder::kDefaultDim < 1.0f && finder::kDefaultDim > 0.0f);
    finder::Config dim = finder::Parse(true, "dim 0.6");
    Check("highlight: dim's level", Close(finder::HighlightStrength(dim, finder::Level::Far), 0.6f, 1e-6f));
    Check("highlight: hidden is off", finder::HighlightStrength(c, finder::Level::Hidden) == 0.0f);
    // The marker: dim far away, brighter and pulsing gently within reach.
    float low = 2.0f, high = -1.0f, step = 0.0f, prev = finder::MarkerStrength(c, finder::Level::Near, 0.0);
    for (int i = 1; i <= 280; ++i) {
        const float s = finder::MarkerStrength(c, finder::Level::Near, i / 90.0);
        low = std::fmin(low, s);
        high = std::fmax(high, s);
        step = std::fmax(step, std::fabs(s - prev));
        prev = s;
    }
    Check("marker: pulses within reach", high - low > 0.15f);
    Check("marker: between kNearLow and 1", low >= finder::kNearLow - 1e-5f && high <= 1.0f + 1e-5f);
    Check("marker: gently", step < 0.02f);
    Check("marker: brighter within reach than beyond", low > finder::MarkerStrength(c, finder::Level::Far, 0.3));
    Check("marker: beyond reach, steady and seen", finder::MarkerStrength(c, finder::Level::Far, 0.0) ==
                                                        finder::MarkerStrength(c, finder::Level::Far, 0.7) &&
                                                    finder::MarkerStrength(c, finder::Level::Far, 0.0) >= 0.4f);
    Check("marker: hidden is off", finder::MarkerStrength(c, finder::Level::Hidden, 0.0) == 0.0f);
    Check("marker: off has none, even within reach", finder::MarkerStrength(off, finder::Level::Near, 0.0) == 0.0f);
    Check("marker: a long session still pulses",
          finder::MarkerStrength(c, finder::Level::Near, 86400.0 * 3 + 0.7) > finder::kNearLow + 0.1f);
}

void TestTracker() {
    finder::Tracker t;
    Check("track: nothing on the ground", t.Update(false, -1.0f, false) == finder::Event::None && !t.inScene());
    Check("track: dropped is marked", t.Update(true, 80.0f, false) == finder::Event::Marked && t.inScene());
    Check("track: and only once", t.Update(true, 90.0f, false) == finder::Event::None && t.inScene());
    Check("track: still in the scene 500 m away", t.Update(true, 50000.0f, false) == finder::Event::None && t.inScene());
    Check("track: taken (held, sheathed or pulled)", t.Update(false, -1.0f, false) == finder::Event::Taken && !t.inScene());
    Check("track: dropped again, marked again", t.Update(true, 100.0f, false) == finder::Event::Marked);
    Check("track: a load takes it out of the scene", t.Update(false, -1.0f, true) == finder::Event::OutOfScene &&
                                                         !t.inScene());
    Check("track: nothing more after", t.Update(false, -1.0f, true) == finder::Event::None);
    // Too far from Jin, and back.
    finder::Tracker f;
    f.Update(true, 100.0f, false);
    Check("track: beyond kSceneCm, out of the scene",
          f.Update(true, finder::kSceneCm + 1.0f, false) == finder::Event::OutOfScene && !f.inScene());
    Check("track: and not marked again until well back in",
          f.Update(true, finder::kSceneCm - 1.0f, false) == finder::Event::None && !f.inScene());
    Check("track: back within kSceneBackCm, marked again",
          f.Update(true, finder::kSceneBackCm - 1.0f, false) == finder::Event::Marked && f.inScene());
    // A place that cannot be read is out of the scene, not taken.
    finder::Tracker u;
    u.Update(true, 100.0f, false);
    Check("track: an unreadable place is out of the scene", u.Update(true, NAN, false) == finder::Event::OutOfScene);
    // Dropped far away from the start (not seen in play, but never shown).
    finder::Tracker d;
    Check("track: dropped beyond the scene is not marked",
          d.Update(true, finder::kSceneCm + 10.0f, false) == finder::Event::None && !d.inScene());
}

}  // namespace

int main() {
    TestParse();
    TestSizing();
    TestProject();
    TestLevels();
    TestTracker();
    std::printf("weapon_finder_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
