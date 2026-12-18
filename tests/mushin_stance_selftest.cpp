// Offline checks for Mushin's stance (src/game/MushinStance.h, 2026-12-18): Raiken's rib chamber
// with a weapon held (one hand and a fist, two hands on one handle, a weapon in each), what never
// counts (no weapon, an open hand, a thumb up, a guard out in front, the hands together in front,
// the gesture guard), the upright word, the hold and the toggle, the try log, and mushin.txt's
// words (Mushin.h Parse) with the Focus's stance (begin, end, Raiken never taking it).
//
//   build\bin\mushin_stance_selftest.exe

#include "game/Mushin.h"
#include "game/MushinStance.h"

#include <cmath>
#include <cstdio>

using namespace tsv;
using namespace tsv::mushinstance;

namespace {
int g_checks = 0;
int g_failures = 0;

void Expect(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s\n", name);
    }
}

// The owner's Raiken capture (RAIKEN-POSE-2026-12-11.md), the right fist holding the katana: the
// left 2 cm ahead, 20 cm left, 44 cm below the head; the right 6 cm ahead, 24 cm right, 41 cm
// below. The head at 1.6 m looking `yaw` degrees left of -Z.
PoseInput Owner(float yaw = 0.0f, uint64_t now = 1000) {
    PoseInput in;
    in.now = now;
    in.headValid = true;
    in.head[0] = 0.3f;
    in.head[1] = 1.6f;
    in.head[2] = -0.4f;
    const float h = yaw * 3.14159265f / 360.0f;
    in.headQ[1] = std::sin(h);
    in.headQ[3] = std::cos(h);
    float forward[3], right[3];
    raiken::Level(in.headQ, forward, right);
    const float place[2][3] = {{0.02f, -0.20f, 0.44f}, {0.06f, 0.24f, 0.41f}};
    for (int side = 0; side < 2; ++side) {
        in.handValid[side] = true;
        for (int k = 0; k < 3; ++k) {
            in.hand[side][k] = in.head[k] + forward[k] * place[side][0] + right[k] * place[side][1];
        }
        in.hand[side][1] = in.head[1] - place[side][2];
        in.grip[side] = 1.0f;
        in.trigger[side] = 1.0f;
        in.rest[side] = 1;
    }
    in.weapon[1] = true;  // the katana in the right hand
    in.free[0] = true;    // the left a free fist
    // The right controller pointing straight up (-Z turned onto +Y: 90 deg about X).
    const float a = 3.14159265f / 4.0f;
    in.handQ[1][0] = std::sin(a);
    in.handQ[1][3] = std::cos(a);
    return in;
}

// Hand `side` moved to `ahead`, `out` (to its own side), `below` cm from the head (yaw 0).
void Put(PoseInput& in, int side, float ahead, float out, float below) {
    in.hand[side][0] = in.head[0] + (side == 0 ? -out : out) / 100.0f;
    in.hand[side][1] = in.head[1] - below / 100.0f;
    in.hand[side][2] = in.head[2] - ahead / 100.0f;
}

