// Offline checks for a dropped katana or scabbard (src/game/NativeDrop.h).
//
//   build\bin\native_drop_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>

#include "game/NativeDrop.h"

using namespace tsv::nativedrop;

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

bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }

// Turned by `yaw` and then `pitch`, at a place (rows are its axes).
void Pose(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    for (int i = 0; i < 16; ++i) {
        out[i] = m[i];
    }
}

const float kStill[3] = {0.0f, 0.0f, 0.0f};

void TestFall() {
    for (const float rate : {30.0f, 72.0f, 144.0f}) {
        for (const float pitch : {-1.5707963f, -0.6f, 0.0f, 0.8f, 1.5707963f, 3.1f}) {
            float start[16];
            Pose(0.7f, pitch, -31000.0f, -656000.0f, 4800.0f, start);
            Fallen item;
            Check("fall: starts", item.Drop(start, kStill, 4700.0f) && item.active() &&
                                      !item.resting());
            float time = 0.0f, landed = -1.0f, turn = 0.0f;
            bool rigid = true, above = true;
            float last[16];
            for (int i = 0; i < 16; ++i) {
                last[i] = item.place()[i];
            }
            while (time < 3.0f && !item.resting()) {
                item.Update(1.0f / rate);
                time += 1.0f / rate;
                const float* p = item.place();
                rigid = rigid && tsv::nativesword::Rigid(p);
                above = above && p[14] >= 4700.0f + kThickness - 0.01f;
                if (landed < 0.0f && p[14] <= 4700.0f + kThickness + 0.01f) {
                    landed = time;
                }
                for (int i = 0; i < 11; ++i) {
                    turn = std::fmax(turn, std::fabs(p[i] - last[i]));
                }
                for (int i = 0; i < 16; ++i) {
                    last[i] = p[i];
                }
            }
            // 97 cm takes 0.445 s.
            Check("fall: takes the right time", Near(landed, 0.445f, 1.1f / rate + 0.01f));
            Check("fall: comes to rest", item.resting() && time < 1.0f);
            Check("fall: rigid all the way", rigid);
            Check("fall: never below the floor", above);
            Check("fall: lies flat", Near(item.place()[10], 0.0f, 0.01f));
            Check("fall: straight down", Near(item.place()[12], -31000.0f, 0.1f) &&
                                             Near(item.place()[13], -656000.0f, 0.1f));
            Check("fall: does not snap flat", turn < 12.0f / rate + 0.1f);
            // It stays there.
            for (int i = 0; i < 16; ++i) {
                last[i] = item.place()[i];
            }
            for (int i = 0; i < 1000; ++i) {
                item.Update(1.0f / rate);
            }
            bool same = true;
            for (int i = 0; i < 16; ++i) {
                same = same && item.place()[i] == last[i];
            }
            Check("fall: stays where it is", same);
        }
    }
}

int g_surface = 9;  // Dirt: what the made-up ground is

// A made-up ground, hit only from above, as the game's rays do.
template <typename Height>
GroundAnswer Cast(const GroundAsk& ask, Height height) {
    GroundAnswer out{};
    for (int i = 0; i < kRays; ++i) {
        const float x = ask.from[i][0], y = ask.from[i][1];
        const float h = height(x, y);
        out.hit[i] = ask.use[i] && h <= ask.from[i][2] && h >= ask.from[i][2] - kRayDown;
        out.surface[i] = out.hit[i] ? g_surface : kNoSurface;
        if (out.hit[i]) {
            out.height[i] = h;
            const float dx = (height(x + 0.5f, y) - height(x - 0.5f, y));
            const float dy = (height(x, y + 0.5f) - height(x, y - 0.5f));
            const float size = std::sqrt(dx * dx + dy * dy + 1.0f);
            out.normal[i][0] = -dx / size;
            out.normal[i][1] = -dy / size;
            out.normal[i][2] = 1.0f / size;
        }
    }
    return out;
}

