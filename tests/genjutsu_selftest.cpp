// Offline checks for Genjutsu (src/game/Genjutsu.h): the hit that would kill and the damage that
// spares him, the spell's state (armed, the trigger, the grace, the cancel), the killer's
// judgement, the swap's geometry and the fallback's blink; and its sign in the shipped hand-sign
// table (HandSigns.h) and its Ki cost (Ki.h).

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/Genjutsu.h"
#include "game/GenjutsuSky.h"
#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/Ki.h"

namespace gj = tsv::genjutsu;
namespace hs = tsv::handsigns;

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

bool Near(float a, float b, float tolerance = 0.01f) { return std::fabs(a - b) <= tolerance; }

float Flat(const float a[3], const float b[3]) {
    return std::sqrt((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
}

void TestLethal() {
    Check("lethal: all his health", gj::Lethal(50.0f, 50.0f) && gj::Lethal(50.0f, 80.0f));
    Check("lethal: not less", !gj::Lethal(50.0f, 49.9f));
    Check("lethal: not when he has none", !gj::Lethal(0.0f, 10.0f) && !gj::Lethal(-1.0f, 10.0f));
    Check("lethal: not a NAN", !gj::Lethal(NAN, 10.0f) && !gj::Lethal(10.0f, NAN));
    // He keeps a quarter of his most.
    Check("spare: 30 of 120 kept", Near(gj::SpareDamage(50.0f, 120.0f, 80.0f), 20.0f));
    Check("spare: a hit that does not kill is the game's", Near(gj::SpareDamage(50.0f, 120.0f, 30.0f), 30.0f));
    Check("spare: less than the keep: no damage", Near(gj::SpareDamage(10.0f, 120.0f, 40.0f), 0.0f));
    Check("spare: at least 1 kept", Near(gj::Keep(50.0f, 2.0f), 1.0f));
    Check("spare: most not known: 1 kept", Near(gj::SpareDamage(50.0f, NAN, 60.0f), 49.0f));
    Check("spare: never below 0", gj::SpareDamage(0.5f, 120.0f, 10.0f) >= 0.0f);
    const float after = 50.0f - gj::SpareDamage(50.0f, 120.0f, 500.0f);
    Check("spare: he lives", after > 0.0f && !gj::Lethal(after, 0.0f));
}

void TestIllusion() {
    gj::Illusion ill;
    Check("state: not armed: a lethal hit passes", ill.OnLethal(100) == gj::Verdict::Pass);
    Check("state: armed", ill.Arm(1000) && ill.armed());
    Check("state: armed twice is not a new cast", !ill.Arm(1100) && ill.armed());
    Check("state: the trigger", ill.OnLethal(5000) == gj::Verdict::Trigger && !ill.armed() &&
                                    ill.triggers() == 1 && ill.triggeredAt() == 5000);
    Check("state: spent: the next is grace", ill.OnLethal(5500) == gj::Verdict::Grace && ill.triggers() == 1);
    Check("state: grace to its end", ill.OnLethal(5000 + gj::kGraceMs - 1) == gj::Verdict::Grace);
    Check("state: after the grace, a lethal hit passes", ill.OnLethal(5000 + gj::kGraceMs) == gj::Verdict::Pass);
    Check("state: armed again", ill.Arm(9000));
    Check("state: the cancel", ill.Cancel() && !ill.armed() && !ill.Cancel());
    Check("state: cancelled: passes", ill.OnLethal(9500) == gj::Verdict::Pass);
    gj::Illusion zero;
    zero.Arm(0);
    Check("state: a trigger at time 0 still graces", zero.OnLethal(0) == gj::Verdict::Trigger &&
                                                         zero.InGrace(1));
}

gj::KillerIn Good() {
    gj::KillerIn in;
    in.who = 0x1000;
    in.seenAt = 9800;
    in.now = 10000;
    in.placed = true;
    in.apartCm = 150.0f;
    in.alive = true;
    return in;
}

void TestJudge() {
    Check("judge: the swap", gj::Judge(Good()) == gj::Killer::Swap);
    gj::KillerIn in = Good();
    in.who = 0;
    Check("judge: none seen (a fall, fire)", gj::Judge(in) == gj::Killer::None);
    in = Good();
    in.seenAt = in.now - gj::kAttackerFreshMs - 1;
    Check("judge: stale", gj::Judge(in) == gj::Killer::Stale);
    in.seenAt = in.now + 5;
    Check("judge: from the future is stale", gj::Judge(in) == gj::Killer::Stale);
    in = Good();
    in.apartCm = gj::kMostSwapCm + 1.0f;
    Check("judge: an archer far away", gj::Judge(in) == gj::Killer::TooFar);
    in = Good();
    in.alive = false;
    Check("judge: dead or down", gj::Judge(in) == gj::Killer::Down);
    in = Good();
    in.ally = true;
    Check("judge: an ally", gj::Judge(in) == gj::Killer::Ally);
    in = Good();
    in.placed = false;
    Check("judge: no place", gj::Judge(in) == gj::Killer::NoPlace);
}

void TestSwap() {
    // He stands 2 m east of Jin and strikes west.
    const float jin[3] = {1000.0f, 500.0f, 20.0f};
    const float foe[3] = {1200.0f, 500.0f, 40.0f};
    gj::Swap sw;
    Check("swap: planned", gj::PlanSwap(jin, foe, 0.0f, &sw));
    Check("swap: he is where Jin was", Near(sw.foeTo[0], 1000.0f) && Near(sw.foeTo[1], 500.0f) &&
                                           Near(sw.foeTo[2], 20.0f));
    Check("swap: he faces the way he struck (west)", Near(std::fabs(sw.foeYaw), 180.0f, 0.1f));
    Check("swap: Jin behind him, kBehindCm", Near(Flat(sw.jinTo, sw.foeTo), gj::kBehindCm, 0.1f));
    // Behind: from him to Jin is the opposite of his front.
    const float fx = std::cos(sw.foeYaw * gj::kPi / 180.0f), fy = std::sin(sw.foeYaw * gj::kPi / 180.0f);
    const float bx = sw.jinTo[0] - sw.foeTo[0], by = sw.jinTo[1] - sw.foeTo[1];
    Check("swap: Jin at his back", (fx * bx + fy * by) / gj::kBehindCm < -0.99f);
    Check("swap: Jin faces his back", Near(sw.jinYaw, sw.foeYaw, 0.1f));
    Check("swap: Jin between the old spots", sw.jinTo[0] > 1000.0f && sw.jinTo[0] < 1200.0f);
    Check("swap: Jin's height between", sw.jinTo[2] > 20.0f && sw.jinTo[2] < 40.0f);
    // A diagonal: the same rules.
    const float foe2[3] = {800.0f, 300.0f, 20.0f};
    Check("swap: diagonal", gj::PlanSwap(jin, foe2, 0.0f, &sw));
    const float fx2 = std::cos(sw.foeYaw * gj::kPi / 180.0f), fy2 = std::sin(sw.foeYaw * gj::kPi / 180.0f);
    Check("swap: diagonal faces Jin's old spot", Near(fx2, 0.7071f, 0.001f) && Near(fy2, 0.7071f, 0.001f));
    Check("swap: diagonal behind", Near(Flat(sw.jinTo, sw.foeTo), gj::kBehindCm, 0.1f));
    // On one spot: his own facing decides.
    Check("swap: one spot", gj::PlanSwap(jin, jin, 90.0f, &sw) && Near(sw.foeYaw, 90.0f, 0.1f) &&
                                Near(sw.jinTo[1], jin[1] - gj::kBehindCm, 0.1f));
    // Closer than kBehindCm: Jin at his old height difference, all of it.
    const float near[3] = {1050.0f, 500.0f, 60.0f};
    Check("swap: close", gj::PlanSwap(jin, near, 0.0f, &sw) && Near(sw.jinTo[2], 60.0f));
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("swap: NAN refused", !gj::PlanSwap(jin, bad, 0.0f, &sw));
}

void TestBlink() {
    const float jin[3] = {0.0f, 0.0f, 10.0f};
    const float archer[3] = {3000.0f, 0.0f, 10.0f};
    float to[3] = {}, yaw = 0.0f;
    Check("blink: away from the archer", gj::PlanBlink(jin, archer, 0.0f, to, &yaw) &&
                                             Near(to[0], -gj::kBlinkCm) && Near(to[1], 0.0f) &&
                                             Near(yaw, 0.0f, 0.1f));
    Check("blink: no attacker: straight back", gj::PlanBlink(jin, nullptr, 90.0f, to, &yaw) &&
                                                   Near(to[0], 0.0f, 0.1f) && Near(to[1], -gj::kBlinkCm, 0.1f) &&
                                                   Near(yaw, 90.0f));
    Check("blink: the attacker on his spot: back", gj::PlanBlink(jin, jin, 180.0f, to, &yaw) &&
                                                       Near(to[0], gj::kBlinkCm, 0.1f));
    Check("blink: kBlinkCm", Near(Flat(jin, to), gj::kBlinkCm, 0.1f) && Near(to[2], 10.0f));
    const float bad[3] = {0.0f, NAN, 0.0f};
    Check("blink: NAN refused", !gj::PlanBlink(bad, nullptr, 0.0f, to, &yaw));
}

void TestStrikeDue() {
    Check("strike: not before", !gj::StrikeDue(1000, 1000 + gj::kStrikeAfterMs - 1));
    Check("strike: then", gj::StrikeDue(1000, 1000 + gj::kStrikeAfterMs));
    Check("strike: no swap, no stab", !gj::StrikeDue(0, 5000));
}

void TestSignAndCost() {
    const hs::Config c = hs::Parse(true, hs::kBetaTable);
    const hs::Spell* found = nullptr;
    for (const hs::Spell& s : c.spells) {
        if (s.id == "genjutsu") found = &s;
    }
    Check("sign: genjutsu is in the beta's table", found && found->effect == "genjutsu");
    Check("sign: both hands forward", found && found->signs.size() == 1 && found->signs[0] == (hs::Sign{1, 1}));
    tsv::jutsu::Spell spell = tsv::jutsu::Spell::Count;
    Check("sign: its effect is a spell", tsv::jutsu::SpellOfId("genjutsu", &spell) &&
                                             spell == tsv::jutsu::Spell::Genjutsu);
    tsv::ki::Ability a = tsv::ki::Ability::Count;
    Check("ki: genjutsu, 2 keys, no cooldown",
          tsv::ki::AbilityOfId("genjutsu", &a) && a == tsv::ki::Ability::Genjutsu &&
              Near(tsv::ki::DefaultCost(a).ki, 2.0f) && tsv::ki::DefaultCost(a).cooldownMs == 0);
}

}  // namespace

// --- The black sky (GenjutsuSky.h) ----------------------------------------------------------

// Steps the sky from `from` to `to` (ms) every 10 ms with `in` (its now set each step); the
// events seen, in order, without repeats of None.
std::vector<gj::SkyEvent> Run(gj::BlackSky& sky, const gj::Sky& s, gj::SkyIn in, uint64_t from, uint64_t to) {
    std::vector<gj::SkyEvent> evs;
    for (uint64_t t = from; t <= to; t += 10) {
        in.now = t;
        gj::SkyEvent e = gj::SkyEvent::None;
        sky.Step(in, s, &e);
        if (e != gj::SkyEvent::None) evs.push_back(e);
    }
    return evs;
}

bool Has(const std::vector<gj::SkyEvent>& v, gj::SkyEvent e) {
    for (gj::SkyEvent x : v)
        if (x == e) return true;
    return false;
}

void TestSkyCastHoldBreak() {
    gj::Sky s;
    gj::BlackSky sky;
    gj::SkyIn in;
    Run(sky, s, in, 1000, 1100);
    Check("sky: clear before the cast", sky.w() == 0.0f);
    in.armed = true;
    auto ev = Run(sky, s, in, 1110, 1600);
    Check("sky: the cast falls to black", !ev.empty() && ev[0] == gj::SkyEvent::Falling);
    Check("sky: half way after half the ease", sky.w() > 0.4f && sky.w() < 0.6f);
    ev = Run(sky, s, in, 1610, 2200);
    Check("sky: black after the ease", sky.w() == 1.0f && Has(ev, gj::SkyEvent::Black));
    ev = Run(sky, s, in, 2210, 9000);
    Check("sky: held while armed", sky.w() == 1.0f && ev.empty());
    // The trigger: armed false and a new trigger together.
    in.armed = false;
    in.triggers = 1;
    in.now = 9010;
    gj::SkyEvent e = gj::SkyEvent::None;
    sky.Step(in, s, &e);
    Check("sky: the trigger breaks it", e == gj::SkyEvent::Breaking);
    Check("sky: the flash at the break", sky.Flash(9010 + 30, s) > 0.9f);
    ev = Run(sky, s, in, 9020, 9140);
    Check("sky: snapped back within the break time", sky.w() == 0.0f && Has(ev, gj::SkyEvent::Clear));
    Check("sky: the flash is over", sky.Flash(9010 + gj::kSkyFlashMs + 10, s) == 0.0f);
    gj::Sky quiet = s;
    quiet.flash = false;
    Check("sky: flash no: none", sky.Flash(9040, quiet) == 0.0f);
}

void TestSkyTriggerSeenLate() {
    // The blend sees armed false a frame before the trigger's count: lifting, then the break.
    gj::Sky s;
    gj::BlackSky sky;
    gj::SkyIn in;
    in.armed = true;
    Run(sky, s, in, 0, 1500);
    in.armed = false;
    gj::SkyEvent e = gj::SkyEvent::None;
    in.now = 1510;
    sky.Step(in, s, &e);
    Check("sky late: lifting first", e == gj::SkyEvent::Lifting);
    in.triggers = 1;
    in.now = 1520;
    sky.Step(in, s, &e);
    Check("sky late: then the break", e == gj::SkyEvent::Breaking);
    Run(sky, s, in, 1530, 1530 + s.breakMs + 10);
    Check("sky late: back at the break's speed", sky.w() == 0.0f);
}

void TestSkyCancel() {
    gj::Sky s;
    gj::BlackSky sky;
    gj::SkyIn in;
    in.armed = true;
    Run(sky, s, in, 0, 1500);
    in.armed = false;
    auto ev = Run(sky, s, in, 1510, 2200);
    Check("sky cancel: lifting", !ev.empty() && ev[0] == gj::SkyEvent::Lifting);
    Check("sky cancel: eased, not snapped", sky.w() > 0.4f && sky.w() < 0.7f);
    Check("sky cancel: no flash", sky.Flash(1600, s) == 0.0f);
    ev = Run(sky, s, in, 2210, 3200);
    Check("sky cancel: clear after the back time", sky.w() == 0.0f && Has(ev, gj::SkyEvent::Clear));
}

void TestSkyCuts() {
    gj::Sky s;
    {
        // A death, a load or a menu (the cut count): at once.
        gj::BlackSky sky;
        gj::SkyIn in;
        in.armed = true;
        Run(sky, s, in, 0, 1500);
        in.armed = false;
        in.cuts = 1;
        in.now = 1510;
        gj::SkyEvent e = gj::SkyEvent::None;
        Check("sky cut: zero at once", sky.Step(in, s, &e) == 0.0f && e == gj::SkyEvent::Cut);
        Check("sky cut: no flash", sky.Flash(1520, s) == 0.0f);
        Run(sky, s, in, 1520, 2000);
        Check("sky cut: stays clear", sky.w() == 0.0f);
    }
    {
        // A cutscene while armed: the game's sky, then black again after it if still armed.
        gj::BlackSky sky;
        gj::SkyIn in;
        in.armed = true;
        Run(sky, s, in, 0, 1500);
        in.hardCut = true;
        auto ev = Run(sky, s, in, 1510, 2000);
        Check("sky cutscene: the game's sky", sky.w() == 0.0f && !ev.empty() && ev[0] == gj::SkyEvent::Cut);
        in.hardCut = false;
        ev = Run(sky, s, in, 2010, 3500);
        Check("sky cutscene: black again after", sky.w() == 1.0f && Has(ev, gj::SkyEvent::Falling));
    }
    {
        // "genjutsu sky none": nothing at all.
        gj::Sky none = s;
        none.black = false;
        gj::BlackSky sky;
        gj::SkyIn in;
        in.armed = true;
        auto ev = Run(sky, none, in, 0, 2000);
        Check("sky none: never black", sky.w() == 0.0f && ev.empty());
    }
    {
        // The first step sees counts from before (a trigger long ago): no break.
        gj::BlackSky sky;
        gj::SkyIn in;
        in.triggers = 5;
        in.cuts = 3;
        auto ev = Run(sky, s, in, 0, 100);
        Check("sky: old counts are no event", ev.empty() && sky.Flash(50, s) == 0.0f);
    }
}

void TestSkyParse() {
    gj::Sky s;
    Check("sky parse: black", gj::SkyLine({"genjutsu", "sky", "none"}, &s) && !s.black &&
                                  gj::SkyLine({"genjutsu", "sky", "black"}, &s) && s.black);
    Check("sky parse: strength", gj::SkyLine({"genjutsu", "sky", "strength", "0.6"}, &s) && Near(s.strength, 0.6f));
    Check("sky parse: strength range", !gj::SkyLine({"genjutsu", "sky", "strength", "2"}, &s) && Near(s.strength, 0.6f));
    Check("sky parse: ease", gj::SkyLine({"genjutsu", "sky", "ease", "2.5"}, &s) && s.easeMs == 2500);
    Check("sky parse: back", gj::SkyLine({"genjutsu", "sky", "back", "0.5"}, &s) && s.backMs == 500);
    Check("sky parse: break", gj::SkyLine({"genjutsu", "sky", "break", "0"}, &s) && s.breakMs == 0);
    Check("sky parse: flash", gj::SkyLine({"genjutsu", "sky", "flash", "no"}, &s) && !s.flash);
    Check("sky parse: junk", !gj::SkyLine({"genjutsu", "sky", "ease", "x"}, &s) &&
                                 !gj::SkyLine({"genjutsu", "sky", "purple"}, &s) &&
                                 !gj::SkyLine({"cost", "genjutsu", "2"}, &s));
    // Through jutsu.txt's parser.
    const tsv::jutsu::Config c = tsv::jutsu::Parse("genjutsu sky strength 0.8\ngenjutsu sky ease 2\n");
    Check("sky parse: jutsu.txt", c.badLines == 0 && Near(c.sky.strength, 0.8f) && c.sky.easeMs == 2000 && c.sky.black);
    const tsv::jutsu::Config d = tsv::jutsu::Parse("genjutsu sky blue\n");
    Check("sky parse: jutsu.txt's bad line", d.badLines == 1 && d.sky.black);
}

// A fake blended set with the look's entries.
void PutEntry(std::vector<uint8_t>& set, int id, int32_t type, const float v[4]) {
    uint8_t* e = set.data() + static_cast<size_t>(id) * gj::kSkyEntry;
    std::memcpy(e, v, 16);
    std::memcpy(e + gj::kSkyIdAt, &id, 4);
    std::memcpy(e + gj::kSkyTypeAt, &type, 4);
}

float Get(const std::vector<uint8_t>& set, int id, int c = 0) {
    float f[4] = {};
    std::memcpy(f, set.data() + static_cast<size_t>(id) * gj::kSkyEntry, 16);
    return f[c];
}

void TestSkyWrite() {
    std::vector<uint8_t> set(gj::kSkySetCount * gj::kSkyEntry, 0);
    for (int i = 0; i < gj::kSkySetCount; ++i) {
        const int32_t t = -1;
        std::memcpy(set.data() + i * gj::kSkyEntry + gj::kSkyIdAt, &i, 4);
        std::memcpy(set.data() + i * gj::kSkyEntry + gj::kSkyTypeAt, &t, 4);
    }
    const float one[4] = {1.0f, 0, 0, 0};
    const float flare[4] = {1.0f, 0.8f, 0.6f, 0.6f};
    const float none[4] = {0.0f, 0, 0, 0};
    PutEntry(set, 8, gj::kSkyFloat, one);
    PutEntry(set, 157, gj::kSkyFloat, one);
    PutEntry(set, 22, gj::kSkyFloat, one);
    PutEntry(set, 158, gj::kSkyFloat, one);
    PutEntry(set, 154, gj::kSkyRgb, flare);
    PutEntry(set, 37, gj::kSkyFloat, none);
    const std::vector<uint8_t> game = set;
    Check("sky write: weight 0 writes nothing", gj::ApplySky(set.data(), 0.0f, 0.0f) == 0 && set == game);
    Check("sky write: all six", gj::ApplySky(set.data(), 1.0f, 0.0f) == gj::kSkyLookCount);
    Check("sky write: the sky black", Get(set, 8) == 0.0f && Get(set, 157) == 0.0f && Get(set, 22) == 0.0f);
    Check("sky write: the haze dark", Near(Get(set, 158), 0.15f));
    Check("sky write: no flare, 4th kept blue", Get(set, 154, 0) == 0.0f && Get(set, 154, 3) == Get(set, 154, 2));
    Check("sky write: drained", Near(Get(set, 37), 0.3f));
    set = game;
    gj::ApplySky(set.data(), 0.5f, 0.0f);
    Check("sky write: half way", Near(Get(set, 8), 0.5f) && Near(Get(set, 37), 0.15f));
    set = game;
    gj::ApplySky(set.data(), 0.0f, 1.0f);
    Check("sky write: the flash brightens the sky", Near(Get(set, 8), 4.0f) && Near(Get(set, 157), 4.0f) &&
                                                         Get(set, 22) == 1.0f);
    // Over Mushin's storm: whatever the storm made the sky (even its lightning's flash), black wins.
    set = game;
    const float stormy[4] = {2.4f, 0, 0, 0};
    PutEntry(set, 8, gj::kSkyFloat, stormy);
    gj::ApplySky(set.data(), 1.0f, 0.0f);
    Check("sky write: black over the storm's sky", Get(set, 8) == 0.0f);
    // A wrong type or a stale value is left alone.
    set = game;
    PutEntry(set, 8, gj::kSkyRgb, flare);
    const float bad[4] = {NAN, 0, 0, 0};
    PutEntry(set, 157, gj::kSkyFloat, bad);
    Check("sky write: wrong type and NaN left", gj::ApplySky(set.data(), 1.0f, 0.0f) == gj::kSkyLookCount - 2 &&
                                                     Get(set, 8) == 1.0f);
}

int main() {
    TestLethal();
    TestIllusion();
    TestJudge();
    TestSwap();
    TestBlink();
    TestStrikeDue();
    TestSignAndCost();
    TestSkyCastHoldBreak();
    TestSkyTriggerSeenLate();
    TestSkyCancel();
    TestSkyCuts();
    TestSkyParse();
    TestSkyWrite();
    std::printf("genjutsu_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
