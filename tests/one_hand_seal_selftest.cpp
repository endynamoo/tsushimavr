// Offline checks for the one-hand seal (src/game/OneHandSeal.h): the point at the chest with a
// weapon in the other hand, the tips measured in the head's level frame whatever the hand's own
// turn, in and out by the hand's side, the mapping (every effect a spell the jutsu rules know, no
// single tip a prefix of a longer chain), Genjutsu as out then forward with the katana in the
// other hand, the grip kept from the game, fizzles and cancels.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Jutsu.h"
#include "game/OneHandSeal.h"

using namespace tsv;
namespace oh = tsv::onehandseal;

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

constexpr float kFrame = 1.0f / 90.0f;
constexpr float kRad = 0.0174532925f;

void AxisAngle(float x, float y, float z, float degrees, float q[4]) {
    const float h = 0.5f * degrees * kRad;
    q[0] = x * std::sin(h);
    q[1] = y * std::sin(h);
    q[2] = z * std::sin(h);
    q[3] = std::cos(h);
}

// The controller's own turn at the seal: somewhat rotated, as a real one is.
void Base(int side, float q[4]) {
    float a[4], b[4];
    AxisAngle(0.0f, 1.0f, 0.0f, side == 0 ? 70.0f : -70.0f, a);
    AxisAngle(1.0f, 0.0f, 0.0f, 60.0f, b);
    handsigns::Multiply(a, b, q);
}

// The base turned in the world: `fwd` degrees forward (about the world's -X, the head looking
// down -Z), `right` degrees to the right (about the world's -Z).
void Tipped(int side, float fwd, float right, float q[4]) {
    float base[4], f[4], r[4], t[4];
    Base(side, base);
    AxisAngle(1.0f, 0.0f, 0.0f, -fwd, f);
    AxisAngle(0.0f, 0.0f, 1.0f, -right, r);
    handsigns::Multiply(f, base, t);
    handsigns::Multiply(r, t, q);
}

// The left hand (`side` 0) or right points at the chest; the other holds the katana (grip and
// trigger down, not free).
oh::Input Point(int side) {
    oh::Input in;
    in.on = true;
    in.inPlay = true;
    in.hold = 0.2f;
    vrmenu::Hands& h = in.hands;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[1] = 1.6f;
    const int other = 1 - side;
    const float chest[3] = {side == 0 ? -0.02f : 0.02f, 1.32f, -0.15f};
    const float sword[3] = {other == 0 ? -0.30f : 0.30f, 1.0f, -0.35f};
    std::memcpy(h.at[side], chest, sizeof(chest));
    std::memcpy(h.at[other], sword, sizeof(sword));
    h.grip[side] = 1.0f;
    h.trigger[side] = 0.0f;
    h.grip[other] = h.trigger[other] = 1.0f;
    in.free[side] = true;
    in.free[other] = false;
    for (int s = 0; s < 2; ++s) {
        in.turnValid[s] = true;
        Base(s, in.turn[s]);
    }
    return in;
}

oh::Input Tip(oh::Input in, int side, float fwd, float right) {
    Tipped(side, fwd, right, in.turn[side]);
    return in;
}

struct Seen {
    bool entered = false;
    int side = -1;
    int accepted = 0;
    oh::Tip last = oh::Tip::None;
    std::string cast;
    bool fizzled = false;
    oh::Cancel cancelled = oh::Cancel::None;
    oh::Output out;
};

Seen Run(oh::Recognizer* r, const oh::Input& in, float seconds) {
    Seen seen;
    oh::Input step = in;
    step.dt = kFrame;
    const int frames = static_cast<int>(seconds / kFrame + 0.5f);
    for (int i = 0; i < frames; ++i) {
        const oh::Output out = r->Update(step);
        seen.entered = seen.entered || out.entered;
        if (out.entered) seen.side = out.side;
        if (out.accepted != oh::Tip::None) {
            ++seen.accepted;
            seen.last = out.accepted;
        }
        if (out.cast) seen.cast = out.cast;
        seen.fizzled = seen.fizzled || out.fizzled;
        if (out.cancelled != oh::Cancel::None) seen.cancelled = out.cancelled;
        seen.out = out;
    }
    return seen;
}

void TestMapping() {
    for (const oh::Entry& e : oh::kTable) {
        jutsu::Spell spell;
        Check((std::string("mapping: a known spell ") + e.effect).c_str(),
              jutsu::SpellOfId(e.effect, &spell));
        std::vector<oh::Tip> chain(e.tips, e.tips + e.count);
        bool longer = true;
        Check((std::string("mapping: the chain casts ") + e.effect).c_str(),
              oh::EffectOf(chain, &longer) == std::string(e.effect));
        Check((std::string("mapping: no longer chain starts with ") + e.effect).c_str(), !longer);
    }
    // Every spell the jutsu rules know has a one-hand chain.
    for (int i = 0; i < jutsu::kSpells; ++i) {
        bool found = false;
        for (const oh::Entry& e : oh::kTable) found = found || std::string(e.effect) == jutsu::SpellId(static_cast<jutsu::Spell>(i));
        Check((std::string("mapping: covers ") + jutsu::SpellId(static_cast<jutsu::Spell>(i))).c_str(), found);
    }
    bool longer = false;
    Check("mapping: out alone casts nothing, it waits", oh::EffectOf({oh::Tip::Out}, &longer) == nullptr && longer);
    Check("mapping: genjutsu is out then forward",
          std::string(oh::EffectOf({oh::Tip::Out, oh::Tip::Forward})) == "genjutsu");
    Check("mapping: forward forward is no spell", oh::EffectOf({oh::Tip::Forward, oh::Tip::Forward}) == nullptr);
}

