// Offline checks for intro_horde.txt (src/game/IntroHorde.h): its settings, how many enemies a
// story battle should have (outnumbered, however many allies fall), the waves, the harder hits
// on the allies, the frame-rate gate and the choice of spawn spot.

#include "game/IntroHorde.h"

#include <cmath>
#include <cstdio>
#include <string>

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
        Check("settings: defaults",
              d.enemies == 10 && d.cap == 14 && d.ratio == 1.0f && d.minFps == 72.0f &&
                  d.minAllies == 3 && d.wave == 2 && d.gap == 8.0f && d.most == 20 &&
                  d.allyHarm == 100.0f && d.keep == 1);
        Check("settings: null is the defaults", h::Parse(nullptr).cap == 14);
        const h::Settings launcher = h::Parse("10 14 1 72 3 2 8 20 100 1\n");
        Check("settings: the launcher's text is the defaults",
              launcher.enemies == d.enemies && launcher.cap == d.cap && launcher.ratio == d.ratio &&
                  launcher.minFps == d.minFps && launcher.minAllies == d.minAllies &&
                  launcher.wave == d.wave && launcher.gap == d.gap && launcher.most == d.most &&
                  launcher.allyHarm == d.allyHarm && launcher.keep == d.keep);
        const h::Settings two = h::Parse("20 30");
        Check("settings: two numbers", two.enemies == 20 && two.cap == 30 && two.wave == d.wave &&
                                           two.allyHarm == d.allyHarm);
        const h::Settings low = h::Parse("-3 0 -1 -5 0 0 0 -1 0.2 -4");
        Check("settings: too little is the least",
              low.enemies == 0 && low.cap == 1 && low.ratio == 0.0f && low.minFps == 0.0f &&
                  low.minAllies == 1 && low.wave == 1 && low.gap == h::kLeastGap && low.most == 0 &&
                  low.allyHarm == 1.0f && low.keep == 0);
        const h::Settings high = h::Parse("99 999 99 1000 999 99 9999 9999 9999 99");
        Check("settings: too much is the most",
              high.enemies == h::kMostEnemies && high.cap == h::kMostCap &&
                  high.ratio == h::kMostRatio && high.minFps == h::kMostMinFps &&
                  high.minAllies == 50 && high.wave == h::kMostWave && high.gap == h::kMostGap &&
                  high.most == h::kMostMost && high.allyHarm == h::kMostAllyHarm &&
                  high.keep == h::kMostKeep);
        Check("settings: infinity is the default", h::Parse("inf nan").enemies == d.enemies &&
                                                       h::Parse("inf nan").cap == d.cap);
        Check("settings: whole numbers are rounded", h::Parse("15.6 21.4").enemies == 16 &&
                                                         h::Parse("15.6 21.4").cap == 21);
        Check("settings: harm 1 is the game's damage", h::Parse("16 24 2 60 3 4 6 60 1").allyHarm == 1.0f);
        Check("settings: an eleventh number is ignored",
              h::Parse("10 14 1 72 3 2 8 20 100 1 77").keep == 1);
    }

    // Big battles
    {
        const h::Settings s;  // at least 3 allies
        Check("big: no allies, not big", !h::Big(s, false, 0, 5));
        Check("big: two allies, not big", !h::Big(s, false, 2, 5));
        Check("big: three allies, big", h::Big(s, false, 3, 5));
        Check("big: stays big as the allies fall", h::Big(s, true, 0, 5) && h::Big(s, true, 1, 0));
        Check("big: a town's samurai with no enemy are no battle", !h::Big(s, false, 6, 0));
        Check("fighting: enemies near", h::Fighting(h::Count{0, 2, 0, 0}));
        Check("fighting: allies alone are no fight", !h::Fighting(h::Count{5, 0, 0, 0}));
    }

    // Sides (fix/horde-sides): the game's side test (+0x847D80), the hostile side learned or 2
    {
        Check("side: 2 is the enemy by default", h::SideOf(2, 0) == h::Side::Enemy);
        Check("side: 1 is an ally by default (the beach's samurai)", h::SideOf(1, 0) == h::Side::Ally);
        Check("side: the learned hostile side 2", h::SideOf(2, 2) == h::Side::Enemy &&
                                                      h::SideOf(1, 2) == h::Side::Ally);
        Check("side: a learned hostile side 1 turns it round", h::SideOf(1, 1) == h::Side::Enemy &&
                                                                  h::SideOf(2, 1) == h::Side::Ally);
        Check("side: no team, a hero or not read is neither",
              h::SideOf(0, 2) == h::Side::Unknown && h::SideOf(3, 2) == h::Side::Unknown &&
                  h::SideOf(4, 2) == h::Side::Unknown && h::SideOf(-1, 2) == h::Side::Unknown);
        Check("side: nonsense learned is the default", h::SideOf(2, 7) == h::Side::Enemy);

        // fix/sides-everywhere: the shared users. A camp's garrison of Mongols (side 2, their
        // team byte equal to +0x3496774, which the old fortress test called NOT hostile).
        const uint8_t heroByte = 5;
        h::SideCount camp;
        for (int i = 0; i < 6; ++i) camp.Add(h::SideOf(2, 2), h::ByteSaidAlly(5, heroByte));
        Check("sides: a Mongol camp is hostile", camp.Hostile() && camp.enemies == 6 &&
                                                     camp.allies == 0 && camp.byteAllies == 6);
        h::SideCount samurai;
        for (int i = 0; i < 3; ++i) samurai.Add(h::SideOf(1, 2), h::ByteSaidAlly(4, heroByte));
        samurai.Add(h::SideOf(0, 2), false);
        Check("sides: a samurai group is no garrison", !samurai.Hostile() && samurai.allies == 3 &&
                                                         samurai.unknown == 1 &&
                                                         samurai.byteAllies == 0);
        Check("sides: an unread byte said nothing",
              !h::ByteSaidAlly(0xFF, heroByte) && !h::ByteSaidAlly(5, 0xFF));
        Check("sides: a mixed group with one enemy is hostile", [] {
            h::SideCount m;
            m.Add(h::Side::Ally, false);
            m.Add(h::Side::Enemy, true);
            return m.Hostile();
        }());
        // Chi-Homura drains an enemy only: Jin's own hits on side 2 (the enemies), not on an
        // ally, no team, a hero (Jin) or a side not read.
        Check("sides: Chi-Homura drains an enemy", h::IsEnemy(2, 0) && h::IsEnemy(2, 2) &&
                                                       h::IsEnemy(1, 1));
        Check("sides: Chi-Homura spares the rest", !h::IsEnemy(1, 0) && !h::IsEnemy(1, 2) &&
                                                       !h::IsEnemy(0, 2) && !h::IsEnemy(3, 2) &&
                                                       !h::IsEnemy(4, 2) && !h::IsEnemy(-1, 2));

        // The open world's logs (2026-12-04..08): every roster person near Jin is side 2, the
        // hostile side; the world's list has no allies. Counted by sides, no ally, no big battle.
        const h::Settings s;
        const int open[4] = {2, 2, 2, 2};
        h::Count c;
        for (int side : open) {
            const h::Side who = h::SideOf(side, 2);
            if (who == h::Side::Ally) ++c.allies;
            if (who == h::Side::Enemy) ++c.enemies;
        }
        Check("open world: 4 enemies, 0 allies", c.enemies == 4 && c.allies == 0);
        Check("open world: not a big battle", !h::Big(s, false, c.allies, c.enemies));
        Check("open world: no target, no wave", h::Target(s, false, c.allies) == 0);

        // The intro's beach: samurai (side 1) beside Jin against the Mongols (side 2).
        const int beach[8] = {1, 1, 1, 1, 2, 2, 2, 2};
        h::Count b;
        for (int side : beach) {
            const h::Side who = h::SideOf(side, 0);
            if (who == h::Side::Ally) ++b.allies;
            if (who == h::Side::Enemy) ++b.enemies;
        }
        Check("beach: 4 allies, 4 enemies", b.allies == 4 && b.enemies == 4);
        Check("beach: a big battle", h::Big(s, false, b.allies, b.enemies));
    }

    // How many: the player is outnumbered, the allies do not set the number
    {
        // 16 at least (the old default; 20 now), 2 for each of Jin and his allies, at most 24
        const h::Settings s = h::Parse("16 24 2 60 3 4 6 60 5 1");
        Check("target: the default is 10 now (bout 162: performance)", h::Target(h::Settings{}, true, 0) == 10);
        Check("target: not a big battle, none", h::Target(s, false, 8) == 0);
        Check("target: 3 allies, 16 (2 x 4 is fewer)", h::Target(s, true, 3) == 16);
        Check("target: every ally fallen, still 16", h::Target(s, true, 0) == 16);
        Check("target: 9 allies, 2 x 10 = 20", h::Target(s, true, 9) == 20);
        Check("target: 20 allies, the cap", h::Target(s, true, 20) == 24);
        Check("target: falling allies never lower it under <enemies>",
              h::Target(s, true, 7) >= h::Target(s, true, 2) && h::Target(s, true, 2) == 16);
        h::Settings small = s;
        small.enemies = 30;
        small.cap = 22;
        Check("target: never above the cap", h::Target(small, true, 1) == 22);
        h::Settings noRatio = s;
        noRatio.ratio = 0.0f;
        Check("target: ratio 0 is <enemies> alone", h::Target(noRatio, true, 15) == 16);

        h::Count c;
        c.allies = 6;  // target 16
        c.enemies = 12;
        Check("wave: 4 missing, a wave of 4", h::Wave(s, true, c) == 4);
        c.enemies = 14;
        Check("wave: 2 missing, 2", h::Wave(s, true, c) == 2);
        c.enemies = 3;
        Check("wave: 13 missing, no more than a wave", h::Wave(s, true, c) == 4);
        c.enemies = 16;
        Check("wave: none missing", h::Wave(s, true, c) == 0);
        c.enemies = 30;
        Check("wave: more than the target is never negative", h::Wave(s, true, c) == 0);
        c.allies = 20;  // target 24, the cap
        c.enemies = 23;
        Check("wave: one under the cap, one", h::Wave(s, true, c) == 1);
        c.enemies = 24;
        Check("wave: at the cap, none", h::Wave(s, true, c) == 0);
        c.allies = 6;
        c.enemies = 4;
        c.made = 58;
        Check("wave: the fight's most is near: 2 left", h::Wave(s, true, c) == 2);
        c.made = 60;
        Check("wave: the fight's most was added: none", h::Wave(s, true, c) == 0);
        c.made = 0;
        Check("wave: not a big battle: none", h::Wave(s, false, c) == 0);
        c.allies = 0;
        Check("wave: every ally fallen, still waves", h::Wave(s, true, c) == 4);
        // The script's beats: no wave while none of the script's own Mongols are near.
        c.enemies = 5;
        c.ours = 5;
        Check("wave: only ours are left: none (the script may end the fight)",
              h::Wave(s, true, c) == 0);
        c.ours = 4;
        Check("wave: one of the script's own is left: waves go on", h::Wave(s, true, c) == 4);
        c.enemies = 0;
        c.ours = 0;
        Check("wave: no enemy at all (between beats): none", h::Wave(s, true, c) == 0);
        // Bout 133's beach: about 6 samurai seen fighting, 12 Mongols at the start, then 1 to 6.
        h::Count beach;
        beach.allies = 6;
        beach.enemies = 12;
        Check("beach: the first 12 against 6 get 4 more", h::Wave(s, true, beach) == 4);
        beach.enemies = 3;
        Check("beach: 3 left get a wave of 4", h::Wave(s, true, beach) == 4);
        h::Settings capped = s;
        capped.cap = 5;
        Check("wave: a cap of 5 with 3 alive adds 2", h::Wave(capped, true, beach) == 2);
    }

    // The allies fall
    {
        const h::Settings s;  // 3 times, keep 1
        h::AllyHit hit;
        hit.big = true;
        hit.alliesNear = 5;
        hit.targetAlly = true;
        hit.archetype = h::kSamurai;
        hit.targetMost = 60.0f;
        hit.nearJin = true;
        hit.byEnemy = true;
        Check("harm: a Mongol's hit on a samurai in a big battle", h::Harms(s, hit));
        h::AllyHit t = hit;
        t.big = false;
        Check("harm: not outside a big battle", !h::Harms(s, t));
        t = hit;
        t.byEnemy = false;
        Check("harm: never by Jin or an ally", !h::Harms(s, t));
        t = hit;
        t.targetAlly = false;
        Check("harm: never on a Mongol", !h::Harms(s, t));
        t = hit;
        t.archetype = 14;  // PedMale
        Check("harm: never on a villager", !h::Harms(s, t));
        t = hit;
        t.archetype = 7;  // Khan
        Check("harm: never on another archetype", !h::Harms(s, t));
        t = hit;
        t.targetMost = 400.0f;
        Check("harm: never on one with a story character's health", !h::Harms(s, t));
        t.targetMost = 0.0f;
        Check("harm: never on one whose health is not known", !h::Harms(s, t));
        t = hit;
        t.nearJin = false;
        Check("harm: never far from Jin", !h::Harms(s, t));
        t = hit;
        t.alliesNear = 1;
        Check("harm: the last <keep> allies take the game's damage", !h::Harms(s, t));
        t.alliesNear = 2;
        Check("harm: one more than <keep> falls faster", h::Harms(s, t));
        h::Settings none = s;
        none.allyHarm = 1.0f;
        Check("harm: 1 is off", !h::Harms(none, hit));
        h::Settings all = s;
        all.keep = 0;
        t.alliesNear = 1;
        Check("harm: keep 0, the last ally too", h::Harms(all, t));

        Check("harmed: -10 three times is -30", h::Harmed(-10.0f, 3.0f) == -30.0f);
        Check("harmed: a heal stays", h::Harmed(5.0f, 3.0f) == 5.0f);
        Check("harmed: a block with no damage stays", h::Harmed(0.0f, 3.0f) == 0.0f);
        Check("harmed: the killing blow stays", h::Harmed(-3.4e38f, 3.0f) == -3.4e38f);
        Check("harmed: nonsense stays", std::isnan(h::Harmed(std::nanf(""), 3.0f)));
        Check("harmed: harm 1 or less changes nothing",
              h::Harmed(-10.0f, 1.0f) == -10.0f && h::Harmed(-10.0f, 0.5f) == -10.0f);
        Check("harmed: a huge hit is never made a killing blow",
              h::Harmed(-5.0e5f, 3.0f) == -5.0e5f);
        // A samurai of 60 health: the game's Mongol hits of 10 to 15 take 4 to 6 of them; at
        // 3 times, 2.
        Check("harmed: two hits of 10 down a samurai of 60", h::Harmed(-10.0f, 3.0f) * 2.0f <= -60.0f);
    }

    // The allies the Mongols hit lately
    {
        h::Recent r;
        uintptr_t out[h::Recent::kKept] = {};
        Check("recent: none at first", r.Lately(1000, out, h::Recent::kKept) == 0);
        r.Note(0x100, 1000);
        r.Note(0x200, 2000);
        r.Note(0x100, 3000);  // the same, again
        r.Note(0, 3000);      // nobody: nothing
        Check("recent: two, each once", r.Lately(3000, out, h::Recent::kKept) == 2);
        Check("recent: the first is still there 20 s after its last hit",
              r.Lately(3000 + h::kRecentMs, out, h::Recent::kKept) == 1 && out[0] == 0x100);
        Check("recent: then gone", r.Lately(3001 + h::kRecentMs, out, h::Recent::kKept) == 0);
        Check("recent: at most `most`", r.Lately(3000, out, 1) == 1);
        h::Recent full;
        for (int i = 0; i < h::Recent::kKept; ++i) {
            full.Note(0x1000 + static_cast<uintptr_t>(i), 1000 + static_cast<uint64_t>(i));
        }
        full.Note(0x9999, 5000);  // takes the oldest's (0x1000) place
        const int n = full.Lately(5000, out, h::Recent::kKept);
        bool hasNew = false, hasOldest = false;
        for (int i = 0; i < n; ++i) {
            hasNew = hasNew || out[i] == 0x9999;
            hasOldest = hasOldest || out[i] == 0x1000;
        }
        Check("recent: full, the newest takes the oldest's place",
              n == h::Recent::kKept && hasNew && !hasOldest);
        full.Reset();
        Check("recent: reset", full.Lately(5000, out, h::Recent::kKept) == 0);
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
        const h::Settings s = h::Parse("20 24 2 60 3 4 6 60 5 1");  // the old numbers these were written for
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

    // Why an ally hit was not made harder (bout 160: 0 made harder, nothing said why).
    {
        const h::Settings s = h::Parse("20 24 2 60 3 4 6 60 5 1");  // the old numbers these were written for
        h::AllyHit hit;
        hit.big = true;
        hit.alliesNear = 5;
        hit.targetAlly = true;
        hit.byEnemy = true;
        hit.archetype = h::kSamurai;
        hit.targetMost = 60.0f;
        hit.nearJin = true;
        Check("why: harmed", h::Judge(s, hit) == h::AllyWhy::Harmed);
        h::AllyHit t = hit;
        t.big = false;
        Check("why: not big", h::Judge(s, t) == h::AllyWhy::NotBig);
        t = hit;
        t.archetype = 7;
        Check("why: not a samurai", h::Judge(s, t) == h::AllyWhy::NotSamurai);
        t = hit;
        t.targetMost = 400.0f;
        Check("why: too strong", h::Judge(s, t) == h::AllyWhy::TooStrong);
        t = hit;
        t.alliesNear = 1;
        Check("why: kept", h::Judge(s, t) == h::AllyWhy::Kept);
        t = hit;
        t.nearJin = false;
        Check("why: not near", h::Judge(s, t) == h::AllyWhy::NotNear);
        h::Settings off = s;
        off.allyHarm = 1.0f;
        Check("why: off", h::Judge(off, hit) == h::AllyWhy::Off);
        Check("why: every reason has a name",
              std::string(h::AllyWhyName(h::AllyWhy::TooStrong)) != "?" &&
                  std::string(h::AllyWhyName(h::AllyWhy::Harmed)) != "?");
        Check("why: the default harm is 10 (the owner: far fewer allies)", h::Settings{}.allyHarm == 100.0f);
    }

    // The allies bleed (bouts 160 and 161: no hit on an ally was ever made harder).
    {
        const h::Settings s = h::Parse("16 24 2 60 3 4 6 60 5 1");  // harm 5: 4% a second
        Check("bleed: 4% of 100 in a second", std::fabs(h::Bled(s, 100.0f, 100.0f, 1.0f) - 96.0f) < 1e-3f);
        Check("bleed: a quarter second", std::fabs(h::Bled(s, 100.0f, 100.0f, 0.25f) - 99.0f) < 1e-3f);
        Check("bleed: never below the floor", h::Bled(s, 2.0f, 100.0f, 1.0f) == h::kBleedFloor);
        Check("bleed: at the floor stays", h::Bled(s, h::kBleedFloor, 100.0f, 1.0f) == h::kBleedFloor);
        Check("bleed: the dead stay dead", h::Bled(s, 0.0f, 100.0f, 1.0f) == 0.0f);
        Check("bleed: a story character's health is left alone",
              h::Bled(s, 5000.0f, 5000.0f, 1.0f) == 5000.0f);
        Check("bleed: a long pause is one second", std::fabs(h::Bled(s, 100.0f, 100.0f, 30.0f) - 96.0f) < 1e-3f);
        h::Settings off = s;
        off.allyHarm = 1.0f;
        Check("bleed: harm 1 is off", h::Bled(off, 100.0f, 100.0f, 1.0f) == 100.0f);
        Check("bleed: nonsense stays", std::isnan(h::Bled(s, std::nanf(""), 100.0f, 1.0f)) &&
                                           h::Bled(s, 50.0f, 0.0f, 1.0f) == 50.0f &&
                                           h::Bled(s, 50.0f, 100.0f, -1.0f) == 50.0f);
        // From full to the floor in about 25 s at harm 5.
        float hp = 100.0f;
        int quarter = 0;
        while (hp > h::kBleedFloor && quarter < 1000) {
            hp = h::Bled(s, hp, 100.0f, 0.25f);
            ++quarter;
        }
        Check("bleed: full to the floor in 24 to 26 s", quarter >= 96 && quarter <= 104);
    }

    // Counting the rosters' people and the world's list once each (bout 160).
    {
        const uintptr_t rosters[] = {1, 2, 3};
        const uintptr_t world[] = {3, 4, 5, 5, 0};
        Check("union: each once", h::CountUnion(rosters, 3, world, 5) == 5);
        Check("union: world only", h::CountUnion(nullptr, 0, world, 5) == 3);
        Check("union: rosters only", h::CountUnion(rosters, 3, nullptr, 0) == 3);
        const uintptr_t twice[] = {7, 7};
        Check("union: a repeat in the rosters", h::CountUnion(twice, 2, nullptr, 0) == 1);
        // The horde's wave sees the world's enemies as the script's own.
        h::Count c;
        c.allies = 2;
        c.enemies = h::CountUnion(nullptr, 0, world, 5);
        Check("union: world enemies let a wave come", h::Wave(h::Settings{}, true, c) > 0);
    }

    // The roster list: a new roster always gets in (bout 160: 128 full, the beach's missed).
    {
        static h::RosterList list;  // large
        for (int i = 0; i < h::RosterList::kSize; ++i) {
            Check("rosters: room", list.Add(static_cast<uintptr_t>(0x1000 + i), 100 + i) == 0);
        }
        Check("rosters: full", list.count() == h::RosterList::kSize);
        Check("rosters: a repeat is not added", list.Add(0x1000 + 5, 9999) == 0 &&
                                                    list.count() == h::RosterList::kSize);
        Check("rosters: the oldest goes for a new one", list.Add(0x9000, 5000) == 0x1000);
        bool newIn = false, oldOut = true;
        for (int i = 0; i < list.count(); ++i) {
            newIn = newIn || list.at(i) == 0x9000;
            oldOut = oldOut && list.at(i) != 0x1000;
        }
        Check("rosters: the new one is in, the old one out", newIn && oldOut);
        Check("rosters: the next oldest goes next", list.Add(0x9001, 5001) == 0x1001);
        Check("rosters: remove", list.Remove(0x9000) && list.count() == h::RosterList::kSize - 1 &&
                                     !list.Remove(0x9000));
        Check("rosters: room again after a remove", list.Add(0x9002, 6000) == 0);
        Check("rosters: zero is never added", list.Add(0, 7000) == 0 &&
                                                  list.count() == h::RosterList::kSize);
        // A roster with people near Jin (Touch) stays over newer ones not used since.
        int at1002 = -1;
        for (int i = 0; i < list.count(); ++i) {
            if (list.at(i) == 0x1002) at1002 = i;
        }
        list.Touch(at1002, 8000);
        Check("rosters: a touched roster is kept", list.Add(0x9003, 8001) == 0x1003);
        Check("rosters: its start time is kept", list.seen(at1002) == 102);
    }

    // The game's numbers the mod relies on (RE-NOTES "Story rosters").
    Check("game: the roster's list and its members' person",
          h::kMembers == 0x220 && h::kMemberCount == 0x228 && h::kMemberPerson == 0x70 &&
              h::kMemberKind == 0x40 && h::kEntryStride == 0x30);

    // A member that never appeared is defeated in place, never taken out (bout 241's crash).
    Check("unspawned: in its roster, no person, not defeated: defeated",
          h::WhatOfUnspawned(true, false, 0) == h::Unspawned::Defeat);
    Check("unspawned: any other state but defeated: defeated",
          h::WhatOfUnspawned(true, false, 1) == h::Unspawned::Defeat &&
              h::WhatOfUnspawned(true, false, 2) == h::Unspawned::Defeat &&
              h::WhatOfUnspawned(true, false, -1) == h::Unspawned::Defeat);
    Check("unspawned: not in its roster's list: left alone",
          h::WhatOfUnspawned(false, false, 0) == h::Unspawned::Leave);
    Check("unspawned: its person came after all: left alone",
          h::WhatOfUnspawned(true, true, 0) == h::Unspawned::Leave);
    Check("unspawned: already defeated: left alone",
          h::WhatOfUnspawned(true, false, h::kMemberDefeated) == h::Unspawned::Leave);
    Check("game: a member's state and defeated",
          h::kMemberState == 0xA4 && h::kMemberDefeated == 3);

    std::printf("intro_horde_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
