// Offline checks for the one-hand seal (src/game/OneHandSeal.h): the fist (grip, trigger and the
// thumb rest) at the chest with a
// weapon in the other hand, the tips measured in the head's level frame whatever the hand's own
// turn, in and out by the hand's side, the mapping (every effect a spell the jutsu rules know, no
// single tip a prefix of a longer chain), Genjutsu as out then forward with the katana in the
// other hand, the grip kept from the game, fizzles and cancels. The fist seal (knuckle to knuckle
// at the chest) against the clap and Raiken's stance, its tips and its empowered casts; the
// empowered powers (Jutsu.h PowerOf), their cost, Hachiman's five cuts, the dog's longer time and
// Genjutsu's heal.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/Genjutsu.h"
#include "game/Hachiman.h"
#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/JutsuArts.h"
#include "game/OneHandSeal.h"
#include "game/SpiritDog.h"

#include "jutsu_registries.h"
#include "owner_signs.h"

using namespace tsv;
namespace oh = tsv::onehandseal;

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

constexpr float kFrame = 1.0f / 90.0f;
constexpr float kRad = 0.0174532925f;

void AxisAngle(float x, float y, float z, float degrees, float q[4]) {
    const float h = 0.5f * degrees * kRad;
    q[0] = x * std::sin(h);
    q[1] = y * std::sin(h);
    q[2] = z * std::sin(h);
    q[3] = std::cos(h);
}

// The controller's own turn at the seal: somewhat rotated, as a real one is.
void Base(int side, float q[4]) {
    float a[4], b[4];
    AxisAngle(0.0f, 1.0f, 0.0f, side == 0 ? 70.0f : -70.0f, a);
    AxisAngle(1.0f, 0.0f, 0.0f, 60.0f, b);
    handsigns::Multiply(a, b, q);
}

// The base turned in the world: `fwd` degrees forward (about the world's -X, the head looking
// down -Z), `right` degrees to the right (about the world's -Z).
void Tipped(int side, float fwd, float right, float q[4]) {
    float base[4], f[4], r[4], t[4];
    Base(side, base);
    AxisAngle(1.0f, 0.0f, 0.0f, -fwd, f);
    AxisAngle(0.0f, 0.0f, 1.0f, -right, r);
    handsigns::Multiply(f, base, t);
    handsigns::Multiply(r, t, q);
}

// The left hand (`side` 0) or right is a fist with the thumb on the rest at the chest; the other
// holds the katana (grip and trigger down, not free).
oh::Input Point(int side) {
    oh::Input in;
    in.on = true;
    in.inPlay = true;
    in.hold = 0.2f;
    vrmenu::Hands& h = in.hands;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[1] = 1.6f;
    const int other = 1 - side;
    const float chest[3] = {side == 0 ? -0.02f : 0.02f, 1.32f, -0.15f};
    const float sword[3] = {other == 0 ? -0.30f : 0.30f, 1.0f, -0.35f};
    std::memcpy(h.at[side], chest, sizeof(chest));
    std::memcpy(h.at[other], sword, sizeof(sword));
    h.grip[side] = 1.0f;
    h.trigger[side] = 1.0f;
    in.rest[side] = 1;
    h.grip[other] = h.trigger[other] = 1.0f;
    in.free[side] = true;
    in.free[other] = false;
    for (int s = 0; s < 2; ++s) {
        in.turnValid[s] = true;
        Base(s, in.turn[s]);
    }
    return in;
}

oh::Input Tip(oh::Input in, int side, float fwd, float right) {
    Tipped(side, fwd, right, in.turn[side]);
    return in;
}

struct Seen {
    bool entered = false;
    int side = -1;
    int accepted = 0;
    oh::Tip last = oh::Tip::None;
    std::string cast;
    bool fizzled = false;
    oh::Cancel cancelled = oh::Cancel::None;
    oh::Output out;
};

Seen Run(oh::Recognizer* r, const oh::Input& in, float seconds) {
    Seen seen;
    oh::Input step = in;
    step.dt = kFrame;
    const int frames = static_cast<int>(seconds / kFrame + 0.5f);
    for (int i = 0; i < frames; ++i) {
        const oh::Output out = r->Update(step);
        seen.entered = seen.entered || out.entered;
        if (out.entered) seen.side = out.side;
        if (out.accepted != oh::Tip::None) {
            ++seen.accepted;
            seen.last = out.accepted;
        }
        if (out.cast) seen.cast = out.cast;
        seen.fizzled = seen.fizzled || out.fizzled;
        if (out.cancelled != oh::Cancel::None) seen.cancelled = out.cancelled;
        seen.out = out;
    }
    return seen;
}