// Lets it fall, with answers that come some images late. The first questions can be lost:
// the mod only answers the newest one. Returns how far its lowest and highest checked
// points are above the ground.
template <typename Height>
bool Land(Fallen& item, const Body& body, float rate, int late, Height height, float* low,
          float* high, int lost = 0) {
    GroundAsk asks[8]{};
    bool asked[8]{};
    for (int image = 0; image < 600 && !item.resting(); ++image) {
        const int now = image % 8, then = (image + 8 - late) % 8;
        asked[now] = item.Ask(&asks[now]);
        if (image >= late + lost && asked[then]) {
            item.Answer(asks[then], Cast(asks[then], height));
        }
        item.Update(1.0f / rate);
    }
    *low = 1.0e9f;
    *high = -1.0e9f;
    const float* p = item.place();
    for (int i = 0; i <= 20; ++i) {
        const float s = body.all.from + (body.all.to - body.all.from) * i / 20.0f;
        const float gap = p[14] + p[10] * s - height(p[12] + p[8] * s, p[13] + p[9] * s);
        *low = std::fmin(*low, gap);
        *high = std::fmax(*high, gap);
    }
    return item.resting() && tsv::nativesword::Rigid(p);
}

void TestGround() {
    float start[16], low = 0.0f, high = 0.0f;
    for (const Body& body : {kKatana, kScabbard}) {
        for (const float degrees : {0.0f, 10.0f, 25.0f, 40.0f}) {
            for (const float yaw : {0.0f, 0.8f, 1.5707963f, 2.6f, 4.0f}) {
                for (const float pitch : {-1.2f, 0.0f, 0.9f, 1.5707963f}) {
                    for (const int late : {0, 1, 3}) {
                        const float slope = std::tan(degrees / 57.29578f);
                        auto hill = [slope](float x, float) { return slope * x; };
                        Pose(yaw, pitch, 50.0f, -20.0f, slope * 50.0f + 110.0f, start);
                        Fallen item;
                        item.Drop(start, kStill, 0.0f, body);
                        const bool ok = Land(item, body, 72.0f, late, hill, &low, &high);
                        Check("ground: lands on a hill", ok);
                        // Not in it, and all of it on it (3 cm away from a 40 degree hill
                        // is 3.9 cm straight up).
                        Check("ground: not inside the hill", low > 2.9f);
                        Check("ground: all of it lies on the hill", high < 4.1f);
                        // Its widest side is along the hill.
                        const float* p = item.place();
                        const float up = (-slope * p[0] + p[2]) / std::hypot(slope, 1.0f);
                        Check("ground: lies on its side there", std::fabs(up) > 0.999f);
                    }
                }
            }
        }
    }

    // Thrown down as fast as it goes, with late answers: still not under the ground.
    for (const int late : {1, 3, 6}) {
        for (const float down : {-300.0f, -1200.0f}) {
            const float velocity[3] = {0.0f, 0.0f, down};
            auto hill = [](float x, float) { return 0.3f * x; };
            Pose(0.4f, 0.2f, 0.0f, 0.0f, 60.0f, start);
            Fallen item;
            item.Drop(start, velocity, -500.0f);
            Check("ground: a fast throw lands",
                  Land(item, kKatana, 72.0f, late, hill, &low, &high));
            Check("ground: a fast throw is not under it", low > 2.9f && high < 4.1f);
        }
    }

    // The same when the first answers never come. At 72 images a second it is over 1 m
    // under the hill by the first one, and still before it would use his feet's height.
    for (const int lost : {4, 8}) {
        const float velocity[3] = {0.0f, 0.0f, -1200.0f};
        auto hill = [](float x, float) { return 0.3f * x; };
        Pose(0.4f, 0.2f, 0.0f, 0.0f, 10.0f, start);
        Fallen item;
        item.Drop(start, velocity, -500.0f);
        Check("ground: lost answers, it lands",
              Land(item, kKatana, 72.0f, 1, hill, &low, &high, lost));
        Check("ground: lost answers, not under it", low > 2.9f && high < 4.1f);
    }

    // Lower than his feet (down a slope or stairs): it lands there, not at his feet.
    auto below = [](float, float) { return -60.0f; };
    Pose(0.0f, 0.0f, 0.0f, 0.0f, -10.0f, start);
    Fallen lower;
    lower.Drop(start, kStill, 0.0f);
    Check("ground: goes down to lower ground", Land(lower, kKatana, 72.0f, 1, below, &low, &high));
    Check("ground: is on the lower ground", Near(low, kThickness, 0.1f));

    // No ground anywhere: his feet's height, as before.
    auto none = [](float, float) { return -1.0e6f; };
    Pose(0.0f, 0.0f, 0.0f, 0.0f, 100.0f, start);
    Fallen lost;
    lost.Drop(start, kStill, 0.0f);
    Land(lost, kKatana, 72.0f, 1, none, &low, &high);
    Check("ground: without a hit, at his feet",
          lost.resting() && Near(lost.place()[14], kThickness, 0.01f));
}

