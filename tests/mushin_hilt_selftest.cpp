// Offline checks for Mushin and the hand on the hilt (src/game/MushinHilt.h, NativeDraw.h's
// escape gate, Mushin.h's draw-cut; the owner, 2026-12-07: "if I put my hand on the sword while
// I'm running ... it auto unsheaths the katana, which it shouldn't do. It should let me hold it
// for as long as I want"). A running Jin with the hand resting on the hilt never draws and never
// fires a draw-cut; only a pull draws, and only a swing against his body is a draw-cut.
//
//   build\bin\mushin_hilt_selftest.exe

#include <cmath>
#include <cstdio>

#include "game/Mushin.h"
#include "game/MushinHilt.h"
#include "game/NativeDraw.h"

using namespace tsv::mushinhilt;
using tsv::nativedraw::Escape;
using tsv::nativedraw::State;
using tsv::nativedraw::SwordDraw;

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

constexpr float kDt = 1.0f / 72.0f;
constexpr int kStepMs = 14;

// The world speed alone, as CameraProbe's nativedrop::HandSpeed reads it (0.04 s).
struct WorldSpeed {
    bool known = false;
    float last[3] = {}, v[3] = {};
    void Add(const float p[3], float dt) {
        if (!known) {
            for (int i = 0; i < 3; ++i) last[i] = p[i];
            known = true;
            return;
        }
        const float share = 1.0f - std::exp(-dt / 0.04f);
        for (int i = 0; i < 3; ++i) {
            v[i] += ((p[i] - last[i]) / dt - v[i]) * share;
            last[i] = p[i];
        }
    }
    float speed() const { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
};

// Jin's root running along X at `speed` cm/s; the hand 40 cm ahead of his hip with a run's bob
// (1.5 cm at 3 Hz) plus `swing` cm/s of its own along Y from `swingFrom` s on.
void Places(float t, float speed, float swing, float swingFrom, float body[3], float hand[3]) {
    body[0] = speed * t;
    body[1] = 0.0f;
    body[2] = 90.0f;
    const float bob = 1.5f * std::sin(6.2831853f * 3.0f * t);
    const float own = t > swingFrom ? swing * (t - swingFrom) : 0.0f;
    hand[0] = body[0] + 20.0f;
    hand[1] = body[1] - 25.0f + own;
    hand[2] = body[2] + 10.0f + bob;
}

void TestBodySpeed() {
    for (const float run : {620.0f, 1200.0f}) {
        BodyHandSpeed rel;
        WorldSpeed world;
        float mostRel = 0.0f, mostWorld = 0.0f;
        for (int i = 0; i < 72 * 3; ++i) {
            float body[3], hand[3];
            Places(i * kDt, run, 0.0f, 1e9f, body, hand);
            rel.Add(hand, body, kDt);
            world.Add(hand, kDt);
            if (i > 10) {
                mostRel = std::fmax(mostRel, rel.speed());
                mostWorld = std::fmax(mostWorld, world.speed());
            }
        }
        std::printf("  body: running %.0f cm/s, the still hand: %.0f against his body, %.0f in "
                    "the world\n",
                    run, mostRel, mostWorld);
        Check("body: a still hand on a running Jin is slow against him",
              mostRel < 0.5f * tsv::mushin::kStrikeHand);
        Check("body: (the old world speed read it as a draw-cut)",
              mostWorld >= tsv::mushin::kStrikeHand);
    }
    {
        BodyHandSpeed rel;
        float most = 0.0f;
        for (int i = 0; i < 72; ++i) {
            float body[3], hand[3];
            Places(i * kDt, 620.0f, 600.0f, 0.5f, body, hand);
            rel.Add(hand, body, kDt);
            most = std::fmax(most, rel.speed());
        }
        Check("body: a 600 cm/s swing while running is a draw-cut", most >= tsv::mushin::kStrikeHand);
    }
    {
        BodyHandSpeed rel;
        const float a[3] = {0, 0, 0}, b[3] = {1, 1, 1};
        rel.Add(a, a, kDt);
        rel.Add(b, a, 0.0f);  // a gap
        Check("body: a gap forgets", !rel.known());
        const float bad[3] = {NAN, 0, 0};
        rel.Add(a, a, kDt);
        rel.Add(bad, a, kDt);
        Check("body: a place not sane forgets", !rel.known());
    }
}

// Mushin's focus with the sword drawn and held still while Jin runs: no draw-cut for 10 s.
void TestNoDrawCutRunning() {
    using namespace tsv::mushin;
    Settings s = Parse(true, "");
    Focus f;
    FocusInput in;
    in.on = true;
    in.scabbard = true;
    in.stored = true;
    in.now = 1000;
    f.Update(in, s);
    in.click = true;
    in.now += kStepMs;
    Check("focus: starts", f.Update(in, s).started);
    in.click = false;
    in.stored = false;
    in.held = true;
    BodyHandSpeed rel;
    int cuts = 0;
    for (int i = 0; i < 72 * 10; ++i) {
        float body[3], hand[3];
        Places(i * kDt, 620.0f, 0.0f, 1e9f, body, hand);
        rel.Add(hand, body, kDt);
        in.now += kStepMs;
        in.handSpeed = rel.known() ? rel.speed() : 1.0e9f;
        cuts += f.Update(in, s).drawCut ? 1 : 0;
    }
    Check("focus: a drawn sword held still while running: no draw-cut in 10 s", cuts == 0);
    bool cut = false;
    for (int i = 0; i < 36 && !cut; ++i) {
        float body[3], hand[3];
        Places(10.0f + i * kDt, 620.0f, 700.0f, 10.0f, body, hand);
        rel.Add(hand, body, kDt);
        in.now += kStepMs;
        in.handSpeed = rel.speed();
        cut = f.Update(in, s).drawCut;
    }
    Check("focus: a real swing while running is the draw-cut", cut);
}

// A joint turned by `yaw` and then `pitch`, at a place (rows are its axes): NativeDraw's frames.
void Joint(float yaw, float pitch, float x, float y, float z, float out[16]) {
    const float cy = std::cos(yaw), sy = std::sin(yaw);
    const float cp = std::cos(pitch), sp = std::sin(pitch);
    const float m[16] = {cy * cp, sy * cp, -sp, 0.0f, -sy, cy, 0.0f, 0.0f,
                         cy * sp, sy * sp, cp,  0.0f, x,   y,  z,    1.0f};
    for (int i = 0; i < 16; ++i) out[i] = m[i];
}

struct Player {
    SwordDraw draw;
    SwordDraw::Input in;
    SwordDraw::Output out;
    int drawPresses = 0;
    int escapes = 0;
    float t = 0.0f;
    float jitter = 0.0f;  // cm, the run's bob of the right hand against the scabbard

