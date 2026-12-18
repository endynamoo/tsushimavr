// Offline checks for Ikazuchi (src/game/Ikazuchi.h) and its look (src/render/BoltMath.h):
// ikazuchi.txt, the aim's cone (hands and gaze), II's jumps and their damage, the splash (never a
// boss or a duelist), the cost only on a strike, the cast's life, the triggers kept off the game,
// where the bolt comes from, its registration in place of Hachiman's Fury's stand-in, one bolt for
// both eyes, and what a made frame shows of it.
//
//   build\bin\ikazuchi_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

#include "core/ShippedDefaults.h"
#include "core/ShippedHistory.h"
#include "game/Ikazuchi.h"
#include "game/JutsuArts.h"
#include "render/BoltMath.h"
#include "render/FgOverlayHold.h"

#include "jutsu_registries.h"

namespace ik = tsv::ikazuchi;
namespace bl = tsv::bolt;
namespace fg = tsv::fgoverlay;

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
bool Near(float a, float b, float within = 1.0e-3f) { return std::fabs(a - b) <= within; }

ik::Foe At(float x, float y, float z = 130.0f, bool ok = true, bool boss = false) {
    ik::Foe f;
    f.chest[0] = x, f.chest[1] = y, f.chest[2] = z;
    f.ok = ok;
    f.boss = boss;
    return f;
}

constexpr float kHand[3] = {0.0f, 0.0f, 130.0f};
constexpr float kAhead[3] = {1.0f, 0.0f, 0.0f};

// A foe `cm` away, `deg` to the left of straight ahead.
ik::Foe Off(float cm, float deg, bool ok = true) {
    return At(cm * std::cos(deg * ik::kDegree), cm * std::sin(deg * ik::kDegree), 130.0f, ok);
}

void TestFile() {
    const ik::Config d = ik::Parse("");
    Check("file: the defaults (docs/JUTSU-TREE.md: 30 m, 20 deg, 2 s, 2 strikes, 2 m, 2 jumps in 6 m)",
          d.enabled && d.rangeCm == 3000.0f && d.coneDeg == 20.0f && d.aimS == 2.0f && d.strikes == 2.0f &&
              d.twoHands == 2.0f && d.splashCm == 200.0f && d.stun && d.rank == 1 && d.jumps == 2 && d.jumpCm == 600.0f &&
              d.from == ik::From::Auto && d.roofCm == 2500.0f && d.cooldownS == 0.0f && d.badLines == 0);
    const ik::Config c = ik::Parse(
        "range 20\ncone 15  # narrow\ngaze 10\naim 1\nstrikes 3\ntwo_hands 1.5\nsplash 0\nstun no\nrank 2\njumps 4\n"
        "jump 8\nfalloff 0.7\nfrom hand\nroof 10\ncooldown 5\n");
    Check("file: every word", c.rangeCm == 2000.0f && c.coneDeg == 15.0f && c.gazeDeg == 10.0f && c.aimS == 1.0f &&
                                  c.strikes == 3.0f && c.twoHands == 1.5f && c.splashCm == 0.0f && !c.stun && c.rank == 2 &&
                                  c.jumps == 4 && c.jumpCm == 800.0f && Near(c.falloff, 0.7f) && c.from == ik::From::Hand &&
                                  c.roofCm == 1000.0f && c.cooldownS == 5.0f && c.badLines == 0);
    const ik::Config bad = ik::Parse("cone 90\nrank 4\nfrom ground\nstun maybe\nlightning\naim 2 3\n");
    Check("file: bad words kept out, the first said", bad.badLines == 6 && bad.firstBad == "cone 90" && bad.coneDeg == 20.0f &&
                                                          bad.rank == 1 && bad.from == ik::From::Auto && bad.stun);
    Check("file: the switch word", !ik::Parse("off\n").enabled);
    bool shipped = false;
    for (const auto& def : tsv::shipped::All()) {
        if (std::wstring(def.file) == L"ikazuchi.txt") shipped = ik::Parse(def.text).enabled && ik::Parse(def.text).badLines == 0;
    }
    Check("shipped: ikazuchi.txt, the defaults", shipped);
    bool past = false;
    for (const auto& p : tsv::shipped::kPast) past = past || (std::wstring(p.file) == L"ikazuchi.txt" && !*p.text);
    Check("shipped: its text is in the history", past);
}

