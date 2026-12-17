// Offline checks for the drawn blade in an enemy's body (src/game/BladeBody.h, docs/BLADE-IN-BODY.md). Run:
//   build\bin\blade_body_selftest.exe
// Swings of the katana and the tanto at a standing man (the bones of a 180 cm one), image by image: a
// slash across his chest, slow and fast; one that kills; a stab to its depth, sideways in the wound and out
// again; a slow press; a hand that goes on past the limits; a man who walks into a still blade.

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/BladeBody.h"
#include "game/HeldBlade.h"
#include "game/ShieldStop.h"

namespace bb = tsv::bladebody;
namespace bt = tsv::bladetouch;
namespace rd = tsv::ragdoll;
namespace wc = tsv::weaponcollide;

namespace {

int g_checks = 0, g_failures = 0;
void Check(const char* what, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

const bb::Config kOn = bb::Parse(true, "");

// A man standing at `at` (his feet), facing -Y, the player at the origin facing +Y. Z up.
bb::Body Man(float x, float y, uintptr_t id = 7) {
    static constexpr float kAt[rd::kRoles][3] = {
        {0, 0, 95},    {0, 0, 108},  {0, 0, 125},    {0, 0, 150},   {0, 0, 160},  {-18, 0, 143},
        {-30, 0, 118}, {-34, -8, 95}, {18, 0, 143},  {30, 0, 118},  {34, -8, 95}, {-10, 0, 90},
        {-11, -2, 50}, {-11, 2, 10}, {10, 0, 90},    {11, -2, 50},  {11, 2, 10}};
    float bones[rd::kRoles][16] = {};
    for (int r = 0; r < rd::kRoles; ++r) {
        for (int k = 0; k < 4; ++k) bones[r][k * 5] = 1.0f;
        bones[r][12] = kAt[r][0] + x;
        bones[r][13] = kAt[r][1] + y;
        bones[r][14] = kAt[r][2];
    }
    bb::Body b;
    Check("a man's pose is a body", bb::BodyOf(bones, 1.0f, &b) && b.count == 17);
    b.id = id;
    return b;
}

// The weapon with its hand at `hand`, its blade along `way`.
void FrameAt(const float hand[3], const float way[3], float handZ, float out[16]) {
    float z[3], x[3], y[3];
    const float l = std::sqrt(bt::Dot(way, way));
    for (int k = 0; k < 3; ++k) z[k] = way[k] / l;
    const float up[3] = {0, std::fabs(z[2]) > 0.9f ? 1.0f : 0.0f, std::fabs(z[2]) > 0.9f ? 0.0f : 1.0f};
    bt::Cross(up, z, x);
    const float lx = std::sqrt(bt::Dot(x, x));
    for (float& v : x) v /= lx;
    bt::Cross(z, x, y);
    for (int k = 0; k < 3; ++k) {
        out[k] = x[k];
        out[4 + k] = y[k];
        out[8 + k] = z[k];
        out[12 + k] = hand[k] - z[k] * handZ;
    }
    out[3] = out[7] = out[11] = 0.0f;
    out[15] = 1.0f;
}

// How deep the drawn blade is in any bone of his (cm; 0 outside).
float DeepIn(const wc::Shape& s, const float frame[16], const bt::Correction& fix, const bb::Body& b) {
    float P[wc::kPoints][3], most = 0.0f;
    wc::Points(s, frame, fix, P);
    for (int i = 0; i < b.count; ++i) most = std::fmax(most, -bb::NearCap(P, b.caps[i]).gap);
    return most;
}

struct Seen {
    int began = 0, ended = 0;
    bb::Story last;
    float deepest = 0.0f;   // while it was held within its limits
    float heldFor = 0.0f;
    float firstKind = 0;
    float left = 0.0f;      // cm the drawn blade is from the player's at the end
    float give = 0.0f;
};

const wc::Shape kKatana = wc::ShapeOf(tsv::heldblade::Katana(0.0f));

// A level slash at chest height: the blade turns round the hand from `from` to `to` degrees (0 straight ahead) at
// `cmS` at the tip, then stays there `rest` s. `kill` the image after the contact.
Seen Slash(const bb::Body& man, float from, float to, float cmS, float dt, float rest, const bb::Config& c,
           bool kill = false, float power = NAN) {
    bb::Contact contact;
    Seen s;
    const float rate = cmS / (85.0f - kKatana.hand[2]) * 57.29578f * (to > from ? 1.0f : -1.0f);
    float angle = from, stays = 0.0f;
    bool told = false;
    while (stays <= rest) {
        const float a = angle / 57.29578f, hand[3] = {0, 0, 128}, way[3] = {std::sin(a), std::cos(a), 0.0f};
        float frame[16];
        FrameAt(hand, way, kKatana.hand[2], frame);
        const bb::Result r = contact.Update(frame, kKatana, 1.0f, &man, 1, c, true, dt, bt::kTurnLength);
        s.began += r.began ? 1 : 0;
        s.ended += r.ended ? 1 : 0;
        if (r.ended) s.last = r.story;
        if (r.held) {
            s.heldFor += dt;
            s.give = std::fmax(s.give, r.give);
            const float turn = bt::Angle(r.fix) * 57.29578f;
            if (turn < c.turn - 0.5f) s.deepest = std::fmax(s.deepest, DeepIn(kKatana, frame, r.fix, man));
            if (kill) contact.Landed(man.id, 1.0f, true);
            else if (!told && std::isfinite(power)) contact.Landed(man.id, power, false);
            told = true;
        }
        s.left = r.push;
        if (angle != to) angle = to > from ? std::fmin(to, angle + rate * dt) : std::fmax(to, angle + rate * dt);
        else stays += dt;
    }
    return s;
}

void TestSlash() {
    const bb::Body man = Man(0, 62);
    for (const float dt : {1.0f / 90.0f, 1.0f / 60.0f, 1.0f / 31.0f}) {
        for (const float cmS : {600.0f, 1400.0f, 2700.0f}) {
            char name[160];
            const Seen s = Slash(man, 80, -40, cmS, dt, 2.0f, kOn);
            std::snprintf(name, sizeof(name), "a slash at %.0f cm/s, %.0f images a second: held %.2f s, %.1f cm deep, let go: %s",
                          cmS, 1.0f / dt, s.heldFor, s.deepest, bb::EndName(s.last.end));
            Check(name, s.began == 1 && s.ended == 1 && s.last.kind == bb::Kind::Slash && s.heldFor >= 0.1f && s.heldFor <= 0.85f);
            std::snprintf(name, sizeof(name), "  it does not go through: %.1f cm deep at %.0f cm/s", s.deepest, cmS);
            Check(name, s.deepest > 0.5f && s.deepest <= 10.0f);
            Check("  and is the player's again after", s.left < 0.1f);
            Check("  his bone gives", s.give > 1.0f && s.give <= kOn.give + 1e-3f);
        }
    }
    // A slash that stops in him stays, when the hand stops there too.
    const Seen stays = Slash(man, 80, 12, 1200, 1.0f / 60.0f, 2.0f, kOn);
    Check("a hand that stops just past his skin is held a while", stays.began == 1 && stays.heldFor > 0.5f);
    // Light and full, on his chest (15 cm thick) and on a forearm (4).
    Check("a light cut is shallow, a full one deep, two hands deeper",
          bb::DepthOf(kOn, 900, 0.4f, 1, 15) == kOn.shallow && bb::DepthOf(kOn, 900, 1.3f, 1, 15) == kOn.deep &&
              bb::DepthOf(kOn, 900, 1.3f, 2, 15) > kOn.deep && bb::DepthOf(kOn, 1800, NAN, 1, 15) == kOn.deep &&
              bb::DepthOf(kOn, 250, NAN, 1, 15) == kOn.shallow && bb::DepthOf(kOn, 900, 1.3f, 1, 4) <= 3.2f);
    // A killing blow.
    const Seen kill = Slash(man, 80, -40, 2000, 1.0f / 60.0f, 0.5f, kOn, true);
    Check("a kill lets it through at the next image", kill.began == 1 && kill.heldFor < 0.04f && kill.last.end == bb::End::Killed);
    bb::Body weak = man;
    weak.weak = true;
    Check("a blow that will kill him is free from the start", Slash(weak, 80, -40, 2000, 1.0f / 60.0f, 0.3f, kOn).began == 0);
    // Past him.
    Check("a swing that does not reach him is free", Slash(Man(0, 140), 80, -60, 1500, 1.0f / 60.0f, 0.2f, kOn).began == 0);
    Check("off: free", !bb::Parse(false, "").on && !bb::Parse(true, "off").on);
}

void TestStab() {
    const bb::Body man = Man(0, 110);
    for (const bool tanto : {false, true}) {
        const wc::Shape blade = tanto ? wc::ShapeOf(tsv::heldblade::Tanto(-6.0f, 24.0f, 0.5f, 0.4f)) : kKatana;
        const float most = std::fmin(kOn.stab, blade.local[4][2] - blade.local[1][2] - 2.0f);
        const float reach = blade.local[4][2] - blade.hand[2];
        const float dt = 1.0f / 60.0f;
        bb::Contact contact;
        bb::Result r;
        float frame[16], deep = 0.0f, hand = 0.0f;
        bool went = false, held = false;
        const float start = 110.0f - 15.0f - reach - 20.0f;
        const auto at = [&](float x, float y, float tilt) {
            const float place[3] = {x, y, 128}, way[3] = {tilt, 1, 0};
            FrameAt(place, way, blade.hand[2], frame);
            r = contact.Update(frame, blade, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
            return r;
        };
        float y = start;
        for (; y < start + 20.0f + most + 12.0f; y += 500.0f * dt) {
            at(0, y, 0);
            if (r.began) went = r.story.kind == bb::Kind::Stab;
            held = held || r.held;
            if (r.held) deep = std::fmax(deep, DeepIn(blade, frame, r.fix, man));
            hand = std::fmax(hand, std::sqrt(bt::Dot(r.fix.move, r.fix.move)));
        }
        char name[160];
        std::snprintf(name, sizeof(name), "%s: a stab goes in, no deeper than %.0f cm, then the hand is held (%.1f cm)",
                      tanto ? "the tanto" : "the katana", most, hand);
        Check(name, went && held && r.held && hand > 5.0f && hand < 20.0f);
        // Sideways: the blade goes on through the wound.
        float off = 0.0f;
        for (float x = 0.0f; x < 12.0f; x += 1.0f) {
            at(x, y - 14.0f, 0);
            if (!r.held) continue;
            float P[wc::kPoints][3], c1[3], c2[3], s1, s2;
            wc::Points(blade, frame, r.fix, P);
            const float a[3] = {0, 95, 128}, b[3] = {0, 95.01f, 128};
            off = std::fmax(off, wc::Closest(P[1], P[4], a, b, &s1, &s2, c1, c2));
        }
        std::snprintf(name, sizeof(name), "  sideways it turns round the wound (%.2f cm from it)", off);
        Check(name, r.held && off < 1.0f && bt::Angle(r.fix) > 0.02f);
        for (float x = 12.0f; x > 0.0f; x -= 1.0f) at(x, y - 14.0f, 0);
        // Out again, faster than it may come: the hand lags, then is free.
        float lag = 0.0f;
        int ended = 0;
        for (float back = y - 14.0f; back > start - 10.0f; back -= 400.0f * dt) {
            at(0, back, 0);
            if (r.held) lag = std::fmax(lag, std::sqrt(bt::Dot(r.fix.move, r.fix.move)));
            ended += r.ended ? 1 : 0;
        }
        for (int i = 0; i < 60; ++i) {
            at(0, start - 10.0f, 0);
            ended += r.ended ? 1 : 0;
        }
        std::snprintf(name, sizeof(name), "  drawn out it drags (%.1f cm) and comes free", lag);
        Check(name, lag > 2.0f && ended == 1 && !r.held && r.push < 0.1f);
        // And a second one is a contact of its own.
        bool again = false;
        for (y = start - 10.0f; y < start + 30.0f; y += 500.0f * dt) again = at(0, y, 0).began || again;
        Check("  and it can stab again", again);
    }
}

void TestPress() {
    const bb::Body man = Man(0, 62);
    const float dt = 1.0f / 60.0f;
    bb::Contact contact;
    bb::Result r;
    float frame[16], deep = 0.0f, give = 0.0f;
    bool press = false;
    // The flat blade across him, pushed forward at 20 cm/s.
    const auto at = [&](float y) {
        const float hand[3] = {-45, y, 128}, way[3] = {1, 0, 0};
        FrameAt(hand, way, kKatana.hand[2], frame);
        r = contact.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
        return r;
    };
    float y = 40.0f;
    for (; y < 54.0f; y += 20.0f * dt) {
        at(y);
        if (r.began) press = r.story.kind == bb::Kind::Press;
        if (r.held) deep = std::fmax(deep, DeepIn(kKatana, frame, r.fix, man));
        give = std::fmax(give, r.give);
    }
    Check("a slow blade rests on him", press && r.held && deep < 1.0f);
    Check("and his bone gives a few cm", give > 1.0f && give <= kOn.give);
    // Left there: no limit while it is near the player's.
    for (int i = 0; i < 180; ++i) at(50.0f);
    Check("it may rest there", r.held);
    int ended = 0;
    bb::Story last;
    for (; y < 90.0f; y += 60.0f * dt) {
        at(y);
        if (r.ended) {
            ++ended;
            last = r.story;
        }
        if (r.held) Check("the hand is never held farther than `most`", std::sqrt(bt::Dot(r.fix.move, r.fix.move)) <= kOn.most + 0.1f);
    }
    Check("a hand that goes on is let go, once", ended == 1 && !r.held && last.end != bb::End::Out && last.held > 1.0f);
    // The second eye's repeat of a pose.
    bb::Contact eye;
    const float hand[3] = {-45, 40, 128}, in[3] = {-45, 58, 128}, way[3] = {1, 0, 0};
    FrameAt(hand, way, kKatana.hand[2], frame);
    eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
    FrameAt(in, way, kKatana.hand[2], frame);
    const bb::Result left = eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
    const bb::Result right = eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, 0.0002f, bt::kTurnLength);
    Check("both eyes see one blade", left.held && right.held && bt::Distance(left.fix.move, right.fix.move) < 0.2f &&
                                         bt::Distance(left.fix.turn, right.fix.turn) < 0.01f);
    // The stop taken back.
    float drawn[wc::kPoints][3], player[wc::kPoints][3], back[3], worst = 0.0f;
    wc::Points(kKatana, frame, right.fix, drawn);
    wc::Points(kKatana, frame, bt::Correction(), player);
    for (int i = 0; i < wc::kPoints; ++i) {
        tsv::shieldstop::Unstopped(right.fix, right.pivot, drawn[i], back);
        worst = std::fmax(worst, bt::Distance(back, player[i]));
    }
    Check("the swing is the player's own blade", worst < 0.01f && right.push > 2.0f);
    // It may not stop: let go, and it glides back.
    bb::Result off = eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, false, dt, bt::kTurnLength);
    Check("not allowed: let go", off.ended && !off.held && off.story.end == bb::End::Off && off.push > 1.0f);
    for (int i = 0; i < 90; ++i) off = eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, false, dt, bt::kTurnLength);
    Check("and glides back", off.push < 0.05f);
    for (int i = 0; i < 5; ++i) off = eye.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
    Check("allowed again while in him: not stopped until it is clear", !off.held && off.push < 0.05f);
    // His guard took the blow: no deeper than the skin.
    bb::Contact blocked;
    float before = 0.0f, after = 9.0f;
    for (int i = 0; i < 40; ++i) {
        const float into[3] = {-45, std::fmin(54.0f, 40.0f + 5.0f * static_cast<float>(i)), 128};
        FrameAt(into, way, kKatana.hand[2], frame);
        const bb::Result b = blocked.Update(frame, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
        if (i == 6) before = DeepIn(kKatana, frame, b.fix, man);
        if (i == 6) blocked.Guarded(man.id);
        if (b.held) after = DeepIn(kKatana, frame, b.fix, man);
    }
    char name[120];
    std::snprintf(name, sizeof(name), "a blow his guard took goes back to the skin (%.1f cm, then %.1f)", before, after);
    Check(name, before > 1.5f && after < 0.6f);
}

void TestComes() {
    // He walks into a still blade.
    const float dt = 1.0f / 60.0f, hand[3] = {-45, 40, 128}, way[3] = {1, 0, 0};
    float frame[16], most = 0.0f;
    FrameAt(hand, way, kKatana.hand[2], frame);
    bb::Contact contact;
    bool began = false, his = false, ended = false;
    for (float y = 80.0f; y > 0.0f; y -= 200.0f * dt) {
        const bb::Body man = Man(0, y);
        float moved[16];
        std::memcpy(moved, frame, sizeof(moved));
        moved[12] += 0.01f * std::sin(y);  // a hand is never quite still
        const bb::Result r = contact.Update(moved, kKatana, 1.0f, &man, 1, kOn, true, dt, bt::kTurnLength);
        began = began || r.began;
        ended = ended || r.ended;
        if (r.ended) his = r.story.his;
        if (r.held) most = std::fmax(most, r.push);
    }
    Check("a man who walks into it pushes it a little, then passes", began && ended && his && most > 3.0f && most <= bb::kHisMost + 0.5f);
}

// His shield is stopped at first (CameraProbe.cpp StopAtEnemies): the body sees the blade from there.
void TestShield() {
    const bb::Body man = Man(0, 62);
    wc::Plate plate;
    Check("the round shield's board", tsv::shieldstop::MeasuredPlate(17, tsv::shieldstop::Config(), &plate));
    const wc::Shape shield = tsv::shieldstop::ShapeOf(plate);
    for (const float x : {0.0f, 110.0f}) {  // in front of his chest, and off to his side
        float board[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, 45, 128, 1};
        wc::Pair pair;
        bb::Contact contact;
        bool stopped = false, met = false;
        for (float y = 5.0f; y <= 65.0f; y += 12.0f) {  // the blade across him, straight at him at 720 cm/s
            const float hand[3] = {-45, y, 128}, way[3] = {1, 0, 0};
            float frame[16], now[16];
            FrameAt(hand, way, kKatana.hand[2], frame);
            const wc::Result r = pair.Update(frame, kKatana, 1.0f, board, shield, 1.0f, true, 1.0f / 60.0f, bt::kTurnLength);
            wc::FrameWith(kKatana, frame, r.fix[0], now);
            const bb::Result b = contact.Update(now, kKatana, 1.0f, &man, 1, kOn, true, 1.0f / 60.0f, bt::kTurnLength);
            stopped = stopped || r.touching;
            met = met || b.began;
        }
        Check(x == 0.0f ? "the board before him takes the blade, and he is not touched" : "a swing that meets no board lands",
              x == 0.0f ? stopped && !met : !stopped && met);
    }
    // Let go by the hand's own limit: they pass, and it glides back.
    wc::Pair pair;
    float board[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 45, 128, 1}, frame[16];
    const float way[3] = {1, 0, 0};
    wc::Result r;
    for (float y = 20.0f; y < 50.0f; y += 2.0f) {
        const float hand[3] = {-45, y, 128};
        FrameAt(hand, way, kKatana.hand[2], frame);
        r = pair.Update(frame, kKatana, 1.0f, board, shield, 1.0f, true, 1.0f / 60.0f, bt::kTurnLength);
    }
    const float held = r.push;
    const bool touching = pair.touching();
    pair.Pass();
    for (int i = 0; i < 60; ++i) r = pair.Update(frame, kKatana, 1.0f, board, shield, 1.0f, true, 1.0f / 60.0f, bt::kTurnLength);
    Check("a shield lets go when it is told to", touching && held > 5.0f && !r.touching && r.push < 0.1f);
}

void TestRest() {
    Check("the held push comes up and goes back", tsv::bonegive::HeldStep(0.0f, true, 0.1f) > 0.85f &&
              tsv::bonegive::HeldStep(1.0f, false, 0.1f) < 0.5f && tsv::bonegive::HeldStep(0.015f, false, 0.01f) == 0.0f &&
              tsv::bonegive::HeldStep(0.5f, true, 0.0f) == 0.5f);
    const bb::Config c = bb::Parse(true, "most 20 turn 60 hold 0.4 deep x stab 10 give 3");
    Check("the words", c.on && c.most == 20 && c.turn == 60 && c.hold == 0.4f && c.deep == 8 && c.stab == 10 && c.give == 3);
    float bones[rd::kRoles][16] = {};
    bb::Body b;
    Check("a torn pose is no body", !bb::BodyOf(bones, 1.0f, &b));
    // The cost: a fast swing through one man of four.
    const bb::Body men[4] = {Man(0, 62, 1), Man(70, 40, 2), Man(-70, 60, 3), Man(20, 130, 4)};
    bb::Contact contact;
    const auto began = std::chrono::steady_clock::now();
    constexpr int kImages = 20000;
    for (int i = 0; i < kImages; ++i) {
        const float a = 1.3f * std::sin(0.35f * static_cast<float>(i)), hand[3] = {0, 0, 128}, way[3] = {std::sin(a), std::cos(a), 0.1f};
        float frame[16];
        FrameAt(hand, way, kKatana.hand[2], frame);
        contact.Update(frame, kKatana, 1.0f, men, 4, kOn, true, 1.0f / 60.0f, bt::kTurnLength);
    }
    const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - began).count() / kImages;
    std::printf("blade_body_selftest: %.1f us an image, swinging hard among four men\n", us);
    Check("cheap enough", us < 200.0);
}

}  // namespace

int main() {
    TestSlash();
    TestStab();
    TestPress();
    TestComes();
    TestShield();
    TestRest();
    std::printf("blade_body_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
