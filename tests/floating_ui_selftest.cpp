// Offline checks for the floating UI's screen and its switch (src/xr/FloatingUi.h).
//
//   build\bin\floating_ui_selftest.exe

#include <cmath>
#include <cstdio>

#include "xr/FloatingUi.h"

using namespace tsv::floatui;

namespace {

int g_checks = 0;
int g_failures = 0;

void Near(const char* name, float actual, float expected, float tolerance = 1.0e-3f) {
    ++g_checks;
    if (!(std::fabs(actual - expected) <= tolerance)) {
        ++g_failures;
        std::printf("FAIL %s actual=%.5f expected=%.5f\n", name, actual, expected);
    }
}

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// The head's orientation for a yaw (left positive) and pitch (up positive).
void Orientation(float yaw, float pitch, float q[4]) {
    const float hy = 0.5f * yaw, hp = 0.5f * pitch;
    const float yw = std::cos(hy), yy = std::sin(hy);
    const float pw = std::cos(hp), px = std::sin(hp);
    q[0] = yw * px;
    q[1] = yy * pw;
    q[2] = -yy * px;
    q[3] = yw * pw;
}

// Rotates v by the quaternion q (x, y, z, w).
void Rotate(const float q[4], const float v[3], float out[3]) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    const float tx = 2.0f * (y * v[2] - z * v[1]);
    const float ty = 2.0f * (z * v[0] - x * v[2]);
    const float tz = 2.0f * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

void TestParse() {
    const ScreenSettings d = Parse("");
    Near("parse: empty gives the distance", d.distance, ScreenSettings{}.distance);
    Near("parse: empty gives the width", d.width, ScreenSettings{}.width);
    Check("parse: curved by default", d.curve);
    const ScreenSettings s = Parse(
        "# the screen\r\ndistance = 3\r\nwidth=3.5\nCURVE: 0 ; flat\ndrop 8\n"
        "follow_angle=45\nfollow_after=0\nfollow_move=1.5\nreopen_gap=2\nsmooth=0.8\nx=1\n");
    Near("parse: distance", s.distance, 3.0f);
    Near("parse: width", s.width, 3.5f);
    Check("parse: curve off", !s.curve);
    Near("parse: drop", s.drop, 8.0f);
    Near("parse: follow_angle", s.followAngle, 45.0f);
    Near("parse: follow_after 0 (only when opened)", s.followAfter, 0.0f);
    Near("parse: follow_move", s.followMove, 1.5f);
    Near("parse: reopen_gap", s.reopenGap, 2.0f);
    Near("parse: smooth", s.smooth, 0.8f);
    const ScreenSettings bad = Parse("distance=0.1\ndrop=90\n");
    Near("parse: distance clamped", bad.distance, 0.8f);
    Near("parse: NAN width is the default", Parse("width=nan").width, ScreenSettings{}.width);
    Near("parse: drop clamped", bad.drop, 30.0f);
    // Never wider than 120 degrees of arc.
    const ScreenSettings wide = Parse("distance=1\nwidth=9\n");
    Near("parse: width at most 120 degrees", wide.width, 120.0f * kDeg);
}

void TestDefaults() {
    const ScreenSettings s = Valid(ScreenSettings{});
    // About 2.4 m at 2.2 m: big enough to read a menu, small enough to see it all at once
    // (the headsets' own view is 90 to 110 degrees wide).
    const float degrees = 2.0f * std::atan(0.5f * s.width / s.distance) / kDeg;
    Check("defaults: between 50 and 70 degrees wide", degrees > 50.0f && degrees < 70.0f);
    // The headset's eye image is about 2000 pixels wide: a menu's text needs about 20 a degree.
    Check("defaults: sharp enough to read", PixelsPerDegree(2064, s.width, s.distance) > 25.0f);
    Near("sharpness: none for no width", PixelsPerDegree(2064, 0.0f, 2.0f), 0.0f);
    Check("defaults: below the eyes, not at the floor", s.drop >= 8.0f && s.drop <= 15.0f);
}

void TestStale() {
    Check("stale: the image's own record is not", !Stale(100, 100));
    Check("stale: a few images of render-ahead are not", !Stale(95, 100));
    Check("stale: kStaleFrames is not yet", !Stale(100, 100 + kStaleFrames));
    Check("stale: past it, the camera was not posed", Stale(100, 101 + kStaleFrames));
    Check("stale: a record after the image is not", !Stale(200, 100));
    Check("why: every reason has a name",
          WhyName(Why::Play)[0] && WhyName(Why::NoCamera)[0] && WhyName(Why::Scripted)[0] &&
              WhyName(Why::Hold)[0] && WhyName(Why::Unfocused)[0] &&
              WhyName(Why::Unreadable)[0] && WhyName(Why::Stale)[0]);
}

void TestYaw() {
    for (float yaw : {0.0f, 0.7f, -1.9f, 3.0f}) {
        for (float pitch : {0.0f, 0.4f, -0.8f}) {
            float q[4];
            Orientation(yaw, pitch, q);
            Near("yaw: from the head, whatever the pitch", WrapAngle(Yaw(q) - yaw), 0.0f);
        }
    }
    float up[4];
    Orientation(0.0f, kPi * 0.5f, up);
    Check("yaw: straight up gives a number", Yaw(up) == Yaw(up));
}

void TestOpenClose() {
    ScreenSettings s = Valid(ScreenSettings{});
    Screen screen;
    const float head[3] = {0.1f, 1.6f, -0.2f};
    Check("open: placed in front when it first opens",
          screen.Update(s, true, head, 0.5f, 0.011f) == Event::Placed);
    Near("open: facing the head's yaw", screen.yaw, 0.5f);
    Near("open: from the head", screen.origin[1], 1.6f);
    // Open: fixed in the room while the head looks around and moves a little.
    const float moved[3] = {0.3f, 1.5f, 0.0f};
    for (int i = 0; i < 300; ++i) screen.Update(s, true, moved, 0.5f + 40.0f * kDeg, 0.011f);
    Near("open: stays put for a look around", screen.yaw, 0.5f);
    Near("open: stays put when the head moves a little", screen.origin[0], 0.1f);
    // A flicker: closed for a moment and open again, it stays where it was.
    Check("flicker: closes", screen.Update(s, false, head, 2.0f, 0.011f) == Event::Closed);
    screen.Update(s, false, head, 2.0f, 0.011f);
    Check("flicker: kept where it was",
          screen.Update(s, true, head, 2.0f, 0.011f) == Event::Kept);
    Near("flicker: same yaw", screen.yaw, 0.5f);
    // Closed for longer than reopen_gap: placed again in front of the head.
    screen.Update(s, false, head, 2.0f, 0.011f);
    for (int i = 0; i < 100; ++i) screen.Update(s, false, head, 2.0f, 0.016f);
    Check("reopen: placed again", screen.Update(s, true, head, 2.0f, 0.011f) == Event::Placed);
    Near("reopen: in front of the head", screen.yaw, 2.0f);
    Check("reopen: counted", screen.placements == 2);
    // Closed while closed: nothing to say.
    screen.Update(s, false, head, 2.0f, 0.011f);
    Check("closed: no event while closed",
          screen.Update(s, false, head, 2.0f, 0.011f) == Event::None);
}

void TestGlide() {
    ScreenSettings s = Valid(ScreenSettings{});
    Screen screen;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    screen.Update(s, true, head, 0.0f, 0.011f);
    // Turned well away (past follow_angle): it glides back after follow_after seconds.
    const float away = 90.0f * kDeg;
    int frames = 0;
    Event e = Event::None;
    while (e != Event::Glide && frames < 1000) {
        e = screen.Update(s, true, head, away, 0.011f);
        ++frames;
    }
    Near("glide: after follow_after seconds", frames * 0.011f, s.followAfter, 0.02f);
    for (int i = 0; i < 600; ++i) screen.Update(s, true, head, away, 0.011f);
    Near("glide: arrives in front", screen.yaw, away, 1.0f * kDeg);
    Check("glide: done", !screen.gliding);
    // A head turned less than follow_angle for long: it stays (reading the corners).
    const float arrived = screen.yaw;
    for (int i = 0; i < 1000; ++i) screen.Update(s, true, head, away + 30.0f * kDeg, 0.011f);
    Near("glide: not for reading a corner", screen.yaw, arrived, 1.0e-6f);
    // Walked away: it comes along.
    const float walked[3] = {1.2f, 1.6f, 0.0f};
    for (int i = 0; i < 800; ++i) screen.Update(s, true, walked, away, 0.011f);
    Near("glide: follows a walk", screen.origin[0], 1.2f, 0.03f);
    // follow_after 0: only when opened.
    s.followAfter = 0.0f;
    Screen fixed;
    fixed.Update(s, true, head, 0.0f, 0.011f);
    for (int i = 0; i < 1000; ++i) fixed.Update(s, true, head, kPi * 0.9f, 0.011f);
    Near("glide: never with follow_after 0", fixed.yaw, 0.0f);
    // Across the back (the yaw wraps): the short way.
    s.followAfter = 0.5f;
    Screen back;
    back.Update(s, true, head, 3.0f, 0.011f);
    for (int i = 0; i < 1000; ++i) back.Update(s, true, head, -2.0f, 0.011f);
    Near("glide: wraps the short way", WrapAngle(back.yaw + 2.0f), 0.0f, 1.0f * kDeg);
    // A bad dt or yaw does no harm.
    back.Update(s, true, head, NAN, NAN);
    Check("glide: NAN", back.yaw == back.yaw && back.origin[0] == back.origin[0]);
}

void TestFlat() {
    ScreenSettings s = Valid(ScreenSettings{});
    s.drop = 0.0f;
    Screen screen;
    const float head[3] = {1.0f, 1.6f, -0.5f};
    screen.Update(s, true, head, 0.0f, 0.011f);
    const float aspect = ImageAspect(2560, 1440);
    Near("aspect: 16:9", aspect, 9.0f / 16.0f);
    Near("aspect: none gives 16:9", ImageAspect(0, 0), 9.0f / 16.0f);
    Flat f = PlaceFlat(s, screen, aspect);
    Near("flat: ahead x", f.position[0], 1.0f);
    Near("flat: at eye height", f.position[1], 1.6f);
    Near("flat: distance ahead", f.position[2], -0.5f - s.distance);
    Near("flat: width", f.width, s.width);
    Near("flat: height", f.height, s.width * 9.0f / 16.0f);
    // Turned left a quarter: ahead is -X, and the quad faces back at the eyes (+X).
    screen.yaw = kPi * 0.5f;
    f = PlaceFlat(s, screen, aspect);
    Near("flat: left x", f.position[0], 1.0f - s.distance);
    const float normal[3] = {0.0f, 0.0f, 1.0f};
    float facing[3];
    Rotate(f.orientation, normal, facing);
    Near("flat: faces the eyes", facing[0], 1.0f);
    // Dropped: below the eyes, tilted back to face them.
    s.drop = 10.0f;
    screen.yaw = 0.0f;
    f = PlaceFlat(s, screen, aspect);
    Near("flat: dropped", f.position[1], 1.6f - s.distance * std::sin(10.0f * kDeg));
    Rotate(f.orientation, normal, facing);
    const float toEyes[3] = {head[0] - f.position[0], head[1] - f.position[1],
                             head[2] - f.position[2]};
    const float length =
        std::sqrt(toEyes[0] * toEyes[0] + toEyes[1] * toEyes[1] + toEyes[2] * toEyes[2]);
    Near("flat: square to the line of sight",
         (facing[0] * toEyes[0] + facing[1] * toEyes[1] + facing[2] * toEyes[2]) / length, 1.0f);
    // The mapping: the middle of the view is the middle of the image.
    float u = 0, v = 0;
    const float ahead[3] = {0.0f, 0.0f, -1.0f};
    Check("flat uv: ahead hits", FlatUv(f, s.distance, ahead, &u, &v));
    Near("flat uv: ahead is the middle u", u, 0.5f);
    Near("flat uv: ahead is the middle v", v, 0.5f);
    const float behind[3] = {0.0f, 0.0f, 1.0f};
    Check("flat uv: behind misses", !FlatUv(f, s.distance, behind, &u, &v));
}

void TestCurved() {
    ScreenSettings s = Valid(ScreenSettings{});
    Screen screen;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    screen.Update(s, true, head, 0.3f, 0.011f);
    const float aspect = 9.0f / 16.0f;
    const Curved c = PlaceCurved(s, screen, aspect);
    Near("curved: radius is the distance", c.radius, s.distance);
    Near("curved: the arc is the width", c.radius * c.centralAngle, s.width);
    Near("curved: shape of the image", c.aspectRatio, 16.0f / 9.0f);
    Near("curved: centred on the eyes x", c.position[0], 0.0f);
    Near("curved: lowered by the drop", c.position[1],
         1.6f - s.distance * std::tan(s.drop * kDeg));
    // Its -Z is the head's yaw when it opened.
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    float ahead[3];
    Rotate(c.orientation, forward, ahead);
    Near("curved: faces the yaw it opened at", std::atan2(-ahead[0], -ahead[2]), 0.3f);
    Near("curved: upright", ahead[1], 0.0f);
    // The mapping the runtime draws it with (in its own frame): the middle at the middle,
    // the arc's ends at the image's sides, and every column at the same distance.
    float u = 0, v = 0;
    const float middle[3] = {0.0f, 0.0f, -1.0f};
    Check("curved uv: ahead hits", CurvedUv(c, middle, &u, &v));
    Near("curved uv: ahead is the middle u", u, 0.5f);
    Near("curved uv: ahead is the middle v", v, 0.5f);
    const float half = 0.5f * c.centralAngle - 1.0e-4f;
    const float right[3] = {std::sin(half), 0.0f, -std::cos(half)};
    Check("curved uv: the right end hits", CurvedUv(c, right, &u, &v));
    Near("curved uv: the right end is u 1", u, 1.0f, 1.0e-3f);
    const float left[3] = {-std::sin(half), 0.0f, -std::cos(half)};
    Check("curved uv: the left end hits", CurvedUv(c, left, &u, &v));
    Near("curved uv: the left end is u 0", u, 0.0f, 1.0e-3f);
    const float past[3] = {std::sin(half + 0.05f), 0.0f, -std::cos(half + 0.05f)};
    Check("curved uv: past the end misses", !CurvedUv(c, past, &u, &v));
    // The top edge: half the height up, at the radius.
    const float height = c.radius * c.centralAngle / c.aspectRatio;
    const float top[3] = {0.0f, 0.5f * height / c.radius - 1.0e-4f, -1.0f};
    Check("curved uv: the top hits", CurvedUv(c, top, &u, &v));
    Near("curved uv: the top is v 0", v, 0.0f, 1.0e-3f);
    const float above[3] = {0.0f, 0.6f * height / c.radius, -1.0f};
    Check("curved uv: above misses", !CurvedUv(c, above, &u, &v));
    const float straightUp[3] = {0.0f, 1.0f, 0.0f};
    Check("curved uv: straight up misses", !CurvedUv(c, straightUp, &u, &v));
    // Near the middle the flat and the curved screens agree (the same size at the same
    // distance), so turning the curve off does not change what the player reads there.
    s.drop = 0.0f;
    const Flat f = PlaceFlat(s, screen, aspect);
    const float slight[3] = {0.05f, 0.02f, -1.0f};
    float fu = 0, fv = 0;
    Check("flat and curved: both hit", CurvedUv(c, slight, &u, &v) &&
                                           FlatUv(f, s.distance, slight, &fu, &fv));
    Near("flat and curved: agree near the middle u", u, fu, 0.003f);
    Near("flat and curved: agree near the middle v", v, fv, 0.003f);
}

void TestSwitches() {
    Switches sw;
    Check("switches: the first state is logged", sw.Note(Why::Play, 0.011f));
    Check("switches: the same state is not", !sw.Note(Why::Play, 0.011f));
    Check("switches: a menu is", sw.Note(Why::NoCamera, 0.011f));
    Check("switches: one switch is no flicker", !sw.Flickering());
    for (int i = 0; i < 6; ++i) sw.Note(i % 2 ? Why::Play : Why::Scripted, 0.011f);
    Check("switches: six in a second is a flicker", sw.Flickering());
    for (int i = 0; i < 120; ++i) sw.Note(Why::Scripted, 0.011f);
    Check("switches: a second later it is not", !sw.Flickering());
    Near("switches: time in the state", sw.since, 120 * 0.011f, 0.02f);
    Check("events: every event has a name",
          EventName(Event::None)[0] && EventName(Event::Placed)[0] && EventName(Event::Kept)[0] &&
              EventName(Event::Closed)[0] && EventName(Event::Glide)[0]);
}

}  // namespace