void TestMapping() {
    for (const oh::Entry& e : oh::kTable) {
        jutsu::Spell spell;
        Check((std::string("mapping: a known spell ") + e.effect).c_str(),
              jutsu::SpellOfId(e.effect, &spell));
        std::vector<oh::Tip> chain(e.tips, e.tips + e.count);
        bool longer = true;
        Check((std::string("mapping: the chain casts ") + e.effect).c_str(),
              oh::EffectOf(chain, &longer) == std::string(e.effect));
        Check((std::string("mapping: no longer chain starts with ") + e.effect).c_str(), !longer);
    }
    // Every spell the jutsu rules know has a one-hand chain.
    for (int i = 0; i < jutsu::kSpells; ++i) {
        // Shuradō: Kanashibari has only the two-hand form (Jutsu.h SpellInfo twoHandsOnly).
        if (jutsu::InfoOf(static_cast<jutsu::Spell>(i))->twoHandsOnly) continue;
        bool found = false;
        for (const oh::Entry& e : oh::kTable) found = found || std::string(e.effect) == jutsu::SpellId(static_cast<jutsu::Spell>(i));
        Check((std::string("mapping: covers ") + jutsu::SpellId(static_cast<jutsu::Spell>(i))).c_str(), found);
    }
    bool longer = false;
    Check("mapping: out alone casts nothing, it waits", oh::EffectOf({oh::Tip::Out}, &longer) == nullptr && longer);
    Check("mapping: genjutsu is out then forward",
          std::string(oh::EffectOf({oh::Tip::Out, oh::Tip::Forward})) == "genjutsu");
    Check("mapping: the school's tips cast nothing alone",
          !oh::EffectOf({oh::Tip::In}) && !oh::EffectOf({oh::Tip::Back}) && !oh::EffectOf({oh::Tip::Out, oh::Tip::Back}) &&
              !oh::EffectOf({oh::Tip::Out, oh::Tip::In}));
    std::string clash;
    Check("mapping: no chain is another's or starts another's", oh::Collisions(&clash) == 0 && clash.empty());
    Check("mapping: forward forward is no spell", oh::EffectOf({oh::Tip::Forward, oh::Tip::Forward}) == nullptr);
}

void TestAngles() {
    float q0[4], q[4], fwd = 0, side = 0;
    const float forward[3] = {0.0f, 0.0f, -1.0f}, right[3] = {1.0f, 0.0f, 0.0f};
    Base(1, q0);
    Tipped(1, 90.0f, 0.0f, q);
    oh::TipAngles(q0, q, forward, right, &fwd, &side);
    Check("angles: forward 90", std::fabs(fwd - 90.0f) < 1.0f && std::fabs(side) < 1.0f);
    Tipped(1, 0.0f, -90.0f, q);
    oh::TipAngles(q0, q, forward, right, &fwd, &side);
    Check("angles: left 90", std::fabs(side + 90.0f) < 1.0f && std::fabs(fwd) < 1.0f);
    bool upright = false;
    Check("classify: the left hand to the left is out", oh::Classify(0.0f, -90.0f, 0, &upright) == oh::Tip::Out);
    Check("classify: the left hand to the right is in", oh::Classify(0.0f, 90.0f, 0, &upright) == oh::Tip::In);
    Check("classify: the right hand to the right is out", oh::Classify(0.0f, 90.0f, 1, &upright) == oh::Tip::Out);
    Check("classify: the right hand to the left is in", oh::Classify(0.0f, -90.0f, 1, &upright) == oh::Tip::In);
    Check("classify: back", oh::Classify(-80.0f, 10.0f, 1, &upright) == oh::Tip::Back);
    Check("classify: a diagonal is nothing", oh::Classify(70.0f, 60.0f, 1, &upright) == oh::Tip::None);
    oh::Classify(10.0f, 5.0f, 1, &upright);
    Check("classify: upright", upright);
}

void TestGenjutsuWithKatana() {
    // The katana in the right hand, the left a fist at the chest: out (left), upright, forward.
    oh::Recognizer r;
    const oh::Input in = Point(0);
    Seen s = Run(&r, in, 0.4f);
    Check("katana: the left hand's seal begins", s.entered && s.side == 0);
    Check("katana: the left grip is kept from the game", s.out.block[0] && !s.out.block[1]);
    s = Run(&r, Tip(in, 0, 0.0f, -90.0f), 0.4f);
    Check("katana: out accepted", s.accepted == 1 && s.last == oh::Tip::Out && s.cast.empty());
    s = Run(&r, in, 0.2f);
    s = Run(&r, Tip(in, 0, 90.0f, 0.0f), 0.4f);
    Check("katana: out then forward casts genjutsu", s.cast == "genjutsu");
    Check("katana: the seal ends after the cast", r.state() == oh::State::After);
    oh::Input let = in;
    let.hands.grip[0] = let.hands.trigger[0] = 0.0f;
    Run(&r, let, 0.1f);
    Check("katana: let go: idle", r.state() == oh::State::Idle);
}