void TestCone() {
    ik::Foe foes[5] = {Off(2000.0f, 10.0f), Off(900.0f, 19.5f), Off(500.0f, 21.0f), Off(3100.0f, 0.0f), Off(300.0f, 0.0f, false)};
    ik::Pick p = ik::PickTarget(kHand, kAhead, foes, 5, 3000.0f, 20.0f);
    Check("cone: the nearest inside 20 deg and 30 m, not the nearer one at 21 deg, nor a dead one",
          p.index == 1 && Near(p.cm, 900.0f, 0.5f) && Near(p.offDeg, 19.5f, 0.05f) && p.inCone == 2 && p.inRange == 3);
    const float behind[3] = {-1.0f, 0.0f, 0.0f};
    Check("cone: none behind the hand", ik::PickTarget(kHand, behind, foes, 5, 3000.0f, 20.0f).index == -1);
    const float long3[3] = {7.0f, 0.0f, 0.0f};
    Check("cone: the line's length does not count", ik::PickTarget(kHand, long3, foes, 5, 3000.0f, 20.0f).index == 1);
    const float none[3] = {};
    Check("cone: no line, no one; no foes, no one", ik::PickTarget(kHand, none, foes, 5, 3000.0f, 20.0f).index == -1 &&
                                                        ik::PickTarget(kHand, kAhead, nullptr, 0, 3000.0f, 20.0f).index == -1);
    ik::Foe nan[1] = {At(std::numeric_limits<float>::quiet_NaN(), 0.0f)};
    Check("cone: a place that cannot be read is no one", ik::PickTarget(kHand, kAhead, nan, 1, 3000.0f, 20.0f).index == -1);
    Check("cone: up counts too (an archer on a tower)",
          [] {
              ik::Foe f[1] = {At(1000.0f, 0.0f, 130.0f + 1000.0f * std::tan(25.0f * ik::kDegree))};
              const float up[3] = {std::cos(20.0f * ik::kDegree), 0.0f, std::sin(20.0f * ik::kDegree)};
              return ik::PickTarget(kHand, kAhead, f, 1, 3000.0f, 20.0f).index == -1 &&
                     ik::PickTarget(kHand, up, f, 1, 3000.0f, 20.0f).index == 0;
          }());
    // The one chosen is kept to 1.4 x the cone, though another is nearer; past it he is let go.
    ik::Foe two[2] = {Off(2000.0f, 27.0f), Off(900.0f, 5.0f)};
    p = ik::PickTarget(kHand, kAhead, two, 2, 3000.0f, 20.0f, 0);
    Check("cone: the chosen one kept at 27 deg", p.index == 0 && p.kept);
    two[0] = Off(2000.0f, 29.0f);
    p = ik::PickTarget(kHand, kAhead, two, 2, 3000.0f, 20.0f, 0);
    Check("cone: let go at 29 deg", p.index == 1 && !p.kept);
    two[0] = Off(2000.0f, 5.0f, false);
    Check("cone: let go when dead", ik::PickTarget(kHand, kAhead, two, 2, 3000.0f, 20.0f, 0).index == 1);
}

void TestChoose() {
    const bool both[2] = {true, true};
    const ik::Pick noHands[2];
    ik::Pick hands[2], gaze;
    gaze.index = 4, gaze.cm = 700.0f;
    ik::Choice c = ik::Choose(hands, both, gaze);
    Check("choose: no hand's cone has one: the look's", c.index == 4 && c.hand == 2);
    hands[0].index = 1, hands[0].offDeg = 12.0f;
    c = ik::Choose(hands, both, gaze);
    Check("choose: a hand before the look", c.index == 1 && c.hand == 0);
    hands[1].index = 2, hands[1].offDeg = 5.0f;
    Check("choose: two hands: the truer one", ik::Choose(hands, both, gaze).hand == 1);
    hands[0].kept = true;
    Check("choose: the hand that keeps its own first", ik::Choose(hands, both, gaze).hand == 0);
    const bool rightOnly[2] = {false, true};
    Check("choose: a hand not seen never", ik::Choose(hands, rightOnly, gaze).hand == 1);
    Check("choose: no one", ik::Choose(hands, rightOnly, gaze).index == 2 &&
                                ik::Choose(noHands, both, ik::Pick()).index == -1);
}