void TestPose() {
    const Settings s;
    {
        const Result r = mushinstance::Check(s, Owner());
        Expect("pose: the owner's chamber with the katana", r.miss == Miss::None);
        Expect("pose: one hand and a fist", r.form == Form::OneHand && r.main == 1);
        Expect("pose: places as Raiken's", std::fabs(r.place[1].side - 24.0f) < 0.5f &&
                                                std::fabs(r.place[0].below - 44.0f) < 0.5f);
        Expect("pose: the katana upright", r.tilt < 1.0f);
    }
    for (float yaw : {90.0f, -135.0f}) {
        Expect("pose: any way the head looks", mushinstance::Check(s, Owner(yaw)).miss == Miss::None);
    }
    {
        PoseInput in = Owner();
        in.weapon[1] = false;
        in.free[1] = true;
        Expect("pose: no weapon: Raiken's, not this", mushinstance::Check(s, in).miss == Miss::NoWeapon);
    }
    {
        PoseInput in = Owner();
        in.trigger[0] = 0.2f;
        Expect("pose: the other hand open: not", mushinstance::Check(s, in).miss == Miss::OtherHand);
        in = Owner();
        in.free[0] = false;  // the scabbard or a gadget in it
        Expect("pose: the other hand holds something else: not", mushinstance::Check(s, in).miss == Miss::OtherHand);
    }
    {
        PoseInput in = Owner();
        in.rest[0] = 0;
        Expect("pose: a thumb up: not", mushinstance::Check(s, in).miss == Miss::Thumbs);
        in.rest[0] = -1;
        Expect("pose: no sensor: not asked", mushinstance::Check(s, in).miss == Miss::None);
    }
    {
        // A guard out in front (chudan): both hands 40 cm ahead, together on the centre line.
        PoseInput in = Owner();
        Put(in, 1, 40.0f, 3.0f, 45.0f);
        Put(in, 0, 38.0f, -3.0f, 47.0f);
        in.free[0] = false;
        in.second[0] = true;
        Expect("pose: a two-hand guard in front: not", mushinstance::Check(s, in).miss == Miss::Forward);
        // One hand's guard in front, the free fist chambered.
        in = Owner();
        Put(in, 1, 35.0f, 15.0f, 40.0f);
        Expect("pose: a one-hand guard in front: not", mushinstance::Check(s, in).miss == Miss::Forward);
        // The weapon hand across the body.
        in = Owner();
        Put(in, 1, 5.0f, -5.0f, 40.0f);
        Expect("pose: the weapon hand across the body: not", mushinstance::Check(s, in).miss == Miss::Side);
        // Low at the hip.
        in = Owner();
        Put(in, 1, 5.0f, 22.0f, 75.0f);
        Expect("pose: the weapon hand at the hip: not", mushinstance::Check(s, in).miss == Miss::Below);
    }
    {
        // Two hands on the handle at the right ribs.
        PoseInput in = Owner();
        Put(in, 1, 5.0f, 22.0f, 42.0f);
        Put(in, 0, 6.0f, -12.0f, 48.0f);  // 10 cm left of the right hand, a little lower
        in.free[0] = false;
        in.second[0] = true;
        in.trigger[0] = 0.0f;
        const Result r = mushinstance::Check(s, in);
        Expect("pose: two hands on one handle at the ribs", r.miss == Miss::None && r.form == Form::TwoHands);
        Put(in, 0, 6.0f, 20.0f, 48.0f);  // 42 cm apart
        Expect("pose: two hands too far apart: not", mushinstance::Check(s, in).miss == Miss::Apart);
    }
    {
        PoseInput in = Owner();
        in.weapon[0] = true;
        in.free[0] = false;
        Expect("pose: a weapon in each hand", mushinstance::Check(s, in).form == Form::Dual && mushinstance::Check(s, in).miss == Miss::None);
        in = Owner();
        in.weapon[1] = false;
        in.weapon[0] = true;
        in.free[0] = false;
        in.free[1] = true;
        Expect("pose: the weapon in the left", mushinstance::Check(s, in).miss == Miss::None && mushinstance::Check(s, in).main == 0);
    }
    {
        PoseInput in = Owner();
        in.guarded = true;
        Expect("pose: the gesture guard holds it off", mushinstance::Check(s, in).miss == Miss::Guard);
        in = Owner();
        in.handValid[0] = false;
        Expect("pose: a hand not tracked", mushinstance::Check(s, in).miss == Miss::NotTracked);
        Settings off;
        off.on = false;
        Expect("pose: stance off", mushinstance::Check(off, Owner()).miss == Miss::Off);
    }
    {
        Settings up;
        up.upright = 30.0f;
        PoseInput in = Owner();
        Expect("upright: straight up counts", mushinstance::Check(up, in).miss == Miss::None);
        in.handQ[1][0] = std::sin(-3.14159265f / 4.0f);  // straight down (reverse grip)
        Expect("upright: straight down counts", mushinstance::Check(up, in).miss == Miss::None);
        in.handQ[1][0] = 0.0f;
        in.handQ[1][3] = 1.0f;  // level, pointing ahead
        const Result r = mushinstance::Check(up, in);
        Expect("upright: level is not", r.miss == Miss::Upright && std::fabs(r.tilt - 90.0f) < 1.0f);
        Expect("upright: not asked by default", mushinstance::Check(Settings{}, in).miss == Miss::None);
    }
    {
        // The player's height scales the ranges (as Raiken's).
        PoseInput in = Owner();
        Put(in, 1, 5.0f, 40.0f, 40.0f);
        Expect("scale: 40 cm out is too far at x1", mushinstance::Check(s, in).miss == Miss::Side);
        in.scale = 1.2f;
        Expect("scale: ... and fine at x1.2", mushinstance::Check(s, in).miss == Miss::None);
    }
}

void TestBeat() {
    const Settings s;
    Stance st;
    PoseInput in = Owner(0.0f, 1000);
    StanceOut o = st.Update(s, in);
    Expect("beat: taken", o.began && o.holding && !o.fire);
    in.now = 1290;
    Expect("beat: not yet at 0.29 s", !st.Update(s, in).fire);
    in.now = 1300;
    Expect("beat: fires at 0.3 s", st.Update(s, in).fire);
    in.now = 2500;
    Expect("beat: once per hold", !st.Update(s, in).fire);
    PoseInput open = Owner(0.0f, 2600);
    open.trigger[0] = 0.0f;
    o = st.Update(s, open);
    Expect("beat: let go after firing is no drop", !o.dropped && !o.holding);
    // While Mushin runs: 1 s.
    in.now = 3000;
    in.active = true;
    st.Update(s, in);
    in.now = 3500;
    Expect("beat: 0.5 s is no end", !st.Update(s, in).fire);
    in.now = 4000;
    Expect("beat: 1 s ends", st.Update(s, in).fire);
    // A drop before its time.
    Stance d;
    in = Owner(0.0f, 5000);
    d.Update(s, in);
    open.now = 5200;
    o = d.Update(s, open);
    Expect("beat: dropped at 0.2 s", o.dropped && o.heldMs == 200);
}

