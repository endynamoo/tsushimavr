// Offline checks for the foliage layers (src/game/FoliageLayers.h).

#include "game/FoliageLayers.h"

#include <cmath>
#include <cstdio>

using namespace tsv::foliage;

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
}  // namespace

int main() {
    // --- foliage.txt ---
    {
        const Settings s = Parse("grass 3\nflowers 5 far 1.5\nbushes 1.2 blend 2 battle 1.5\n");
        Check("parse: grass", s.scale[kGrass] == 3.0f);
        Check("parse: flowers", s.scale[kFlowers] == 5.0f);
        Check("parse: far", s.scale[kFar] == 1.5f);
        Check("parse: bushes", Near(s.scale[kBushes], 1.2f));
        Check("parse: blend", s.blend == 2.0f);
        Check("parse: battle", s.battle == 1.5f);
        Check("parse: align and centre on by default", s.align && s.centre && !s.off);
    }
    {
        const Settings s = Parse("GRASS 9\nflowers -1\nfar nan\nblend 99\n# grass 2\nalign off centre off\n");
        Check("parse: out of range grass is not given", std::isnan(s.scale[kGrass]));
        Check("parse: a negative is not given", std::isnan(s.scale[kFlowers]));
        Check("parse: NAN is not given", std::isnan(s.scale[kFar]));
        Check("parse: a long blend is not taken", s.blend == kDefaultBlend);
        Check("parse: align off", !s.align);
        Check("parse: centre off", !s.centre);
    }
    Check("parse: off", Parse("off\n").off);
    Check("parse: empty is the defaults", std::isnan(Parse("").scale[kGrass]) && Parse("").align);
    Check("parse: align on", Parse("align off align on").align);

    // --- the targets ---
    {
        const Targets t = Resolve(Parse("", false), NAN, 2.0f);
        Check("defaults: grass 4 as before", t.scale[kGrass] == 4.0f);
        Check("defaults: the flowers follow the grass", t.scale[kFlowers] == 4.0f);
        Check("defaults: the far end and bushes are the game's",
              t.scale[kFar] == 1.0f && t.scale[kBushes] == 1.0f);
        Check("defaults: aligned and centred", t.align && t.centre);
        Check("defaults: shadows as given", t.scale[kShadows] == 2.0f);
    }
    {
        const Targets t = Resolve(Parse("", false), 2.5f, 2.0f);
        Check("grass_detail.txt keeps its meaning", t.scale[kGrass] == 2.5f && t.scale[kFlowers] == 2.5f);
        const Targets u = Resolve(Parse("grass 3"), 2.5f, 2.0f);
        Check("foliage.txt's grass wins", u.scale[kGrass] == 3.0f);
        const Targets bad = Resolve(Parse("", false), 7.0f, 2.0f);
        Check("a bad grass_detail.txt is the game's, as before", bad.scale[kGrass] == 1.0f);
    }
    {
        const Targets t = Resolve(Parse("off grass 4"), NAN, 2.0f);
        Check("off: the game's own", t.scale[kGrass] == 1.0f && t.scale[kFlowers] == 1.0f &&
                                         t.scale[kFar] == 1.0f && !t.align && !t.centre);
        Check("off: shadows are their own file's", t.scale[kShadows] == 2.0f);
    }
    {
        Targets t = Resolve(Parse("grass 4 flowers 6 far 1.5 bushes 1"), NAN, 2.0f);
        const Targets c = Cap(t, true, 2.0f, 1.0f);
        Check("battle: capped", c.scale[kGrass] == 2.0f && c.scale[kFlowers] == 2.0f &&
                                    c.scale[kFar] == 1.5f && c.scale[kShadows] == 1.0f);
        Check("battle: under the cap is kept", c.scale[kBushes] == 1.0f);
        Check("no battle: as set", Cap(t, false, 2.0f, 1.0f).scale[kGrass] == 4.0f);
    }

    // --- the battle's hold (hysteresis) ---
    {
        BattleHold h;
        Check("hold: off at first", !h.Update(false, 0.0));
        Check("hold: on at once", h.Update(true, 1.0));
        Check("hold: still on 4 s after", h.Update(false, 5.0));
        Check("hold: a flicker back on restarts it", h.Update(true, 5.5) && h.Update(false, 9.0));
        Check("hold: off 5 s after the last", !h.Update(false, 10.6));
    }

    // --- the blend ---
    {
        Ramp r;
        Check("ramp: the first target is taken at once", !r.Retarget(4.0f, 0.0, 3.0f) &&
                                                             r.Value(0.0) == 4.0f);
        Check("ramp: the same target is no change", !r.Retarget(4.0f, 1.0, 3.0f));
        Check("ramp: a new target starts a change", r.Retarget(2.0f, 10.0, 3.0f));
        Check("ramp: starts where it was", r.Value(10.0) == 4.0f);
        Check("ramp: halfway at half the time", Near(r.Value(11.5), 3.0f));
        Check("ramp: between", r.Value(10.5) < 4.0f && r.Value(10.5) > r.Value(11.5));
        Check("ramp: there at the end", r.Value(13.0) == 2.0f && r.Value(20.0) == 2.0f);
        Check("ramp: moving", r.Moving(12.0) && !r.Moving(13.5));
        // Turned back halfway: from where it is, no jump.
        r.Retarget(2.0f, 20.0, 3.0f);
        Check("ramp: retarget", r.Retarget(4.0f, 30.0, 3.0f));
        const float mid = r.Value(31.5);
        Check("ramp: turned back halfway", r.Retarget(2.0f, 31.5, 3.0f) && Near(r.Value(31.5), mid));
        Check("ramp: and goes back", r.Value(34.5) == 2.0f);
        // No blend: at once.
        Ramp z;
        z.Retarget(1.0f, 0.0, 0.0f);
        z.Retarget(3.0f, 1.0, 0.0f);
        Check("ramp: blend 0 is a step", z.Value(1.0) == 3.0f);
        Check("ramp: NAN is no target", !z.Retarget(NAN, 2.0, 1.0f) && z.Value(2.0) == 3.0f);
        // Monotonic, no overshoot.
        Ramp m;
        m.Retarget(1.0f, 0.0, 1.0f);
        m.Retarget(4.0f, 0.0, 1.0f);
        bool ok = true;
        float last = 1.0f;
        for (int i = 0; i <= 100; ++i) {
            const float v = m.Value(i / 100.0);
            ok = ok && v >= last - 1e-6f && v <= 4.0f;
            last = v;
        }
        Check("ramp: rises steadily, no overshoot", ok);
    }

    // --- the hooks' rules ---
    {
        float lanes[4] = {0.5f, 0.5f, 0.5f, 0.5f};
        float limit = tsv::grass::kTileLimit;
        Latched l;
        l.grass = 4.0f;
        Check("tiles: changed", TileRules(lanes, limit, l));
        Check("tiles: far end untouched at far 1", lanes[0] == 0.5f && lanes[3] == 0.5f);
        Check("tiles: ring 4x", limit == tsv::grass::kTileLimit * 16.0f);
        // The game's test: d^2 > s^2 * limit; the far: d^2 >= s^2 * 21000^2.
        float lanes2[4] = {0.5f, 0.5f, 0.5f, 0.5f};
        float limit2 = tsv::grass::kTileLimit;
        Latched f;
        f.grass = 4.0f;
        f.farScale = 1.5f;
        f.bushes = 1.25f;
        TileRules(lanes2, limit2, f);
        const float ring = std::sqrt(lanes2[0] * lanes2[0] * limit2);
        const float farEnd = lanes2[0] * kFarEnd;
        Check("tiles: the ring is s * grass / bushes", Near(ring, 1250.0f * 4.0f * 0.5f / 1.25f, 0.5f));
        Check("tiles: the far end is s * far / bushes", Near(farEnd, 21000.0f * 0.5f * 1.5f / 1.25f, 0.5f));
        float other[4] = {0.5f, 0.5f, 0.5f, 0.5f};
        float wrong = 1.0f;
        Check("tiles: an unexpected limit is left alone", !TileRules(other, wrong, f) &&
                                                              wrong == 1.0f && other[0] == 0.5f);
        float off[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        float offLimit = tsv::grass::kTileLimit;
        TileRules(off, offLimit, Latched{});
        Check("tiles: all 1 is the game's own", off[0] == 1.0f && offLimit == tsv::grass::kTileLimit);
    }
    {
        Latched l;
        l.grass = 4.0f;
        l.flowers = 4.0f;
        l.align = false;
        float a = 1000, b = 1250, c = 500, d = 2500;
        DrawRanges(a, b, c, d, 0.5f, 1.43f, l);
        Check("draw: no align is the plain scale", a == 4000 && b == 5000 && c == 2000 && d == 10000);
        l.align = true;
        float a2 = 1000, b2 = 1250, c2 = 500, d2 = 2500;
        DrawRanges(a2, b2, c2, d2, 0.5f, 1.43f, l);
        const float k = 1.43f * kShaderK * 0.5f;
        Check("draw: aligned", Near(b2, 5000.0f * k, 0.5f) && Near(d2, 10000.0f * k, 0.5f));
        // Aligned, the shader's ramp ends where the CPU's ring is, for any s and tanV.
        for (float s : {0.3f, 0.5f, 1.0f, 2.0f}) {
            for (float tanV : {0.48f, 1.0f, 1.43f}) {
                Latched m;
                m.grass = 4.0f;
                m.flowers = 4.0f;
                m.align = true;
                const Distances dd = Measure(s, tanV, m);
                char name[96];
                std::snprintf(name, sizeof(name), "aligned: morph ends at the ring (s %.1f, tanV %.2f)", s, tanV);
                Check(name, Near(dd.morph, dd.ring, 0.05f));
            }
        }
        float x = 999, y = 1250, z = 500, w = 2400;
        DrawRanges(x, y, z, w, 0.5f, 1.43f, l);
        Check("draw: unexpected values are left alone", x == 999 && y == 1250 && z == 500 && w == 2400);
        float g1 = 1000, g2 = 1250, g3 = 500, g4 = 2500;
        DrawRanges(g1, g2, g3, g4, 1.0f, 1.0f / kShaderK, Latched{});
        Check("draw: all 1 in flat is the game's own", g1 == 1000 && g2 == 1250 && g3 == 500 && g4 == 2500);
    }
    {
        Check("align: flat is 1", Near(AlignFactor(1.0f / kShaderK, 1.0f, 1.0f), 1.0f));
        Check("align: a bad tanV is 1", AlignFactor(0.0f, 0.5f, 1.0f) == 1.0f &&
                                            AlignFactor(NAN, 0.5f, 1.0f) == 1.0f);
        Check("align: a bad s is 1", AlignFactor(1.4f, NAN, 1.0f) == 1.0f);
        Check("align: clamped", AlignFactor(9.0f, 4.0f, 0.5f) == 8.0f);
        Check("align: the bushes' share comes out", Near(AlignFactor(1.0f, 1.0f, 2.0f),
                                                         AlignFactor(1.0f, 0.5f, 1.0f)));
    }
    {
        // The headset today (tanV 1.43, s about 0.45, grass 4, the second range not scaled).
        Latched today;
        today.grass = 4.0f;
        today.flowers = 1.0f;
        const Distances d = Measure(0.45f, 1.43f, today);
        Check("today: the second range ends far before the ring", d.second < d.ring * 0.5f);
        Latched fixed = today;
        fixed.flowers = 4.0f;
        fixed.align = true;
        const Distances e = Measure(0.45f, 1.43f, fixed);
        Check("fixed: the ranges keep the game's proportions",
              Near(e.second / e.ring, 2.0f, 0.01f) && Near(e.morph, e.ring, 0.01f));
    }

    // --- the game's clamp of s to 2 (2026-12-16, native stereo's lod_scale= makes s 4..9) ---
    {
        Check("base: no raw is the old rule", Near(GrassBase(0.5f, NAN, 1.25f), 0.4f));
        Check("base: raw under the clamp is the same", Near(GrassBase(0.7f, 0.7f, 1.5f), 0.7f / 1.5f));
        Check("base: raw over the clamp: the bushes already gone", Near(GrassBase(2.0f, 6.33f, 1.5f), 2.0f));
        Check("base: raw just over the clamp: raw / bushes", Near(GrassBase(2.0f, 2.4f, 1.5f), 1.6f));
        Check("base: a raw that does not agree is not used", Near(GrassBase(0.5f, 6.0f, 1.25f), 0.4f));
        Check("base: a bad bushes is 1", Near(GrassBase(2.0f, 6.0f, NAN), 2.0f));
        // The 2026-12-16 ride: s 6.33 walking (bushes 1.5) and 9.49 riding (bushes 2.25), grass 4,
        // far 1.5 -> 2.0. Before: ring 66.7 -> 44.4 m, far end 420 -> 372 m. Now nothing draws in.
        Latched walk;
        walk.grass = 2.7f;
        walk.farScale = 1.0f;
        walk.bushes = 1.5f;
        Latched ride = walk;
        ride.bushes = 2.25f;
        float lw[4] = {2, 2, 2, 2}, lr[4] = {2, 2, 2, 2};
        float limW = tsv::grass::kTileLimit, limR = tsv::grass::kTileLimit;
        TileRules(lw, limW, walk, 6.33f);
        TileRules(lr, limR, ride, 9.49f);
        const float ringW = std::sqrt(lw[0] * lw[0] * limW), ringR = std::sqrt(lr[0] * lr[0] * limR);
        Check("clamp: the ring is 25 m x grass", Near(ringW, 2500.0f * 2.7f, 1.0f));
        Check("clamp: riding keeps the ring", Near(ringR, ringW, 1.0f));
        Check("clamp: the far end is 420 m x far", Near(lw[0] * kFarEnd, 42000.0f, 1.0f));
        Check("clamp: riding keeps the far end", Near(lr[0] * kFarEnd, lw[0] * kFarEnd, 1.0f));
        float lo[4] = {2, 2, 2, 2};
        float limO = tsv::grass::kTileLimit;
        TileRules(lo, limO, ride);  // no raw: the old rule, the ring drawn in by the bushes
        Check("clamp: without raw the old rule", Near(lo[0], 2.0f / 2.25f, 1e-4f));
        // The draw pass agrees with the tiles, and Measure (the log) says the same.
        Latched d = walk;
        d.flowers = 1.35f;
        d.align = true;
        float a = 1000, b = 1250, c = 500, e = 2500;
        DrawRanges(a, b, c, e, 2.0f, 1.428f, d, 6.33f);
        const float shader = 1.428f * kShaderK;
        Check("clamp: the morph ends at the ring", Near(b / shader, ringW, 1.0f));
        Check("clamp: the flowers end at 50 m x flowers", Near(e / shader, 5000.0f * 1.35f, 1.0f));
        const Distances m = Measure(6.33f, 1.428f, d);
        Check("clamp: the log's ring, flowers and far end", Near(m.ring, 67.5f, 0.05f) &&
                                                            Near(m.second, 67.5f, 0.05f) &&
                                                            Near(m.morph, 67.5f, 0.05f) &&
                                                            Near(m.farEnd, 420.0f, 0.5f));
        // The bug in the log: s over 4 turned the alignment off (16.9 m for 66.7 m).
        Latched old;
        old.grass = 4.0f;
        old.flowers = 2.0f;
        old.farScale = 1.5f;
        old.bushes = 1.5f;
        old.align = true;
        const Distances o = Measure(6.33f, 1.428f, old);
        Check("clamp: the log no longer says 16.9 m", o.second > 60.0f);
    }

    // --- both eyes from one place ---
    {
        EyeRecord r[kEyeRecords];
        r[0].pair = 7;
        r[0].eye[0] = 100.0f; r[0].eye[1] = -3.1f; r[0].eye[2] = 50.0f;
        r[0].centre[0] = 100.0f; r[0].centre[1] = 0.0f; r[0].centre[2] = 50.0f;
        r[1] = r[0];
        r[1].eye[1] = 3.1f;
        float out[3] = {};
        const float left[3] = {100.0f, -3.1f, 50.0f};
        const float right[3] = {100.2f, 3.0f, 50.0f};
        const float other[3] = {100.0f, 30.0f, 50.0f};
        Check("centre: the left eye", CentreFor(left, r, kEyeRecords, out) && out[1] == 0.0f);
        Check("centre: the right eye, within the match", CentreFor(right, r, kEyeRecords, out) && out[1] == 0.0f);
        Check("centre: another camera is left alone", !CentreFor(other, r, kEyeRecords, out));
        EyeRecord empty[kEyeRecords];
        const float zero[3] = {0.0f, 0.0f, 0.0f};
        Check("centre: empty records match nothing", !CentreFor(zero, empty, kEyeRecords, out));
    }


    // --- the view's pace (bout 229: the battle cap's ramp seen in plain sight) ---
    {
        const Settings s = Parse("still 40 edge 0.6\n");
        Check("parse: still", s.still == 40.0f);
        Check("parse: edge", Near(s.edge, 0.6f));
        Check("parse: defaults: still 20, edge 1", Parse("").still == kDefaultStill && Parse("").edge == 1.0f);
        Check("parse: a long still is not taken", Parse("still 500").still == kDefaultStill);
        Check("parse: an edge under 0.4 is not taken", Parse("edge 0.1").edge == 1.0f);
        Check("resolve: the edge goes through", Near(Resolve(s, NAN, 1.0f).edge, 0.6f));
    }
    Check("pace: still view", Near(PaceFactor(0.0f, 3.0f, 20.0f), 0.15f));
    Check("pace: NAN turn is still", Near(PaceFactor(NAN, 3.0f, 20.0f), 0.15f));
    Check("pace: a fast turn is the full pace", PaceFactor(200.0f, 3.0f, 20.0f) == 1.0f);
    Check("pace: between, linear", Near(PaceFactor(75.0f, 3.0f, 20.0f), 0.575f));
    Check("pace: still 0 masks nothing", PaceFactor(0.0f, 3.0f, 0.0f) == 1.0f);
    Check("pace: blend 0 masks nothing", PaceFactor(0.0f, 0.0f, 20.0f) == 1.0f);
    {
        // A still view: 3 s of blend take 20 s.
        MaskClock c;
        const float fwd[3] = {1.0f, 0.0f, 0.0f};
        const float pos[3] = {0.0f, 0.0f, 0.0f};
        double t = 1000.0;
        c.Update(t, fwd, pos, 3.0f, 20.0f);
        const double start = c.value();
        for (int i = 0; i < 20 * 90; ++i) {
            t += 1.0 / 90.0;
            c.Update(t, fwd, pos, 3.0f, 20.0f);
        }
        Check("clock: still, 20 s are 3 s", Near(static_cast<float>(c.value() - start), 3.0f, 0.02f));
        Check("clock: the pace is logged", Near(c.TakePace(), 0.15f));
        // Riding forward at 10 m/s is not a cut and does not speed the clock.
        float p[3] = {0.0f, 0.0f, 0.0f};
        const double before = c.value();
        for (int i = 0; i < 90; ++i) {
            t += 1.0 / 90.0;
            p[0] += 1000.0f / 90.0f;
            c.Update(t, fwd, p, 3.0f, 20.0f);
        }
        Check("clock: riding is still", Near(static_cast<float>(c.value() - before), 0.15f, 0.01f) && c.cuts() == 0);
        // A head turn at 180 deg/s: the full pace (after the low-pass settles).
        const double turnStart = c.value();
        float yaw = 0.0f;
        for (int i = 0; i < 90; ++i) {
            t += 1.0 / 90.0;
            yaw += 180.0f / 90.0f * 0.0174533f;
            const float f[3] = {std::cos(yaw), std::sin(yaw), 0.0f};
            c.Update(t, f, p, 3.0f, 20.0f);
        }
        Check("clock: a fast turn runs near the full pace",
              static_cast<float>(c.value() - turnStart) > 0.85f && c.cuts() == 0);
        // A cut (the view jumps 50 m): any change under way finishes.
        const float far[3] = {p[0] + 5000.0f, p[1], p[2]};
        const float f[3] = {std::cos(yaw), std::sin(yaw), 0.0f};
        const double cutStart = c.value();
        t += 1.0 / 90.0;
        c.Update(t, f, far, 3.0f, 20.0f);
        Check("clock: a cut jumps a whole blend", c.value() - cutStart >= 3.0 && c.cuts() == 1);
        // No view (menus): the full pace, and the next view is not a cut.
        const double freeStart = c.value();
        c.Free(t + 1.0);
        Check("clock: no view, the full pace", Near(static_cast<float>(c.value() - freeStart), 1.0f));
        const float back[3] = {0.0f, 0.0f, 0.0f};
        c.Update(t + 1.5, fwd, back, 3.0f, 20.0f);
        Check("clock: back from no view, no cut", c.cuts() == 1 && Near(static_cast<float>(c.value() - freeStart), 1.5f));
        Check("clock: never backwards", [&] {
            const double v = c.value();
            c.Update(t, fwd, back, 3.0f, 20.0f);
            return c.value() == v;
        }());
    }
    {
        // A ramp on the masked clock: the battle cap, with the view still, is gentle.
        MaskClock c;
        Ramp r;
        const float fwd[3] = {1.0f, 0.0f, 0.0f};
        const float pos[3] = {};
        double t = 50.0;
        r.Retarget(4.0f, c.Update(t, fwd, pos, 3.0f, 20.0f), 3.0f);
        r.Retarget(2.0f, c.value(), 3.0f);
        float worst = 0.0f;
        float last = r.Value(c.value());
        for (int i = 0; i < 25 * 90; ++i) {
            t += 1.0 / 90.0;
            const float v = r.Value(c.Update(t, fwd, pos, 3.0f, 20.0f));
            worst = std::fmax(worst, std::fabs(v - last));
            last = v;
        }
        Check("ramp on the clock: ends at the cap", last == 2.0f);
        // The ring is 8.8 m times the scale: at most 3 cm a frame (2.6 m/s at 90 fps).
        Check("ramp on the clock: the ring moves slowly", worst * 8.8f * 100.0f < 3.0f);
    }
    {
        // The edge: the morph ends at that share of the ring; the ring stays.
        Latched l;
        l.grass = 4.0f;
        l.flowers = 4.0f;
        l.align = true;
        l.edge = 0.6f;
        float fs = 1000.0f, fe = 1250.0f, ss = 500.0f, se = 2500.0f;
        DrawRanges(fs, fe, ss, se, 0.703f, 1.428f, l);
        Latched full = l;
        full.edge = 1.0f;
        float fs1 = 1000.0f, fe1 = 1250.0f, ss1 = 500.0f, se1 = 2500.0f;
        DrawRanges(fs1, fe1, ss1, se1, 0.703f, 1.428f, full);
        Check("edge: the morph ends at 0.6 of it", Near(fe / fe1, 0.6f));
        Check("edge: the second range is left alone", se == se1);
        const Distances d = Measure(0.703f, 1.428f, l);
        Check("edge: measured", Near(d.morph / d.ring, 0.6f, 0.01f));
        l.edge = 0.2f;
        float a = 1000.0f, b = 1250.0f, c2 = 500.0f, e = 2500.0f;
        DrawRanges(a, b, c2, e, 0.703f, 1.428f, l);
        Check("edge: out of range is 1", b == fe1);
    }

    std::printf("foliage_layers_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
