// Offline checks for Jin's hands on the reins (ReinAnchor.h): the reins' ends from the
// horse's joints, the fist, the game's hand and the made one, and the hold's easing and
// letting go. Run: build\bin\rein_anchor_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <vector>

#include "game/HiltAnchor.h"
#include "game/ReinAnchor.h"

using namespace tsv;
using nativearms::HandTarget;
using reinanchor::Event;
using reinanchor::Source;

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

float Apart(const float a[3], const float b[3]) {
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

bool Same(const HandTarget& a, const HandTarget& b, float tolerance) {
    return Apart(a.wrist, b.wrist) <= tolerance && Apart(a.fingers, b.fingers) <= tolerance &&
           Apart(a.thumb, b.thumb) <= tolerance;
}

bool Unit(const float v[3]) { return Near(std::sqrt(nativearms::Dot(v, v)), 1.0f, 1.0e-4f); }

constexpr float kNan = std::numeric_limits<float>::quiet_NaN();

// A rigid joint: turned by `yaw` about up and `pitch` about its left, at (x, y, z).
void Pose(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    std::memcpy(out, m, sizeof(m));
}

// A horse of 122 joints with joint 8 at `rider`, and its rein ends at `ends` in that frame.
std::vector<float> Horse(const float rider[16], const float ends[2][3]) {
    std::vector<float> joints(reinanchor::kHorseJoints * 16, 0.0f);
    for (uint32_t j = 0; j < reinanchor::kHorseJoints; ++j) {
        joints[j * 16] = joints[j * 16 + 5] = joints[j * 16 + 10] = joints[j * 16 + 15] = 1.0f;
    }
    std::memcpy(joints.data() + reinanchor::kRider * 16, rider, 16 * sizeof(float));
    for (int side = 0; side < 2; ++side) {
        float* end = joints.data() + reinanchor::kEnds[side] * 16;
        nativedraw::ToModel(ends[side], rider, end + 12);
    }
    return joints;
}

// A joint as the game has the hand: left fingers +X and thumb -Z, right fingers -X and
// thumb +Z.
void Joint(int side, const HandTarget& hand, float out[16]) {
    const float sign = side == 0 ? 1.0f : -1.0f;
    float x[3], z[3], y[3];
    for (int k = 0; k < 3; ++k) {
        x[k] = sign * hand.fingers[k];
        z[k] = -sign * hand.thumb[k];
    }
    nativearms::Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = hand.wrist[k];
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

void TestEnds() {
    const float recorded[2][3] = {
        {reinanchor::kRecorded[0][0], reinanchor::kRecorded[0][1], reinanchor::kRecorded[0][2]},
        {reinanchor::kRecorded[1][0], reinanchor::kRecorded[1][1], reinanchor::kRecorded[1][2]}};
    Check("ends: the recorded ones are a pair",
          Near(Apart(recorded[0], recorded[1]), reinanchor::kApart, 0.1f) &&
              recorded[0][1] > recorded[1][1]);
    for (const float yaw : {0.0f, 1.3f, -2.9f}) {
        for (const float pitch : {0.0f, 0.12f, -0.2f}) {
            float rider[16];
            Pose(yaw, pitch, -31.0f, 4.0f, 90.0f, rider);
            const std::vector<float> horse = Horse(rider, recorded);
            float ends[2][3] = {};
            const bool ok = reinanchor::Ends(horse.data(), reinanchor::kHorseJoints, ends);
            Check("ends: read in the rider's frame",
                  ok && Apart(ends[0], recorded[0]) < 0.01f && Apart(ends[1], recorded[1]) < 0.01f);
        }
    }
    float rider[16];
    Pose(0.7f, 0.0f, 10.0f, 20.0f, 30.0f, rider);
    const float keep[2][3] = {{1.0f, 2.0f, 3.0f}, {4.0f, 5.0f, 6.0f}};
    const auto untouched = [&](const char* name, const std::vector<float>& horse, uint32_t count) {
        float ends[2][3];
        std::memcpy(ends, keep, sizeof(ends));
        Check(name, !reinanchor::Ends(horse.data(), count, ends) &&
                        std::memcmp(ends, keep, sizeof(ends)) == 0);
    };
    const std::vector<float> good = Horse(rider, recorded);
    untouched("ends: another skeleton", good, 123);
    untouched("ends: no skeleton", good, 0);
    float none[2][3];
    Check("ends: no joints", !reinanchor::Ends(nullptr, reinanchor::kHorseJoints, none));
    {
        std::vector<float> horse = good;
        horse[reinanchor::kRider * 16] = 2.0f;  // stretched
        untouched("ends: a rider that is not rigid", horse, reinanchor::kHorseJoints);
    }
    {
        const float close[2][3] = {{19.6f, 5.0f, 93.6f}, {19.7f, -5.0f, 94.2f}};
        untouched("ends: not 25 cm apart", Horse(rider, close), reinanchor::kHorseJoints);
    }
    {
        const float swapped[2][3] = {{recorded[1][0], recorded[1][1], recorded[1][2]},
                                     {recorded[0][0], recorded[0][1], recorded[0][2]}};
        untouched("ends: the left one on the right", Horse(rider, swapped),
                  reinanchor::kHorseJoints);
    }
    {
        const float low[2][3] = {{19.6f, 12.5f, 10.0f}, {19.7f, -12.6f, 10.0f}};
        untouched("ends: too near the rider", Horse(rider, low), reinanchor::kHorseJoints);
        const float high[2][3] = {{19.6f, 12.5f, 160.0f}, {19.7f, -12.6f, 160.0f}};
        untouched("ends: too far from the rider", Horse(rider, high), reinanchor::kHorseJoints);
    }
    {
        std::vector<float> horse = good;
        horse[reinanchor::kEnds[1] * 16 + 13] = kNan;
        untouched("ends: a place that cannot be read", horse, reinanchor::kHorseJoints);
    }
}

// The fist's middle is where the game's grips on the hilt hold it (HiltAnchor.h).
void TestFist() {
    for (const float yaw : {0.0f, 0.9f, -2.4f}) {
        for (const float pitch : {0.0f, 1.1f, 2.9f}) {
            float sword[16];
            Pose(yaw, pitch, 12.0f, -30.0f, 95.0f, sword);
            HandTarget right{}, left{};
            float fist[3], want[3];
            Check("fist: the right grip", hilt::Grip(sword, 0.0f, &right));
            reinanchor::Fist(1, right, fist);
            const float middle[3] = {0.0f, 0.0f, 0.5f * (-1.8f + 5.3f)};
            nativedraw::ToModel(middle, sword, want);
            Check("fist: the right one holds the hilt where its fingers do",
                  Apart(fist, want) < 0.05f);
            Check("fist: the left grip", hilt::LeftGrip(sword, 0.0f, 0.0f, &left));
            reinanchor::Fist(0, left, fist);
            const float lower[3] = {0.0f, 0.0f, 0.5f * (-15.1f - 9.2f)};
            nativedraw::ToModel(lower, sword, want);
            Check("fist: the left one holds the hilt where its fingers do",
                  Apart(fist, want) < 0.05f);
        }
    }
    // The palm faces the hilt.
    float sword[16];
    Pose(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, sword);
    HandTarget right{};
    hilt::Grip(sword, 0.0f, &right);
    float palm[3];
    reinanchor::Palm(1, right, palm);
    const float toAxis[3] = {-right.wrist[0], -right.wrist[1], 0.0f};
    Check("fist: the right palm faces the hilt", nativearms::Dot(palm, toAxis) > 0.0f);
    HandTarget left{};
    hilt::LeftGrip(sword, 0.0f, 0.0f, &left);
    reinanchor::Palm(0, left, palm);
    const float toLeft[3] = {-left.wrist[0], -left.wrist[1], 0.0f};
    Check("fist: the left palm faces the hilt", nativearms::Dot(palm, toLeft) > 0.0f);
}

void TestFromJoint() {
    float sword[16];
    Pose(0.4f, 0.8f, 3.0f, -7.0f, 100.0f, sword);
    HandTarget hands[2]{};
    hilt::LeftGrip(sword, -2.0f, 0.3f, &hands[0]);
    hilt::Grip(sword, -3.0f, &hands[1]);
    for (int side = 0; side < 2; ++side) {
        float joint[16];
        Joint(side, hands[side], joint);
        HandTarget back{};
        Check("joint: read as a hand", reinanchor::FromJoint(side, joint, &back) &&
                                           Same(back, hands[side], 0.02f));
    }
    float right[16];
    Check("joint: the same as the hilt's", hilt::HandJoint(hands[1], right));
    HandTarget back{};
    Check("joint: the right hand's joint as HiltAnchor makes it",
          reinanchor::FromJoint(1, right, &back) && Same(back, hands[1], 0.02f));
    right[0] = 3.0f;
    Check("joint: not rigid", !reinanchor::FromJoint(1, right, &back));
}

void TestMade() {
    const float ends[2][3] = {{19.6f, 11.8f, 93.6f}, {19.7f, -13.3f, 94.2f}};
    HandTarget made[2]{};
    for (int side = 0; side < 2; ++side) {
        Check("made: a hand", reinanchor::Made(side, ends[side], &made[side]));
        const HandTarget& h = made[side];
        float fist[3], palm[3];
        reinanchor::Fist(side, h, fist);
        reinanchor::Palm(side, h, palm);
        const float in = side == 0 ? -1.0f : 1.0f;
        Check("made: the fist on the rein's end", Apart(fist, ends[side]) < 0.01f);
        Check("made: unit directions", Unit(h.fingers) && Unit(h.thumb));
        Check("made: the thumb square to the fingers",
              Near(nativearms::Dot(h.fingers, h.thumb), 0.0f, 1.0e-4f));
        Check("made: the fingers forward, down and in",
              h.fingers[0] > 0.85f && h.fingers[2] < -0.2f && h.fingers[1] * in > 0.1f);
        Check("made: 20 degrees down", Near(std::asin(-h.fingers[2]), reinanchor::kDown, 1.0e-4f));
        Check("made: the thumb on top, turned in", h.thumb[2] > 0.75f && h.thumb[1] * in > 0.2f);
        Check("made: the palm in and a little down", palm[1] * in > 0.5f && palm[2] < -0.1f);
        Check("made: the wrist behind the fist", h.wrist[0] < fist[0] - 5.0f);
        Check("made: about a hand from the fist", Apart(h.wrist, fist) > 7.0f &&
                                                     Apart(h.wrist, fist) < 10.0f);
    }
    // Mirrored, apart from the fists' sizes (the right one is longer).
    const float mirror[3] = {ends[1][0], -ends[1][1], ends[1][2]};
    HandTarget left{};
    reinanchor::Made(0, mirror, &left);
    Check("made: the hands mirror each other",
          Near(left.fingers[0], made[1].fingers[0], 1.0e-5f) &&
              Near(left.fingers[1], -made[1].fingers[1], 1.0e-5f) &&
              Near(left.fingers[2], made[1].fingers[2], 1.0e-5f) &&
              Near(left.thumb[0], made[1].thumb[0], 1.0e-5f) &&
              Near(left.thumb[1], -made[1].thumb[1], 1.0e-5f) &&
              Near(left.thumb[2], made[1].thumb[2], 1.0e-5f));
    const float bad[3] = {kNan, 0.0f, 90.0f};
    HandTarget none{};
    Check("made: not at an end that cannot be read", !reinanchor::Made(0, bad, &none));
}

void TestOnRein() {
    const float end[3] = {19.7f, -13.3f, 94.2f};
    HandTarget made{};
    reinanchor::Made(1, end, &made);
    // The game's hand: turned a little from the made one, its fist `off` cm up from the end.
    const auto game = [&](float off, float out[16]) {
        HandTarget h = made;
        const float c = std::cos(0.3f), s = std::sin(0.3f);
        const float f[3] = {h.fingers[0] * c - h.fingers[1] * s,
                            h.fingers[0] * s + h.fingers[1] * c, h.fingers[2]};
        const float t[3] = {h.thumb[0] * c - h.thumb[1] * s, h.thumb[0] * s + h.thumb[1] * c,
                            h.thumb[2]};
        std::memcpy(h.fingers, f, sizeof(f));
        std::memcpy(h.thumb, t, sizeof(t));
        float fist[3];
        reinanchor::Fist(1, h, fist);
        for (int k = 0; k < 3; ++k) {
            h.wrist[k] += end[k] - fist[k] + (k == 2 ? off : 0.0f);
        }
        Joint(1, h, out);
    };
    float joint[16];
    HandTarget out{}, own{};
    float gap = 0.0f;
    game(5.0f, joint);
    reinanchor::FromJoint(1, joint, &own);
    Check("on: the game's hand on the rein is used",
          reinanchor::OnRein(1, end, joint, &out, &gap) == Source::Game && Same(out, own, 1.0e-4f) &&
              Near(gap, 5.0f, 0.01f));
    game(20.0f, joint);
    Check("on: one away from it is not",
          reinanchor::OnRein(1, end, joint, &out, &gap) == Source::Made && Same(out, made, 1.0e-4f) &&
              Near(gap, 20.0f, 0.01f));
    game(reinanchor::kGameNear + 2.0f, joint);
    Check("on: near the limit, the made one first",
          reinanchor::OnRein(1, end, joint, &out, &gap, Source::Made) == Source::Made);
    Check("on: and the game's is kept once it is used",
          reinanchor::OnRein(1, end, joint, &out, &gap, Source::Game) == Source::Game);
    game(reinanchor::kGameNear + reinanchor::kGameKeep + 1.0f, joint);
    Check("on: but not far past it",
          reinanchor::OnRein(1, end, joint, &out, &gap, Source::Game) == Source::Made);
    Check("on: no game hand, the made one",
          reinanchor::OnRein(1, end, nullptr, &out, &gap) == Source::Made && gap == -1.0f &&
              Same(out, made, 1.0e-4f));
    game(0.0f, joint);
    joint[5] = 4.0f;
    Check("on: a game hand that is not rigid is not used",
          reinanchor::OnRein(1, end, joint, &out, &gap) == Source::Made && gap == -1.0f);
    const float bad[3] = {kNan, kNan, kNan};
    Check("on: nothing at an end that cannot be read",
          reinanchor::OnRein(1, bad, nullptr, &out, &gap) == Source::None);
    // The game's hand where the hold is made: either one is the same.
    Joint(1, made, joint);
    Check("on: the made hand is a game hand on the rein",
          reinanchor::OnRein(1, end, joint, &out, &gap) == Source::Game && gap < 0.01f &&
              Same(out, made, 1.0e-4f));
}

void TestBeyond() {
    const reinanchor::Travel t;
    const auto beyond = [&](float x, float y, float z) {
        const float moved[3] = {x, y, z};
        return reinanchor::Beyond(t, moved);
    };
    Check("travel: still", beyond(0.0f, 0.0f, 0.0f) == 0.0f);
    Check("travel: a full pull back", beyond(-25.0f, 0.0f, 0.0f) == 0.0f);
    Check("travel: a full stop and more", beyond(-30.0f, 0.0f, 5.0f) == 0.0f);
    Check("travel: a full turn to either side",
          beyond(0.0f, 30.0f, 0.0f) == 0.0f && beyond(0.0f, -30.0f, 0.0f) == 0.0f);
    Check("travel: pushed forward", beyond(25.0f, 0.0f, 0.0f) == 0.0f);
    Check("travel: the bob of the ride", beyond(-10.0f, 5.0f, -10.0f) == 0.0f);
    Check("travel: back too far", Near(beyond(-40.0f, 0.0f, 0.0f), 10.0f, 1.0e-4f));
    Check("travel: to a side too far", Near(beyond(0.0f, -45.0f, 0.0f), 15.0f, 1.0e-4f));
    Check("travel: raised", Near(beyond(0.0f, 0.0f, 40.0f), 30.0f, 1.0e-4f));
    Check("travel: two ways at once", Near(beyond(-33.0f, 34.0f, 0.0f), 5.0f, 1.0e-4f));
    Check("travel: not a number is far", beyond(kNan, 0.0f, 0.0f) > 1000.0f);
}

void TestHold() {
    const float at[3] = {30.0f, -12.0f, 115.0f};
    const auto moved = [&](float x, float y, float z, float out[3]) {
        out[0] = at[0] + x;
        out[1] = at[1] + y;
        out[2] = at[2] + z;
    };
    reinanchor::Hold hold;
    Check("hold: nothing yet", hold.Update(false, at, 0.011f) == Event::None && !hold.held() &&
                                   hold.weight() == 0.0f);
    Check("hold: takes it", hold.Update(true, at, 0.0f) == Event::Took && hold.held() &&
                                hold.on() && hold.weight() == 0.0f);
    hold.Update(true, at, reinanchor::Hold::kTake * 0.5f);
    Check("hold: half way, half there", Near(hold.weight(), 0.5f, 1.0e-4f));
    hold.Update(true, at, reinanchor::Hold::kTake * 0.5f);
    Check("hold: there in the hilt's time", Near(hold.weight(), 1.0f, 1.0e-5f));
    float p[3];
    moved(-25.0f, 10.0f, 0.0f, p);
    Check("hold: steering keeps it", hold.Update(true, p, 0.011f) == Event::None && hold.on() &&
                                         hold.beyond() == 0.0f && hold.weight() == 1.0f);
    moved(-50.0f, 0.0f, 0.0f, p);
    Check("hold: 20 cm past is still on it", hold.Update(true, p, 0.011f) == Event::None &&
                                                 hold.on() && Near(hold.beyond(), 20.0f, 1.0e-4f));
    moved(0.0f, 0.0f, 40.0f, p);
    Check("hold: lets go 30 cm past", hold.Update(true, p, 0.0f) == Event::Away && !hold.on() &&
                                          hold.held() && hold.weight() == 1.0f);
    hold.Update(true, p, reinanchor::Hold::kLeave * 0.5f);
    Check("hold: half way back", Near(hold.weight(), 0.5f, 1.0e-4f));
    moved(0.0f, 0.0f, 30.0f, p);
    Check("hold: not again at 20 cm", hold.Update(true, p, 0.011f) == Event::None && !hold.on());
    moved(0.0f, 0.0f, 20.0f, p);
    Check("hold: again within 15", hold.Update(true, p, 0.011f) == Event::Back && hold.on());
    const float unknown[3] = {kNan, kNan, kNan};
    const float before = hold.weight();
    Check("hold: a lost controller changes nothing",
          hold.Update(true, unknown, 0.011f) == Event::None && hold.on() &&
              hold.weight() > before);
    Check("hold: and a bad time step neither",
          hold.Update(true, at, kNan) == Event::None && hold.weight() > before);
    Check("hold: lets go with the grip", hold.Update(false, at, 0.0f) == Event::LetGo &&
                                             !hold.held() && !hold.on());
    hold.Update(false, at, 1.0f);
    Check("hold: and is back with the controller", hold.weight() == 0.0f);
    Check("hold: no second let go", hold.Update(false, at, 0.011f) == Event::None);
    // A new grab starts from where it is taken.
    float far[3];
    moved(-60.0f, 0.0f, 0.0f, far);
    Check("hold: taken again elsewhere", hold.Update(true, far, 0.011f) == Event::Took);
    Check("hold: and measured from there", hold.Update(true, far, 0.011f) == Event::None &&
                                               hold.beyond() == 0.0f);
    reinanchor::Hold lost;
    Check("hold: not taken without a controller",
          lost.Update(true, unknown, 0.011f) == Event::None && !lost.held());
    Check("hold: but when it is seen", lost.Update(true, at, 0.011f) == Event::Took);
}

// The hand that holds the reins glides from the controller onto them, as onto the hilt.
void TestGlide() {
    const float end[3] = {19.6f, 11.8f, 93.6f};
    HandTarget grip{};
    reinanchor::Made(0, end, &grip);
    HandTarget hand{};
    const float wrist[3] = {35.0f, 14.0f, 118.0f};
    const float fingers[3] = {0.0f, 0.0f, 1.0f};
    const float thumb[3] = {0.0f, 1.0f, 0.0f};
    std::memcpy(hand.wrist, wrist, sizeof(wrist));
    std::memcpy(hand.fingers, fingers, sizeof(fingers));
    std::memcpy(hand.thumb, thumb, sizeof(thumb));
    HandTarget none = hand;
    hilt::Glide(grip, 0.0f, &none);
    Check("glide: none at 0", Same(none, hand, 1.0e-6f));
    HandTarget all = hand;
    hilt::Glide(grip, 1.0f, &all);
    Check("glide: all of it at 1", Same(all, grip, 1.0e-5f));
    HandTarget half = hand;
    hilt::Glide(grip, 0.5f, &half);
    float fist[3];
    reinanchor::Fist(0, all, fist);
    Check("glide: half way between", Apart(half.wrist, hand.wrist) > 1.0f &&
                                         Apart(half.wrist, grip.wrist) > 1.0f &&
                                         Unit(half.fingers) && Unit(half.thumb));
    Check("glide: the fist ends on the rein", Apart(fist, end) < 0.01f);
}

}  // namespace

int main() {
    TestEnds();
    TestFist();
    TestFromJoint();
    TestMade();
    TestOnRein();
    TestBeyond();
    TestHold();
    TestGlide();
    std::printf("rein_anchor_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