void TestRest() {
    const float at[3] = {-20.0f, 30.0f, 80.0f};
    auto rest = [&at](bool a, float ha, bool b, float hb, bool c, float hc, float balance,
                      RestLine* out) {
        GroundAnswer g{};
        g.hit[0] = a;
        g.hit[1] = b;
        g.hit[2] = c;
        g.height[0] = ha;
        g.height[1] = hb;
        g.height[2] = hc;
        return FindRest(at, g, balance, out);
    };
    RestLine line;
    Check("rest: a dip is bridged", rest(true, 0, true, -20, true, 0, 12.0f, &line) &&
                                        Near(line.height, 0.0f, 0.01f) &&
                                        Near(line.rise, 0.0f, 0.001f));
    Check("rest: a hump tips to the heavy side",
          rest(true, 0, true, 20, true, 0, 12.0f, &line) && Near(line.rise, 0.4f, 0.001f) &&
              Near(line.height + 30.0f * line.rise, 20.0f, 0.01f));
    Check("rest: and the other way", rest(true, 0, true, 20, true, 0, 60.0f, &line) &&
                                         Near(line.rise, -0.4f, 0.001f));
    Check("rest: the tip past an edge does not count",
          rest(true, 5, true, 5, false, 0, 12.0f, &line) && Near(line.rise, 0.0f, 0.001f) &&
              Near(line.height, 5.0f, 0.01f));
    Check("rest: on one point, it is level",
          rest(false, 0, true, 7, false, 0, 12.0f, &line) && Near(line.rise, 0.0f, 0.001f) &&
              Near(line.height, 7.0f, 0.01f));
    Check("rest: on a tall rock, not too steep",
          rest(true, 0, true, 0, true, 300, 12.0f, &line) && Near(line.rise, kMostRise, 0.001f) &&
              Near(line.height + 80.0f * line.rise, 300.0f, 0.05f));
    const float nan = std::numeric_limits<float>::quiet_NaN();
    Check("rest: nothing hit", !rest(false, 0, false, 0, false, 0, 12.0f, &line));
    Check("rest: an unreadable height is not a hit",
          !rest(true, nan, false, 0, false, 0, 12.0f, &line));
}

// The katana's real point, 3.8 cm toward its +Y, and the way it goes in.
void RealTip(const float p[16], float at[3], float into[3]) {
    const float y = tsv::nativedraw::CurveY(85.6f, 600.0f);
    const float lean = 0.1168f;  // 6.7 degrees
    for (int i = 0; i < 3; ++i) {
        at[i] = p[12 + i] + p[4 + i] * y + p[8 + i] * 85.6f;
        into[i] = (p[4 + i] * lean + p[8 + i]) / std::hypot(1.0f, lean);
    }
}