void TestChain() {
    // First at 0; 1 at 5 m; 2 at 4 m from 1 (9 from 0); 3 at 7 m from 0 the other way; 4 dead beside 0.
    ik::Foe foes[5] = {At(0, 0), At(500, 0), At(900, 0), At(-700, 0), At(100, 0, 130, false)};
    int order[ik::kMostStruck] = {};
    Check("II: the nearest not struck, from the last one struck", ik::Chain(foes, 5, 0, 2, 600.0f, order) == 3 && order[0] == 0 &&
                                                                      order[1] == 1 && order[2] == 2);
    Check("II: no one within 6 m of the last: it ends there", ik::Chain(foes, 5, 0, 6, 600.0f, order) == 3);
    Check("II: from an end it comes back through the others", ik::Chain(foes, 5, 2, 6, 600.0f, order) == 3 && order[1] == 1 && order[2] == 0);
    Check("II: no one twice, the dead never", [&] {
        const int n = ik::Chain(foes, 5, 0, 6, 5000.0f, order);
        for (int i = 0; i < n; ++i) {
            if (order[i] == 4) return false;
            for (int k = 0; k < i; ++k) {
                if (order[i] == order[k]) return false;
            }
        }
        return n == 4;
    }());
    Check("II: a first one gone: no one", ik::Chain(foes, 5, 4, 2, 600.0f, order) == 0 && ik::Chain(foes, 5, 9, 2, 600.0f, order) == 0);
    ik::Foe crowd[ik::kMostFoes];
    for (int i = 0; i < ik::kMostFoes; ++i) crowd[i] = At(50.0f * static_cast<float>(i), 0);
    Check("II: never past its room", ik::Chain(crowd, ik::kMostFoes, 0, 100, 600.0f, order) == ik::kMostStruck);
    ik::Config c;
    Check("rank I: one struck", ik::MostStruck(c) == 1);
    c.rank = 2;
    Check("rank II: three", ik::MostStruck(c) == 3);
    c.rank = 3;
    Check("rank III (not built): as II", ik::MostStruck(c) == 3);
    c.jumps = 6;
    Check("rank II: at most the room there is", ik::MostStruck(c) == ik::kMostStruck);
    Check("damage: 2, 1, 0.5 strikes", ik::StrikesAt(0, 2, 1, 0.5f) == 2.0f && ik::StrikesAt(1, 2, 1, 0.5f) == 1.0f &&
                                           ik::StrikesAt(2, 2, 1, 0.5f) == 0.5f);
    Check("damage: two hands twice that", ik::StrikesAt(0, 2, ik::PowerOf(ik::Config(), true), 0.5f) == 4.0f &&
                                              ik::PowerOf(ik::Config(), false) == 1.0f);
    Check("damage: bad numbers never heal or run away", ik::StrikesAt(0, -1, 1, 1) == 0.0f &&
                                                            ik::StrikesAt(1, 2, 1, 5.0f) == 2.0f);
}

