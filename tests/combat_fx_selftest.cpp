// Offline checks for the "entered combat" rework (docs/COMBAT-ENTRY-FX.md), header only: the
// combat sting (src/xr/CombatFx.h: combat_fx.txt, the pulse's course, one pulse per fight, the
// bow's flag, the ring over the vignette's shape) and the probe's pure part
// (src/game/CombatFxProbe.h: its windows, the flag's edge, the summary, the live finder's
// masks, rises and ranking).
//
//   build\bin\combat_fx_selftest.exe

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/CombatFxProbe.h"
#include "xr/CombatFx.h"
#include "xr/Comfort.h"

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

bool Near(float a, float b, float tolerance = 1e-4f) { return std::fabs(a - b) <= tolerance; }

using namespace tsv;

// --- combat_fx.txt ------------------------------------------------------------------------

void TestSettings() {
    const combatfx::Settings none = combatfx::Parse(false, "", false);
    Check("settings: on with no file", none.on && none.unknown == 0);
    Check("settings: the defaults", none.ms == 300.0f && none.strength == 0.55f && none.rearm == 10.0f &&
                                        none.tint[0] == 0.35f && none.tint[1] == 0.02f &&
                                        none.tint[2] == 0.02f && none.inner == 30.0f && none.outer == 55.0f);
    Check("settings: a slight red, dark", none.tint[0] > none.tint[1] && none.tint[0] < 0.5f &&
                                              none.tint[1] == none.tint[2]);
    Check("settings: no_combat_fx.txt turns it off", !combatfx::Parse(false, "", true).on &&
                                                         combatfx::Parse(false, "", true).noFile);
    Check("settings: no_combat_fx.txt over combat_fx.txt", !combatfx::Parse(true, "ms 200", true).on);
    const combatfx::Settings off = combatfx::Parse(true, "off\n", false);
    Check("settings: off", !off.on && off.offWord);
    Check("settings: OFF in any case", !combatfx::Parse(true, "  OFF \r\n", false).on);
    Check("settings: an empty file is on", combatfx::Parse(true, "", false).on);
    const combatfx::Settings tuned =
        combatfx::Parse(true, "ms 200\nstrength 0.4\ntint 0.5 0.1 0\nrearm 20\ninner 25\nouter 50\n", false);
    Check("settings: each word", tuned.on && tuned.ms == 200.0f && tuned.strength == 0.4f &&
                                     tuned.tint[0] == 0.5f && tuned.tint[1] == 0.1f && tuned.tint[2] == 0.0f &&
                                     tuned.rearm == 20.0f && tuned.inner == 25.0f && tuned.outer == 50.0f &&
                                     tuned.unknown == 0);
    Check("settings: on one line too",
          combatfx::Parse(true, "ms 400, strength 0.3", false).ms == 400.0f &&
              combatfx::Parse(true, "ms 400, strength 0.3", false).strength == 0.3f);
    const combatfx::Settings wild =
        combatfx::Parse(true, "ms 5\nstrength 3\nrearm 999\ntint 2 -1 nan\ninner 0\nouter 200\n", false);
    Check("settings: the length clamped", wild.ms == combatfx::kMsLowest &&
                                              combatfx::Parse(true, "ms 90000", false).ms == combatfx::kMsHighest);
    Check("settings: the strength clamped", wild.strength == 1.0f);
    Check("settings: the rearm clamped", wild.rearm == combatfx::kRearmHighest &&
                                             combatfx::Parse(true, "rearm 0", false).rearm == combatfx::kRearmLowest);
    Check("settings: a bad tint is not taken", wild.tint[0] == 0.35f && wild.unknown >= 1);
    Check("settings: a tint clamped", combatfx::Parse(true, "tint 2 -1 0.5", false).tint[0] == 1.0f &&
                                          combatfx::Parse(true, "tint 2 -1 0.5", false).tint[1] == 0.0f);
    Check("settings: the ring kept apart and in the view", wild.inner == combatfx::kRingLowest &&
                                                               wild.outer == combatfx::kRingHighest);
    Check("settings: the outer edge past the inner",
          combatfx::Parse(true, "inner 60 outer 40", false).outer >= combatfx::Parse(true, "inner 60 outer 40", false).inner + 5.0f);
    Check("settings: strength 0 is off", !combatfx::Parse(true, "strength 0", false).on);
    const combatfx::Settings bad = combatfx::Parse(true, "loud\nms\nstrength x\n", false);
    Check("settings: words not understood are counted, the rest kept", bad.on && bad.unknown >= 3 &&
                                                                            bad.ms == 300.0f && bad.strength == 0.55f);
}