void TestStick() {
    const float pi = 3.1415927f;
    float start[16], tip[3], into[3], low = 0.0f, high = 0.0f;
    // Point down, leaning up to 30 degrees each way, on slopes up to 10 degrees.
    for (const float degrees : {0.0f, 10.0f}) {
        for (const float yaw : {0.0f, 0.9f, 2.2f, 4.5f}) {
            for (const float lean : {-0.5f, 0.0f, 0.5f}) {
                for (const int late : {0, 1, 3}) {
                    const float slope = std::tan(degrees / 57.29578f);
                    auto hill = [slope](float x, float) { return slope * x; };
                    Pose(yaw, pi - lean, 0.0f, 0.0f, 150.0f, start);
                    Fallen item;
                    item.Drop(start, kStill, 0.0f);
                    Check("stick: comes to rest",
                          Land(item, kKatana, 72.0f, late, hill, &low, &high));
                    Check("stick: point down, it sticks in", item.stuck());
                    const float* p = item.place();
                    RealTip(p, tip, into);
                    const float up[3] = {-slope / std::hypot(1.0f, slope), 0.0f,
                                         1.0f / std::hypot(1.0f, slope)};
                    const float above = (tip[2] - slope * tip[0]) * up[2];
                    const float straight =
                        -(into[0] * up[0] + into[1] * up[1] + into[2] * up[2]);
                    Check("stick: its real point is that far in",
                          Near(-above / straight, item.depth(), 0.2f));
                    Check("stick: a few inches", item.depth() >= kStickLeast - 0.01f &&
                                                     item.depth() <= kStickMost + 0.01f);
                    bool same = true;
                    for (int i = 0; i < 11; ++i) {
                        same = same && p[i] == start[i];
                    }
                    Check("stick: keeps its angle", same);
                }
            }
        }
    }

    auto flat = [](float, float) { return 0.0f; };
    // Too far over, the wrong way up, or too slow: it lies down.
    for (const float pitch : {pi - 1.1f, 1.5707963f, 0.0f}) {
        Pose(0.3f, pitch, 0.0f, 0.0f, 150.0f, start);
        Fallen item;
        item.Drop(start, kStill, 0.0f);
        Check("stick: not point first, it lies down",
              Land(item, kKatana, 72.0f, 1, flat, &low, &high) && !item.stuck() &&
                  low > 2.9f && high < 4.1f);
    }
    Pose(0.0f, pi, 0.0f, 0.0f, 90.0f, start);  // its point 4 cm up: under 100 cm/s
    Fallen gentle;
    gentle.Drop(start, kStill, 0.0f);
    Check("stick: too slow, it lies down",
          Land(gentle, kKatana, 72.0f, 1, flat, &low, &high) && !gentle.stuck());

    // Only the katana, and only when it is on.
    Pose(0.0f, pi, 0.0f, 0.0f, 150.0f, start);
    Fallen scabbard;
    scabbard.Drop(start, kStill, 0.0f, kScabbard);
    Check("stick: the scabbard never does",
          Land(scabbard, kScabbard, 72.0f, 1, flat, &low, &high) && !scabbard.stuck());
    Body off = kKatana;
    off.point = false;
    Fallen never;
    never.Drop(start, kStill, 0.0f, off);
    Check("stick: not when it is off",
          Land(never, off, 72.0f, 1, flat, &low, &high) && !never.stuck());
    auto none = [](float, float) { return -1.0e6f; };
    Fallen nothing;
    nothing.Drop(start, kStill, 0.0f);
    Land(nothing, kKatana, 72.0f, 1, none, &low, &high);
    Check("stick: not without a ray's answer", nothing.resting() && !nothing.stuck());

    // Harder throws go further in. A late answer does not move where it goes in.
    float last = 0.0f;
    for (const float down : {-100.0f, -400.0f, -800.0f}) {
        const float velocity[3] = {0.4f * -down, 0.0f, down};
        float first[2] = {};
        for (const int late : {0, 1, 3}) {
            Pose(0.0f, pi - 0.3f, 0.0f, 0.0f, 180.0f, start);
            Fallen item;
            item.Drop(start, velocity, 0.0f);
            Check("stick: a throw sticks in",
                  Land(item, kKatana, 72.0f, late, flat, &low, &high) && item.stuck());
            if (late == 0) {
                first[0] = item.place()[12];
                first[1] = item.depth();
                Check("stick: faster is deeper", item.depth() > last + 0.5f);
                last = item.depth();
            }
            Check("stick: late answers do not move it",
                  Near(item.place()[12], first[0], 3.0f) &&
                      Near(item.depth(), first[1], 0.5f));
        }
    }

    // Pushed in by hand and let go: exactly where it was.
    for (const int late : {1, 3}) {
        for (const float in : {1.0f, 4.0f, 15.0f, 29.0f, 40.0f}) {
            Pose(1.1f, pi - 0.2f, 10.0f, 20.0f, 0.0f, start);
            RealTip(start, tip, into);
            start[14] = -tip[2] + into[2] * in;
            Fallen item;
            item.Drop(start, kStill, 0.0f);
            const bool ok = Land(item, kKatana, 72.0f, late, flat, &low, &high);
            bool same = true;
            for (int i = 0; i < 16; ++i) {
                same = same && item.place()[i] == start[i];
            }
            if (in >= 4.0f && in <= 29.0f) {
                Check("plant: stays exactly where it was let go", ok && item.stuck() && same);
                Check("plant: knows how deep it is", Near(item.depth(), in, 0.1f));
            } else {
                Check("plant: too shallow or too deep, it lies down", ok && !item.stuck());
            }
        }
    }
    // Swung along the ground with its point in it, and let go: that is a throw.
    Pose(0.0f, pi - 0.2f, 0.0f, 0.0f, 0.0f, start);
    RealTip(start, tip, into);
    start[14] = -tip[2] + into[2] * 10.0f;
    const float along[3] = {600.0f, 0.0f, 0.0f};
    Fallen swung;
    swung.Drop(start, along, 0.0f);
    Check("plant: not when it is thrown",
          Land(swung, kKatana, 72.0f, 1, flat, &low, &high) && !swung.stuck());
    Pose(0.0f, pi - 1.2f, 0.0f, 0.0f, 0.0f, start);
    RealTip(start, tip, into);
    start[14] = -tip[2] + into[2] * 10.0f;
    Fallen over;
    over.Drop(start, kStill, 0.0f);
    Check("plant: too far over, it lies down",
          Land(over, kKatana, 72.0f, 1, flat, &low, &high) && !over.stuck());
}

