// Offline checks for Raiken (src/game/Raiken.h): raiken.txt, calibration.ini's height, the
// stance (the owner's capture of 2026-12-11), its hold and toggle, and the flurry's dash target.

#include "game/Raiken.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <utility>

using namespace tsv::raiken;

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

// The owner's stance (RAIKEN-POSE-2026-12-11.md): the left fist 2 cm ahead, 20 cm left, 44 cm
// below the head; the right 6 cm ahead, 24 cm right, 41 cm below. The head at 1.6 m looking
// `yaw` degrees left of -Z (OpenXR: Y up).
PoseInput Owner(float yaw = 0.0f, uint64_t now = 1000) {
    PoseInput in;
    in.now = now;
    in.headValid = true;
    in.head[0] = 0.3f;
    in.head[1] = 1.6f;
    in.head[2] = -0.4f;
    const float h = yaw * 3.14159265f / 360.0f;
    in.headQ[0] = 0.0f;
    in.headQ[1] = std::sin(h);
    in.headQ[2] = 0.0f;
    in.headQ[3] = std::cos(h);
    float forward[3], right[3];
    Level(in.headQ, forward, right);
    const float place[2][3] = {{0.02f, -0.20f, 0.44f}, {0.06f, 0.24f, 0.41f}};  // ahead, right, below
    for (int side = 0; side < 2; ++side) {
        in.handValid[side] = true;
        for (int k = 0; k < 3; ++k) {
            in.hand[side][k] = in.head[k] + forward[k] * place[side][0] + right[k] * place[side][1];
        }
        in.hand[side][1] = in.head[1] - place[side][2];
        in.grip[side] = 1.0f;
        in.trigger[side] = 1.0f;
        in.free[side] = true;
        in.rest[side] = 1;
    }
    return in;
}

}  // namespace