void TestTry() {
    const Settings s;
    Stance st;
    PoseInput in = Owner(0.0f, 10000);
    Put(in, 1, 35.0f, 15.0f, 40.0f);  // a guard in front
    Expect("try: not at once", !st.Update(s, in).tryLog);
    in.now = 10250;
    StanceOut o = st.Update(s, in);
    Expect("try: logged after 0.25 s", o.tryLog && o.result.miss == Miss::Forward);
    in.now = 10500;
    Expect("try: once per try", !st.Update(s, in).tryLog);
    PoseInput none = in;
    none.weapon[1] = false;  // not a try at all
    none.free[1] = true;
    none.now = 10600;
    Expect("try: no weapon is no try", !st.Update(s, none).tryLog);
    in.now = 11000;
    st.Update(s, in);
    in.now = 11300;
    Expect("try: not again within 3 s", !st.Update(s, in).tryLog);
    none.now = 14000;
    st.Update(s, none);
    in.now = 14100;
    st.Update(s, in);
    in.now = 14400;
    Expect("try: a new try after 3 s", st.Update(s, in).tryLog);
}

void TestWords() {
    using mushin::Parse;
    mushin::Settings m = Parse(true, "");
    Expect("words: the stance on by default", m.stance.on && m.stance.holdMs == 300 && m.stance.endMs == 1000 &&
                                                   m.stance.upright == 0.0f);
    Expect("words: no L3 kick by default", !m.l3Kick);
    m = Parse(true, "stance off");
    Expect("words: stance off", !m.stance.on);
    m = Parse(true, "stance hold 0.5 stance end 1.5 stance upright 35 kick l3 slow 0.2");
    Expect("words: stance hold, end, upright, kick l3",
            m.stance.holdMs == 500 && m.stance.endMs == 1500 && m.stance.upright == 35.0f && m.l3Kick &&
                std::fabs(m.slow - 0.2f) < 1e-4f);
    m = Parse(true, "stance hold 9 stance end 0.01 stance upright 120");
    Expect("words: out of range keeps the defaults",
            m.stance.holdMs == 300 && m.stance.endMs == 1000 && m.stance.upright == 0.0f);
}

void TestFocus() {
    using namespace tsv::mushin;
    const mushin::Settings s = mushin::Parse(true, "");
    FocusInput in;
    in.on = true;
    in.unlocked = true;
    in.now = 10000;
    in.held = true;
    in.bladeInHand = true;
    in.weaponInHand = true;
    Focus f;
    in.stance = true;
    FocusOutput o = f.Update(in, s);
    Expect("focus: the stance begins it", o.started && o.byStance && !o.raiken);
    in.stance = false;
    in.now = 10200;
    f.Update(in, s);
    in.now = 10300;
    in.stance = true;
    Expect("focus: not ended within the debounce", f.Update(in, s).ended == End::None);
    in.now = 12000;
    o = f.Update(in, s);
    Expect("focus: the stance again ends it", o.ended == End::StancePose);
    // A weapon in hand: Raiken's stance never begins it; the blade stance is Mushin's.
    Focus g;
    in.now = 20000;
    in.stance = false;
    in.raikenOn = true;
    in.raikenKick = true;
    Expect("focus: Raiken's stance with a weapon: nothing", !g.Update(in, s).started);
    // L3 with the scabbard still begins it in the logic (the game asks it only with kick l3).
    Focus k;
    FocusInput kick;
    kick.on = true;
    kick.unlocked = true;
    kick.now = 30000;
    kick.scabbard = true;
    kick.click = true;
    o = k.Update(kick, s);
    Expect("focus: the kick's own path is kept", o.started && !o.byStance);
    // Refused by Ki: said as the stance's.
    Focus r;
    in = FocusInput{};
    in.on = true;
    in.unlocked = true;
    in.now = 40000;
    in.stance = true;
    in.resolveKnown = true;
    in.resolve = 0.0f;
    o = r.Update(in, s);
    Expect("focus: a refusal is the stance's", o.refused == Refuse::Resolve && o.byStance && !o.started);
}

}  // namespace

int main() {
    TestPose();
    TestBeat();
    TestTry();
    TestWords();
    TestFocus();
    std::printf("mushin_stance_selftest: %d checks, %d failure(s)\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