void TestSplash() {
    // 0 struck; 1 at 1.9 m; 2 at 2.1 m; 3 a boss at 0.5 m; 4 a dead one at 0.5 m; 5 at 1 m.
    const ik::Foe foes[6] = {At(0, 0), At(190, 0), At(210, 0), At(0, 50, 130, true, true), At(0, -50, 130, false), At(-100, 0)};
    const int struck[1] = {0};
    int out[ik::kMostSplash] = {};
    Check("splash: the ones within 2 m, nearest first; never the struck, the dead, a boss or a duelist",
          ik::Splash(foes, 6, struck, 1, 200.0f, out, ik::kMostSplash) == 2 && out[0] == 5 && out[1] == 1);
    ik::Foe bosses[6];
    for (int i = 0; i < 6; ++i) bosses[i] = At(40.0f * static_cast<float>(i), 0, 130, true, i > 0);
    Check("splash: bosses all round: no one", ik::Splash(bosses, 6, struck, 1, 600.0f, out, ik::kMostSplash) == 0);
    ik::Foe crowd[12];
    for (int i = 0; i < 12; ++i) crowd[i] = At(10.0f * static_cast<float>(i), 0, 130, true, i >= 1 && i <= 4);
    const int n = ik::Splash(crowd, 12, struck, 1, 200.0f, out, ik::kMostSplash);
    Check("splash: bosses take no one's place among the 4", n == ik::kMostSplash && out[0] == 5 && out[3] == 8);
    const int two[2] = {0, 1};
    Check("splash: round each of II's struck", ik::Splash(foes, 6, two, 2, 200.0f, out, ik::kMostSplash) == 2 && out[0] == 2 && out[1] == 5);
    Check("splash 0: no one", ik::Splash(foes, 6, struck, 1, 0.0f, out, ik::kMostSplash) == 0);
    Check("stun: a fighter", ik::Stuns(true, false, false));
    Check("stun: never a boss or a duelist, the dead, or with `stun no`",
          !ik::Stuns(true, true, false) && !ik::Stuns(true, false, true) && !ik::Stuns(false, false, false));
}

void TestCost() {
    Check("cost: paid once, however many were struck", ik::Due(true, 2.0f, 1) == 2.0f && ik::Due(true, 2.0f, 3) == 2.0f);
    Check("cost: nothing when nothing was struck, or when it is free", ik::Due(true, 2.0f, 0) == 0.0f && ik::Due(false, 2.0f, 3) == 0.0f);
    Check("cost: spent on something else while it aimed: it does not fall", !ik::Affords(true, true, 1.4f, 2.0f));
    Check("cost: just enough, free, or not known: it falls", ik::Affords(true, true, 2.0f, 2.0f) && ik::Affords(false, true, 0.0f, 2.0f) &&
                                                                 ik::Affords(true, false, 0.0f, 2.0f));
}

ik::AimIn In(uint64_t now, bool left = false, bool right = false, bool stop = false) {
    ik::AimIn in;
    in.now = now;
    in.trigger[0] = left, in.trigger[1] = right;
    in.stop = stop;
    return in;
}

void TestLife() {
    const ik::Config c;
    ik::Life l;
    Check("life: the sign: it aims", l.Begin(1000, c) == ik::Gate::Go && l.phase() == ik::Phase::Aiming);
    Check("life: a trigger held since the seal does not let it fall", l.Step(In(1010, false, true)) == ik::Act::Wait &&
                                                                          l.Step(In(1500, false, true)) == ik::Act::Wait);
    Check("life: let go, nothing yet", l.Step(In(1510)) == ik::Act::Wait);
    Check("life: the next pull lets it fall", l.Step(In(1600, false, true)) == ik::Act::Release && l.why() == ik::Why::Trigger);
    Check("life: on its way: no second cast", l.Begin(1650, c) == ik::Gate::Busy && l.Step(In(1700, true)) == ik::Act::Wait);
    l.Answered(1700, true, c);
    Check("life: struck: ready at once (no cooldown)", l.phase() == ik::Phase::Idle && l.Begin(1701, c) == ik::Gate::Go);
    Check("life: 2 s of aim, then it falls itself", l.Step(In(3700)) == ik::Act::Wait && l.Step(In(3701)) == ik::Act::Release &&
                                                        l.why() == ik::Why::Time);
    l.Missed();
    Check("life: no one there: ready again", l.phase() == ik::Phase::Idle && l.Begin(4000, c) == ik::Gate::Go);
    Check("life: the sign again: it falls", l.FallNow() && l.Step(In(4010)) == ik::Act::Release && l.why() == ik::Why::Sign);
    Check("life: the sign again when nothing aims: nothing", !l.FallNow());
    Check("life: no answer in 1.5 s: lost", l.Step(In(5510)) == ik::Act::Wait && l.Step(In(5511)) == ik::Act::Lost &&
                                                l.phase() == ik::Phase::Idle);
    l.Begin(6000, c);
    Check("life: down, a menu or a cutscene: called off", l.Step(In(6100, false, true, true)) == ik::Act::Cancel && l.phase() == ik::Phase::Idle);
    l.Answered(6200, true, c);
    Check("life: a late answer changes nothing", l.phase() == ik::Phase::Idle);
    const ik::Config slow = ik::Parse("cooldown 5\naim 0\n");
    l.Begin(7000, slow);
    Check("life: aim 0: at once", l.Step(In(7000)) == ik::Act::Release);
    l.Answered(7010, true, slow);
    float left = 0.0f;
    Check("life: a cooldown of one's own", l.Begin(9010, slow, &left) == ik::Gate::Cooling && Near(left, 3.0f) &&
                                               l.Begin(12010, slow) == ik::Gate::Go);
    ik::Life off;
    Check("life: the switch word: refused", off.Begin(1, ik::Parse("off\n")) == ik::Gate::Off && off.phase() == ik::Phase::Idle);
    // The triggers.
    ik::TriggerKeep keep;
    Check("trigger: the game's when nothing aims", !keep.Keep(1, false, true));
    Check("trigger: the bolt's while a hand aims, pulled or not", keep.Keep(1, true, false) && keep.Keep(1, true, true));
    Check("trigger: kept after it fell until let go, then the game's", keep.Keep(1, false, true) && !keep.Keep(1, false, false) &&
                                                                           !keep.Keep(1, false, true));
    Check("trigger: each hand its own", !keep.Keep(0, false, true) && !keep.Keep(2, true, true));
}