// The tips of `words` one after the other, upright between; what they cast ("" nothing, `afterS`
// after the last included).
std::string Chain(oh::Recognizer* r, int side, const std::string& words, float afterS = 0.0f) {
    const oh::Input in = Point(side);
    Run(r, in, 0.4f);
    std::string cast;
    const std::vector<std::string> w = handsigns::Words(words);
    for (size_t i = 0; i < w.size(); ++i) {
        const float out = side == 0 ? -90.0f : 90.0f;
        const float fwd = w[i] == "forward" ? 90.0f : w[i] == "back" ? -90.0f : 0.0f;
        const float sideways = w[i] == "out" ? out : w[i] == "in" ? -out : 0.0f;
        const Seen s = Run(r, Tip(in, side, fwd, sideways), 0.3f);
        if (!s.cast.empty()) return s.cast + (i + 1 < w.size() ? " too soon" : "");
        if (i + 1 < w.size()) Run(r, in, 0.1f);
    }
    return Run(r, in, afterS).cast;
}

oh::Recognizer With(const jutsu::Registry& arts) {
    oh::Recognizer r;
    r.SetTable(jutsu::ActiveTips(arts));
    return r;
}

void TestSingles() {
    const jutsu::Registry today = testarts::Today();
    oh::Recognizer r = With(today);
    oh::Input in = Point(1);  // the right hand, the left holds a weapon
    Run(&r, in, 0.4f);
    Seen s = Run(&r, Tip(in, 1, 90.0f, 0.0f), 0.4f);
    Check("singles: right forward casts ghost_host", s.cast == "ghost_host");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, 0.0f, -90.0f), 0.22f);
    Check("singles today: the right hand to the left (in) casts Chi-Homura at once (Urami's stand-in), over a Reset",
          s.cast == "urami");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, -90.0f, 0.0f), 0.22f);
    Check("singles today: back casts Kemuri at once (Sumigakure's stand-in)", s.cast == "sumigakure");
    r.Reset();
    Run(&r, in, 0.4f);
    s = Run(&r, Tip(in, 1, 0.0f, 90.0f), 0.4f);
    Check("singles: out waits", s.accepted == 1 && s.cast.empty());
    s = Run(&r, Tip(in, 1, 0.0f, 90.0f), 2.5f);
    Check("singles: out held on, no second tip: a fizzle, not a second out", s.fizzled && s.cast.empty());
    s = Run(&r, Tip(in, 1, 30.0f, 0.0f), 0.1f);
    Check("singles: a short tip does not count", s.accepted == 0);
}

// Every art registered: every chain of the spell table casts its art, with either hand.
void TestArts() {
    const jutsu::Registry full = testarts::Full();
    for (const jutsu::SpellInfo& row : jutsu::kSpellTable) {
        if (!*row.signs1h) continue;
        for (int side = 0; side < 2; ++side) {
            oh::Recognizer r = With(full);
            Check((std::string("arts: ") + (side ? "right " : "left ") + row.signs1h + " casts " + row.id).c_str(),
                  Chain(&r, side, row.signs1h) == row.id);
        }
    }
    const oh::Table all = jutsu::ActiveTips(full);
    Check("arts: all registered, the table is the full one", all.count == oh::kChains && oh::Collisions(all) == 0);
}

// Nothing players have today is lost: each old spell by its own tips at every stage of the merge,
// until the art that takes its place is registered.
void TestStages() {
    const struct {
        const char* tips;
        const char* id;  // the id the seal casts
    } today[] = {{"forward", "ghost_host"}, {"back", "sumigakure"}, {"in", "urami"}, {"out forward", "genjutsu"},
                 {"out back", "ikazuchi"}, {"out in", "tsukumo"}, {"out out", "guide"}};
    const struct {
        const char* name;
        jutsu::Registry arts;
    } stages[] = {
        {"today", testarts::Today()},
        {"A5", testarts::With({"urami", "sumigakure"})},
        {"A5, A2", testarts::With({"urami", "sumigakure", "gofu", "hitodama"})},
        {"A2 alone", testarts::With({"gofu", "hitodama"})},
        {"A4 alone", testarts::With({"ikazuchi"})},
        {"A3 alone", testarts::With({"onibi", "tsukumo"})},
    };
    for (const auto& stage : stages) {
        for (const auto& t : today) {
            jutsu::Spell s = jutsu::Spell::Count;
            jutsu::SpellOfId(t.id, &s);
            if (jutsu::OldOf(s) && !jutsu::StandsFor(stage.arts, s)) continue;
            const std::string name = std::string("stage ") + stage.name + ": " + t.tips + " casts " + t.id;
            oh::Recognizer r = With(stage.arts);
            Check(name.c_str(), Chain(&r, 1, t.tips, 1.6f) == t.id);
            // ... or when the hand lets go after it.
            oh::Recognizer l = With(stage.arts);
            std::string cast = Chain(&l, 1, t.tips);
            if (cast.empty()) {
                oh::Input let = Point(1);
                let.hands.grip[1] = let.hands.trigger[1] = 0.0f;
                cast = Run(&l, let, 0.1f).cast;
            }
            Check((name + ", and let go").c_str(), cast == t.id);
        }
        for (int i = 0; i < jutsu::kSpells; ++i) {
            const jutsu::Spell s = static_cast<jutsu::Spell>(i);
            if (!stage.arts.Of(s) || jutsu::StandsFor(stage.arts, s) || jutsu::InfoOf(s)->twoHandsOnly) continue;
            const jutsu::SignsNow now = jutsu::ActiveSigns(stage.arts);
            oh::Recognizer r = With(stage.arts);
            Check((std::string("stage ") + stage.name + ": tips that cast " + jutsu::SpellId(s)).c_str(),
                  Chain(&r, 1, now.signs1h[i], 1.6f) == jutsu::SpellId(s));
        }
    }
    Check("today: seven chains, none in another's way", jutsu::ActiveTips(testarts::Today()).count == 7 &&
                                                            oh::Collisions(jutsu::ActiveTips(testarts::Today())) == 0);
}

