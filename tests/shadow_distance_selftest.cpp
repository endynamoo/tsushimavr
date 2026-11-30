// Offline checks for the sun shadow distance (src/game/ShadowDistance.h) and the
// grass detail distance (src/game/GrassDetail.h).

#include "game/GrassDetail.h"
#include "game/ShadowDistance.h"

#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace tsv::shadows;

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, float value = 0.0f) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s value=%.3f\n", name, value);
    }
}
}  // namespace

int main() {
    {
        Distance d;
        float game = 20000.0f;
        for (int i = 0; i < 10; ++i) {
            game = d.Update(game, 0.0f);
        }
        Check("off changes nothing", game == 20000.0f, game);
        for (int i = 0; i < 100; ++i) {
            game = d.Update(game, 1.5f);
        }
        Check("it is multiplied once, not every time", game == 30000.0f, game);
        Check("and the game's value is kept", d.base() == 20000.0f, d.base());
        game = d.Update(game, 2.0f);
        Check("a new scale starts from the game's value", game == 40000.0f, game);
        game = 25000.0f;  // the game sets its own value
        for (int i = 0; i < 10; ++i) {
            game = d.Update(game, 2.0f);
        }
        Check("a new game value is multiplied", game == 50000.0f, game);
        game = d.Update(game, 0.0f);
        Check("turning it off gives the game's value back", game == 25000.0f, game);
        game = d.Update(game, 0.0f);
        Check("and keeps it", game == 25000.0f, game);
        game = d.Update(game, 2.0f);
        game = 18000.0f;  // the game sets it just before it is turned off
        game = d.Update(game, 0.0f);
        Check("turning it off never undoes the game's own change", game == 18000.0f, game);
    }
    for (const float scale : {-1.0f, 0.0f, 0.49f, 1.0f, 4.1f, 1000.0f, NAN, INFINITY}) {
        Distance d;
        Check("a bad scale changes nothing", d.Update(20000.0f, scale) == 20000.0f, scale);
        Distance on;
        const float raised = on.Update(20000.0f, 2.0f);
        Check("and turns it off", on.Update(raised, scale) == 20000.0f, scale);
    }
    for (const float scale : {kLeastScale, 0.75f, 1.25f, 3.0f, kMostScale}) {
        Distance d;
        Check("a good scale works", d.Update(20000.0f, scale) == 20000.0f * scale, scale);
        Distance far;
        const float most = far.Update(90000.0f, scale);
        Check("never past the limit", most <= kMost, most);
        Check("the limit is also multiplied once", far.Update(most, scale) == most, most);
        Distance near;
        const float least = near.Update(1200.0f, scale);
        Check("nor too small", least >= kLeast, least);
        Check("and it can always be undone", near.Update(least, 0.0f) == 1200.0f, scale);
        Check("from the top too", far.Update(most, 0.0f) == 90000.0f, scale);
    }
    for (const float bad : {0.0f, -5.0f, 999.0f, 100001.0f, INFINITY}) {
        Distance d;
        Check("a value that is not a distance is left alone", d.Update(bad, 2.0f) == bad, bad);
        Check("and the next good one is the game's", d.Update(15000.0f, 2.0f) == 30000.0f);
    }
    {
        Distance d;
        Check("so is NAN", std::isnan(d.Update(NAN, 2.0f)));
    }
    {
        Distance d;
        float game = d.Update(20000.0f, kDefaultScale);
        Check("the default doubles the distance", game == 40000.0f, game);
        Check("1 gives the game's own back", d.Update(game, 1.0f) == 20000.0f);
        Check("the default grass scale is valid",
              tsv::grass::ValidScale(tsv::grass::kDefaultScale) == 4.0f);
    }
    for (const float scale : {1.0f, 1.5f, 2.0f, 4.0f}) {
        float limit = 1562500.0f, start = 1000.0f, end = 1250.0f;
        tsv::grass::ScaleTileLimit(limit, scale);
        tsv::grass::ScaleFade(start, end, scale);
        Check("the fade moves by the scale", start == 1000.0f * scale && end == 1250.0f * scale);
        Check("and still ends where the tiles change", limit == end * end, limit);
    }
    for (const float scale : {-2.0f, 0.0f, 0.5f, 4.1f, 100.0f, NAN, INFINITY}) {
        float limit = 1562500.0f, start = 1000.0f, end = 1250.0f;
        tsv::grass::ScaleTileLimit(limit, scale);
        tsv::grass::ScaleFade(start, end, scale);
        Check("a bad grass scale changes nothing",
              limit == 1562500.0f && start == 1000.0f && end == 1250.0f, scale);
    }
    {
        float limit = 1562501.0f, start = 1000.0f, end = 1300.0f;
        tsv::grass::ScaleTileLimit(limit, 2.0f);
        tsv::grass::ScaleFade(start, end, 2.0f);
        Check("unexpected grass values are left alone",
              limit == 1562501.0f && start == 1000.0f && end == 1300.0f);
    }

    std::printf("shadowdistance: self-test %s checks=%d failures=%d\n",
                g_failures ? "FAILED" : "PASSED", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