// --- The pulse's course -------------------------------------------------------------------

void TestPulse() {
    const float L = 300.0f;
    Check("pulse: 0 at its start", combatfx::Pulse(0.0f, L) == 0.0f);
    Check("pulse: 0 at its end and after", combatfx::Pulse(L, L) == 0.0f && combatfx::Pulse(L + 100.0f, L) == 0.0f);
    Check("pulse: 0 before it", combatfx::Pulse(-5.0f, L) == 0.0f && combatfx::Pulse(NAN, L) == 0.0f);
    Check("pulse: up by 50 ms", Near(combatfx::Pulse(50.0f, L), 1.0f));
    Check("pulse: held to 110 ms", combatfx::Pulse(80.0f, L) == 1.0f && combatfx::Pulse(109.0f, L) == 1.0f);
    Check("pulse: easing back after", combatfx::Pulse(150.0f, L) < 1.0f && combatfx::Pulse(150.0f, L) > 0.5f);
    Check("pulse: nearly gone near the end", combatfx::Pulse(290.0f, L) < 0.02f);
    float last = 0.0f;
    bool rising = true, falling = true, bounded = true;
    for (float ms = 0.0f; ms <= L; ms += 1.0f) {
        const float v = combatfx::Pulse(ms, L);
        bounded = bounded && v >= 0.0f && v <= 1.0f;
        if (ms <= 50.0f) rising = rising && v >= last;
        if (ms >= 110.0f) falling = falling && v <= last;
        last = v;
    }
    Check("pulse: within 0 and 1", bounded);
    Check("pulse: rises smoothly", rising);
    Check("pulse: falls smoothly", falling);
    // A step between 90 Hz frames is never a jump.
    float most = 0.0f;
    for (float ms = 0.0f; ms + 11.1f <= L; ms += 1.0f) {
        most = std::fmax(most, std::fabs(combatfx::Pulse(ms + 11.1f, L) - combatfx::Pulse(ms, L)));
    }
    Check("pulse: no jump between frames", most < 0.45f);
    // The owner's 200 to 400 ms: a short pulse keeps its rise and hold within it.
    Check("pulse: 150 ms ends at 150", combatfx::Pulse(149.0f, 150.0f) < 0.05f && combatfx::Pulse(150.0f, 150.0f) == 0.0f);
    Check("pulse: 150 ms still peaks", Near(combatfx::Pulse(40.0f, 150.0f), 1.0f));
    Check("pulse: 400 ms", combatfx::Pulse(395.0f, 400.0f) < 0.02f && combatfx::Pulse(110.0f, 400.0f) == 1.0f);
}

// --- One pulse per fight ------------------------------------------------------------------

combatfx::Inputs In(bool flag, bool gameplay = true, bool bow = false, bool enemy = false) {
    combatfx::Inputs in;
    in.flag = flag;
    in.gameplay = gameplay;
    in.bowRecent = bow;
    in.enemyNear = enemy;
    return in;
}

