// Offline checks for a hit on a corpse (src/game/CorpseHit.h, corpse_hits.txt, 2026-12-18):
// 1. corpse_hits.txt's words (no file: nothing; the file: all of it; each word; bad values kept out).
// 2. Judge: a blade entering fast enough is a slash (light or firm), a drag or a body already in the
//    blade is not, the gap per corpse, a fist's and a foot's closing speed, another corpse never.
// 3. KickOf: along the motion, scaled by speed and `kick`, at least the jolt, capped; none without
//    a direction or with no_kick.
// 4. BladeHand and PulseOf.
// 5. CuesOf: the slash's cue, a firm slash's second layer, the strike's thud, `none` and no_sound.
// 6. A sleeping corpse slashed: the kick wakes him and moves the struck arm, more than his middle.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/CorpseHit.h"

using namespace tsv::ragdoll;
using namespace tsv::ragdoll::corpsehit;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(const char* name, bool ok) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", name);
    }
}
bool Near(float a, float b, float t) { return std::fabs(a - b) <= t; }

alive::Contact ContactOf(Vec3 rel, Vec3 normal = V3(1, 0, 0)) {
    alive::Contact c;
    c.met = true;
    c.at = V3(0, 0, 1);
    c.normal = normal;
    c.rel = rel;
    c.depth = 0.01f;
    return c;
}

void TestWords() {
    const Settings none = Parse(false, "");
    Check("words: no file is nothing", !none.on);
    const Settings plain = Parse(true, "");
    Check("words: the file is all of it", plain.on && plain.sound && plain.kick && plain.blood && plain.pulse);
    Check("words: the defaults", Near(plain.slash, 300.0f, 1e-3f) && Near(plain.strike, 300.0f, 1e-3f) &&
                                     Near(plain.foot, 600.0f, 1e-3f) && Near(plain.firm, 700.0f, 1e-3f) &&
                                     Near(plain.kickScale, 1.0f, 1e-6f) && Near(plain.jolt, 0.3f, 1e-6f) &&
                                     Near(plain.bounce, 0.6f, 1e-6f) &&
                                     Near(plain.gapMs, 250.0f, 1e-3f) && plain.cue == kSlashCue &&
                                     plain.wet == kWetCue && plain.thud == kThudCue);
    const Settings off = Parse(true, "off");
    Check("words: off", !off.on);
    const Settings s = Parse(true,
                             "no_sound no_kick no_blood no_pulse slash 400 strike 350 foot 800 firm 900 kick 2 "
                             "jolt 0.5 bounce 0.2 gap 500 pulse 1.5 cue wpn_hero_katana_slice wet none thud none");
    Check("words: each", s.on && !s.sound && !s.kick && !s.blood && !s.pulse && Near(s.slash, 400.0f, 1e-3f) &&
                             Near(s.strike, 350.0f, 1e-3f) && Near(s.foot, 800.0f, 1e-3f) &&
                             Near(s.firm, 900.0f, 1e-3f) && Near(s.kickScale, 2.0f, 1e-6f) &&
                             Near(s.jolt, 0.5f, 1e-6f) && Near(s.bounce, 0.2f, 1e-6f) && Near(s.gapMs, 500.0f, 1e-3f) &&
                             Near(s.pulseScale, 1.5f, 1e-6f) && s.cue == "wpn_hero_katana_slice" && s.wet.empty() &&
                             s.thud.empty());
    const Settings bad = Parse(true, "slash 9 kick 50 jolt 4 gap 1 cue Bad-Name pulse x");
    Check("words: out of range or bad, the default kept",
          Near(bad.slash, 300.0f, 1e-3f) && Near(bad.kickScale, 1.0f, 1e-6f) && Near(bad.jolt, 0.3f, 1e-6f) &&
              Near(bad.gapMs, 250.0f, 1e-3f) && bad.cue == kSlashCue && Near(bad.pulseScale, 1.0f, 1e-6f));
    char text[512];
    Check("words: described", Describe(plain, text, sizeof(text)) > 0 && std::strstr(text, "on:") &&
                                  Describe(none, text, sizeof(text)) > 0 && std::strstr(text, "off"));
}

