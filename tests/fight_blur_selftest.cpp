// Offline checks for the game's fight-start blur held at 0 in VR play (src/game/FightBlur.h,
// docs/COMBAT-ENTRY-FX.md): combat_fx.txt's keep_blur and blur_watch, when the blur is held, the
// write into the blended set, the runs' log and the watch around a fight's start.
//
//   build\bin\fight_blur_selftest.exe

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "game/FightBlur.h"
#include "xr/CombatFx.h"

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

// A blended set as the game copies it: each entry's number and type, values 0.
std::vector<uint8_t> MakeSet() {
    std::vector<uint8_t> set(steady::kResultBytes, 0);
    for (int id = 0; id < steady::kCount; ++id) {
        int32_t type = steady::Float;
        if (id == 160 || id == 283) type = steady::Rgb;  // a centre, WHITE_BALANCE
        uint8_t* e = set.data() + static_cast<size_t>(id) * steady::kEntry;
        std::memcpy(e + steady::kIdAt, &id, 4);
        std::memcpy(e + steady::kTypeAt, &type, 4);
    }
    return set;
}

void SetFloat(std::vector<uint8_t>& set, int id, float v) {
    std::memcpy(set.data() + static_cast<size_t>(id) * steady::kEntry, &v, 4);
}

float GetFloat(const std::vector<uint8_t>& set, int id) {
    float v = 0.0f;
    std::memcpy(&v, set.data() + static_cast<size_t>(id) * steady::kEntry, 4);
    return v;
}

void TestSettings() {
    const combatfx::Settings none = combatfx::Parse(false, "", false);
    Check("settings: no file holds the blur", !none.keepBlur && none.on &&
                                                  none.blurWatch == combatfx::kBlurWatchDefault);
    const combatfx::Settings keep = combatfx::Parse(true, "keep_blur", false);
    Check("settings: keep_blur", keep.keepBlur && keep.on && keep.unknown == 0);
    const combatfx::Settings both = combatfx::Parse(true, "ms 300\nKEEP_BLUR blur_watch 5", false);
    Check("settings: keep_blur among words", both.keepBlur && both.blurWatch == 5 && both.unknown == 0);
    Check("settings: blur_watch clamped", combatfx::Parse(true, "blur_watch 99", false).blurWatch ==
                                              combatfx::kBlurWatchHighest &&
                                          combatfx::Parse(true, "blur_watch -3", false).blurWatch == 0);
    Check("settings: blur_watch without a number", combatfx::Parse(true, "blur_watch", false).unknown == 1);
}

void TestHold() {
    using fightblur::Hold;
    const combatfx::Settings on = combatfx::Parse(false, "", false);
    Check("hold: VR play", Hold(on, true, false, true));
    Check("hold: not in a cutscene", !Hold(on, true, true, true));
    Check("hold: not out of play", !Hold(on, true, false, false));
    Check("hold: not without the headset", !Hold(on, false, false, true));
    Check("hold: keep_blur", !Hold(combatfx::Parse(true, "keep_blur", false), true, false, true));
    Check("hold: no_combat_fx.txt leaves the game's effect", !Hold(combatfx::Parse(false, "", true), true, false, true));
    Check("hold: off leaves the game's effect", !Hold(combatfx::Parse(true, "off", false), true, false, true));
    Check("hold: strength 0 leaves the game's effect", !Hold(combatfx::Parse(true, "strength 0", false), true, false, true));
}

void TestWrite() {
    std::vector<uint8_t> set = MakeSet();
    SetFloat(set, fightblur::kStrengthId, 0.4f);
    SetFloat(set, fightblur::kMaxId, 0.08f);
    SetFloat(set, 161, 0.3f);
    float game[2];
    fightblur::ReadHeld(set.data(), game);
    Check("write: reads the game's values", Near(game[0], 0.4f) && Near(game[1], 0.08f));
    Check("write: two held", fightblur::HoldAtZero(set.data()) == 2);
    Check("write: at 0", GetFloat(set, 163) == 0.0f && GetFloat(set, 164) == 0.0f);
    Check("write: the rest untouched", Near(GetFloat(set, 161), 0.3f));
    Check("write: none when 0", fightblur::HoldAtZero(set.data()) == 0);
    // Another type or number: left alone.
    std::vector<uint8_t> odd = MakeSet();
    int32_t type = steady::Rgb;
    std::memcpy(odd.data() + 163 * steady::kEntry + steady::kTypeAt, &type, 4);
    int32_t id = 7;
    std::memcpy(odd.data() + 164 * steady::kEntry + steady::kIdAt, &id, 4);
    SetFloat(odd, 163, 0.5f);
    SetFloat(odd, 164, 0.5f);
    Check("write: not a Float of its number, left", fightblur::HoldAtZero(odd.data()) == 0 &&
                                                        Near(GetFloat(odd, 163), 0.5f) &&
                                                        Near(GetFloat(odd, 164), 0.5f));
    fightblur::ReadHeld(odd.data(), game);
    Check("write: unread is NAN", std::isnan(game[0]) && std::isnan(game[1]));
    Check("ids: the exe's radial group", fightblur::kStrengthId == 163 && fightblur::kMaxId == 164 &&
                                             steady::kCount == 353);
}