void TestSurface() {
    Check("surface: the list is all there",
          kSurfaceCount == 26 && std::strcmp(SurfaceName(2), "Stone") == 0 &&
              std::strcmp(SurfaceName(6), "Water") == 0 &&
              std::strcmp(SurfaceName(21), "Puddle") == 0 &&
              std::strcmp(SurfaceName(23), "RiverRock") == 0 &&
              std::strcmp(SurfaceName(25), "Ink") == 0);
    Check("surface: others are not known", std::strcmp(SurfaceName(26), "not known") == 0 &&
                                               std::strcmp(SurfaceName(-1), "not known") == 0);
    const float pi = 3.1415927f;
    auto flat = [](float, float) { return 0.0f; };
    float start[16], tip[3], into[3], low = 0.0f, high = 0.0f;
    for (int surface = -1; surface <= 26; ++surface) {
        const bool hard = surface == 2 || surface == 3 || surface == 4 || surface == 6 ||
                          surface == 8 || surface == 12 || surface == 21 || surface == 23;
        g_surface = surface;
        Pose(0.5f, pi - 0.2f, 0.0f, 0.0f, 150.0f, start);
        Fallen thrown;
        thrown.Drop(start, kStill, 0.0f);
        Check("surface: thrown in",
              Land(thrown, kKatana, 72.0f, 1, flat, &low, &high) &&
                  thrown.stuck() == !hard && thrown.surface() == surface);
        Check("surface: lies on what it cannot stick in",
              thrown.stuck() || (low > 2.9f && high < 4.1f));
        RealTip(start, tip, into);
        start[14] += -tip[2] + into[2] * 10.0f;
        Fallen planted;
        planted.Drop(start, kStill, 0.0f);
        Check("surface: pushed in by hand",
              Land(planted, kKatana, 72.0f, 1, flat, &low, &high) &&
                  planted.stuck() == !hard && planted.surface() == surface);
    }
    g_surface = 10;
    Pose(0.5f, 1.5707963f, 0.0f, 0.0f, 100.0f, start);
    Fallen level;
    level.Drop(start, kStill, 0.0f, kScabbard);
    Check("surface: known for what lies down",
          Land(level, kScabbard, 72.0f, 1, flat, &low, &high) && level.surface() == 10);
    g_surface = 9;
}