    explicit Player(bool escapeDraw) {
        in.now = 100000;
        in.dt = kDt;
        in.drawn = 0;
        in.valid[0] = in.valid[1] = true;
        in.restOnHilt = !escapeDraw;
        Rest();
        Run(50);
    }
    void Rest() {
        for (int side = 0; side < 2; ++side) {
            for (int i = 0; i < 3; ++i) in.at[side][i] = tsv::nativedraw::kGrab[side][i];
        }
    }
    void Once() {
        in.now += kStepMs;
        t += kDt;
        Rest();
        // Measured in the scabbard's frame, running is no pull: what is left is the hands' bob
        // against each other, on every axis.
        in.at[1][0] += jitter * std::sin(6.2831853f * 3.0f * t);
        in.at[1][1] += jitter * std::cos(6.2831853f * 2.0f * t);
        in.at[1][2] += jitter * std::sin(6.2831853f * 3.3f * t + 1.0f);
        Joint(0.0f, 0.0f, in.at[0][0], in.at[0][1], in.at[0][2], in.leftHand);
        const SwordDraw::Output before = out;
        out = draw.Update(in);
        drawPresses += out.pressDraw && !before.pressDraw ? 1 : 0;
        escapes += out.escape == Escape::Draw ? 1 : 0;
        if (out.pressDraw) in.drawn = 1;  // the game draws when asked
    }
    void Run(int ms) {
        for (int k = 0; k < ms; k += kStepMs) Once();
    }
};

void TestRestingHandNeverDraws() {
    Player p(false);
    p.jitter = 1.2f;
    p.in.grip[0] = p.in.grip[1] = true;  // the scabbard and the hilt held, no pull
    p.Run(10000);
    std::printf("  rest: 10 s on the hilt running: %s, %d draw presses, %d escapes\n",
                p.out.state == State::Stored ? "STORED" : "not stored", p.drawPresses, p.escapes);
    Check("rest: a running Jin, the hand resting on the hilt 10 s: never drawn",
          p.out.state == State::Stored && p.drawPresses == 0 && p.escapes == 0);
    Check("rest: and both hands still hold it", p.out.hold[0] && p.out.hold[1]);
    // A slow creep out of the scabbard (6 cm over 6 s, past the 2.7 cm start): no draw either.
    {
        Player c(false);
        c.in.grip[0] = c.in.grip[1] = true;
        c.Run(100);
        for (int i = 0; i < 6000 / kStepMs; ++i) {
            c.in.now += kStepMs;
            c.Rest();
            c.in.at[1][2] -= 6.0f * i * kStepMs / 6000.0f;
            Joint(0.0f, 0.0f, c.in.at[0][0], c.in.at[0][1], c.in.at[0][2], c.in.leftHand);
            c.out = c.draw.Update(c.in);
            c.drawPresses += c.out.pressDraw ? 1 : 0;
        }
        Check("rest: a slow creep of 6 cm never draws",
              c.out.state == State::Stored && c.drawPresses == 0);
    }
    p.in.grip[1] = false;
    p.Run(2000);
    Check("rest: let go of the hilt: nothing happens",
          p.out.state == State::Stored && p.drawPresses == 0 && !p.out.hold[1]);
    // The deliberate draw: a pull along the scabbard (its -Z) still draws, at once.
    p.in.grip[1] = true;
    p.Run(100);
    bool drew = false;
    for (int i = 0; i < 20 && !drew; ++i) {
        p.in.now += kStepMs;
        p.t += kDt;
        p.in.at[1][2] = tsv::nativedraw::kGrab[1][2] - 2.0f * (i + 1);
        Joint(0.0f, 0.0f, p.in.at[0][0], p.in.at[0][1], p.in.at[0][2], p.in.leftHand);
        p.out = p.draw.Update(p.in);
        drew = p.out.pressDraw || p.out.state == State::Drawing || p.out.state == State::Sliding;
    }
    Check("rest: a pull still draws", drew);
    // The old escape (mushin.txt "hilt escape"): both hands on it a second draw it.
    Player q(true);
    q.in.grip[0] = q.in.grip[1] = true;
    q.Run(2000);
    Check("rest: with \"hilt escape\" the second's escape draws as before", q.escapes > 0);
    // The sword the game drew and the mod shows in the scabbard (Sheathed): the same.
    Player r(false);
    r.in.drawn = 1;
    r.Run(100);
    r.jitter = 1.2f;
    r.in.grip[0] = r.in.grip[1] = true;
    r.Run(5000);
    Check("rest: shown in the scabbard, resting: never slides out",
          r.out.state == State::Sheathed && r.escapes == 0);
}

void TestHiltRest() {
    HiltRest h;
    RestSaid r = h.Update(true, false, 20.0f, 1000);
    Check("said: not at once", !r.say);
    r = h.Update(true, false, 45.0f, 1900);
    Check("said: not before a second", !r.say);
    r = h.Update(true, false, 30.0f, 2000);
    Check("said: after a second, with the fastest", r.say && !r.letGo && r.heldMs == 1000 &&
                                                        r.most == 45.0f);
    r = h.Update(true, false, 30.0f, 4000);
    Check("said: not again within 5 s", !r.say);
    r = h.Update(true, false, 1.0e9f, 7000);
    Check("said: again after 5 s (an untracked hand not counted)", r.say && r.most == 45.0f);
    r = h.Update(false, false, 0.0f, 9000);
    Check("said: as it lets go", r.say && r.letGo && r.heldMs == 8000);
    r = h.Update(false, false, 0.0f, 9100);
    Check("said: once", !r.say);
    h.Update(true, false, 10.0f, 10000);
    r = h.Update(true, true, 10.0f, 12000);
    Check("said: never once it draws", !r.say);
    r = h.Update(false, true, 10.0f, 12100);
    Check("said: nor as a draw lets go", !r.say);
    h.Update(true, false, 10.0f, 20000);
    r = h.Update(false, false, 10.0f, 20500);
    Check("said: a short touch is nothing", !r.say);
}

void TestWords() {
    using tsv::mushin::Parse;
    Check("words: no escape draw by default", !Parse(true, "").hiltEscape);
    Check("words: hilt escape", Parse(true, "slow 0.2 hilt escape").hiltEscape);
    Check("words: hilt alone is nothing", !Parse(true, "hilt").hiltEscape);
}

}  // namespace

int main() {
    TestBodySpeed();
    TestNoDrawCutRunning();
    TestRestingHandNeverDraws();
    TestHiltRest();
    TestWords();
    std::printf("mushin_hilt_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