void TestOrigin() {
    Check("from: the sky; under a roof the hand", ik::Origin(ik::From::Auto, true, false) == ik::From::Sky &&
                                                      ik::Origin(ik::From::Auto, true, true) == ik::From::Hand);
    Check("from: a roof but no hand known: the sky", ik::Origin(ik::From::Auto, false, true) == ik::From::Sky &&
                                                         ik::Origin(ik::From::Hand, false, true) == ik::From::Sky);
    Check("from: as ikazuchi.txt says", ik::Origin(ik::From::Sky, true, true) == ik::From::Sky &&
                                            ik::Origin(ik::From::Hand, true, false) == ik::From::Hand);
    const float chest[3] = {100.0f, 200.0f, 130.0f};
    float a[3], b[3];
    ik::SkyPoint(chest, 12345, a);
    ik::SkyPoint(chest, 12345, b);
    Check("from: the sky's point, 30 m up and near, the same each time",
          Near(a[2], 3130.0f) && std::hypot(a[0] - 100.0f, a[1] - 200.0f) <= 801.0f && std::memcmp(a, b, sizeof(a)) == 0);
    Check("the crack carries", ik::CrackGain(1.0f) == 1.0f && Near(ik::CrackGain(0.25f), 0.7f) &&
                                   ik::CrackGain(std::numeric_limits<float>::quiet_NaN()) == ik::kLeastCrack);
}

// The arts' table: Ikazuchi in place of Hachiman's Fury's stand-in (JutsuArts.h).
void TestArt() {
    namespace js = tsv::jutsu;
    js::Registry r = testarts::Today();
    const auto interim = [](const js::Registry& g) { const js::Art* a = g.Of(js::Spell::Ikazuchi); return a && a->interim; };
    Check("art: the stand-in before it, Hachiman's Fury shown", interim(r) && std::string(js::ShownOf(r, js::Spell::Ikazuchi).name) != "Ikazuchi");
    Check("art: it replaces the stand-in", r.Add({.id = ik::kName, .cast = testarts::Cast}) == js::Added::Replaced && !interim(r) &&
                                               std::string(js::ShownOf(r, js::Spell::Ikazuchi).name) == "Ikazuchi");
    js::Registry first;  // the other order of the static initialisers
    first.Add({.id = ik::kName, .cast = testarts::Cast});
    Check("art: in either order", first.Add({.id = "ikazuchi", .cast = testarts::Cast, .interim = true}) == js::Added::Kept && !interim(first));
    const js::SignsNow now = js::ActiveSigns(r);
    const int i = static_cast<int>(js::Spell::Ikazuchi);
    Check("art: its own signs then (left forward twice; in, in)",
          std::string(now.signs2h[i]) == "L+90 L+90" && std::string(now.signs1h[i]) == "in in");
}