void TestThrow() {
    float start[16];
    Pose(0.0f, 0.3f, 0.0f, 0.0f, 150.0f, start);
    const float forward[3] = {300.0f, 0.0f, 200.0f};
    Fallen item;
    Check("throw: starts", item.Drop(start, forward, 0.0f));
    float highest = 0.0f;
    for (int i = 0; i < 300; ++i) {
        item.Update(1.0f / 72.0f);
        highest = std::fmax(highest, item.place()[14]);
    }
    // Up for 0.204 s (20.4 cm), then down 167.4 cm in 0.584 s: 0.788 s at 300 cm/s.
    Check("throw: goes up first", Near(highest, 170.4f, 1.5f));
    Check("throw: goes the right distance", Near(item.place()[12], 236.0f, 5.0f));
    Check("throw: lands", item.resting() && Near(item.place()[14], kThickness, 0.01f));

    const float wild[3] = {90000.0f, 0.0f, 0.0f};
    Fallen fast;
    fast.Drop(start, wild, 0.0f);
    fast.Update(0.1f);
    Check("throw: a bad speed is limited", Near(fast.place()[12], kMostSpeed * 0.1f, 1.0f));

    // A long pause in the images does not put it through the floor, or far away.
    Fallen paused;
    paused.Drop(start, forward, 0.0f);
    paused.Update(30.0f);
    Check("throw: a long pause is short for it",
          paused.place()[14] > kThickness && paused.place()[12] < 80.0f);

    // Let go below the floor, such as on stairs: up to it, without falling.
    Fallen low;
    Pose(0.0f, 0.0f, 0.0f, 0.0f, -20.0f, start);
    low.Drop(start, kStill, 0.0f);
    for (int i = 0; i < 60; ++i) {
        low.Update(1.0f / 72.0f);
    }
    Check("throw: below the floor comes up to it",
          low.resting() && Near(low.place()[14], kThickness, 0.01f));
}

void TestBad() {
    const float nan = std::numeric_limits<float>::quiet_NaN();
    float start[16];
    Pose(0.0f, 0.0f, 0.0f, 0.0f, 100.0f, start);
    const float bad[3] = {0.0f, nan, 0.0f};
    Fallen item;
    Check("bad: speed refused", !item.Drop(start, bad, 0.0f) && !item.active());
    Check("bad: floor refused", !item.Drop(start, kStill, nan) && !item.active());
    start[0] = 0.0f;
    Check("bad: collapsed refused", !item.Drop(start, kStill, 0.0f) && !item.active());
    const float at[3] = {0.0f, 0.0f, 100.0f};
    Check("bad: nothing to reach", item.Distance(at, kHandle) > 1.0e8f);
    Pose(0.0f, 0.0f, 0.0f, 0.0f, 100.0f, start);
    item.Drop(start, kStill, 0.0f);
    Check("bad: a lost hand cannot reach", item.Distance(bad, kHandle) > 1.0e8f);
    item.Update(nan);
    Check("bad: an unreadable time does nothing", item.place()[14] == 100.0f);
    item.Clear();
    Check("bad: cleared", !item.active() && !item.resting());
}