void TestJudge() {
    const Settings s = Parse(true, "");
    const double never = 1e9;
    const Hit light = Judge(s, alive::By::Blade, ContactOf(V3(0, 5.0f, 0)), false, never);
    Check("judge: a 5 m/s blade entering is a light slash", light.hit && light.tier == Tier::Light &&
                                                              Near(light.speed, 5.0f, 1e-4f));
    const Hit firm = Judge(s, alive::By::Blade, ContactOf(V3(0, 0, -9.0f)), false, never);
    Check("judge: a 9 m/s blade is a firm slash", firm.hit && firm.tier == Tier::Firm && firm.gain > light.gain);
    Check("judge: the gain is bounded", Near(Judge(s, alive::By::Blade, ContactOf(V3(30, 0, 0)), false, never).gain,
                                             1.0f, 1e-6f) &&
                                            Near(Judge(s, alive::By::Blade, ContactOf(V3(3.1f, 0, 0)), false, never)
                                                     .gain,
                                                 kLeastGain, 0.06f));
    Check("judge: a slow drag is nothing", !Judge(s, alive::By::Blade, ContactOf(V3(2.0f, 0, 0)), false, never).hit);
    Check("judge: a body already in the blade is nothing",
          !Judge(s, alive::By::Blade, ContactOf(V3(9, 0, 0)), true, never).hit);
    Check("judge: within the gap nothing, after it a hit",
          !Judge(s, alive::By::Blade, ContactOf(V3(9, 0, 0)), false, 0.2).hit &&
              Judge(s, alive::By::Blade, ContactOf(V3(9, 0, 0)), false, 0.26).hit);
    Check("judge: another corpse is never a hit", !Judge(s, alive::By::Body, ContactOf(V3(9, 0, 0)), false, never).hit);
    Check("judge: no contact, nothing", !Judge(s, alive::By::Blade, alive::Contact{}, false, never).hit);
    Check("judge: off, nothing", !Judge(Parse(true, "off"), alive::By::Blade, ContactOf(V3(9, 0, 0)), false, never).hit);
    // A fist: its closing speed (into him), not its speed across him.
    Check("judge: a 4 m/s fist into him is a strike",
          Judge(s, alive::By::Hand, ContactOf(V3(4, 0, 0), V3(1, 0, 0)), false, never).hit);
    Check("judge: a 4 m/s fist across him is not",
          !Judge(s, alive::By::Hand, ContactOf(V3(0, 4, 0), V3(1, 0, 0)), false, never).hit);
    Check("judge: a strike is never firm",
          Judge(s, alive::By::Hand, ContactOf(V3(9, 0, 0)), false, never).tier == Tier::Light);
    Check("judge: a 4 m/s foot is no kick, a 7 m/s one is",
          !Judge(s, alive::By::Foot, ContactOf(V3(4, 0, 0)), false, never).hit &&
              Judge(s, alive::By::Foot, ContactOf(V3(7, 0, 0)), false, never).hit);
    Check("judge: a NaN motion is nothing",
          !Judge(s, alive::By::Blade, ContactOf(V3(NAN, 0, 0)), false, never).hit);
}

void TestKick() {
    const Settings s = Parse(true, "");
    const alive::Contact c = ContactOf(V3(0, 8, 0));
    const Vec3 j = KickOf(s, alive::By::Blade, c, 8.0f);
    Check("kick: along the blade's motion", j.y > 0.0f && Near(j.x, 0.0f, 1e-4f) && Near(j.z, 0.0f, 1e-4f));
    Check("kick: speed x the blade's mass", Near(Length(j), 8.0f * kKickMassBlade, 1e-3f));
    const Vec3 slow = KickOf(s, alive::By::Blade, ContactOf(V3(0, 1, 0)), 1.0f);
    Check("kick: at least the jolt", Near(Length(slow), kLeastKick, 1e-3f));
    const Vec3 fast = KickOf(s, alive::By::Foot, ContactOf(V3(0, 40, 0)), 40.0f);
    Check("kick: capped", Near(Length(fast), kMostKick, 1e-3f));
    const Vec3 twice = KickOf(Parse(true, "kick 2"), alive::By::Blade, c, 8.0f);
    Check("kick: x kick", Near(Length(twice), 2.0f * Length(j), 1e-3f));
    Check("kick: a foot pushes more than a fist", Length(KickOf(s, alive::By::Foot, c, 8.0f)) >
                                                      Length(KickOf(s, alive::By::Hand, c, 8.0f)));
    Check("kick: no_kick or kick 0, none", Length(KickOf(Parse(true, "no_kick"), alive::By::Blade, c, 8.0f)) == 0.0f &&
                                               Length(KickOf(Parse(true, "kick 0"), alive::By::Blade, c, 8.0f)) == 0.0f);
    Check("kick: no direction, none", Length(KickOf(s, alive::By::Blade, ContactOf(Vec3{}), 8.0f)) == 0.0f);
    // A chop straight down on a man lying on the ground: he rebounds (up), never pressed into it.
    const Vec3 chop = KickOf(s, alive::By::Blade, ContactOf(V3(0, 0, -8)), 8.0f);
    Check("kick: a chop down rebounds him", chop.z > 0.0f && Near(Length(chop), 8.0f * kKickMassBlade, 1e-3f));
    const Vec3 slant = KickOf(s, alive::By::Blade, ContactOf(V3(6, 0, -8)), 10.0f);
    Check("kick: a slanted chop keeps its way along the ground", slant.x > 0.0f && slant.z > 0.0f &&
                                                                  slant.z < slant.x);
    Check("kick: `bounce 0`, a chop straight down: none (it would only press him into the ground)",
          Length(KickOf(Parse(true, "bounce 0"), alive::By::Blade, ContactOf(V3(0, 0, -8)), 8.0f)) == 0.0f);
    const Vec3 up = KickOf(s, alive::By::Blade, ContactOf(V3(0, 0, 8)), 8.0f);
    Check("kick: an upward cut stays upward", up.z > 0.0f && Near(up.z, Length(up), 1e-3f));
}

