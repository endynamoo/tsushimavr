// Offline checks for intro_horde.txt (src/game/IntroHorde.h): its settings, how many enemies a
// story battle should have, the waves, the frame-rate gate and the choice of spawn spot.

#include "game/IntroHorde.h"

#include <cstdio>

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok, double value = 0.0) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL %s (%g)\n", name, value);
    }
}
}  // namespace

int main() {
    namespace h = tsv::horde;

    // Settings
    {
        const h::Settings d = h::Parse("");
        Check("settings: defaults", d.ratio == 2.0f && d.cap == 22 && d.minFps == 60.0f &&
                                        d.minAllies == 3 && d.wave == 4 && d.gap == 6.0f &&
                                        d.most == 40);
        Check("settings: null is the defaults", h::Parse(nullptr).cap == 22);
        const h::Settings launcher = h::Parse("2 22 60 3 4 6 40\n");
        Check("settings: the launcher's text is the defaults",
              launcher.ratio == d.ratio && launcher.cap == d.cap && launcher.minFps == d.minFps &&
                  launcher.minAllies == d.minAllies && launcher.wave == d.wave &&
                  launcher.gap == d.gap && launcher.most == d.most);
        const h::Settings two = h::Parse("1.5 16");
        Check("settings: two numbers", two.ratio == 1.5f && two.cap == 16 && two.wave == d.wave);
        const h::Settings low = h::Parse("0.2 0 -5 0 0 0 -1");
        Check("settings: too little is the least",
              low.ratio == 1.0f && low.cap == 1 && low.minFps == 0.0f && low.minAllies == 1 &&
                  low.wave == 1 && low.gap == h::kLeastGap && low.most == 0);
        const h::Settings high = h::Parse("99 999 1000 999 99 9999 9999");
        Check("settings: too much is the most",
              high.ratio == h::kMostRatio && high.cap == h::kMostCap &&
                  high.minFps == h::kMostMinFps && high.minAllies == 50 &&
                  high.wave == h::kMostWave && high.gap == h::kMostGap && high.most == h::kMostMost);
        Check("settings: infinity is the default", h::Parse("inf nan").ratio == d.ratio &&
                                                       h::Parse("inf nan").cap == d.cap);
        Check("settings: whole numbers are rounded", h::Parse("2 21.6").cap == 22);
    }

    // How many
    {
        const h::Settings s;  // 2 for each ally, at most 22, 3 allies at least
        Check("target: no allies is not a big battle", h::Target(s, 0) == 0);
        Check("target: two allies is not a big battle", h::Target(s, 2) == 0);
        Check("target: three allies, six Mongols", h::Target(s, 3) == 6);
        Check("target: eight allies, sixteen", h::Target(s, 8) == 16);
        Check("target: twenty allies, the cap", h::Target(s, 20) == 22);
        h::Settings half = s;
        half.ratio = 1.5f;
        Check("target: 1.5 for 5 allies rounds up to 8", h::Target(half, 5) == 8,
              h::Target(half, 5));
        Check("target: 1.5 for 4 allies is 6 exactly", h::Target(half, 4) == 6, h::Target(half, 4));

        h::Count c;
        c.allies = 8;  // target 16
        c.enemies = 12;
        Check("wave: 4 missing, a wave of 4", h::Wave(s, c) == 4);
        c.enemies = 14;
        Check("wave: 2 missing, 2", h::Wave(s, c) == 2);
        c.enemies = 3;
        Check("wave: 13 missing, no more than a wave", h::Wave(s, c) == 4);
        c.enemies = 16;
        Check("wave: none missing", h::Wave(s, c) == 0);
        c.enemies = 30;
        Check("wave: more than the target is never negative", h::Wave(s, c) == 0);
        c.allies = 20;  // target 22, the cap
        c.enemies = 21;
        Check("wave: one under the cap, one", h::Wave(s, c) == 1);
        c.enemies = 22;
        Check("wave: at the cap, none", h::Wave(s, c) == 0);
        c.allies = 8;
        c.enemies = 4;
        c.made = 38;
        Check("wave: the fight's most is near: 2 left", h::Wave(s, c) == 2);
        c.made = 40;
        Check("wave: the fight's most was added: none", h::Wave(s, c) == 0);
        c.made = 0;
        c.allies = 2;
        Check("wave: not a big battle: none", h::Wave(s, c) == 0);
        // Bout 133's beach: about 6 samurai seen fighting, 12 Mongols at the start, then 1 to 6.
        h::Count beach;
        beach.allies = 6;
        beach.enemies = 12;
        Check("beach: the first wave of 12 against 6 is already 2 for each", h::Wave(s, beach) == 0);
        beach.enemies = 3;
        Check("beach: 3 left against 6 get a wave of 4", h::Wave(s, beach) == 4);
        h::Settings capped = s;
        capped.cap = 5;
        Check("wave: a cap of 5 with 3 alive adds 2", h::Wave(capped, beach) == 2);
    }

    // When
    {
        h::FrameRate r;
        Check("rate: unknown at first", r.Fps() == 0.0 && !r.Room(60.0f));
        Check("rate: no gate with 0", r.Room(0.0f));
        for (int i = 0; i < h::kWarmFrames - 1; ++i) r.Add(1000.0 / 90.0);
        Check("rate: not before the warm frames", !r.Room(60.0f), r.frames);
        r.Add(1000.0 / 90.0);
        Check("rate: 90 fps has room for 60", r.Room(60.0f), r.Fps());
        Check("rate: but not for 120", !r.Room(120.0f), r.Fps());
        r.Add(5000.0);
        r.Add(-1.0);
        Check("rate: a pause or a load is left out", r.Fps() > 89.0 && r.Fps() < 91.0, r.Fps());
        for (int i = 0; i < 200; ++i) r.Add(1000.0 / 45.0);
        Check("rate: 45 fps has no room for 60", !r.Room(60.0f), r.Fps());
        Check("rate: smoothed toward 45", r.Fps() > 44.0 && r.Fps() < 46.0, r.Fps());

        h::FrameRate fast;
        for (int i = 0; i < 60; ++i) fast.Add(10.0);  // 100 fps
        const h::Settings s;
        Check("due: the first wave at once", h::WaveDue(s, fast, 100000, 0));
        Check("due: not 5 s after the last", !h::WaveDue(s, fast, 105000, 100000));
        Check("due: 6 s after the last", h::WaveDue(s, fast, 106000, 100000));
        Check("due: never without room", !h::WaveDue(s, r, 200000, 0));
    }

    // Where (the head at the origin, looking along +X)
    {
        const float eye[3] = {0.0f, 0.0f, 170.0f};
        const float ahead[3] = {2000.0f, 0.0f, 0.0f};
        const float behind[3] = {-2000.0f, 0.0f, 0.0f};
        const float side[3] = {0.0f, 2000.0f, 0.0f};
        const float farAhead[3] = {4000.0f, 300.0f, 0.0f};
        const float tooNear[3] = {-500.0f, 0.0f, 0.0f};
        const float sAhead = h::SpotScore(ahead, eye, 0.0f);
        const float sBehind = h::SpotScore(behind, eye, 0.0f);
        const float sSide = h::SpotScore(side, eye, 0.0f);
        const float sFar = h::SpotScore(farAhead, eye, 0.0f);
        const float sNear = h::SpotScore(tooNear, eye, 0.0f);
        Check("where: 20 m ahead is in view and near", sAhead < 0.0f, sAhead);
        Check("where: behind is out of view", sBehind >= 2.0f, sBehind);
        Check("where: to the side (90 degrees) is out of view", sSide >= 2.0f, sSide);
        Check("where: behind is better than the side", sBehind > sSide);
        Check("where: 40 m ahead is at the edge", sFar >= 1.0f && sFar < 2.0f, sFar);
        Check("where: nearer than 12 m is never chosen", sNear <= -1000.0f);
        Check("where: turning the head turns the view",
              h::SpotScore(behind, eye, 3.14159265f) < 0.0f &&
                  h::SpotScore(ahead, eye, 3.14159265f) >= 2.0f);
        Check("where: angles wrap", h::SpotScore(behind, eye, 6.2831853f * 3.0f) >= 2.0f);
        Check("where ok: out of view at once", h::SpotOk(sBehind, 0));
        Check("where ok: at the edge at once", h::SpotOk(sFar, 0));
        Check("where ok: in view and near waits", !h::SpotOk(sAhead, h::kWaitInViewMs - 1));
        Check("where ok: then any that is not too near",
              h::SpotOk(sAhead, h::kWaitInViewMs) && !h::SpotOk(sNear, h::kWaitInViewMs * 10));
    }

    // The game's numbers the mod relies on (RE-NOTES "Story rosters").
    Check("game: the roster's list and its members' person",
          h::kMembers == 0x220 && h::kMemberCount == 0x228 && h::kMemberPerson == 0x70 &&
              h::kMemberKind == 0x40 && h::kEntryStride == 0x30);

    std::printf("intro_horde_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