// The owner's one-hand seals from the log (owner_signs.h), the hand's tips from one sample to the next.
void TestOwnerReplay() {
    const jutsu::Registry today = testarts::Today();
    for (const ownersigns::Tips& t : ownersigns::kTips) {
        oh::Recognizer r = With(today);
        oh::Input in = Point(t.hand);
        in.hold = 0.15f;
        in.timeout = 2.7f;
        Run(&r, in, 0.4f);
        std::string cast;
        int ms = -1, k = 0;
        for (float at = 0.0f; cast.empty() && at <= static_cast<float>(t.castMs + 100); at += 1000.0f * kFrame) {
            while (k + 1 < t.count && t.samples[k + 1][0] <= at) ++k;
            const float* a = t.samples[k];
            const float* b = t.samples[k + 1 < t.count ? k + 1 : k];
            const float f = b[0] > a[0] ? std::fmin(1.0f, std::fmax(0.0f, (at - a[0]) / (b[0] - a[0]))) : 0.0f;
            // One turn about the axis both parts make (TipAngles reads them back).
            const float fwd = a[1] + f * (b[1] - a[1]), sd = a[2] + f * (b[2] - a[2]);
            const float n = std::sqrt(fwd * fwd + sd * sd);
            oh::Input now = in;
            if (n > 0.01f) {
                float base[4], turn[4];
                Base(t.hand, base);
                AxisAngle(-fwd / n, 0.0f, -sd / n, n, turn);
                handsigns::Multiply(turn, base, now.turn[t.hand]);
            }
            now.dt = kFrame;
            const oh::Output o = r.Update(now);
            if (o.cast) {
                jutsu::Spell s = jutsu::Spell::Count;
                jutsu::SpellOfId(o.cast, &s);
                const jutsu::OldSpell* old = jutsu::StandsFor(today, s);
                cast = old ? old->id : o.cast;
                ms = static_cast<int>(at);
            }
        }
        std::printf("  owner %s: the log cast %s at %d ms; now %s at %d ms\n", t.when, t.cast, t.castMs, cast.c_str(), ms);
        Check((std::string("owner: ") + t.when + ": the same cast, within 60 ms").c_str(),
              cast == t.cast && std::abs(ms - t.castMs) <= 60);
    }
}