void TestHandAndPulse() {
    const Vec3 left = V3(0, 0.3f, 1.2f), right = V3(0, -0.3f, 1.2f);
    Check("hand: the hand nearer the hilt", BladeHand(V3(0, -0.25f, 1.2f), true, left, true, right) == 1 &&
                                                 BladeHand(V3(0, 0.2f, 1.1f), true, left, true, right) == 0);
    Check("hand: one known, that one", BladeHand(V3(0, -0.3f, 1.2f), true, left, false, right) == 0);
    Check("hand: none known, none", BladeHand(V3(0, 0, 1), false, left, false, right) == -1);
    Check("hand: no hilt, the right", BladeHand(V3(NAN, 0, 0), true, left, true, right) == 1);
    const Settings s = Parse(true, "");
    const Hit light = Judge(s, alive::By::Blade, ContactOf(V3(4, 0, 0)), false, 1e9);
    const Hit firm = Judge(s, alive::By::Blade, ContactOf(V3(11, 0, 0)), false, 1e9);
    const float pl = PulseOf(s, alive::By::Blade, light), pf = PulseOf(s, alive::By::Blade, firm);
    Check("pulse: a firm slash's stronger, at least 0.6", pf > pl && pf >= 0.6f && pl > 0.25f && pf <= 1.0f);
    Check("pulse: a foot none", PulseOf(s, alive::By::Foot, firm) == 0.0f);
    Check("pulse: no_pulse none", PulseOf(Parse(true, "no_pulse"), alive::By::Blade, firm) == 0.0f);
    Check("pulse: x pulse, at most 1", PulseOf(Parse(true, "pulse 2"), alive::By::Blade, firm) == 1.0f &&
                                           Near(PulseOf(Parse(true, "pulse 0.5"), alive::By::Blade, light), pl * 0.5f,
                                                1e-5f));
    Check("pulse: no hit none", PulseOf(s, alive::By::Blade, Hit{}) == 0.0f);
}

void TestCues() {
    const Settings s = Parse(true, "");
    const Hit light = Judge(s, alive::By::Blade, ContactOf(V3(4, 0, 0)), false, 1e9);
    const Hit firm = Judge(s, alive::By::Blade, ContactOf(V3(11, 0, 0)), false, 1e9);
    const Cues l = CuesOf(s, alive::By::Blade, light);
    Check("cues: a light slash, the slash's cue", l.count == 1 && l.id[0] == tsv::fxcat::NameHash(kSlashCue) &&
                                                     std::strcmp(l.name[0], kSlashCue) == 0);
    const Cues f = CuesOf(s, alive::By::Blade, firm);
    Check("cues: a firm one, the wet layer too", f.count == 2 && f.id[1] == tsv::fxcat::NameHash(kWetCue));
    const Hit strike = Judge(s, alive::By::Hand, ContactOf(V3(5, 0, 0)), false, 1e9);
    const Cues t = CuesOf(s, alive::By::Hand, strike);
    Check("cues: a strike, the thud", t.count == 1 && t.id[0] == tsv::fxcat::NameHash(kThudCue));
    Check("cues: `wet none`", CuesOf(Parse(true, "wet none"), alive::By::Blade, firm).count == 1);
    Check("cues: `thud none`", CuesOf(Parse(true, "thud none"), alive::By::Hand, strike).count == 0);
    Check("cues: no_sound", CuesOf(Parse(true, "no_sound"), alive::By::Blade, firm).count == 0);
    Check("cues: no hit", CuesOf(s, alive::By::Blade, Hit{}).count == 0);
    // The hash the audio spawn takes (EffectCatalogue.h): the shield sounds' table names this cue too.
    Check("cues: the name hash is the game's (h*101+c)", tsv::fxcat::NameHash("ab") == 'a' * 101u + 'b');
}