// A camera at (x, y, 170) looking ahead (+X): rows forward, left, up, then the place.
void Camera(float x, float y, float out[16]) {
    const float m[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, 170.0f, 1};
    std::memcpy(out, m, sizeof(m));
}

bl::Bolt Strike(float age, uint32_t seed = 77) {
    bl::Bolt b;
    b.from[0] = 1100.0f, b.from[1] = 300.0f, b.from[2] = 3130.0f;
    b.to[0] = 1000.0f, b.to[1] = 0.0f, b.to[2] = 130.0f;
    b.age = age;
    b.seed = seed;
    return b;
}

void TestLook() {
    // The shape: pinned at both ends, jagged between, the same for the same seed.
    const bl::Bolt b = Strike(0.0f);
    float p[bl::kMostPoints][3], q[bl::kMostPoints][3];
    const int n = bl::Jag(b.from, b.to, 14, 0.06f, 5, p);
    float off = 0.0f;
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / 14.0f;
        off = std::fmax(off, std::fabs(p[i][1] - (b.from[1] + (b.to[1] - b.from[1]) * t)));
    }
    Check("bolt: 14 segments, both ends exact", n == 15 && Near(p[0][2], 3130.0f, 0.1f) && Near(p[14][0], 1000.0f, 0.1f) && Near(p[14][2], 130.0f, 0.1f));
    Check("bolt: jagged", off > 20.0f && off < 1000.0f);
    Check("bolt: the same for the same seed, another for another", bl::Jag(b.from, b.to, 14, 0.06f, 5, q) == 15 &&
                                                                       std::memcmp(p, q, sizeof(float) * 45) == 0 &&
                                                                       bl::Jag(b.from, b.to, 14, 0.06f, 6, q) == 15 &&
                                                                       std::memcmp(p, q, sizeof(float) * 45) != 0);
    Check("bolt: no length, no bolt", bl::Jag(b.to, b.to, 14, 0.06f, 5, p) == 0);
    // Its light.
    Check("light: bright 150 ms, an afterglow of 300, then gone", bl::StrikeLight(0.0f) == 1.0f && bl::StrikeLight(0.14f) == 1.0f &&
                                                                      bl::StrikeLight(0.2f) < 0.5f && bl::StrikeLight(0.2f) > 0.0f &&
                                                                      bl::StrikeLight(0.451f) == 0.0f && bl::StrikeLight(-0.1f) == 0.0f);
    Check("shows: not before its time, not after", !bl::Showing(bl::Kind::Jump, -0.01f) && bl::Showing(bl::Kind::Main, 0.44f) &&
                                                       !bl::Showing(bl::Kind::Main, 0.46f) && bl::Showing(bl::Kind::Aim, 2.0f));
    // The most a cast can ask for fits in the painter's room: the bolt, 6 jumps or 4 forks.
    bl::Bolt all[bl::kMostBolts];
    int count = 0;
    all[count++] = Strike(0.01f);
    for (int i = 0; i < 2; ++i) all[count] = Strike(0.01f, 100u + i), all[count++].kind = bl::Kind::Jump;
    for (int i = 0; i < ik::kMostSplash; ++i) all[count] = Strike(0.01f, 200u + i), all[count++].kind = bl::Kind::Fork;
    bl::Scene scene;
    Check("scene: the bolt, II's 2 jumps and 4 forks all drawn", bl::Build(all, count, 3, &scene) && scene.count == 14 + 2 * 8 + 4 * 5);
}