void TestSting() {
    const float rearm = 10.0f;
    {
        combatfx::Sting s;
        Check("sting: nothing at rest", s.Update(In(false), 1000, rearm) == combatfx::Event::None &&
                                            s.Amount(1000, 300.0f) == 0.0f);
        Check("sting: the flag's rise fires", s.Update(In(true), 2000, rearm) == combatfx::Event::Fired);
        Check("sting: the pulse runs", s.Amount(2080, 300.0f) == 1.0f && s.Amount(2300, 300.0f) == 0.0f);
        Check("sting: nothing more while the flag stays up", s.Update(In(true), 2100, rearm) == combatfx::Event::None);
        // A flicker: down for a frame, up again.
        s.Update(In(false), 3000, rearm);
        Check("sting: a flicker does not fire again", s.Update(In(true), 3011, rearm) == combatfx::Event::Debounced);
        // Down for a while, but less than the rearm.
        s.Update(In(false), 4000, rearm);
        s.Update(In(false), 13000, rearm);
        Check("sting: not re-armed within 10 s", !s.armed() &&
                                                     s.Update(In(true), 13500, rearm) == combatfx::Event::Debounced);
        // Down for the whole rearm: the next fight fires.
        s.Update(In(false), 14000, rearm);
        s.Update(In(false), 24000, rearm);
        Check("sting: re-armed after 10 s of calm", s.armed());
        Check("sting: the next fight fires", s.Update(In(true), 24100, rearm) == combatfx::Event::Fired);
    }
    {
        // A horde: the flag drops for a few seconds between waves.
        combatfx::Sting s;
        int fired = 0;
        uint64_t t = 1000;
        for (int wave = 0; wave < 5; ++wave) {
            for (int i = 0; i < 300; ++i, t += 11) {
                fired += s.Update(In(true), t, rearm) == combatfx::Event::Fired ? 1 : 0;
            }
            for (int i = 0; i < 400; ++i, t += 11) s.Update(In(false), t, rearm);  // 4.4 s down
        }
        Check("sting: a horde's waves give one pulse", fired == 1);
    }
    {
        // The bow alone: its flag gives no pulse, and does not use the fight's up.
        combatfx::Sting s;
        Check("sting: the bow's rise does not fire", s.Update(In(true, true, true, false), 1000, rearm) == combatfx::Event::Bow);
        Check("sting: nothing drawn for it", s.Amount(1080, 300.0f) == 0.0f && s.armed());
        Check("sting: it is the bow's while the flag stays up", s.bowPeriod());
        Check("sting: nothing while it stays up", s.Update(In(true, true, false, false), 3000, rearm) == combatfx::Event::None);
        s.Update(In(false), 4000, rearm);
        Check("sting: the next real fight fires", s.Update(In(true), 5000, rearm) == combatfx::Event::Fired);
    }
    {
        // The bow drawn, then an enemy shows up while its flag stays up: a fight after all.
        combatfx::Sting s;
        s.Update(In(true, true, true, false), 1000, rearm);
        Check("sting: an enemy near during the bow's flag fires", s.Update(In(true, true, true, true), 1400, rearm) == combatfx::Event::Fired);
        Check("sting: once", s.Update(In(true, true, true, true), 1500, rearm) == combatfx::Event::None);
    }
    {
        // The bow drawn in a fight with enemies near: a fight.
        combatfx::Sting s;
        Check("sting: the bow with an enemy near fires", s.Update(In(true, true, true, true), 1000, rearm) == combatfx::Event::Fired);
    }
    {
        // Out of play: no pulse, and that fight's is used up.
        combatfx::Sting s;
        Check("sting: not in play does not fire", s.Update(In(true, false), 1000, rearm) == combatfx::Event::NotInPlay);
        Check("sting: nothing drawn", s.Amount(1080, 300.0f) == 0.0f);
        Check("sting: and back in play, the same fight does not fire",
              s.Update(In(true, true), 2000, rearm) == combatfx::Event::None);
    }
    {
        // The flag up at the start (a load into a fight): a fight.
        combatfx::Sting s;
        Check("sting: the flag up at once fires", s.Update(In(true), 5, rearm) == combatfx::Event::Fired);
    }
    Check("sting: event names", std::string(combatfx::EventName(combatfx::Event::Bow)) == "the bow's");
}

// --- The ring over the vignette's shape ---------------------------------------------------