void TestRuns() {
    fightblur::Runs runs;
    float g[2] = {0.0f, 0.1f};
    Check("runs: none at 0 (whatever the max)", runs.Update(g, true, 0).kind == fightblur::RunEvent::None);
    g[0] = 0.3f;
    Check("runs: started", runs.Update(g, true, 100).kind == fightblur::RunEvent::Started);
    g[0] = 0.6f;
    Check("runs: none while up", runs.Update(g, true, 200).kind == fightblur::RunEvent::None);
    g[0] = 0.0f;
    const fightblur::RunEvent e = runs.Update(g, true, 500);
    Check("runs: ended with its peak and length", e.kind == fightblur::RunEvent::Ended &&
                                                      Near(e.peak[0], 0.6f) && e.ms == 400 && e.held);
    g[0] = 0.2f;
    runs.Update(g, true, 1000);
    runs.Update(g, false, 1100);
    g[0] = 0.0f;
    Check("runs: not held all along", !runs.Update(g, true, 1200).held);
    g[0] = 0.05f;
    runs.Update(g, true, 2000);
    Check("runs: a resting value said once", runs.Update(g, true, 2000 + fightblur::kSteadyMs).kind ==
                                                 fightblur::RunEvent::Steady &&
                                             runs.Update(g, true, 3000 + fightblur::kSteadyMs).kind ==
                                                 fightblur::RunEvent::None);
}

void TestWatch() {
    using namespace fightblur;
    Check("watch: moved", Moved(0.0f, 0.01f) && !Moved(1.0f, 1.0005f) && Moved(1.0f, 1.01f) &&
                              !Moved(NAN, NAN) && Moved(0.0f, NAN));
    Watch w;
    Report r;
    std::vector<uint8_t> set = MakeSet();
    SetFloat(set, 0, 1.0f);    // EXPOSURE: drifts with the walk, does not come back
    SetFloat(set, 58, 0.0f);   // HALLUCINATION_STRENGTH: untouched
    uint64_t t = 10000;
    // Calm play, flag down: notes.
    for (; t < 12000; t += 16) {
        Check("watch: nothing before a rise", !w.Update(set.data(), t, false, true, &r));
    }
    // The blur starts 100 ms before the flag (the flag lags), peaks at +200, gone by +700.
    const uint64_t rise = t + 300;
    bool done = false;
    int ended = 0;
    for (uint64_t now = rise - 300; now < rise + 4000; now += 16) {
        const int ms = static_cast<int>(static_cast<int64_t>(now) - static_cast<int64_t>(rise));
        float s = 0.0f;
        if (ms >= -100 && ms < 200) s = 0.5f * (ms + 100) / 300.0f;
        else if (ms >= 200 && ms < 700) s = 0.5f * (700 - ms) / 500.0f;
        SetFloat(set, 163, s);
        SetFloat(set, 164, s > 0.0f ? 0.1f : 0.0f);
        SetFloat(set, 0, 1.0f + (ms > 0 ? 0.002f * ms / 16.0f : 0.0f) * 0.1f);
        if (w.Update(set.data(), now, now >= rise, true, &r)) {
            done = true;
            ended = ms;
            break;
        }
    }
    Check("watch: a window ends kAfterMs after the rise", done && ended >= kAfterMs && ended < kAfterMs + 32);
    Check("watch: the base before the rise", r.window == 1 && r.baseMs <= -kBeforeMs + 50 && r.baseMs >= -kBeforeMs - 300);
    Check("watch: the radial blur moved", r.radialMoved);
    bool strength = false, hallucination = false;
    for (const Change& c : r.changes) {
        if (c.id == 163) {
            strength = true;
            Check("watch: strength rose and fell", c.back && Near(c.base, 0.0f) && c.peak > 0.45f &&
                                                     c.peakMs >= 150 && c.peakMs <= 250 &&
                                                     c.lastMs < 750);
        }
        if (c.id == 58) hallucination = true;
    }
    Check("watch: strength found", strength);
    Check("watch: untouched left out", !hallucination);
    Check("watch: the rise and fall first", !r.changes.empty() && r.changes[0].back &&
                                                r.changes.back().id == 0 && !r.changes.back().back);
    Check("watch: the course", r.course[(kBeforeMs - 500) / kCourseStepMs] == 0.0f &&
                                   r.course[(kBeforeMs + 200) / kCourseStepMs] > 0.4f &&
                                   r.course[(kBeforeMs + 1000) / kCourseStepMs] == 0.0f);
    Check("watch: found, no more windows", w.budget() == 0);
    // No more windows after it was found: another rise gives nothing.
    bool again = false;
    for (uint64_t now = t + 10000; now < t + 16000; now += 16) {
        again = again || w.Update(set.data(), now, now >= t + 12000, true, &r);
    }
    Check("watch: none after found", !again);
    w.SetBudget(2);
    Check("watch: a new number in the file starts again", w.budget() == 2);

    // A rise out of play is not watched; a rise in play with nothing moving uses one window.
    Watch q;
    q.SetBudget(1);
    std::vector<uint8_t> calm = MakeSet();
    bool any = false;
    for (uint64_t now = 0; now < 3000; now += 16) any = any || q.Update(calm.data(), now, now >= 2000, false, &r);
    Check("watch: not out of play", !any && q.budget() == 1);
    for (uint64_t now = 3000; now < 9000; now += 16) any = any || q.Update(calm.data(), now, false, true, &r);
    for (uint64_t now = 9000; now < 13000; now += 16) {
        if (q.Update(calm.data(), now, true, true, &r)) any = true;
    }
    Check("watch: an empty window", any && r.changes.empty() && !r.radialMoved && q.budget() == 0);
    Watch z;
    z.SetBudget(0);
    any = false;
    for (uint64_t now = 0; now < 8000; now += 16) any = any || z.Update(calm.data(), now, now >= 4000, true, &r);
    Check("watch: blur_watch 0 watches nothing", !any);
}

}  // namespace

int main() {
    TestSettings();
    TestHold();
    TestWrite();
    TestRuns();
    TestWatch();
    std::printf("fight_blur: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