// Both eyes: one scene a pair, whatever the time is when the second eye asks.
void TestBothEyes() {
    bl::ForPair pair;
    Check("eyes: the first eye of a pair makes the scene", pair.Need(41));
    const bl::Bolt at1 = Strike(0.030f);
    bl::Build(&at1, 1, 1000 / bl::kJitterMs, &pair.Fill(41));
    const bl::Scene seen = pair.scene();
    Check("eyes: the second eye never makes it again", !pair.Need(41) && std::memcmp(&seen, &pair.scene(), sizeof(seen)) == 0);
    Check("eyes: the next pair makes its own", pair.Need(42));
    float left[16], right[16];
    Camera(0.0f, 3.2f, left);
    Camera(0.0f, -3.2f, right);
    bl::Shown l, r;
    Check("eyes: both see it", bl::Project(pair.scene(), left, 1.2f, 1.2f, &l) && bl::Project(pair.scene(), right, 1.2f, 1.2f, &r));
    bool same = true, apart = true, upright = true;
    for (int i = 0; i < bl::kSegments; ++i) {
        same = same && l.key[i] == r.key[i] && (l.look[i][1] > 0.0f) == (r.look[i][1] > 0.0f) && l.look[i][1] == r.look[i][1];
        if (!(l.look[i][1] > 0.0f)) continue;
        // One bolt in the world: the eyes' 6.4 cm is all that is between the two images.
        const float depth = seen.seg[i][0][0];
        apart = apart && Near(l.seg[i][0] - r.seg[i][0], 6.4f / (depth * 1.2f), 1.0e-4f);
        upright = upright && Near(l.seg[i][1], r.seg[i][1], 1.0e-4f);
    }
    Check("eyes: the same pieces, the same light", same);
    Check("eyes: only the eyes' own distance apart, the same heights", apart && upright);
    const bl::Bolt later = Strike(0.075f);
    bl::Scene next;
    bl::Build(&later, 1, 1000 / bl::kJitterMs + 1, &next);
    Check("eyes: 40 ms later another jag (why one scene a pair is needed)", std::memcmp(next.seg, seen.seg, sizeof(seen.seg)) != 0 && next.key[0] != seen.key[0]);
}

// Made frames (FgOverlayHold.h): the same jag halfway, a new one as the newer image has it; both
// eyes the same choice, piece by piece.
void TestHold() {
    const auto shown = [](uint64_t step, float age, float eye, float x) {
        const bl::Bolt b = Strike(age);
        bl::Scene scene;
        bl::Build(&b, 1, step, &scene);
        float camera[16];
        Camera(x, eye, camera);
        bl::Shown s;
        bl::Project(scene, camera, 1.2f, 1.2f, &s);
        return s;
    };
    fg::Shift still;
    still.ok = true, still.x = still.y = 0.0f;
    fg::Counts n[2];
    bool half = true, newer = true, agree = true;
    bl::Shown made[2];
    for (int eye = 0; eye < 2; ++eye) {
        const float y = eye == 0 ? 3.2f : -3.2f;
        const bl::Shown a = shown(25, 0.010f, y, 0.0f), b = shown(25, 0.030f, y, 100.0f), c = shown(26, 0.050f, y, 100.0f);
        bl::Shown out;
        fg::HoldBolt(a, b, 0.5f, still, 1.2f, 1.2f, &out, &n[eye]);
        for (int i = 0; i < 14; ++i) half = half && Near(out.seg[i][1], 0.5f * (a.seg[i][1] + b.seg[i][1]), 1.0e-5f);
        fg::HoldBolt(b, c, 0.5f, still, 1.2f, 1.2f, &out, &n[eye]);
        newer = newer && std::memcmp(out.seg, c.seg, sizeof(out.seg)) == 0;
        made[eye] = out;
    }
    for (int i = 0; i < bl::kSegments; ++i) agree = agree && made[0].key[i] == made[1].key[i];
    Check("hold: the same jag: halfway between the two images", half);
    Check("hold: a new jag: the newer image's, never a mix of two", newer);
    Check("hold: both eyes choose the same", agree && n[0].held == 1 && n[0].shifted == 1 && n[1].held == 1 && n[1].shifted == 1);
    // One aim's line: another enemy chosen is another line.
    Check("hold: the pieces' numbers differ by bolt and place", bl::KeyOf(1, bl::Kind::Main, 0) != bl::KeyOf(1, bl::Kind::Main, 1) &&
                                                                    bl::KeyOf(1, bl::Kind::Aim, 0) != bl::KeyOf(1, bl::Kind::Main, 0) &&
                                                                    bl::KeyOf(1, bl::Kind::Main, 0) != bl::KeyOf(2, bl::Kind::Main, 0));
}

}  // namespace

int main() {
    TestFile();
    TestCone();
    TestChoose();
    TestChain();
    TestSplash();
    TestCost();
    TestLife();
    TestOrigin();
    TestArt();
    TestLook();
    TestBothEyes();
    TestHold();
    std::printf("ikazuchi_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