// A tall image (an eye's 2688 x 2880 under resolution.txt `eye`, the owner's Quest 3): its shape
// kept (never squashed or cropped), held to max_height degrees tall, and its uv still the image's.
void TestPortrait() {
    // The defaults keep the VR UI window brief's 60 to 80 degrees across for it: not narrowed.
    const ScreenSettings d = Valid(ScreenSettings{});
    const float aspect = ImageAspect(2688, 2880);
    Near("portrait: the image's shape", aspect, 2880.0f / 2688.0f);
    const Size dz = ScreenSize(d, aspect);
    Check("portrait, defaults: not narrowed", !dz.capped);
    Near("portrait, defaults: its shape kept", dz.height / dz.width, aspect, 1.0e-4f);
    Check("portrait, defaults: 60 to 80 deg across", AcrossDegrees(d, dz, true) >= 60.0f &&
                                                         AcrossDegrees(d, dz, true) <= 80.0f);
    // max_height 54 (floating_screen.txt): held to 54 degrees tall.
    const ScreenSettings s = Parse("max_height = 54");
    const Size z = ScreenSize(s, aspect);
    Check("portrait: made narrower", z.capped && z.width < s.width);
    Near("portrait: its shape kept (not squashed)", z.height / z.width, aspect, 1.0e-4f);
    Near("portrait: max_height tall", TallDegrees(s, z), s.maxHeight, 0.05f);
    Near("portrait: 2.10 m wide", z.width, 2.092f, 0.01f);
    Check("portrait: its bottom no lower than 40 deg", TallDegrees(s, z) * 0.5f + s.drop <= 40.0f);
    Check("portrait: still sharp (px/deg over a Quest 3's ~25)",
          2688.0f / AcrossDegrees(s, z, true) > 40.0f);
    // A 16:9 image is untouched.
    const Size wide = ScreenSize(s, 9.0f / 16.0f);
    Check("16:9: untouched", !wide.capped);
    Near("16:9: the width", wide.width, s.width);
    // The placed layers agree with the size.
    Screen screen;
    const float head[3] = {0.0f, 1.6f, 0.0f};
    screen.Update(s, true, head, 0.0f, 0.011f);
    const Curved c = PlaceCurved(s, screen, aspect);
    Near("portrait curved: the arc is the size's width", c.radius * c.centralAngle, z.width, 1.0e-3f);
    Near("portrait curved: its shape", c.aspectRatio, 2688.0f / 2880.0f, 1.0e-4f);
    const Flat f = PlaceFlat(s, screen, aspect);
    Near("portrait flat: width", f.width, z.width);
    Near("portrait flat: height", f.height, z.height);
    // Not flipped: up on the screen is the image's top (v 0), right is u 1.
    float u = 0, v = 0;
    const float upish[3] = {0.0f, 0.3f, -1.0f};
    Check("portrait curved uv: up hits", CurvedUv(c, upish, &u, &v));
    Check("portrait curved uv: up is the image's top half", v < 0.5f);
    const float rightish[3] = {0.3f, 0.0f, -1.0f};
    Check("portrait curved uv: right hits", CurvedUv(c, rightish, &u, &v));
    Check("portrait curved uv: right is the image's right half", u > 0.5f);
    // max_height from the file, clamped.
    Near("parse: max_height", Parse("max_height = 40").maxHeight, 40.0f);
    Near("parse: max_height clamped", Parse("max_height = 5").maxHeight, 20.0f);
    Near("parse: max_height NAN", Parse("max_height = nan").maxHeight, ScreenSettings{}.maxHeight);
    // With a big max_height the old size comes back.
    ScreenSettings old = s;
    old.maxHeight = 120.0f;
    Near("max_height 120: the width as before", ScreenSize(old, aspect).width, s.width);
    Near("parse: max_height default", Parse("").maxHeight, 90.0f);
}

int main() {
    TestParse();
    TestDefaults();
    TestStale();
    TestYaw();
    TestOpenClose();
    TestGlide();
    TestFlat();
    TestCurved();
    TestSwitches();
    TestPortrait();
    std::printf("floating_ui_selftest: %d/%d passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