void TestAngles() {
    float q0[4], q[4], fwd = 0, side = 0;
    const float forward[3] = {0.0f, 0.0f, -1.0f}, right[3] = {1.0f, 0.0f, 0.0f};
    Base(1, q0);
    Tipped(1, 90.0f, 0.0f, q);
    oh::TipAngles(q0, q, forward, right, &fwd, &side);
    Check("angles: forward 90", std::fabs(fwd - 90.0f) < 1.0f && std::fabs(side) < 1.0f);
    Tipped(1, 0.0f, -90.0f, q);
    oh::TipAngles(q0, q, forward, right, &fwd, &side);
    Check("angles: left 90", std::fabs(side + 90.0f) < 1.0f && std::fabs(fwd) < 1.0f);
    bool upright = false;
    Check("classify: the left hand to the left is out", oh::Classify(0.0f, -90.0f, 0, &upright) == oh::Tip::Out);
    Check("classify: the left hand to the right is in", oh::Classify(0.0f, 90.0f, 0, &upright) == oh::Tip::In);
    Check("classify: the right hand to the right is out", oh::Classify(0.0f, 90.0f, 1, &upright) == oh::Tip::Out);
    Check("classify: the right hand to the left is in", oh::Classify(0.0f, -90.0f, 1, &upright) == oh::Tip::In);
    Check("classify: back", oh::Classify(-80.0f, 10.0f, 1, &upright) == oh::Tip::Back);
    Check("classify: a diagonal is nothing", oh::Classify(70.0f, 60.0f, 1, &upright) == oh::Tip::None);
    oh::Classify(10.0f, 5.0f, 1, &upright);
    Check("classify: upright", upright);
}

void TestGenjutsuWithKatana() {
    // The katana in the right hand, the left points at the chest: out (left), upright, forward.
    oh::Recognizer r;
    const oh::Input in = Point(0);
    Seen s = Run(&r, in, 0.4f);
    Check("katana: the left hand's seal begins", s.entered && s.side == 0);
    Check("katana: the left grip is kept from the game", s.out.block[0] && !s.out.block[1]);
    s = Run(&r, Tip(in, 0, 0.0f, -90.0f), 0.4f);
    Check("katana: out accepted", s.accepted == 1 && s.last == oh::Tip::Out && s.cast.empty());
    s = Run(&r, in, 0.2f);
    s = Run(&r, Tip(in, 0, 90.0f, 0.0f), 0.4f);
    Check("katana: out then forward casts genjutsu", s.cast == "genjutsu");
    Check("katana: the seal ends after the cast", r.state() == oh::State::After);
    oh::Input let = in;
    let.hands.grip[0] = 0.0f;
    Run(&r, let, 0.1f);
    Check("katana: let go: idle", r.state() == oh::State::Idle);
}

void TestSingles() {
    oh::Recognizer r;
    oh::Input in = Point(1);  // the right hand, the left holds a weapon
    Run(&r, in, 0.4f);
    Seen s = Run(&r, Tip(in, 1, 90.0f, 0.0f), 0.4f);
    Check("singles: right forward casts ghost_host", s.cast == "ghost_host");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, 0.0f, -90.0f), 0.4f);
    Check("singles: the right hand to the left (in) casts chi_homura", s.cast == "chi_homura");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, -90.0f, 0.0f), 0.4f);
    Check("singles: back casts kemuri", s.cast == "kemuri");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, 0.0f, 90.0f), 0.4f);
    Check("singles: out waits", s.accepted == 1 && s.cast.empty());
    s = Run(&r, Tip(in, 1, 0.0f, 90.0f), 2.5f);
    Check("singles: out held on, no second tip: a fizzle, not a second out", s.fizzled && s.cast.empty());
    s = Run(&r, Tip(in, 1, 30.0f, 0.0f), 0.1f);
    Check("singles: a short tip does not count", s.accepted == 0);
}

void TestRefusals() {
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.free[0] = false;
        Check("refuse: a hand that holds something", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.hands.at[0][0] = -0.25f;
        Check("refuse: the hand off to the side", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.hands.trigger[0] = 1.0f;
        Check("refuse: a fist, not a point", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.free[1] = true;
        in.hands.trigger[1] = 0.0f;
        std::memcpy(in.hands.at[1], in.hands.at[0], sizeof(in.hands.at[0]));
        in.hands.at[1][0] = 0.02f;
        Check("refuse: both hands pointing at the chest", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.busy.clap = true;
        Check("refuse: the clap's stance", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.on = false;
        Check("refuse: hand signs off", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Check("cancel: entered", Run(&r, in, 0.4f).entered);
        oh::Input let = in;
        let.hands.grip[0] = 0.0f;
        Check("cancel: the grip let go", Run(&r, let, 0.1f).cancelled == oh::Cancel::Grip);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Run(&r, in, 0.4f);
        oh::Input away = in;
        away.hands.at[0][2] = -0.6f;
        Check("cancel: the hand left the chest", Run(&r, away, 0.5f).cancelled == oh::Cancel::Left);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Run(&r, in, 0.4f);
        oh::Input took = in;
        took.free[0] = false;
        Check("cancel: the hand took something", Run(&r, took, 0.1f).cancelled == oh::Cancel::NotFree);
    }
}

}  // namespace

int main() {
    TestMapping();
    TestAngles();
    TestGenjutsuWithKatana();
    TestSingles();
    TestRefusals();
    std::printf("one_hand_seal_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