void TestRefusals() {
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.free[0] = false;
        Check("refuse: a hand that holds something", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.hands.at[0][0] = -0.25f;
        Check("refuse: the hand off to the side", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.hands.trigger[0] = 0.0f;
        in.rest[0] = 0;
        Check("refuse: the grip alone (a grab's), not a fist", !Run(&r, in, 0.6f).entered);
        in.rest[0] = -1;
        Check("refuse: the grip alone with no thumb-rest sensor", !Run(&r, in, 0.6f).entered);
    }
    {
        // 16:10:17: the right hand holds the katana in front of the chest, the left closes its
        // grip on the hilt 2 cm from it to two-hand it (the trigger let go): a grab, never a seal.
        oh::Recognizer r;
        oh::Input in = Point(0);
        const float hilt[3] = {0.0f, 1.30f, -0.30f};
        std::memcpy(in.hands.at[1], hilt, sizeof(hilt));
        in.hands.at[0][0] = 0.0f;
        in.hands.at[0][1] = 1.30f;
        in.hands.at[0][2] = -0.28f;
        in.hands.trigger[0] = 0.0f;
        in.rest[0] = 0;
        const Seen s = Run(&r, in, 1.0f);
        Check("refuse: two-handing the katana's hilt (the logged case)", !s.entered);
        Check("refuse: two-handing: the left grip goes to the game", !s.out.block[0] && !s.out.block[1]);
        in.rest[0] = 1;
        Check("refuse: two-handing with the thumb on the rest but no trigger", !Run(&r, in, 1.0f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.rest[0] = 0;
        Check("refuse: a fist with the thumb off the rest", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.rest[0] = -1;
        Check("no sensor: the fist at 0.35 s is not yet a seal", !Run(&r, in, 0.35f).entered);
        Check("no sensor: the fist held 0.5 s seals", Run(&r, in, 0.25f).entered);
    }
    {
        // No thumb rest (ThumbSense.h): the thumb on the stick stands in, held 0.5 s.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.stickThumb[0] = true;
        Check("stick thumb: the fist at 0.35 s is not yet a seal", !Run(&r, in, 0.35f).entered);
        Check("stick thumb: the fist held 0.5 s seals", Run(&r, in, 0.25f).entered);
    }
    {
        // ... and the thumb off the stick (or pushing it) is no seal, however long.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.stickThumb[0] = true;
        in.rest[0] = 0;
        Check("stick thumb: a fist with the thumb off the stick", !Run(&r, in, 1.0f).entered);
    }
    {
        // A grab with the thumb on the stick: the hand is not free (a hilt, a rein, a gadget).
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.stickThumb[0] = true;
        in.free[0] = false;
        Check("stick thumb: a grab (the hand not free) never seals", !Run(&r, in, 1.0f).entered);
    }
    {
        // The grip alone with the thumb on the stick (a grab's): not a fist.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.stickThumb[0] = true;
        in.hands.trigger[0] = 0.0f;
        Check("stick thumb: the grip alone never seals", !Run(&r, in, 1.0f).entered);
    }
    {
        // A grab that moves through the chest with the thumb on the stick: not still.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.stickThumb[0] = true;
        in.dt = kFrame;
        bool entered = false;
        for (int i = 0; i < 90; ++i) {
            in.hands.at[0][2] = -0.15f + 0.01f * static_cast<float>(i % 4);
            entered = entered || r.Update(in).entered;
        }
        Check("stick thumb: a hand moving at the chest never seals", !entered);
    }
    {
        // A fist that moves through the chest (a punch's path) is not held still.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.dt = kFrame;
        bool entered = false;
        for (int i = 0; i < 60; ++i) {
            in.hands.at[0][2] = -0.15f + 0.01f * static_cast<float>(i % 4);  // 0.9 m/s back and forth
            entered = entered || r.Update(in).entered;
        }
        Check("refuse: a fist moving at the chest", !entered);
    }
    {
        // A punch, then the fist straight back at the chest: not before kPunchS.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.dt = kFrame;
        oh::Input punch = in;
        punch.hands.at[0][2] = -0.55f;
        r.Update(in);
        r.Update(punch);  // 36 m/s
        bool early = false;
        for (int i = 0; i < 30; ++i) early = early || r.Update(in).entered;  // 0.33 s
        Check("refuse: just after a punch", !early);
        Check("after a punch: held on, it seals", Run(&r, in, 0.4f).entered);
    }
    {
        // Both fists at the chest but not knuckle to knuckle: the fist seal forming, not one hand.
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.free[1] = true;
        in.rest[1] = 1;
        std::memcpy(in.hands.at[1], in.hands.at[0], sizeof(in.hands.at[0]));
        in.hands.at[1][0] = 0.12f;
        const Seen s = Run(&r, in, 0.6f);
        Check("refuse: the other free fist near (the fist seal's)", !s.entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.busy.clap = true;
        Check("refuse: the clap's stance", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        in.on = false;
        Check("refuse: hand signs off", !Run(&r, in, 0.6f).entered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Check("cancel: entered", Run(&r, in, 0.4f).entered);
        oh::Input let = in;
        let.hands.grip[0] = 0.0f;
        Check("cancel: the grip let go", Run(&r, let, 0.1f).cancelled == oh::Cancel::Grip);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Run(&r, in, 0.4f);
        oh::Input away = in;
        away.hands.at[0][2] = -0.6f;
        Check("cancel: the hand left the chest", Run(&r, away, 0.5f).cancelled == oh::Cancel::Left);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(0);
        Run(&r, in, 0.4f);
        oh::Input took = in;
        took.free[0] = false;
        Check("cancel: the hand took something", Run(&r, took, 0.1f).cancelled == oh::Cancel::NotFree);
    }
}


// Both fists knuckle to knuckle at the chest: the left controller pointing right (-Z to +X), the
// right one pointing left, 10 cm apart.
oh::Input Fists() {
    oh::Input in;
    in.on = true;
    in.inPlay = true;
    in.hold = 0.2f;
    vrmenu::Hands& h = in.hands;
    h.valid[0] = h.valid[1] = true;
    h.headValid = true;
    h.head[1] = 1.6f;
    const float at[2][3] = {{-0.05f, 1.32f, -0.20f}, {0.05f, 1.32f, -0.20f}};
    std::memcpy(h.at, at, sizeof(at));
    h.grip[0] = h.grip[1] = h.trigger[0] = h.trigger[1] = 1.0f;
    in.free[0] = in.free[1] = true;
    in.turnValid[0] = in.turnValid[1] = true;
    AxisAngle(0.0f, 1.0f, 0.0f, -90.0f, in.turn[0]);
    AxisAngle(0.0f, 1.0f, 0.0f, 90.0f, in.turn[1]);
    return in;
}

// Both fists turned in the world (as Tipped, from the fists' own turns).
oh::Input FistsTipped(oh::Input in, float fwd, float right) {
    const oh::Input base = Fists();
    for (int s = 0; s < 2; ++s) {
        float f[4], r[4], t[4];
        AxisAngle(1.0f, 0.0f, 0.0f, -fwd, f);
        AxisAngle(0.0f, 0.0f, 1.0f, -right, r);
        handsigns::Multiply(f, base.turn[s], t);
        handsigns::Multiply(r, t, in.turn[s]);
    }
    return in;
}

// Raiken's stance (RAIKEN-POSE-2026-12-11.md; feat/raiken Raiken.h: each fist 10-36 cm to its own
// side of the head, -10..20 cm ahead, 28-60 cm below, the ranges scaled 0.75..1.35): both fists
// chambered at the ribs, 44 cm apart.
oh::Input Raiken() {
    oh::Input in = Fists();
    const float at[2][3] = {{-0.20f, 1.16f, -0.02f}, {0.24f, 1.19f, -0.06f}};
    std::memcpy(in.hands.at, at, sizeof(at));
    float down[4];
    AxisAngle(1.0f, 0.0f, 0.0f, -60.0f, down);  // the fists ahead, knuckles forward and down
    std::memcpy(in.turn[0], down, sizeof(down));
    std::memcpy(in.turn[1], down, sizeof(down));
    return in;
}

// Raiken.h's stance ranges (copied: not on this branch), at its smallest scale: whether a hand at
// `at` (the head at 0, 1.6, 0 looking down -Z) is in them.
bool InRaikenRange(const float at[3], int side) {
    const float scale = 0.75f;
    const float ahead = -at[2] * 100.0f, out = (side == 0 ? -at[0] : at[0]) * 100.0f,
                below = (1.6f - at[1]) * 100.0f;
    return ahead >= -10.0f * 1.35f && ahead <= 20.0f * 1.35f && out >= 10.0f * scale &&
           out <= 36.0f * 1.35f && below >= 28.0f * scale && below <= 60.0f * 1.35f;
}

void TestFistSeal() {
    const oh::Input fists = Fists();
    Check("fist: the shape", oh::Knuckles(fists.hands, fists.turn) && oh::FistsAtChest(fists.hands, fists.turn));
    {
        // Palms together (both pointing ahead) is the clap's, not the fists'.
        oh::Input clap = fists;
        AxisAngle(0.0f, 1.0f, 0.0f, 0.0f, clap.turn[0]);
        AxisAngle(0.0f, 1.0f, 0.0f, 0.0f, clap.turn[1]);
        Check("fist: palms together is not knuckles", !oh::Knuckles(clap.hands, clap.turn));
    }
    {
        const oh::Input r = Raiken();
        Check("fist: Raiken's stance is not the fist seal", !oh::Knuckles(r.hands, r.turn));
        oh::Recognizer rec;
        Check("fist: Raiken's stance never enters", !Run(&rec, r, 1.0f).entered);
        oh::Input thumbs = r;
        thumbs.rest[0] = thumbs.rest[1] = 1;
        oh::Recognizer rec2;
        Check("fist: Raiken's stance with the thumbs on the rests never enters (one hand or two)",
              !Run(&rec2, thumbs, 1.0f).entered);
        oh::Input one = thumbs;  // one fist chambered, the other holding the katana
        one.free[1] = false;
        oh::Recognizer rec3;
        Check("fist: one fist chambered at the ribs is not the one-hand seal", !Run(&rec3, one, 1.0f).entered);
        Check("fist: Raiken's capture is in Raiken's ranges (the mirror is right)",
              InRaikenRange(r.hands.at[0], 0) && InRaikenRange(r.hands.at[1], 1));
        Check("fist: the fist seal is out of Raiken's ranges (each fist 5 cm off the middle)",
              !InRaikenRange(fists.hands.at[0], 0) && !InRaikenRange(fists.hands.at[1], 1));
    }
    {
        // The clap's recognizer: the same buttons and place, side by side, so without the gate it
        // would take the fists as a clap.
        handsigns::Recognizer clap;
        handsigns::Config config = handsigns::Parse(true, handsigns::kBetaTable);
        clap.SetConfig(config);
        handsigns::Input in;
        in.inPlay = true;
        in.hands = fists.hands;
        in.turnValid[0] = in.turnValid[1] = true;
        std::memcpy(in.turn, fists.turn, sizeof(in.turn));
        in.dt = kFrame;
        bool entered = false;
        for (int i = 0; i < 60; ++i) entered = entered || clap.Update(in).entered;
        Check("fist: without the gate the clap would take the fists", entered);
        handsigns::Recognizer gated;
        gated.SetConfig(config);
        in.fistShape = true;
        entered = false;
        for (int i = 0; i < 60; ++i) {
            const handsigns::Output o = gated.Update(in);
            entered = entered || o.entered || gated.state() != handsigns::State::Idle;
        }
        Check("fist: with the fist shape the clap never forms", !entered);
    }
    {
        oh::Recognizer r;
        oh::Input withRests = fists;
        withRests.rest[0] = withRests.rest[1] = 1;
        Seen s = Run(&r, withRests, 0.4f);
        Check("fist: the seal begins (thumbs on the rests: still the fist seal)", s.entered && r.fist());
        Check("fist: both hands kept from the game", s.out.block[0] && s.out.block[1] && s.out.fist);
        s = Run(&r, FistsTipped(fists, 90.0f, 0.0f), 0.4f);
        Check("fist: both forward casts ghost_host", s.cast == "ghost_host");
    }
    {
        oh::Recognizer r;
        Run(&r, fists, 0.4f);
        bool empowered = false;
        oh::Input step = FistsTipped(fists, 0.0f, 90.0f);
        step.dt = kFrame;
        for (int i = 0; i < 36; ++i) empowered = empowered || r.Update(step).empowered;
        Check("fist: to the right is out (waits)", r.chain().size() == 1 && r.chain()[0] == oh::Tip::Out);
        Run(&r, fists, 0.2f);
        step = FistsTipped(fists, 90.0f, 0.0f);
        step.dt = kFrame;
        const char* cast = nullptr;
        for (int i = 0; i < 36; ++i) {
            const oh::Output o = r.Update(step);
            if (o.cast) {
                cast = o.cast;
                empowered = o.empowered;
            }
        }
        Check("fist: out then forward casts genjutsu, empowered",
              cast && std::string(cast) == "genjutsu" && empowered);
    }
    {
        oh::Recognizer r;
        oh::Input in = Point(1);
        Run(&r, in, 0.4f);
        bool empowered = true;
        oh::Input step = Tip(in, 1, 90.0f, 0.0f);
        step.dt = kFrame;
        for (int i = 0; i < 36; ++i) {
            const oh::Output o = r.Update(step);
            if (o.cast) empowered = o.empowered;
        }
        Check("fist: a one-hand cast is not empowered", !empowered);
    }
    {
        oh::Recognizer r;
        Run(&r, fists, 0.4f);
        oh::Input open = fists;
        open.hands.trigger[0] = 0.0f;
        Check("fist: a fist opened ends it", Run(&r, open, 0.1f).cancelled == oh::Cancel::Grip);
    }
    {
        oh::Recognizer r;
        oh::Input in = fists;
        in.free[0] = false;
        // The right fist alone on the centre line, the left holding: the one-hand seal, never the fist's.
        const Seen s = Run(&r, in, 0.6f);
        Check("fist: a hand that holds something: no fist seal", !s.out.fist && !r.fist());
    }
}

void TestEmpowered() {
    using jutsu::Spell;
    Check("power: plain is x1", jutsu::PowerOf(Spell::Hachiman, false) == 1.0f);
    Check("power: ghost host 6 -> 8 ghosts (capped)",
          jutsu::Empowered(6, jutsu::PowerOf(Spell::GhostHost, true), 8) == 8);
    // The old spells keep their own powers while they stand in (JutsuArts.h PowerNow); the arts have theirs.
    const jutsu::Registry now = testarts::Today();
    const jutsu::Registry full = testarts::Full();
    Check("power: one hand is x1 always", jutsu::PowerNow(now, Spell::Urami, false) == 1.0f);
    Check("power: gofu 3 -> 5 talismans", jutsu::Empowered(3, jutsu::PowerNow(full, Spell::Gofu, true), 5) == 5);
    Check("power: tsukumo 3 -> 5 kunai", jutsu::Empowered(3, jutsu::PowerNow(full, Spell::Tsukumo, true), 5) == 5);
    Check("power: hitodama 25% -> 37.5%",
          std::fabs(jutsu::EmpoweredShare(0.25f, jutsu::PowerNow(full, Spell::Hitodama, true)) - 0.375f) < 1e-4f);
    Check("power: ikazuchi x2, urami x1.5", jutsu::PowerNow(full, Spell::Ikazuchi, true) == 2.0f &&
                                                 jutsu::PowerNow(full, Spell::Urami, true) == 1.5f);
    Check("power: ghost host 4 -> 6 ghosts", jutsu::Empowered(4, jutsu::PowerOf(Spell::GhostHost, true), 8) == 6);
    Check("power: hachiman 3 -> 5 cuts",
          jutsu::Empowered(jutsu::hachiman::kMostCuts, jutsu::PowerNow(now, Spell::Hachiman, true),
                           jutsu::hachiman::kMostCutsEmpowered) == 5);
    Check("power: kemuri three smoke bombs", jutsu::Empowered(1, jutsu::PowerNow(now, Spell::Kemuri, true), 3) == 3);
    Check("power: kemuri plain one", jutsu::Empowered(1, jutsu::PowerOf(Spell::Kemuri, false), 3) == 1);
    Check("power: chi-homura heal 25% -> 50%",
          std::fabs(jutsu::EmpoweredShare(0.25f, jutsu::PowerNow(now, Spell::ChiHomura, true)) - 0.5f) < 1e-4f);
    Check("power: a share at most 1", jutsu::EmpoweredShare(0.8f, 2.0f) == 1.0f);
    Check("power: guide x1", jutsu::PowerOf(Spell::Guide, true) == 1.0f);
    // The cost: x1.25 when empowered.
    jutsu::Config c;
    jutsu::Book book;
    jutsu::Situation in;
    in.resolveKnown = true;
    in.resolve = 2.2f;
    Check("cost: ikazuchi plain 2 of 2.2", book.Decide(Spell::Ikazuchi, c, in).refusal == jutsu::Refusal::None &&
                                              std::fabs(book.Decide(Spell::Ikazuchi, c, in).resolve - 2.0f) < 1e-4f);
    const jutsu::Decision d = book.Decide(Spell::Ikazuchi, c, in, true);
    Check("cost: ikazuchi empowered needs 2.5", d.refusal == jutsu::Refusal::Resolve && std::fabs(d.need - 2.5f) < 1e-4f);
    in.resolve = 4.0f;
    Check("cost: ikazuchi empowered spends 2.5",
          std::fabs(book.Decide(Spell::Ikazuchi, c, in, true).resolve - 2.5f) < 1e-4f);
    // Hachiman's plan: five foes in a line, 3 planned plain, 5 empowered.
    namespace hm = jutsu::hachiman;
    hm::Foe foes[6];
    for (int i = 0; i < 6; ++i) {
        foes[i].dx = 300.0f * static_cast<float>(i + 1);
        foes[i].dy = 0.0f;
        foes[i].ok = true;
    }
    int order[hm::kMostCutsEmpowered] = {};
    Check("hachiman: plain plans 3", hm::Plan(foes, 6, order) == 3);
    Check("hachiman: empowered plans 5", hm::Plan(foes, 6, order, 5) == 5 && order[4] == 4);
    hm::Chain chain;
    chain.Start(5, 1000);
    Check("hachiman: a chain of 5", chain.cuts() == 5);
    hm::StepIn step;
    step.now = 1000 + hm::kChainMostMs + 1;
    Check("hachiman: 5 cuts get more time", chain.Step(step).act != hm::Act::TimedOut);
    // The dog: 30 s when empowered.
    namespace sd = jutsu::spiritdog;
    sd::Life life;
    life.Made(0, static_cast<uint64_t>(sd::kOutMs * 1.5));
    sd::In a;
    a.now = 1000;
    a.appeared = true;
    life.Step(a);
    sd::In later;
    later.now = 1000 + sd::kOutMs + 1;
    Check("dog: empowered still out after 20 s", life.Step(later) == sd::Do::Nothing);
    later.now = 1000 + static_cast<uint64_t>(sd::kOutMs * 1.5);
    Check("dog: empowered let go at 30 s", life.Step(later) == sd::Do::Release);
    // Genjutsu's heal.
    namespace gj = tsv::genjutsu;
    Check("genjutsu: healed to half", std::fabs(gj::HealTo(10.0f, 120.0f, gj::kKeepShare * 2.0f) - 60.0f) < 1e-3f);
    Check("genjutsu: never down", gj::HealTo(90.0f, 120.0f, 0.5f) == 90.0f);
}

}  // namespace

int main() {
    TestMapping();
    TestAngles();
    TestGenjutsuWithKatana();
    TestSingles();
    TestArts();
    TestStages();
    TestOwnerReplay();
    TestRefusals();
    TestFistSeal();
    TestEmpowered();
    std::printf("one_hand_seal_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