void TestShape() {
    using namespace comfort;
    const float tint[3] = {0.35f, 0.02f, 0.02f};
    const Shape plain = ShapeFor(Strength::Off, 0.0f, 0.0f);
    Check("shape: no sting, nothing to draw", !WithSting(plain, 30.0f, 55.0f, 0.0f, tint).draw);
    const Shape sting = WithSting(plain, 30.0f, 55.0f, 0.55f, tint);
    Check("shape: the sting is drawn", sting.draw && Near(sting.sting, 0.55f));
    Check("shape: the middle is clear", DarknessAt(sting, 0.0f, 0.0f) == 0.0f &&
                                            DarknessAt(sting, std::tan(29.0f * 0.0174532925f), 0.0f) == 0.0f);
    const float side = std::tan(50.0f * 0.0174532925f);
    Check("shape: the side of a headset's view darkens", DarknessAt(sting, side, 0.0f) > 0.4f &&
                                                             DarknessAt(sting, side, 0.0f) <= 0.55f + 1e-4f);
    Check("shape: never past its strength", DarknessAt(sting, 2.0f, 2.0f) <= 0.55f + 1e-4f &&
                                                 DarknessAt(sting, 2.0f, 2.0f) > 0.5f);
    Check("shape: round", Near(DarknessAt(sting, side, 0.0f), DarknessAt(sting, 0.0f, -side)) &&
                              Near(DarknessAt(sting, side * 0.7071f, side * 0.7071f), DarknessAt(sting, side, 0.0f), 1e-3f));
    Check("shape: the tint is kept", sting.tint[0] == 0.35f && sting.tint[1] == 0.02f);
    // Over the comfort vignette: never lighter than either.
    const Shape vignette = ShapeFor(Strength::Medium, 1.0f, 0.0f);
    const Shape both = WithSting(vignette, 30.0f, 55.0f, 0.55f, tint);
    Check("shape: over the vignette, darker than either",
          DarknessAt(both, side, 0.0f) >= DarknessAt(vignette, side, 0.0f) &&
              DarknessAt(both, side, 0.0f) >= DarknessAt(sting, side, 0.0f));
    Check("shape: the vignette alone unchanged by a sting of 0",
          DarknessAt(WithSting(vignette, 30.0f, 55.0f, 0.0f, tint), side, 0.0f) == DarknessAt(vignette, side, 0.0f));
    // A frame of the pulse, as HeadTracking.cpp gives it: the same for both eyes.
    combatfx::Sting s;
    s.Update(In(true), 1000, 10.0f);
    const float amount = s.Amount(1150, 300.0f) * 0.55f;
    const Shape frame = WithSting(plain, 30.0f, 55.0f, amount, tint);
    Check("shape: a frame of the pulse is under its strength", frame.sting > 0.0f && frame.sting < 0.55f);
}

// --- The probe's pure part ----------------------------------------------------------------