int main() {
    // --- raiken.txt -------------------------------------------------------------------------
    {
        const Settings none = Parse(false, "");
        Check("file: not there is off", !none.on);
        const Settings empty = Parse(true, "");
        Check("file: empty is on with the defaults",
              empty.on && empty.holdMs == 300 && empty.holdOffMs == 1000 && empty.thumbs && empty.dash &&
                  empty.fx && Near(empty.reach, kReachDefault) && empty.fxNames == 0 && empty.badLines == 0);
        Check("file: off", !Parse(true, "off\n").on);
        const Settings s = Parse(true,
                                 "hold 0.5\nhold_off 1.5\nforward -5 15\nside 12 30\nbelow 30 50\n"
                                 "height 180\nthumbs 0\nreach 6\ncone 30\nchain 2\nfx_name lightning_02\n"
                                 "fx_name 0x1234\nfx_every 0.5\nprobe\n");
        Check("file: every word", s.on && s.holdMs == 500 && s.holdOffMs == 1500 &&
                                      Near(s.forward.min, -5) && Near(s.forward.max, 15) &&
                                      Near(s.side.min, 12) && Near(s.side.max, 30) &&
                                      Near(s.below.min, 30) && Near(s.below.max, 50) &&
                                      Near(s.heightCm, 180) && !s.thumbs && Near(s.reach, 600) &&
                                      Near(s.cone, 30) && Near(s.chain, 2) && s.fxEveryMs == 500 &&
                                      s.probe && s.badLines == 0);
        Check("file: fx names by name and by hex",
              s.fxNames == 2 && s.fxName[0] == NameHash("lightning_02") && s.fxName[1] == 0x1234);
        const Settings bad = Parse(true, "hold 9\nside 30 10\nwat\nreach 0.5\nfx maybe\n");
        Check("file: out of range and unknown lines are counted, defaults kept",
              bad.on && bad.badLines == 5 && bad.holdMs == 300 && Near(bad.side.min, kSideMin) &&
                  Near(bad.reach, kReachDefault) && bad.fx && bad.firstBad == "hold 9");
        Check("file: comments", Parse(true, "# a note\nnodash # trailing\n").badLines == 0 &&
                                    !Parse(true, "nodash\n").dash);
        Check("file: fx 0", !Parse(true, "fx 0\n").fx);
        Check("hash: the game's (c_hips)", NameHash("c_hips") == 0xF4965128FAull);
    }

    // --- The player's height ------------------------------------------------------------------
    {
        Check("height: none is 1", Near(ScaleFor(0.0f), 1.0f) && Near(ScaleFor(NAN), 1.0f));
        Check("height: the owner's is 1", Near(ScaleFor(kReferenceHeightCm), 1.0f));
        Check("height: taller scales up", Near(ScaleFor(175.2f), 1.2f, 1e-3f));
        Check("height: clamped", Near(ScaleFor(400.0f), kScaleMost) && Near(ScaleFor(20.0f), kScaleLeast));
        const std::string ini =
            "# TsushimaVR auto calibration\ntime=2026-12-11 13:33:07\narm_span_cm=126.0\n"
            "eye_height_cm=146.6\nheight_from_span_cm=146\n";
        Check("ini: the eye height first", Near(CalibratedHeight(ini), 146.6f));
        Check("ini: else the span's", Near(CalibratedHeight("eye_height_cm=unknown (no floor)\n"
                                                            "height_from_span_cm=170\n"),
                                           170.0f));
        Check("ini: none", Near(CalibratedHeight(""), 0.0f) && Near(CalibratedHeight("x=1\n"), 0.0f));
        Check("ini: a key inside another is not it",
              Near(CalibratedHeight("jin_eye_height_cm=150\n"), 0.0f));
    }

    // --- The stance: the owner's capture ----------------------------------------------------
    {
        const Settings s = Parse(true, "");
        Place p[2];
        PoseInput in = Owner();
        Check("stance: the owner's capture is held", Check(s, in, p) == Miss::None);
        Check("stance: its places", Near(p[0].forward, 2.0f, 0.05f) && Near(p[0].side, 20.0f, 0.05f) &&
                                        Near(p[0].below, 44.0f, 0.05f) && Near(p[1].forward, 6.0f, 0.05f) &&
                                        Near(p[1].side, 24.0f, 0.05f) && Near(p[1].below, 41.0f, 0.05f));
        bool turned = true;
        for (float yaw : {-115.5f, 45.0f, 90.0f, 180.0f}) {
            PoseInput t = Owner(yaw);
            turned = turned && Check(s, t, p) == Miss::None && Near(p[0].side, 20.0f, 0.05f) &&
                     Near(p[1].forward, 6.0f, 0.05f);
        }
        Check("stance: held whichever way the head looks", turned);
        // A head looking down a little does not move the level frame.
        {
            PoseInput t = Owner();
            const float a = -0.3f;  // pitch about X
            t.headQ[0] = std::sin(a / 2);
            t.headQ[1] = 0.0f;
            t.headQ[3] = std::cos(a / 2);
            Check("stance: a head tilted down still holds it", Check(s, t, p) == Miss::None);
        }
        PoseInput open = Owner();
        open.trigger[1] = 0.2f;
        Check("stance: an open hand is no stance", Check(s, open, p) == Miss::NotFists);
        PoseInput held = Owner();
        held.free[0] = false;
        Check("stance: a hand that holds something", Check(s, held, p) == Miss::NotFree);
        PoseInput thumb = Owner();
        thumb.rest[1] = 0;
        Check("stance: a thumb off its rest", Check(s, thumb, p) == Miss::Thumbs);
        thumb.rest[1] = -1;
        Check("stance: no thumb-rest sensor is not asked", Check(s, thumb, p) == Miss::None);
        thumb.rest[1] = 0;
        Check("stance: thumbs 0 asks none", Check(Parse(true, "thumbs 0\n"), thumb, p) == Miss::None);
        PoseInput punch = Owner();
        punch.hand[1][2] -= 0.40f;  // the right fist 40 cm out ahead (-Z)
        Check("stance: a fist punched out is not chambered", Check(s, punch, p) == Miss::Forward);
        PoseInput together = Owner();
        together.hand[0][0] = together.head[0] - 0.03f;
        together.hand[1][0] = together.head[0] + 0.03f;
        Check("stance: fists together at the chest (the seal stance's place) is not it",
              Check(s, together, p) == Miss::Side);
        PoseInput crossed = Owner();
        std::swap(crossed.hand[0], crossed.hand[1]);
        Check("stance: the fists crossed over", Check(s, crossed, p) == Miss::Side);
        PoseInput high = Owner();
        high.hand[0][1] = high.head[1] - 0.10f;
        Check("stance: a fist at the face (a guard) is not it", Check(s, high, p) == Miss::Below);
        PoseInput low = Owner();
        low.hand[1][1] = low.head[1] - 0.75f;
        Check("stance: a hand hanging at the hip is not it", Check(s, low, p) == Miss::Below);
        PoseInput lost = Owner();
        lost.handValid[0] = false;
        Check("stance: a hand not tracked", Check(s, lost, p) == Miss::NotTracked);
        // A shorter player (the ranges x0.8): 41 cm below is within 28 to 60 x0.8, 44 too.
        PoseInput small = Owner();
        small.scale = 0.8f;
        Check("stance: scaled for a shorter player", Check(s, small, p) == Miss::None);
        PoseInput tall = Owner();
        tall.scale = 1.3f;  // 20 cm out >= 10 x1.3; 41 cm below >= 28 x1.3 = 36.4
        Check("stance: scaled for a taller player", Check(s, tall, p) == Miss::None);
        tall.hand[0][1] = tall.head[1] - 0.33f;  // 33 cm below: under 36.4
        Check("stance: a taller player's ranges are lower", Check(s, tall, p) == Miss::Below);
    }

    // --- The hold and the toggle --------------------------------------------------------------
    {
        const Settings s = Parse(true, "");
        Stance st;
        StanceOut o = st.Update(s, Owner(0.0f, 1000));
        Check("hold: taken, not yet", o.began && o.holding && !o.fire);
        o = st.Update(s, Owner(0.0f, 1200));
        Check("hold: 0.2 s, not yet", !o.fire && o.heldMs == 200);
        o = st.Update(s, Owner(0.0f, 1300));
        Check("hold: 0.3 s fires", o.fire);
        o = st.Update(s, Owner(0.0f, 2500));
        Check("hold: once per stance", !o.fire && o.holding);
        PoseInput off = Owner(0.0f, 2600);
        off.trigger[0] = 0.0f;
        o = st.Update(s, off);
        Check("hold: let go", !o.holding && !o.dropped && o.miss == Miss::NotFists);
        // While on, the exit needs hold_off (1 s): a fist chambered between punches is no exit.
        PoseInput on = Owner(0.0f, 3000);
        on.active = true;
        o = st.Update(s, on);
        on.now = 3500;
        o = st.Update(s, on);
        Check("hold: while on, 0.5 s does not end it", !o.fire);
        PoseInput punch = on;
        punch.now = 3600;
        punch.hand[1][2] -= 0.40f;
        o = st.Update(s, punch);
        Check("hold: a punch out between is a drop", o.dropped && !o.fire);
        on.now = 3700;
        st.Update(s, on);
        on.now = 4699;
        Check("hold: while on, 0.999 s still not", !st.Update(s, on).fire);
        on.now = 4700;
        Check("hold: while on, 1 s ends it", st.Update(s, on).fire);
        Stance offFile;
        Check("hold: raiken.txt off never fires",
              !offFile.Update(Parse(true, "off\n"), Owner(0.0f, 0)).holding &&
                  !offFile.Update(Parse(true, "off\n"), Owner(0.0f, 5000)).fire);
    }

    // --- The flurry's dash target -----------------------------------------------------------
    {
        const Settings s = Parse(true, "");
        // Jin faces +X (gaze 0).
        const Foe foes[] = {
            {1, 60.0f, 0.0f},     // in the fist's reach: no dash
            {2, 400.0f, 30.0f},   // ahead, 4 m
            {3, 300.0f, 300.0f},  // 45 deg off
            {4, 900.0f, 0.0f},    // beyond 8 m
            {5, -300.0f, 0.0f},   // behind
        };
        Pick p = Choose(s, foes, 5, true, 0.0f, false, 0.0f, 0);
        Check("dash: the one ahead within reach", p.index == 1 && p.byGaze && Near(p.gap, 401.1f, 0.5f));
        p = Choose(s, foes, 5, false, 0.0f, true, 3.14159265f / 4, 0);
        Check("dash: by the fist's way when the gaze is not known", p.index == 2 && !p.byGaze);
        p = Choose(s, foes, 5, true, 0.0f, false, 0.0f, 2);
        Check("dash: the chain prefers another (none other in the cone: the same)", p.index == 1);
        const Foe two[] = {{2, 400.0f, 30.0f}, {6, 500.0f, -60.0f}};
        p = Choose(s, two, 2, true, 0.0f, false, 0.0f, 2);
        Check("dash: the chain takes the other one", p.index == 1);
        p = Choose(s, foes, 1, true, 0.0f, false, 0.0f, 0);
        Check("dash: nobody beyond the fist's reach", p.index < 0);
        p = Choose(s, foes, 5, true, 3.14159265f, false, 0.0f, 0);
        Check("dash: looking back, the one behind", p.index == 4);
        p = Choose(Parse(true, "reach 10\n"), foes, 5, true, 0.0f, false, 0.0f, 0);
        Check("dash: reach 10 m: the nearer ahead still first", p.index == 1);
        const Foe far[] = {{4, 900.0f, 0.0f}};
        Check("dash: reach 10 m takes the 9 m one", Choose(Parse(true, "reach 10\n"), far, 1, true, 0.0f,
                                                           false, 0.0f, 0).index == 0);
        Chain c;
        Check("chain: closed at first", !c.Open(1000, 1.5f) && c.Avoid(1000, 1.5f) == 0);
        c.Landed(7, 1000);
        Check("chain: open after a landing", c.Open(2000, 1.5f) && c.Avoid(2000, 1.5f) == 7 && c.links() == 1);
        Check("chain: closed after its time", !c.Open(2600, 1.5f) && c.Avoid(2600, 1.5f) == 0 && c.links() == 0);
        c.Landed(7, 3000);
        c.Missed();
        Check("chain: a miss closes it", !c.Open(3100, 1.5f));
    }

    // --- The electricity --------------------------------------------------------------------
    {
        Check("fx: the fists are weighted most", kFxJoints[0].weight == 2 && kFxJoints[1].weight == 2);
        Check("fx: slots", FxSlots() == 13);
        float a[4], b[4];
        FxPlace(0, a);
        FxPlace(1, b);
        Check("fx: two on a fist do not sit on each other", !(Near(a[0], b[0]) && Near(a[1], b[1])) &&
                                                               Near(a[3], 1.0f) && Near(b[3], 1.0f));
        Check("fx: defaults", kFxDefaultCount >= 3);
        Check("names", std::string(MissName(Miss::Side)) == "a fist not at its side of the ribs" &&
                           std::string(kName) == "Raiken");
    }

    std::printf("raiken_selftest: %d/%d checks passed\n", g_checks - g_failures, g_checks);
    return g_failures ? 1 : 0;
}