void TestReach() {
    float start[16];
    Pose(0.0f, 1.5707963f, 1000.0f, 2000.0f, 50.0f, start);  // its Z is world X
    Fallen item;
    item.Drop(start, kStill, 0.0f);
    const float handle[3] = {990.0f, 2000.0f, 60.0f};
    Check("reach: at the handle", Near(item.Distance(handle, kHandle), 10.0f, 0.1f));
    const float tip[3] = {1085.0f, 2000.0f, 50.0f};
    Check("reach: not by the blade", item.Distance(tip, kHandle) > kReach);
    Check("reach: anywhere on the scabbard", item.Distance(tip, kScabbardBody) < 1.0f);
    const float past[3] = {1100.0f, 2000.0f, 50.0f};
    Check("reach: past its end", Near(item.Distance(past, kScabbardBody), 11.5f, 0.1f));
}

void TestPickUpReach() {
    Check("pick up: from 2 m with the force pull", PickUpReach(false) == kPullReach);
    Check("pick up: close without it", PickUpReach(true) == kReach && kReach < kPullReach);
}

void TestSpeed() {
    HandSpeed hand;
    float at[3] = {0.0f, 0.0f, 0.0f};
    for (int i = 0; i < 30; ++i) {
        at[0] += 300.0f / 72.0f;
        at[2] -= 100.0f / 72.0f;
        hand.Add(at, 1.0f / 72.0f);
    }
    Check("speed: steady", Near(hand.velocity()[0], 300.0f, 2.0f) &&
                               Near(hand.velocity()[2], -100.0f, 2.0f));
    for (int i = 0; i < 15; ++i) {
        hand.Add(at, 1.0f / 72.0f);
    }
    Check("speed: stopping first is not a throw", std::fabs(hand.velocity()[0]) < 5.0f);
    at[0] += 5000.0f;
    hand.Add(at, 2.0f);
    Check("speed: a gap is not a throw", hand.velocity()[0] == 0.0f);
    at[0] += 1.0f;
    hand.Add(at, 1.0f / 72.0f);
    Check("speed: starts again after it", hand.velocity()[0] == 0.0f);
}

void TestPull() {
    float from[16], hand[16], out[16];
    Pose(0.4f, 1.5f, -31000.0f, -656000.0f, 4700.0f, from);
    for (const float distance : {0.0f, 100.0f, 200.0f, 5000.0f}) {
        ForcePull pull;
        Check("pull: nothing until it starts", !pull.Update(0.01f, from, out));
        Check("pull: starts", pull.Start(from, distance, kPullSpeed) && pull.active());
        float time = 0.0f, step = 0.0f, last[3] = {from[12], from[13], from[14]};
        float first = -1.0f, end = 0.0f;
        bool rigid = true;
        for (int i = 0; i < 400; ++i) {
            // The hand moves while it comes.
            Pose(-0.8f + 0.01f * i, 0.2f, -30950.0f + 0.5f * i, -655900.0f, 4810.0f, hand);
            time += 1.0f / 72.0f;
            const bool going = pull.Update(1.0f / 72.0f, hand, out);
            const float* now = going ? out : hand;
            rigid = rigid && tsv::nativesword::Rigid(now);
            const float moved =
                std::hypot(now[12] - last[0], now[13] - last[1], now[14] - last[2]);
            first = first < 0.0f ? moved : first;
            step = std::fmax(step, moved);
            for (int k = 0; k < 3; ++k) {
                last[k] = now[12 + k];
            }
            if (!going) {
                end = moved;
                break;
            }
        }
        const float wanted = distance <= kReach
                                 ? tsv::weapon::SnapSeconds(distance)
                                 : std::fmax(kPullNear, std::fmin(kPullFar, distance)) / kPullSpeed;
        Check("pull: takes the right time", Near(time, wanted, 2.0f / 72.0f));
        Check("pull: rigid all the way", rigid);
        if (distance > kReach) {  // a snap is over in a few images
            Check("pull: starts and ends gently", first < 0.5f * step && end < 0.8f * step);
        }
        Check("pull: stops", !pull.active() && !pull.Update(0.01f, hand, out));
    }
    ForcePull pull;
    const float bad[16] = {};
    Check("pull: a collapsed start is refused", !pull.Start(bad, 10.0f, kPullSpeed) && !pull.active());
    pull.Start(from, 100.0f, kPullSpeed);
    Check("pull: a hand that cannot be read ends it",
          !pull.Update(0.01f, bad, out) && !pull.active());

    const float nan = std::numeric_limits<float>::quiet_NaN();
    for (const float speed : {0.0f, -50.0f, 19.0f, 1001.0f, nan}) {
        Check("pull: a speed that makes no sense is the default",
              ValidPullSpeed(speed) == kPullSpeed);
    }
    for (const float speed : {20.0f, 85.0f, 1000.0f}) {
        Check("pull: the player's own speed is used", ValidPullSpeed(speed) == speed);
        pull.Start(from, 100.0f, speed);
        float time = 0.0f;
        Pose(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, hand);
        while (time < 20.0f && pull.Update(0.001f, hand, out)) {
            time += 0.001f;
        }
        Check("pull: and it takes that long", Near(time, 100.0f / speed, 0.01f));
    }
}

