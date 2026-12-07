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

    std::printf("foliage_layers_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