void TestProbe() {
    using namespace combatfxprobe;
    {
        Windows w;
        Windows::Window done;
        w.Trigger(10000, Why::Flag);
        Check("probe: a window opens", w.open() && !w.Update(12000, &done));
        Check("probe: and is done 2.5 s after", w.Update(12500, &done) && !w.open());
        Check("probe: from 1.5 s before", done.from == 8500 && done.to == 12500 && done.first == 10000 &&
                                              done.why == Why::Flag && done.triggers == 1);
        Check("probe: once", !w.Update(13000, &done));
        // Two triggers: L3 inside the flag's window extends it.
        w.Trigger(20000, Why::Flag);
        w.Trigger(20800, Why::L3);
        Check("probe: an L3 extends it", !w.Update(22600, &done) && w.Update(23300, &done));
        Check("probe: both in it", done.triggers == 2 && done.at[1] == 20800 && done.whys[1] == Why::L3 &&
                                       done.to == 23300);
        // Triggers that keep coming: 8 s at most.
        for (int64_t t = 30000; t < 40000; t += 1000) w.Trigger(t, Why::L3);
        Check("probe: 8 s at most", w.Update(36500, &done) && done.to - done.from == kLongestMs);
    }
    {
        FlagEdge e;
        Check("probe: a rise", !e.Update(false, 0) && e.Update(true, 100));
        Check("probe: up is not a rise", !e.Update(true, 200));
        e.Update(false, 300);
        Check("probe: a flicker is not a new rise", !e.Update(true, 400));
        e.Update(false, 500);
        Check("probe: a rise after 1 s down is", e.Update(true, 1600));
    }
    {
        Ring r(8);
        for (int i = 0; i < 20; ++i) {
            Record rec;
            rec.ms = i * 10;
            r.Push(rec);
        }
        const std::vector<Record> last = r.Between(0, 1000);
        Check("probe: the ring keeps the last", r.size() == 8 && last.size() == 8 && last.front().ms == 120 &&
                                                    last.back().ms == 190);
        const std::vector<Record> some = r.Between(150, 170);
        Check("probe: a window of it", some.size() == 3 && some[0].ms == 150);
    }
    {
        // A strength from 0 up to 0.4 at +120 ms and back by +640.
        std::vector<Point> series;
        for (int64_t ms = -1500; ms <= 2500; ms += 10) {
            float v = 0.0f;
            if (ms > 0 && ms < 640) v = ms <= 120 ? 0.4f * static_cast<float>(ms) / 120.0f
                                                  : 0.4f * (1.0f - static_cast<float>(ms - 120) / 520.0f);
            series.push_back({ms, v});
        }
        const Summary s = Summarize(series, 1e-4f);
        Check("probe: the summary's rest", s.rest == 0.0f && s.moved);
        Check("probe: the summary's peak", Near(s.peak, 0.4f) && s.peakMs == 120);
        Check("probe: the summary's end", s.backMs >= 630 && s.backMs <= 640);
        std::vector<Point> flat = {{-10, 1.0f}, {0, 1.0f}, {100, 1.0f}};
        const Summary f = Summarize(flat, 1e-4f);
        Check("probe: a float that stays", !f.moved && f.rest == 1.0f && f.backMs == -1);
        Check("probe: an empty series", !Summarize({}, 1e-4f).moved);
        std::vector<Point> stays = {{-10, 0.0f}, {100, 0.5f}, {2000, 0.5f}};
        Check("probe: one not back", Summarize(stays, 1e-4f).backMs == -1);
    }
    {
        // The masks and rises.
        std::vector<uint8_t> page(kPage, 0);
        const float one = 1.0f;
        std::memcpy(page.data() + 8, &one, 4);
        uint8_t mask[kMaskBytes];
        ZeroMask(page.data(), mask);
        Check("probe: zero floats are marked", MaskHas(mask, 0) && MaskHas(mask, 1) && !MaskHas(mask, 2) &&
                                                   MaskHas(mask, 1023));
        const float rose = 0.42f, tiny = 1e-6f, huge = 1e6f, negative = -0.3f;
        std::memcpy(page.data() + 0, &rose, 4);
        std::memcpy(page.data() + 4, &tiny, 4);
        std::memcpy(page.data() + 12, &huge, 4);
        std::memcpy(page.data() + 16, &negative, 4);
        uint16_t risen[kPageRiseMost];
        const int n = RisenInPage(page.data(), mask, risen);
        Check("probe: what rose (0.01 to 100 either way)", n == 2 && risen[0] == 0 && risen[1] == 4);
        Check("probe: a float that was not 0 is not a rise", n == 2);  // the 1.0 at slot 2
        for (int i = 0; i < 100; ++i) std::memcpy(page.data() + 64 + i * 4, &rose, 4);
        Check("probe: a reused page is left out", RisenInPage(page.data(), mask, risen) == -1);
        Check("probe: fell is exactly 0", Fell(0.0f) && !Fell(-0.0f) && !Fell(1e-9f) && !Fell(NAN));
        Check("probe: a rise", Rose(0.5f) && Rose(-2.0f) && !Rose(0.001f) && !Rose(500.0f) && !Rose(NAN) &&
                                   !Rose(INFINITY));
    }
    {
        // Ranking: rose and fell in more looks, then with a neighbour, then the bigger rise.
        auto make = [](uintptr_t at, float rise, float last, int hits) {
            Candidate c;
            c.at = at;
            c.course[0] = rise;
            c.course[1] = rise * 0.5f;
            c.course[kChecks - 1] = last;
            c.hits = hits;
            return c;
        };
        std::vector<Candidate> v = {make(0x1000, 0.9f, 0.0f, 1), make(0x2000, 0.3f, 0.0f, 1),
                                    make(0x2004, 0.2f, 0.0f, 1), make(0x3000, 0.1f, 0.0f, 2),
                                    make(0x4000, 0.5f, 0.5f, 1)};
        Check("probe: rose and fell", RoseAndFell(v[0]) && !RoseAndFell(v[4]));
        CountNeighbours(&v);
        Check("probe: neighbours within 32 bytes", v[0].neighbours == 0 && v[1].neighbours == 1 &&
                                                       v[2].neighbours == 1 && v[3].neighbours == 0);
        std::vector<Candidate> sorted(v.begin(), v.begin() + 4);
        std::sort(sorted.begin(), sorted.end(), Better);
        Check("probe: more looks first", sorted[0].at == 0x3000);
        Check("probe: then a neighbour", sorted[1].at == 0x2000 && sorted[2].at == 0x2004);
        Check("probe: then the bigger rise", sorted[3].at == 0x1000);
        const Course c = CourseOf(v[0]);
        Check("probe: the course's peak and end", Near(c.peak, 0.9f) && c.peakMs == 0 && c.backMs == 1000);
        Check("probe: last up", LastUp(v[0]) == 500 && LastUp(v[4]) == 3000);
    }
    Check("probe: the research's fields", kRadialBlurStrength == 163 && kRadialFirst == 160 && kRadialLast == 178);
    Check("probe: the window's span", kBeforeMs == 1500 && kAfterMs == 2500);
}

}  // namespace

int main() {
    TestSettings();
    TestPulse();
    TestSting();
    TestShape();
    TestProbe();
    std::printf("combat_fx: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
