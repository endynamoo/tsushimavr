// Offline checks for Ibuki (src/game/Ibuki.h): ibuki.txt, the pose (against Raiken's stance,
// the one-hand seal, the fist seal, a punch passing the ribs and a hand that holds something),
// the still hold, the breath's rule and the wind pulse's shape.

#include "game/Ibuki.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace tsv;
using namespace tsv::ibuki;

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

bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

// Each fist `place` = {ahead, out to its own side, below} (m) of a head at 1.6 m looking `yaw`
// degrees left of -Z; both fists closed, free, thumbs off the rests (Ibuki's pose by default:
// the owner's Raiken capture, RAIKEN-POSE-2026-12-11.md).
raiken::PoseInput Hands(const float place[2][3], float yaw = 0.0f, uint64_t now = 1000) {
    raiken::PoseInput in;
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
    for (int side = 0; side < 2; ++side) {
        const float out = side == 0 ? -place[side][1] : place[side][1];  // the left hand to the left
        in.handValid[side] = true;
        for (int k = 0; k < 3; ++k) in.hand[side][k] = in.head[k] + forward[k] * place[side][0] + right[k] * out;
        in.hand[side][1] = in.head[1] - place[side][2];
        in.grip[side] = 1.0f;
        in.trigger[side] = 1.0f;
        in.free[side] = true;
        in.rest[side] = 0;
    }
    return in;
}

const float kRibs[2][3] = {{0.02f, 0.20f, 0.44f}, {0.06f, 0.24f, 0.41f}};
raiken::PoseInput Ribs(float yaw = 0.0f, uint64_t now = 1000) { return Hands(kRibs, yaw, now); }

Settings On() { return Parse(true, ""); }

// The pose held from `from` for `ms`, an image every 11 ms; true if it fired.
bool Holds(Pose& pose, const Settings& s, raiken::PoseInput in, uint64_t from, uint64_t ms, int* fires = nullptr) {
    const raiken::Settings chamber = raiken::Parse(true, "");
    int n = 0;
    for (uint64_t t = from; t <= from + ms; t += 11) {
        in.now = t;
        if (pose.Update(s, chamber, in).fire) ++n;
    }
    if (fires) *fires = n;
    return n > 0;
}

}  // namespace