// A man standing at the origin, facing +X (left +Y), in metres (as ragdoll_alive_selftest's).
Pose Standing() {
    const Vec3 at[kRoles] = {
        V3(0, 0, 1.00f),      V3(0, 0, 1.10f),      V3(0, 0, 1.30f),      V3(0, 0, 1.50f),
        V3(0, 0, 1.62f),      V3(0, 0.20f, 1.45f),  V3(0, 0.22f, 1.16f),  V3(0, 0.23f, 0.92f),
        V3(0, -0.20f, 1.45f), V3(0, -0.22f, 1.16f), V3(0, -0.23f, 0.92f), V3(0, 0.09f, 0.95f),
        V3(0.01f, 0.09f, 0.52f), V3(0, 0.09f, 0.09f), V3(0, -0.09f, 0.95f), V3(0.01f, -0.09f, 0.52f),
        V3(0, -0.09f, 0.09f)};
    Pose p;
    for (int r = 0; r < kRoles; ++r) {
        p.bone[r].p = at[r];
        p.bone[r].q = AxisAngle(V3(0.3f + 0.1f * r, -0.7f, 0.2f * (r % 3) + 0.1f), 0.4f + 0.37f * r);
        p.valid |= 1u << r;
    }
    return p;
}

void TestSlashWakes() {
    // He falls limp and sleeps; a light chop straight down through his upper arm (5 m/s) wakes him and
    // moves the arm (it rebounds: `bounce`).
    Ragdoll rd;
    Config c = ConfigOf(ParseSwitch(true, "on gravity 16"));
    rd.Init(Standing(), nullptr, 0.0f, c, Ground::Flat(0.0f));
    rd.ApplyImpulse(V3(0, 0, 1.3f), V3(-60, 0, 0), kBChest, 0.0f);
    for (int i = 0; i < 90 * 10 && !rd.asleep(); ++i) rd.Step(1.0f / 90.0f);
    Check("slash: he lies asleep first", rd.asleep());
    const Settings s = Parse(true, "");
    Vec3 a, b;
    rd.Capsule(kBUpperArmR, &a, &b);
    const alive::Contact ct = [&] {
        alive::Contact k = ContactOf(V3(0, 0, -5.0f));
        k.at = alive::Lerp(a, b, 0.5f);
        return k;
    }();
    const Hit h = Judge(s, alive::By::Blade, ct, false, 1e9);
    const Vec3 j = KickOf(s, alive::By::Blade, ct, h.speed);
    Check("slash: a hit, with a kick", h.hit && Length(j) > 0.0f);
    Pose before;
    rd.GetPose(&before);
    rd.ApplyImpulse(ct.at, j, kBUpperArmR, s.jolt);
    Check("slash: the kick wakes him", !rd.asleep());
    for (int i = 0; i < 20; ++i) rd.Step(1.0f / 90.0f);
    Pose after;
    rd.GetPose(&after);
    const float arm = Length(after.bone[kForearmR].p - before.bone[kForearmR].p);
    const float hips = Length(after.bone[kPelvis].p - before.bone[kPelvis].p);
    std::printf("slash: a 5 m/s chop down through his right upper arm moved the forearm %.1f cm, the hips %.1f cm "
                "in 0.22 s\n",
                arm * 100.0f, hips * 100.0f);
    Check("slash: the arm moves", arm > 0.01f);
    Check("slash: the arm more than the hips", arm > hips);
    for (int i = 0; i < 90 * 15 && !rd.asleep(); ++i) rd.Step(1.0f / 90.0f);
    Check("slash: and he sleeps again", rd.asleep());
}

}  // namespace

int main() {
    TestWords();
    TestJudge();
    TestKick();
    TestHandAndPulse();
    TestCues();
    TestSlashWakes();
    std::printf("corpse_hit_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