void TestTravel() {
    // The real fast travel: START 9.35 s before it, Y 2.25 s before. The last image in
    // play was just after START.
    TravelWatch watch;
    uint64_t now = 1000000;
    int clock = 300000;
    const auto play = [&](int ms, uint64_t start, uint64_t y) {
        bool any = false;
        for (int t = 0; t < ms; t += 14) {
            now += 14;
            clock += 20;
            any = any || watch.Update(clock, now, start, y) != Moved::No;
        }
        return any;
    };
    Check("travel: playing is not one", !play(5000, 0, 0));
    Check("travel: nor are START and Y in play", !play(3000, now, now + 500));
    uint64_t start = now - 50;
    now += 9300;
    Check("travel: START, then Y, then a new clock",
          watch.Update(121, now, start, start + 7100) == Moved::Travelled);
    clock = 121;
    Check("travel: only once", !play(5000, start, start + 7100));

    // The probable death: no menu. Y was pressed on the screen after it.
    now += 2500;
    Check("travel: an old START and Y are not a fast travel",
          watch.Update(82, now, start, start + 7100) == Moved::Loaded);
    clock = 82;
    play(5000, start, start + 7100);
    const uint64_t died = now;
    now += 2500;
    Check("travel: Y after dying is not a fast travel",
          watch.Update(60, now, start, died + 1000) == Moved::Loaded);
    clock = 60;
    play(5000, start, died + 1000);

    // Loading a save: START, but no Y after it.
    start = now - 50;
    const uint64_t oldY = start - 3000;
    now += 8000;
    Check("travel: loading a save is not a fast travel",
          watch.Update(40, now, start, oldY) == Moved::Loaded);
    clock = 40;
    play(3000, start, oldY);

    // Opening the map, pressing Y and closing it again, then dying later.
    start = now - 50;
    const uint64_t y = now + 2000;
    now += 4000;
    Check("travel: closing the map is not one",
          watch.Update(clock + 20, now, start, y) == Moved::No);
    clock += 20;
    play(6000, start, y);
    now += 2500;
    Check("travel: nor is dying after that", watch.Update(50, now, start, y) == Moved::Loaded);

    TravelWatch fresh;
    Check("travel: the first clock is not one",
          fresh.Update(50, 5000, 4900, 4950) == Moved::No);
}

}  // namespace

int main() {
    TestFall();
    TestGround();
    TestRest();
    TestStick();
    TestSurface();
    TestThrow();
    TestBad();
    TestReach();
    TestPickUpReach();
    TestSpeed();
    TestPull();
    TestTravel();
    std::printf("native_drop: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
