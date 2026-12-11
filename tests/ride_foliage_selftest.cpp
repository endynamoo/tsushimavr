// Offline checks for the riding tune and the tile census (src/game/RideFoliage.h) and the
// ride words in foliage.txt (src/game/FoliageLayers.h Parse).

#include "game/RideFoliage.h"

#include <cmath>
#include <cstdio>
#include <cstring>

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
    // --- foliage.txt's ride words ---
    {
        const Settings s = Parse("flowers 6\nfar 1.5\nbattle 4\nstill 20\n");
        Check("parse: the owner's file keeps its layers", s.scale[kFlowers] == 6.0f &&
                                                             s.scale[kFar] == 1.5f && !s.off);
        Check("parse: ride on by default", s.ride && s.probe);
        Check("parse: ride defaults", Near(s.rideFar, 1.33f) && s.rideBushes == 1.5f &&
                                          s.rideShadows == 1.0f && s.rideSpeed == 4.0f);
    }
    {
        const Settings s = Parse("ride off\nprobe off\nfar 1.5\n");
        Check("parse: ride off is not foliage off", !s.ride && !s.off && !s.probe);
        Check("parse: the next word still read", s.scale[kFar] == 1.5f);
    }
    {
        const Settings s = Parse("ride_far 1.8 ride_bushes 1.2 ride_shadows 1.5 ride_speed 7\n");
        Check("parse: ride_far", Near(s.rideFar, 1.8f));
        Check("parse: ride_bushes", Near(s.rideBushes, 1.2f));
        Check("parse: ride_shadows", s.rideShadows == 1.5f);
        Check("parse: ride_speed", s.rideSpeed == 7.0f);
    }
    {
        const Settings s = Parse("ride_far 5 ride_bushes 0.5 ride_speed 1 ride_shadows -2\n");
        Check("parse: out of range ride factors are the defaults",
              Near(s.rideFar, 1.33f) && s.rideBushes == 1.5f && s.rideSpeed == 4.0f &&
                  s.rideShadows == 1.0f);
    }
    {
        const Settings s = Parse("ride\n");
        Check("parse: ride alone is on", s.ride && !s.off);
    }

    // --- Apply: walking is untouched, riding scales far and bushes only ---
    {
        const Settings s = Parse("flowers 6\nfar 1.5\nbattle 4\nstill 20\n");
        const Targets base = Resolve(s, NAN, 1.0f);
        const Targets walk = ride::Apply(base, s, false);
        bool same = true;
        for (int l = 0; l < kLayerCount; ++l) same = same && walk.scale[l] == base.scale[l];
        Check("apply: on foot nothing changes", same && walk.align == base.align);
        const Targets r = ride::Apply(base, s, true);
        Check("apply: grass kept", r.scale[kGrass] == base.scale[kGrass]);
        Check("apply: flowers kept", r.scale[kFlowers] == base.scale[kFlowers]);
        Check("apply: far x1.33", Near(r.scale[kFar], 1.5f * 1.33f));
        Check("apply: bushes x1.5", Near(r.scale[kBushes], 1.5f));
        Check("apply: shadows 2 kept at ride_shadows 1", ride::Shadows(2.0f, s, true) == 2.0f);
        const Targets capped = Cap(r, true, 4.0f, 1.0f);
        Check("apply: the battle cap still caps", capped.scale[kGrass] <= 4.0f);
    }
    {
        const Settings s = Parse("far 3 bushes 2.5 ride_far 2 ride_bushes 2 ride_shadows 2\n");
        const Targets r = ride::Apply(Resolve(s, NAN, 1.0f), s, true);
        Check("apply: far kept in range", r.scale[kFar] == kMost[kFar]);
        Check("apply: bushes kept in range", r.scale[kBushes] == kMost[kBushes]);
        Check("apply: shadows kept in range", ride::Shadows(3.0f, s, true) == kMost[kShadows]);
        Check("apply: shadows x2", ride::Shadows(1.5f, s, true) == 3.0f);
        Check("apply: shadows on foot", ride::Shadows(1.5f, s, false) == 1.5f);
    }
    {
        const Settings s = Parse("off\n");
        const Targets base = Resolve(s, NAN, 1.0f);
        const Targets r = ride::Apply(base, s, true);
        Check("apply: off stays the game's", r.scale[kFar] == 1.0f && r.scale[kBushes] == 1.0f);
        const Settings n = Parse("ride off\n");
        Check("apply: ride off", ride::Apply(Resolve(n, NAN, 1.0f), n, true).scale[kBushes] == 1.0f);
    }

    // --- SpeedMeter ---
    {
        ride::SpeedMeter m;
        float p[3] = {0.0f, 0.0f, 0.0f};
        m.Update(0.0, p);
        float v = 0.0f;
        for (int i = 1; i <= 40; ++i) {  // 10 m/s along +x, 50 ms steps
            p[0] = i * 50.0f;
            v = m.Update(i * 0.05, p);
        }
        Check("speed: 10 m/s", Near(v, 10.0f, 0.2f));
        Check("speed: heading +x", Near(m.dir()[0], 1.0f, 0.01f));
        Check("speed: the same sample again", m.Update(2.0, p) == v);
        p[0] += 900000.0f;
        Check("speed: a teleport starts again", m.Update(2.05, p) == 0.0f);
        p[0] += 50.0f;
        m.Update(2.10, p);
        Check("speed: after the jump it measures again", m.speed() > 0.0f);
        Check("speed: a long gap starts again", m.Update(10.0, p) == 0.0f);
        p[2] += 500.0f;  // straight up: not horizontal speed
        Check("speed: height is not speed", m.Update(10.05, p) == 0.0f);
    }

    // --- Gate ---
    {
        ride::Gate g;
        Check("gate: on foot fast is off", !g.Update(false, 9.0f, 4.0f, 0.0));
        Check("gate: mounted slow is off", !g.Update(true, 2.0f, 4.0f, 1.0));
        Check("gate: mounted at the speed is on", g.Update(true, 4.5f, 4.0f, 2.0));
        Check("gate: slowing a little keeps it", g.Update(true, 3.0f, 4.0f, 10.0));
        Check("gate: stopped holds for a while", g.Update(true, 0.0f, 4.0f, 12.0));
        Check("gate: stopped long ends it", !g.Update(true, 0.0f, 4.0f, 14.1));
        g.Update(true, 9.0f, 4.0f, 20.0);
        Check("gate: getting off ends it at once", !g.Update(false, 9.0f, 4.0f, 20.1));
    }

    // --- The tile census ---
    {
        uint8_t bytes[ride::kTileBytes] = {};
        const int32_t cells[4] = {-100, 20, -36, 84};
        std::memcpy(bytes + ride::kTileCells, cells, sizeof(cells));
        const int32_t flag = -1;
        std::memcpy(bytes + ride::kTileFlag, &flag, 4);
        const ride::Tile t = ride::ReadTile(bytes, -5);
        Check("tile: cells", t.cells[0] == -100 && t.cells[3] == 84);
        Check("tile: looked and loaded", t.looked && t.loaded);
        Check("tile: not loaded", !ride::ReadTile(bytes, 5).loaded);
        const int32_t zero = 0;
        std::memcpy(bytes + ride::kTileFlag, &zero, 4);
        Check("tile: not looked", !ride::ReadTile(bytes, -5).looked);
    }
    {
        // 64-cell tiles (25 m) in a row along +x; the camera at the origin, travelling +x.
        const float cam[2] = {0.0f, 0.0f};
        const float travel[2] = {1.0f, 0.0f};
        ride::Census c;
        auto tile = [](int x0, int y0, bool looked, bool loaded) {
            ride::Tile t;
            t.cells[0] = x0;
            t.cells[1] = y0;
            t.cells[2] = x0 + 64;
            t.cells[3] = y0 + 64;
            t.looked = looked;
            t.loaded = loaded;
            return t;
        };
        ride::Count(c, tile(-32, -32, true, true), cam, travel);    // under him
        ride::Count(c, tile(32, -32, true, true), cam, travel);     // next, ahead
        ride::Count(c, tile(160, -32, true, false), cam, travel);   // 62.5 m ahead, missing
        ride::Count(c, tile(-288, -32, true, false), cam, travel);  // behind, missing
        ride::Count(c, tile(400, -32, false, false), cam, travel);  // not looked at
        Check("census: counts", c.listed == 5 && c.looked == 4 && c.loaded == 2 &&
                                    c.missing == 2 && c.missingAhead == 1);
        Check("census: under him", Near(c.nearestListed, 0.0f));
        Check("census: nearest missing ahead", Near(c.nearestMissingAhead, 62.5f, 0.01f));
        Check("census: nearest missing (behind is nearer? no)",
              Near(c.nearestMissing, 62.5f, 0.01f));
        Check("census: farthest loaded", Near(c.farthestLoaded, 12.5f, 0.01f));
    }
    {
        ride::Census c;
        const float cam[2] = {0.0f, 0.0f}, travel[2] = {1.0f, 0.0f};
        ride::Tile bad;
        bad.cells[0] = 5;
        bad.cells[2] = 5;  // empty
        bad.cells[3] = 10;
        bad.looked = true;
        ride::Count(c, bad, cam, travel);
        Check("census: an empty box is listed only", c.listed == 1 && c.looked == 0);
        Check("census: none missing", c.nearestMissing < 0.0f && c.nearestMissingAhead < 0.0f);
    }

    std::printf("ride_foliage_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