int main() {
    const raiken::Settings chamber = raiken::Parse(true, "");

    // --- ibuki.txt -----------------------------------------------------------------------------
    {
        const Settings none = Parse(false, "");
        Check("file: no file is off", !none.on);
        const Settings s = On();
        Check("file: empty is on", s.on && s.badLines == 0);
        Check("file: hold 0.2 s by default", s.holdMs == 200);
        Check("file: drift 6 cm", Near(s.drift, 6.0f));
        Check("file: no sensor not offered by default", !s.noSensor);
        Check("file: ring and wind by default", s.ring && s.wind);
        Check("file: ring out to 5 m in 0.7 s, 24 points", Near(s.radius, 500.0f) && s.timeMs == 700 && s.points == 24);
        const Settings t = Parse(true, "hold 0.3\ndrift 4 # cm\nnosensor\nring 0\nwind off\nradius 3\n"
                                       "time 1\npoints 12\nwind_time 2\neffect grass_displacement\nprobe\n");
        Check("file: words read", t.holdMs == 300 && Near(t.drift, 4.0f) && t.noSensor && !t.ring && !t.wind &&
                                      Near(t.radius, 300.0f) && t.timeMs == 1000 && t.points == 12 &&
                                      t.windMs == 2000 && t.effects == 1 && t.probe && t.badLines == 0);
        Check("file: effect hashed", t.effect[0] == raiken::NameHash("grass_displacement"));
        const Settings u = Parse(true, "off\nhold 9\npoints 100\nradius 0.1\nbogus\n");
        Check("file: off", !u.on);
        Check("file: out of range kept and counted", u.holdMs == 200 && u.points == 24 &&
                                                         Near(u.radius, 500.0f) && u.badLines == 4);
        Check("file: first bad line kept", u.firstBad == "hold 9");
    }

    // --- The pose ------------------------------------------------------------------------------
    {
        const Settings s = On();
        raiken::Place place[2];
        Check("pose: fists at the ribs, thumbs off: Ibuki", Check(s, chamber, Ribs(), place) == Miss::None);
        Check("pose: turned 90 deg: still Ibuki", Check(s, chamber, Ribs(90.0f), place) == Miss::None);
        Check("pose: turned 200 deg: still Ibuki", Check(s, chamber, Ribs(200.0f), place) == Miss::None);
        Check("pose: places read", Near(place[0].side, 20.0f, 0.5f) && Near(place[1].below, 41.0f, 0.5f));

        // Raiken's stance: the same chamber with the thumbs on the rests.
        raiken::PoseInput raikenIn = Ribs();
        raikenIn.rest[0] = raikenIn.rest[1] = 1;
        Check("pose: thumbs on both rests is Raiken, not Ibuki",
              Check(s, chamber, raikenIn, place) == Miss::ThumbOnRest);
        raiken::Place rp[2];
        Check("pose: ... and Raiken takes it", raiken::Check(chamber, raikenIn, rp) == raiken::Miss::None);
        Check("pose: Raiken refuses Ibuki's pose (thumbs off)",
              raiken::Check(chamber, Ribs(), rp) == raiken::Miss::Thumbs);
        raiken::PoseInput one = Ribs();
        one.rest[1] = 1;
        Check("pose: one thumb on its rest: neither", Check(s, chamber, one, place) == Miss::ThumbOnRest &&
                                                         raiken::Check(chamber, one, rp) == raiken::Miss::Thumbs);

        // The one-hand seal: one fist (thumb on the rest) at the chest's centre, the other hand open.
        const float seal[2][3] = {{0.15f, 0.25f, 0.70f}, {0.25f, -0.02f, 0.35f}};
        raiken::PoseInput oneHand = Hands(seal);
        oneHand.grip[0] = oneHand.trigger[0] = 0.0f;
        oneHand.rest[1] = 1;
        Check("pose: the one-hand seal is not Ibuki", Check(s, chamber, oneHand, place) == Miss::NotFists);
        // ... even with the other hand a fist and the thumb off: the centre is not the ribs.
        raiken::PoseInput oneFist = Hands(seal);
        Check("pose: a fist at the chest's centre is not Ibuki", Check(s, chamber, oneFist, place) != Miss::None);

        // The fist seal: both fists knuckle to knuckle at the chest's centre.
        const float fistSeal[2][3] = {{0.25f, 0.03f, 0.35f}, {0.25f, 0.03f, 0.35f}};
        raiken::PoseInput fists = Hands(fistSeal);
        Check("pose: the fist seal is not Ibuki", Check(s, chamber, fists, place) != Miss::None);
        fists.rest[0] = fists.rest[1] = 1;
        Check("pose: the fist seal with thumbs on is not Ibuki", Check(s, chamber, fists, place) != Miss::None);

        // Not fists; not tracked.
        raiken::PoseInput open = Ribs();
        open.trigger[1] = 0.2f;
        Check("pose: a grip without the trigger is not a fist", Check(s, chamber, open, place) == Miss::NotFists);
        raiken::PoseInput lost = Ribs();
        lost.handValid[0] = false;
        Check("pose: a hand not tracked", Check(s, chamber, lost, place) == Miss::NotTracked);
        // Too high (at the chest), too far ahead (a punch out).
        const float high[2][3] = {{0.02f, 0.20f, 0.15f}, {0.06f, 0.24f, 0.15f}};
        Check("pose: fists at the shoulders are not at the ribs", Check(s, chamber, Hands(high), place) == Miss::Below);
        const float out[2][3] = {{0.02f, 0.20f, 0.44f}, {0.55f, 0.10f, 0.30f}};
        Check("pose: a fist punched out", Check(s, chamber, Hands(out), place) == Miss::Forward);
    }

    // --- Holding anything: never (the owner: "so that we don't cross our wires") ---------------
    {
        const Settings s = On();
        raiken::Place place[2];
        for (int side = 0; side < 2; ++side) {
            raiken::PoseInput held = Ribs();
            held.free[side] = false;  // a katana, tanto, taken weapon, pole, gadget or rein
            Check(side == 0 ? "free: the left hand holds something: not Ibuki"
                            : "free: the right hand holds something: not Ibuki",
                  Check(s, chamber, held, place) == Miss::NotFree);
            Pose pose;
            Check(side == 0 ? "free: held long with the left hand full: never fires"
                            : "free: held long with the right hand full: never fires",
                  !Holds(pose, s, held, 1000, 3000));
        }
        raiken::PoseInput both = Ribs();
        both.free[0] = both.free[1] = false;
        Pose pose;
        Check("free: both hands full: never fires", !Holds(pose, s, both, 1000, 3000));
        // A weapon in a hand outranks the thumbs: NotFree is said first.
        both.rest[0] = -1;
        Check("free: holding is the reason, before the sensor", Check(s, chamber, both, place) == Miss::NotFree);
    }

    // --- No thumb-rest sensor -----------------------------------------------------------------
    {
        raiken::PoseInput none = Ribs();
        none.rest[0] = none.rest[1] = -1;
        raiken::Place place[2];
        Check("sensor: none: not offered by default", Check(On(), chamber, none, place) == Miss::NoSensor);
        Pose pose;
        Check("sensor: none: never fires by default", !Holds(pose, On(), none, 1000, 2000));
        const Settings ns = Parse(true, "nosensor");
        Check("sensor: none with nosensor: Ibuki", Check(ns, chamber, none, place) == Miss::None);
        raiken::PoseInput mixed = Ribs();
        mixed.rest[0] = -1;
        mixed.rest[1] = 1;
        Check("sensor: nosensor still refuses a thumb that is on a rest", Check(ns, chamber, mixed, place) == Miss::ThumbOnRest);
    }

    // --- No thumb rest: the sticks (ThumbSense.h) ------------------------------------------------
    {
        const Settings s = On();
        raiken::Place place[2], rp[2];
        // Thumbs resting on the sticks: down (rest 1, on 1): Raiken, not Ibuki.
        raiken::PoseInput down = Ribs();
        for (int side = 0; side < 2; ++side) down.rest[side] = down.thumbOn[side] = 1;
        Check("sticks: thumbs resting on the sticks is Raiken", Check(s, chamber, down, place) == Miss::ThumbOnRest &&
                                                                    raiken::Check(chamber, down, rp) == raiken::Miss::None);
        // Thumbs off the sticks (rest 0, on 0): Ibuki, not Raiken.
        raiken::PoseInput off = Ribs();
        for (int side = 0; side < 2; ++side) off.rest[side] = off.thumbOn[side] = 0;
        Check("sticks: thumbs off the sticks is Ibuki", Check(s, chamber, off, place) == Miss::None &&
                                                            raiken::Check(chamber, off, rp) == raiken::Miss::Thumbs);
        // A thumb touching but pushing its stick (Between: rest 0, on 1): neither.
        raiken::PoseInput pushing = off;
        pushing.thumbOn[1] = 1;
        Check("sticks: a thumb pushing its stick is neither", Check(s, chamber, pushing, place) == Miss::ThumbOnRest &&
                                                                  raiken::Check(chamber, pushing, rp) == raiken::Miss::Thumbs);
        // Not known (no sensor): as before, not offered.
        raiken::PoseInput unknown = Ribs();
        unknown.rest[0] = unknown.thumbOn[0] = -1;
        Check("sticks: a thumb not known is no sensor", Check(s, chamber, unknown, place) == Miss::NoSensor);
    }

    // --- The still hold -----------------------------------------------------------------------
    {
        const Settings s = On();
        Pose pose;
        PoseOut out = pose.Update(s, chamber, Ribs(0.0f, 1000));
        Check("hold: taken", out.began && out.holding && !out.fire);
        out = pose.Update(s, chamber, Ribs(0.0f, 1150));
        Check("hold: not yet at 0.15 s", !out.fire);
        out = pose.Update(s, chamber, Ribs(0.0f, 1200));
        Check("hold: fires at 0.2 s", out.fire && out.heldMs == 200);
        out = pose.Update(s, chamber, Ribs(0.0f, 1500));
        Check("hold: once a hold", !out.fire && out.holding);
        raiken::PoseInput away = Ribs(0.0f, 1600);
        away.grip[0] = 0.0f;
        out = pose.Update(s, chamber, away);
        Check("hold: let go", !out.holding && !pose.held());
        out = pose.Update(s, chamber, Ribs(0.0f, 1700));
        Check("hold: taken again", out.began);
        out = pose.Update(s, chamber, Ribs(0.0f, 1900));
        Check("hold: fires again after a letting go", out.fire);

        // A small tremble (2 cm) is still.
        Pose tremble;
        int fires = 0;
        {
            raiken::PoseInput in = Ribs();
            for (uint64_t t = 1000; t <= 1300; t += 11) {
                in = Ribs(0.0f, t);
                in.hand[0][0] += ((t / 11) % 2 ? 0.02f : -0.0f);
                if (tremble.Update(s, chamber, in).fire) ++fires;
            }
        }
        Check("hold: a 2 cm tremble still fires, once", fires == 1);

        // A punch passing the ribs: the right fist sweeps through the chamber at 3 m/s (inside
        // the ranges for a few images only), then out: never still for 0.2 s.
        Pose punch;
        fires = 0;
        for (uint64_t t = 1000; t <= 1600; t += 11) {
            raiken::PoseInput in = Ribs(0.0f, t);
            const float d = 3.0f * static_cast<float>(t - 1000) / 1000.0f;  // m along -Z (forward)
            in.hand[1][2] = Ribs().hand[1][2] + 0.25f - d;  // from 25 cm behind to far ahead
            if (punch.Update(s, chamber, in).fire) ++fires;
        }
        Check("hold: a punch passing the ribs never fires", fires == 0);

        // Fists chambered and moving (a sway at 1 m/s, far more than 6 cm in 0.2 s) restart
        // the hold each time they drift: never still, never fired.
        Pose sway;
        fires = 0;
        int moved = 0;
        for (uint64_t t = 1000; t <= 1600; t += 11) {
            raiken::PoseInput in = Ribs(0.0f, t);
            const float d = 1.0f * static_cast<float>(t - 1000) / 1000.0f;  // 1 m/s
            const float ph = std::fmod(d, 0.32f);                          // a 16 cm back and forth
            const float wob = (ph < 0.16f ? ph : 0.32f - ph) - 0.08f;
            in.hand[0][2] += wob;
            in.hand[1][2] += wob;
            const PoseOut o = sway.Update(s, chamber, in);
            if (o.fire) ++fires;
            if (o.moved) ++moved;
        }
        Check("hold: drifting fists begin again", moved > 0);
        Check("hold: drifting fists (a 16 cm sway) never fire", fires == 0);

        // ibuki.txt off: never.
        Pose off;
        Check("hold: ibuki.txt off never fires", !Holds(off, Parse(true, "off"), Ribs(), 1000, 1000));
        // A longer hold set.
        Pose longer;
        int n = 0;
        Holds(longer, Parse(true, "hold 0.5"), Ribs(), 1000, 450, &n);
        Check("hold: hold 0.5 not at 0.45 s", n == 0);
    }

    // --- The breath's rule ---------------------------------------------------------------------
    {
        Check("rule: Ki below its most fills", Decide(true, 2.0f, 5.0f) == Breath::Fill);
        Check("rule: Ki at 0 fills", Decide(true, 0.0f, 5.0f) == Breath::Fill);
        Check("rule: 4.99 fills", Decide(true, 4.99f, 5.0f) == Breath::Fill);
        Check("rule: full is refused", Decide(true, 5.0f, 5.0f) == Breath::Full);
        Check("rule: 4.9995 counts as full (the slack)", Decide(true, 4.9995f, 5.0f) == Breath::Full);
        Check("rule: ki.txt off: nothing to fill", Decide(false, 0.0f, 5.0f) == Breath::KiOff);
        Check("rule: nonsense is not filled", Decide(true, NAN, 5.0f) == Breath::Full);
    }

    // --- The wind pulse ------------------------------------------------------------------------
    {
        const Settings s = On();
        Check("ring: begins near Jin", Near(RingRadius(0, s), kRingStart));
        Check("ring: grows", RingRadius(100, s) > RingRadius(0, s) && RingRadius(400, s) > RingRadius(100, s));
        Check("ring: fast first (an ease-out)", RingRadius(350, s) - kRingStart > 0.5f * (s.radius - kRingStart));
        Check("ring: near its radius at the end", RingRadius(699, s) > 0.99f * s.radius);
        Check("ring: over after its time", RingRadius(700, s) < 0.0f);
        float p[4];
        RingPlace(0, 4, 100.0f, p);
        Check("ring: point 0 ahead on x", Near(p[0], 100.0f) && Near(p[1], 0.0f) && Near(p[2], kRingHeight) && p[3] == 1.0f);
        RingPlace(1, 4, 100.0f, p);
        Check("ring: point 1 a quarter round", Near(p[0], 0.0f, 1e-3f) && Near(p[1], 100.0f));
        float far = 0.0f;
        for (int k = 0; k < 24; ++k) {
            RingPlace(k, 24, 300.0f, p);
            far = std::fmax(far, std::fabs(std::sqrt(p[0] * p[0] + p[1] * p[1]) - 300.0f));
        }
        Check("ring: every point on the circle", far < 0.01f);
        Check("wind: 0 at the start", Near(WindWeight(0, s), 0.0f));
        Check("wind: full at a fifth", Near(WindWeight(300, s), 1.0f));
        Check("wind: easing", WindWeight(900, s) < 1.0f && WindWeight(900, s) > WindWeight(1400, s));
        Check("wind: over at its time", WindWeight(1500, s) == 0.0f);
        Check("wind: one turn round Jin", Near(WindWay(1500, s, 0.5f) - 0.5f, 2.0f * 3.14159265f, 1e-3f) &&
                                              Near(WindWay(750, s, 0.0f), 3.14159265f, 1e-3f));
    }

    std::printf("ibuki_selftest: %d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
