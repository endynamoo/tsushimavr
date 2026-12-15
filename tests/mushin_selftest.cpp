// Offline checks for Mushin, the focus (src/game/Mushin.h): the settings, the kick (shared with
// the standoff), the focus's lifetime and the reasons it ends, the cooldown and Resolve, the one
// owner of the focus slot (never the skip's), the dash's target, the strike's damage and the
// guard cut.
//
//   build\bin\mushin_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/Mushin.h"
#include "game/OwnDash.h"

using namespace tsv::mushin;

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

bool Near(float a, float b) { return std::fabs(a - b) < 1e-3f; }

void TestName() {
    Check("name: Mushin, one constant", std::strcmp(kName, "Mushin") == 0);
}

void TestSettings() {
    Settings s = Parse(false, "");
    Check("settings: no file is off", !s.on);
    s = Parse(true, "");
    Check("settings: an empty file is on with the defaults",
          s.on && Near(s.slow, 0.1f) && s.timeMs == 15000 && s.cooldownMs == 0 &&
              Near(s.damage, kDamageDefault) && Near(s.resolve, 1.0f) &&
              s.resolveAt == kResolveAtDefault && !s.resolveAtGiven && !s.resolveInt &&
              s.dash && s.tag == 0 && Near(s.reach, 800.0f));
    Check("settings: Resolve's place is the game's (Jin +0x43A4, a float)",
          kResolveAtDefault == 0x43A4);
    s = Parse(true, "slow 0.5\ntime 4.5\ncooldown 12\ndamage 10\nresolve 2\nreach 6");
    Check("settings: slow, time, cooldown, damage, resolve, reach",
          Near(s.slow, 0.5f) && s.timeMs == 4500 && s.cooldownMs == 12000 && Near(s.damage, 10.0f) &&
              Near(s.resolve, 2.0f) && Near(s.reach, 600.0f));
    s = Parse(true, "slow 2 time 90 damage 0 reach 50");
    Check("settings: out of range keeps the defaults",
          Near(s.slow, 0.1f) && s.timeMs == 15000 && Near(s.damage, kDamageDefault) &&
              Near(s.reach, 800.0f));
    s = Parse(true, "timer cooldown 0");
    Check("settings: cooldown 0 is allowed", s.cooldownMs == 0);
    s = Parse(true, "resolve at 1A2C resolve int resolve probe");
    Check("settings: resolve at (hex), int, probe",
          s.resolveAt == 0x1A2C && s.resolveAtGiven && s.resolveInt && s.resolveProbe &&
              Near(s.resolve, 1.0f));
    s = Parse(true, "resolve at 0x1990");
    Check("settings: resolve at with 0x", s.resolveAt == 0x1990 && s.resolveAtGiven);
    s = Parse(true, "resolve at zz");
    Check("settings: a bad resolve at keeps the game's place",
          s.resolveAt == kResolveAtDefault && !s.resolveAtGiven);
    s = Parse(true, "resolve 0");
    Check("settings: resolve 0 is free", Near(s.resolve, 0.0f));
    s = Parse(true, "nodash tag 7024FE720265");
    Check("settings: nodash, tag", !s.dash && s.tag == 0x7024FE720265ull);
}

void TestKickEdge() {
    KickEdge e;
    Check("kick: a stick already up at the start is no kick", !e.Update(false, 0.9f).kicked);
    Check("kick: back under the rearm", !e.Update(false, 0.1f).kicked);
    Kicked k = e.Update(false, 0.8f);
    Check("kick: a firm push up is a kick, by the stick", k.kicked && k.byStick);
    Check("kick: held up is one kick", !e.Update(false, 0.9f).kicked);
    Check("kick: between the two: not rearmed", !e.Update(false, 0.5f).kicked);
    Check("kick: still not", !e.Update(false, 0.8f).kicked);
    e.Update(false, 0.0f);
    k = e.Update(true, 0.0f);
    Check("kick: L3 going down is a kick, not by the stick", k.kicked && !k.byStick);
    Check("kick: L3 held is one kick", !e.Update(true, 0.0f).kicked);
    e.Update(false, 0.0f);
    k = e.Update(true, 0.9f);
    Check("kick: both at once: one kick, L3's", k.kicked && !k.byStick);
}

// The own dash's pull (OwnDash.h DashPull; it was the standoff chain's, tested with it until the
// chain was retired on 2026-12-08).
void TestDashPull() {
    using namespace tsv::owndash;
    float jin[2] = {0.0f, 0.0f};
    const float foe[2] = {800.0f, 0.0f};
    float t = 0.0f;
    float out[2];
    int frames = 0;
    while (frames < 200) {
        DashPull(jin, foe, 1.0f / 90.0f, out);
        jin[0] += out[0];
        jin[1] += out[1];
        t += 1.0f / 90.0f;
        ++frames;
        if (foe[0] - jin[0] <= kArrive) {
            break;
        }
    }
    Check("dash pull: 8 m to arrival in 0.3 to 0.5 s real", t >= 0.3f && t <= 0.5f && out[1] == 0.0f);
    float near[2] = {foe[0] - 100.0f, 0.0f};
    DashPull(near, foe, 0.011f, out);
    Check("dash pull: no closer than contact", out[0] == 0.0f && out[1] == 0.0f);
    DashPull(jin, foe, 0.5f, out);
    Check("dash pull: a long frame (a hitch) moves nothing", out[0] == 0.0f);
}

FocusInput Ready(uint64_t now) {
    FocusInput in;
    in.now = now;
    in.on = true;
    in.scabbard = true;
    in.stored = true;
    return in;
}

// Starts a focus at `now` with L3 (after an image with it up).
FocusOutput Start(Focus& f, const Settings& s, uint64_t now) {
    FocusInput in = Ready(now - 10);
    f.Update(in, s);
    in = Ready(now);
    in.click = true;
    return f.Update(in, s);
}

void TestTrigger() {
    Settings s = Parse(true, "");
    {
        Focus f;
        const FocusOutput out = Start(f, s, 1000);
        Check("trigger: L3 with the scabbard held and the sword in it starts it",
              out.started && !out.byStick && f.active() && Near(out.scale, 0.1f));
        Check("trigger: the strike is armed", f.strikeArmed());
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.scabbard = false;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        Check("trigger: no scabbard grip, no focus", !f.Update(in, s).started && !f.active());
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.stored = false;
        in.held = true;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        Check("trigger: the sword drawn still starts it (bout 160: Mushin in a fight)", f.Update(in, s).started);
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.on = false;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        Check("trigger: mushin.txt off, no focus", !f.Update(in, s).started);
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.standoff = true;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        Check("trigger: in a standoff the kick is the standoff's", !f.Update(in, s).started);
        Check("trigger: and L3 is not Mushin's then", !f.kickWouldCount(in));
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.stickUp = 0.0f;
        f.Update(in, s);
        Check("trigger: L3 counts as Mushin's kick when ready", f.kickWouldCount(in));
        in.now = 1010;
        in.stickUp = 0.85f;
        const FocusOutput out = f.Update(in, s);
        Check("trigger: a firm stick push up starts it, by the stick (only with kStickKick; the kick is L3)", (out.started && out.byStick) == tsv::mushin::kStickKick);
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.stickUp = 0.9f;  // walking forward with the scabbard held
        Check("trigger: a stick already up is no kick", !f.Update(in, s).started);
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        in.cutscene = true;
        Check("trigger: not in a cutscene", !f.Update(in, s).started);
        in.cutscene = false;
        in.menu = true;
        in.click = false;
        f.Update(in, s);
        in.click = true;
        Check("trigger: not in a menu", !f.Update(in, s).started);
    }
}

void TestLifetime() {
    const Settings s = Parse(true, "timer time 3 cooldown 8");
    // The timer.
    {
        Focus f;
        Start(f, s, 1000);
        FocusInput in = Ready(3999);
        Check("lifetime: still on before its time", f.Update(in, s).ended == End::None && f.active());
        in.now = 4000;
        const FocusOutput out = f.Update(in, s);
        Check("lifetime: the timer ends it and restores time",
              out.ended == End::Timer && !f.active() && Near(out.scale, 1.0f));
    }
    // Each reason.
    const auto ends = [&](const char* name, End want, void (*set)(FocusInput&)) {
        Focus f;
        Start(f, s, 1000);
        FocusInput in = Ready(1500);
        set(in);
        const FocusOutput out = f.Update(in, s);
        Check(name, out.ended == want && !f.active() && Near(out.scale, 1.0f));
    };
    ends("lifetime: a cutscene ends it", End::Cutscene, [](FocusInput& in) { in.cutscene = true; });
    ends("lifetime: a menu ends it", End::Menu, [](FocusInput& in) { in.menu = true; });
    ends("lifetime: death ends it", End::Death, [](FocusInput& in) { in.dead = true; });
    ends("lifetime: the switch off ends it", End::Off, [](FocusInput& in) { in.on = false; });
    ends("lifetime: a standoff takes over", End::Standoff, [](FocusInput& in) { in.standoff = true; });
    // Sheathing: only once it was drawn in the focus.
    {
        Focus f;
        Start(f, s, 1000);
        FocusInput in = Ready(1200);
        Check("lifetime: still in the scabbard is no sheathing", f.Update(in, s).ended == End::None);
        in = Ready(1300);
        in.stored = false;
        in.held = true;
        f.Update(in, s);
        Check("lifetime: drawing is encouraged: it goes on", f.active());
        in = Ready(1400);
        const FocusOutput out = f.Update(in, s);
        Check("lifetime: sheathing after the draw ends it", out.ended == End::Sheathed);
    }
    // The strike keeps time slowed past the timer until it is over.
    {
        Focus f;
        Start(f, s, 1000);
        FocusInput in = Ready(3800);
        in.stored = false;
        in.held = true;
        in.struck = true;
        f.Update(in, s);
        Check("lifetime: the strike disarms it", f.active() && !f.strikeArmed());
        in.struck = false;
        in.now = 4500;  // past `time`
        Check("lifetime: the strike's slow motion outlasts the timer", f.Update(in, s).ended == End::None);
        in.now = 3800 + kAfterStrikeMs;
        Check("lifetime: then the strike is over", f.Update(in, s).ended == End::StrikeOver);
    }
    // The longest focus (10 s and a strike at its end) still ends before the cap.
    {
        const Settings longer = Parse(true, "timer time 10");
        Focus f;
        Start(f, longer, 1000);
        FocusInput in = Ready(1000 + 9999);
        in.stored = false;
        in.held = true;
        in.struck = true;
        f.Update(in, longer);
        in.struck = false;
        in.now = 1000 + 9999 + kAfterStrikeMs;
        Check("lifetime: the longest ends by the strike, under the cap",
              f.Update(in, longer).ended == End::StrikeOver && in.now - 1000 < kCapMs);
    }
    Check("lifetime: every end has a name", std::strcmp(EndName(End::Sheathed), "?") != 0 &&
                                                std::strcmp(EndName(End::Cap), "?") != 0);
}

void TestDrawCut() {
    const Settings s = Parse(true, "");
    Focus f;
    Start(f, s, 1000);
    FocusInput in = Ready(1100);
    in.stored = false;
    in.held = true;
    in.handSpeed = 100.0f;
    Check("draw-cut: a slow hand is no strike", !f.Update(in, s).drawCut);
    in.now = 1120;
    in.handSpeed = 450.0f;
    Check("draw-cut: a fast hand with the blade drawn is the strike", f.Update(in, s).drawCut);
    in.now = 1130;
    in.handSpeed = 1.0e9f;
    Check("draw-cut: an untracked hand is none", !f.Update(in, s).drawCut);
    in.now = 1140;
    in.handSpeed = 450.0f;
    in.struck = true;
    f.Update(in, s);
    in.now = 1150;
    in.struck = false;
    Check("draw-cut: none after the strike went", !f.Update(in, s).drawCut);
    Focus idle;
    FocusInput off = Ready(1000);
    off.stored = false;
    off.held = true;
    off.handSpeed = 900.0f;
    Check("draw-cut: none without the focus", !idle.Update(off, s).drawCut);
    // docs/NO-KATANA.md: any blade in a hand is the draw-cut's (an enemy's sword, the tanto), the
    // katana stored; the katana's sheathe still ends the focus only after it was drawn.
    {
        Focus g;
        Start(g, s, 2000);
        FocusInput b = Ready(2100);
        b.stored = true;
        b.held = false;
        b.bladeInHand = true;
        b.handSpeed = 450.0f;
        const FocusOutput o = g.Update(b, s);
        Check("draw-cut: an enemy's sword with the katana stored is the strike", o.drawCut);
        Check("draw-cut: the stored katana does not end it (never drawn)", o.ended == End::None);
        Focus h;
        Start(h, s, 3000);
        FocusInput e = Ready(3100);
        e.stored = true;
        e.held = false;
        e.bladeInHand = false;
        e.handSpeed = 900.0f;
        Check("draw-cut: empty hands, no strike", !h.Update(e, s).drawCut);
    }
}

void TestCooldown() {
    const Settings s = Parse(true, "timer time 3 cooldown 8");
    Focus f;
    Start(f, s, 1000);
    FocusInput in = Ready(4000);
    f.Update(in, s);  // the timer: ends at 4000, cooldown until 12000
    in = Ready(5000);
    f.Update(in, s);
    in = Ready(5010);
    in.click = true;
    FocusOutput out = f.Update(in, s);
    Check("cooldown: a kick too soon is refused", !out.started && out.refused == Refuse::Cooldown);
    Check("cooldown: with the time left", out.cooldownLeft == 12000 - 5010);
    in = Ready(12000);
    f.Update(in, s);
    in = Ready(12010);
    in.click = true;
    out = f.Update(in, s);
    Check("cooldown: after it, the kick starts it again", out.started && out.refused == Refuse::None);
    const Settings none = Parse(true, "timer cooldown 0");
    Focus g;
    Start(g, none, 1000);
    FocusInput end = Ready(1100);
    end.dead = true;
    g.Update(end, none);
    Check("cooldown: 0 chains at once", Start(g, none, 1200).started);
}

void TestResolve() {
    const Settings s = Parse(true, "resolve 1 resolve at 1990");
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.resolveKnown = true;
        in.resolve = 0.5f;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        const FocusOutput out = f.Update(in, s);
        Check("resolve: too little is refused", !out.started && out.refused == Refuse::Resolve);
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.resolveKnown = true;
        in.resolve = 3.0f;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        const FocusOutput out = f.Update(in, s);
        Check("resolve: enough: started, nothing spent at the start (the drain takes it)",
              out.started && Near(out.spend, 0.0f));
    }
    {
        const Settings old = Parse(true, "resolve 1 resolve at 1990 drain 0");
        Focus f;
        FocusInput in = Ready(1000);
        in.resolveKnown = true;
        in.resolve = 3.0f;
        f.Update(in, old);
        in.now = 1010;
        in.click = true;
        const FocusOutput out = f.Update(in, old);
        Check("resolve: drain 0: started, one spent (the old cost)",
              out.started && Near(out.spend, 1.0f));
    }
    {
        Focus f;
        FocusInput in = Ready(1000);
        in.resolveKnown = false;
        f.Update(in, s);
        in.now = 1010;
        in.click = true;
        const FocusOutput out = f.Update(in, s);
        Check("resolve: not known (or a standoff): free", out.started && Near(out.spend, 0.0f));
    }
}

void TestSlot() {
    SlotWant w = Arbitrate(1.0f, 1.0f);
    Check("slot: nobody wants it: 1", w.owner == Owner::None && Near(w.scale, 1.0f));
    w = Arbitrate(1.0f, 0.3f);
    Check("slot: Mushin owns it", w.owner == Owner::Mushin && Near(w.scale, 0.3f));
    w = Arbitrate(0.2f, 1.0f);
    Check("slot: the standoff owns it", w.owner == Owner::Standoff && Near(w.scale, 0.2f));
    w = Arbitrate(0.2f, 0.3f);
    Check("slot: both: the standoff first (its kick is the focus there)",
          w.owner == Owner::Standoff && Near(w.scale, 0.2f));
    Check("slot: owners named", std::strcmp(OwnerName(Owner::Mushin), kName) == 0);

    float scales[28];
    void* calls[28] = {};
    for (float& f : scales) f = 1.0f;
    const int focus = PickFree(scales, calls, 28, kFocusSlots, 3, -1);
    const int skip = PickFree(scales, calls, 28, kSkipSlots, 3, focus);
    Check("slot: the focus takes 3, the skip 5", focus == 3 && skip == 5);
    Check("slot: never the same", focus != skip);
    const int focusAfter = PickFree(scales, calls, 28, kFocusSlots, 3, 5);
    Check("slot: the focus picked after the skip still avoids it", focusAfter == 3);
    scales[3] = 0.5f;  // the game uses 3 now
    Check("slot: a used slot is skipped", PickFree(scales, calls, 28, kFocusSlots, 3, 5) == 1);
    int dummy = 0;
    scales[3] = 1.0f;
    calls[1] = &dummy;
    scales[5] = 1.0f;
    Check("slot: a slot with a callback is skipped",
          PickFree(scales, calls, 28, kFocusSlots, 3, 3) == 5);
    Check("slot: none free: -1", PickFree(scales, calls, 28, kFocusSlots, 3, 5) == 3 &&
                                     PickFree(scales, calls, 28, kSkipSlots, 1, 5) == -1);

    Check("slot: no focus: the read scale as it is", Near(GameOwnScale(0.1f, 1.0f), 0.1f));
    Check("slot: the focus alone is not the game's slow motion", Near(GameOwnScale(0.3f, 0.3f), 1.0f));
    Check("slot: the game's own under the focus is seen", Near(GameOwnScale(0.1f, 0.3f), 0.1f));
    Check("slot: a pause under the focus is seen", Near(GameOwnScale(0.0f, 0.3f), 0.0f));
}

void TestDashTarget() {
    const Foe foes[] = {
        {500.0f, 0.0f},    // 5 m ahead
        {200.0f, 50.0f},   // 2 m ahead, a little left
        {-150.0f, 0.0f},   // 1.5 m behind
        {0.0f, 300.0f},    // 3 m to the side
        {1200.0f, 0.0f},   // 12 m ahead
    };
    float apart = 0.0f;
    int pick = PickDashTarget(foes, 5, true, 0.0f, 800.0f, &apart);
    Check("dash: the nearest in front, not the one behind", pick == 1 && apart > 200.0f && apart < 210.0f);
    pick = PickDashTarget(foes, 5, true, 3.14159265f, 800.0f);
    Check("dash: facing back: the one behind", pick == 2);
    pick = PickDashTarget(foes, 5, true, 1.5707963f, 800.0f);
    Check("dash: facing the side: the one there", pick == 3);
    pick = PickDashTarget(foes + 4, 1, true, 0.0f, 800.0f);
    Check("dash: out of reach: none", pick == -1);
    pick = PickDashTarget(foes, 5, false, 0.0f, 800.0f);
    Check("dash: no gaze: the nearest of all", pick == 2);
    Check("dash: nobody: none", PickDashTarget(foes, 0, true, 0.0f, 800.0f) == -1);
}

void TestStrike() {
    StrikePlan p = PlanStrike(25.0f, 100.0f, 6.0f);
    Check("strike: 6 times a katana kills a 100-health enemy", p.kills && Near(p.amount, 150.0f));
    Check("strike: his health lowered so that X kills", Near(p.lowerTo, 12.5f));
    Check("strike: the fallback kills too", p.fallback >= p.lowerTo);
    p = PlanStrike(25.0f, 400.0f, 6.0f);
    Check("strike: a brute is not killed", !p.kills && Near(p.amount, 150.0f));
    Check("strike: lowered by all but X's own", Near(p.lowerTo, 400.0f - 125.0f));
    Check("strike: the fallback is X's share", Near(p.fallback, 25.0f));
    Check("strike: lowered plus X's is the amount", Near(400.0f - p.lowerTo + p.fallback, 150.0f));
    p = PlanStrike(25.0f, 10.0f, 1.0f);
    Check("strike: never raised", p.lowerTo <= 10.0f && p.kills);
    p = PlanStrike(25.0f, 30.0f, 1.0f);
    Check("strike: damage 1: X's own (a kill only if X kills)", !p.kills && Near(p.lowerTo, 30.0f));
}

// No game animation in the focus. The owner after bout 220 (2026-12-06): "it's better if we
// just don't have animations and are just able to keep slicing through the enemy without
// getting locked into an animation or a finisher." Bout 220's strikes were the game's move (the
// dive refused, then X), holding Jin 1.3 to 1.9 s each.
void TestNoAnimation() {
    const Settings s = Parse(true, "");
    Check("no anim: by default the blade's strike is the mod's own hit",
          RouteStrike(s.strike, s.dash, false) == StrikeRoute::OwnHit);
    Check("no anim: by default the draw-cut is the mod's own dash, not the game's move",
          RouteStrike(s.strike, s.dash, true) == StrikeRoute::OwnDash);
    Check("no anim: nodash: the blade's own hit, and the draw-cut does nothing",
          RouteStrike(StrikeMove::Own, false, false) == StrikeRoute::OwnHit &&
              RouteStrike(StrikeMove::Own, false, true) == StrikeRoute::None);
    Check("no anim: strike dive|x bring the game's move back (behind the switch)",
          RouteStrike(StrikeMove::Dive, true, true) == StrikeRoute::GameMove &&
              RouteStrike(StrikeMove::X, true, false) == StrikeRoute::GameMove);
    Check("no anim: strike x with nodash stays the own hit, as before",
          RouteStrike(StrikeMove::X, false, false) == StrikeRoute::OwnHit);
    // The log line's words: "Mushin: STRIKE ... the mod's own hit, Jin keeps his body".
    Check("no anim: the route's words for the log",
          std::strstr(StrikeRouteName(StrikeRoute::OwnHit), "the mod's own hit, Jin keeps his body") !=
                  nullptr &&
              std::strstr(StrikeRouteName(StrikeRoute::OwnDash), "Jin keeps his body") != nullptr);

    // The own dash: pulled until near, the hit as he arrives or at its time, then missed.
    Check("no anim: dash: pulled while far", StepOwnDash(500.0f, 100) == OwnDashStep::Pull);
    Check("no anim: dash: the hit as he arrives",
          StepOwnDash(kOwnDashArrive, 120) == OwnDashStep::HitArrived);
    Check("no anim: dash: the hit at its time though still far",
          StepOwnDash(400.0f, kOwnDashHitMs) == OwnDashStep::HitInTime);
    Check("no anim: dash: apart not known waits, then hits at its time",
          StepOwnDash(-1.0f, 50) == OwnDashStep::Pull &&
              StepOwnDash(-1.0f, kOwnDashHitMs + 10) == OwnDashStep::HitInTime);
    Check("no anim: dash: missed (the pull lets go) at kOwnDashMs",
          StepOwnDash(50.0f, kOwnDashMs) == OwnDashStep::Missed);
    Check("no anim: dash: the times in order", kOwnDashHitMs < kOwnDashMs);

    // Every hit that connects: at least the strike's damage (6 times the weapon's), a kill
    // when it suffices, more if the swing itself was stronger.
    Check("no anim: a weak cut still does the strike's 150",
          Near(MushinHitAmount(10.0f, 25.0f, 400.0f, 6.0f), 150.0f));
    Check("no anim: a hard cut does its own six times",
          Near(MushinHitAmount(54.7f, 25.0f, 400.0f, 6.0f), 54.7f * 6.0f));
    Check("no anim: kills a basic enemy (93 health)", MushinHitAmount(15.0f, 25.0f, 92.92f, 6.0f) > 92.92f);
    Check("no anim: exactly his health is raised past it",
          MushinHitAmount(25.0f, 25.0f, 150.0f, 6.0f) > 150.0f);
    Check("no anim: a brute (300) is not killed by one", MushinHitAmount(15.0f, 25.0f, 300.0f, 6.0f) < 300.0f);
    Check("no anim: damage 1: the weapon's at least",
          Near(MushinHitAmount(10.0f, 25.0f, 400.0f, 1.0f), 25.0f));
    Check("no anim: a health not read leaves the amount",
          Near(MushinHitAmount(10.0f, 25.0f, NAN, 6.0f), 150.0f) &&
              Near(MushinHitAmount(10.0f, 25.0f, 0.0f, 6.0f), 150.0f));
    Check("no anim: never NaN", std::isfinite(MushinHitAmount(NAN, 25.0f, 100.0f, 6.0f)));
}

void TestGuardCut() {
    Check("guard: on by default: Jin cuts through", DecideGuard(true, false) == GuardCut::Cut);
    Check("guard: off: his guard stops it", DecideGuard(false, false) == GuardCut::Kept);
    Check("guard: in Mushin always through", DecideGuard(false, true) == GuardCut::Mushin &&
                                                 DecideGuard(true, true) == GuardCut::Mushin);
    Check("guard: names", std::strcmp(GuardCutName(GuardCut::Kept), "?") != 0);
    // enemy_guards.txt `cut` (2026-12-15): only a firm swing cuts through.
    Check("guard cut: a soft swing is stopped", DecideGuard(true, false, 0.7f, 1.0f) == GuardCut::Kept);
    Check("guard cut: a firm swing cuts", DecideGuard(true, false, 1.0f, 1.0f) == GuardCut::Cut &&
                                              DecideGuard(true, false, 1.6f, 1.0f) == GuardCut::Cut);
    Check("guard cut: cut 0 is every swing", DecideGuard(true, false, 0.1f, 0.0f) == GuardCut::Cut);
    Check("guard cut: Mushin always", DecideGuard(true, true, 0.1f, 1.0f) == GuardCut::Mushin &&
                                          DecideGuard(false, true, 0.1f, 1.0f) == GuardCut::Mushin);
    Check("guard cut: no_guard_cut: none", DecideGuard(false, false, 3.0f, 1.0f) == GuardCut::Kept);
    Check("guard cut: NaN power is stopped", DecideGuard(true, false, NAN, 1.0f) == GuardCut::Kept);
    Check("guard: the focus's hits are stronger", Near(FocusAmount(25.0f, true, 6.0f), 150.0f) &&
                                                      Near(FocusAmount(25.0f, false, 6.0f), 25.0f));
}

void TestJinTime() {
    // The inverse of the focus's scale, with the whole share (the owner: "do the inverse").
    Check("jin: x0.1 world, Jin x10", Near(JinFactor(0.1f, 1.0f), 10.0f));
    Check("jin: x0.3 world, Jin x3.33", Near(JinFactor(0.3f, 1.0f), 1.0f / 0.3f));
    Check("jin: x0.05 world, Jin x20 (the most)", Near(JinFactor(0.05f, 1.0f), 20.0f));
    Check("jin: under the least slow, capped", Near(JinFactor(0.01f, 1.0f), kJinMostFactor));
    Check("jin: nothing slowed, x1", JinFactor(1.0f, 1.0f) == 1.0f);
    Check("jin: sped up world, x1", JinFactor(6.0f, 1.0f) == 1.0f);
    Check("jin: a pause (0), x1", JinFactor(0.0f, 1.0f) == 1.0f);
    Check("jin: NaN, x1", JinFactor(std::nanf(""), 1.0f) == 1.0f);
    Check("jin: share 0, slowed with the world", JinFactor(0.1f, 0.0f) == 1.0f);
    Check("jin: half the share, sqrt(10)", Near(JinFactor(0.1f, 0.5f), std::sqrt(10.0f)));
    Check("jin: share over 1 is 1", Near(JinFactor(0.1f, 3.0f), 10.0f));
    // The world times Jin's factor is real time again.
    Check("jin: world x Jin = 1", Near(0.1f * JinFactor(0.1f, 1.0f), 1.0f));

    const uintptr_t jin = 0x12340000, other = 0x56780000;
    JinStep s = PlanJin(1.0f, jin, false, 0, false, 1.0f, false);
    Check("jin: no focus, nothing held: nothing", !s.add && !s.remove && !s.forget);
    s = PlanJin(10.0f, jin, false, 0, false, 1.0f, false);
    Check("jin: the focus starts: add", s.add && !s.remove && !s.forget);
    s = PlanJin(10.0f, 0, false, 0, false, 1.0f, false);
    Check("jin: no Jin: nothing", !s.add && !s.remove);
    s = PlanJin(10.0f, jin, true, jin, true, 10.0f, false);
    Check("jin: held, the same: kept", !s.add && !s.remove && !s.forget);
    s = PlanJin(1.0f, jin, true, jin, true, 10.0f, false);
    Check("jin: the focus ends: taken away exactly, nothing added", s.remove && !s.add && !s.forget);
    s = PlanJin(5.0f, jin, true, jin, true, 10.0f, false);
    Check("jin: the scale changed: replaced", s.remove && s.add);
    s = PlanJin(10.0f, jin, true, jin, true, 10.0f, true);
    Check("jin: renewal: replaced", s.remove && s.add);
    s = PlanJin(10.0f, jin, true, jin, false, 10.0f, false);
    Check("jin: the game cleared it (a load): forgotten, added again",
          s.forget && !s.remove && s.add);
    s = PlanJin(1.0f, jin, true, jin, false, 10.0f, false);
    Check("jin: cleared and the focus over: forgotten, never removed", s.forget && !s.remove && !s.add);
    s = PlanJin(10.0f, other, true, jin, true, 10.0f, false);
    Check("jin: another Jin: the old one is never touched", s.forget && !s.remove && s.add);
    s = PlanJin(1.0f, 0, true, jin, true, 10.0f, false);
    Check("jin: Jin gone: forgotten, nothing called", s.forget && !s.remove && !s.add);
}

void TestEffects() {
    Settings s = Parse(true, "");
    Check("effects: jin default 1", Near(s.jin, 1.0f));
    Check("effects: wind default 1", Near(s.wind, 1.0f));
    Check("effects: lightning default 0.33", Near(s.lightning, 0.33f));
    Check("effects: every 3rd", s.lightningEvery == 3);
    s = Parse(true, "jin 0.5 wind 0 lightning 1 lightning every 2");
    Check("effects: jin 0.5", Near(s.jin, 0.5f));
    Check("effects: wind 0", s.wind == 0.0f);
    Check("effects: lightning 1", Near(s.lightning, 1.0f));
    Check("effects: lightning every 2", s.lightningEvery == 2);
    s = Parse(true, "jin 2 wind 5 lightning 1.5 lightning every 0");
    Check("effects: out of range is the default",
          Near(s.jin, 1.0f) && Near(s.wind, 1.0f) && Near(s.lightning, 0.33f) &&
              s.lightningEvery == 3);
    Check("effects: wind trail default 1", Near(s.windTrail, 1.0f));
    s = Parse(true, "wind trail 0.4 wind 0.5");
    Check("effects: wind trail 0.4, wind 0.5", Near(s.windTrail, 0.4f) && Near(s.wind, 0.5f));
    s = Parse(true, "wind trail 3 slow 0.2");
    Check("effects: wind trail out of range is the default, words after it",
          Near(s.windTrail, 1.0f) && Near(s.wind, 1.0f) && Near(s.slow, 0.2f));
    s = Parse(true, "lightning every 4 slow 0.2");
    Check("effects: words after lightning every", s.lightningEvery == 4 && Near(s.slow, 0.2f));

    Check("lightning: 1st strike never", !LightningRoll(1, 3, 0.0f, 1.0f));
    Check("lightning: 2nd strike never", !LightningRoll(2, 3, 0.0f, 1.0f));
    Check("lightning: 3rd, rolled under", LightningRoll(3, 3, 0.1f, 0.33f));
    Check("lightning: 3rd, rolled over", !LightningRoll(3, 3, 0.5f, 0.33f));
    Check("lightning: 6th, rolled under", LightningRoll(6, 3, 0.32f, 0.33f));
    Check("lightning: chance 0 never", !LightningRoll(3, 3, 0.0f, 0.0f));
    Check("lightning: every 1", LightningRoll(1, 1, 0.0f, 0.5f));
    Check("lightning: every 0 never", !LightningRoll(3, 0, 0.0f, 1.0f));
    int fired = 0;
    for (int n = 1; n <= 300; ++n) {
        fired += LightningRoll(n, 3, static_cast<float>(n % 100) / 100.0f, 0.33f) ? 1 : 0;
    }
    Check("lightning: about a third of every 3rd", fired >= 25 && fired <= 40);
}

}  // namespace

// The toggle (the owner, 2026-12-06): no timer; a second kick ends it.
void TestToggle() {
    const Settings s = Parse(true, "");
    Check("toggle: the default", s.toggle);
    Check("toggle: `timer` brings the timer back", !Parse(true, "timer").toggle);
    Focus f;
    Check("toggle: the kick starts it", Start(f, s, 1000).started && f.active());
    FocusInput in = Ready(1000 + 120000);
    Check("toggle: still on two minutes later", f.Update(in, s).ended == End::None && f.active());
    in.now += 10;
    f.Update(in, s);
    in.now += 10;
    in.click = true;
    const FocusOutput out = f.Update(in, s);
    Check("toggle: the next kick ends it", out.ended == End::Kicked && !f.active() && Near(out.scale, 1.0f));
    in.click = false;
    in.now += 10;
    f.Update(in, s);
    Check("toggle: a kick right after does not start it again", !Start(f, s, in.now + 100).started);
    Check("toggle: a kick after the debounce does", Start(f, s, in.now + 1000).started);
}

// The dive strike (the owner after bout 210) and the chain's next target (bouts 210 and 212).
void TestDive() {
    Settings s = Parse(true, "");
    Check("dive: the default strike is the mod's own since bout 220, the dive's key kept",
          s.strike == StrikeMove::Own && s.diveKey == kDiveAsk);
    Check("dive: the keys from bouts 71 and 108",
          kDiveAsk == 0xC35806AF2D079700ull && kDiveMove == 0x9D0BD26E2ABECFEFull);
    // After bout 219 (66 of 66 asks with 117 refused): by its key (123, +0xB0F01D) first, then
    // the perfect dodge's own reason.
    Check("dive: asked by its key (123) first, then as the perfect dodge's (117)",
          kDiveReason == 123 && kDiveReasonDodge == 117);
    Check("dive: strike x brings X back", Parse(true, "strike x").strike == StrikeMove::X &&
                                              Parse(true, "strike X").strike == StrikeMove::X);
    Check("dive: strike dive", Parse(true, "strike x strike dive").strike == StrikeMove::Dive);
    Check("dive: strike own", Parse(true, "strike dive strike own").strike == StrikeMove::Own);
    Check("dive: an unknown strike leaves the default",
          Parse(true, "strike lunge").strike == StrikeMove::Own);
    s = Parse(true, "dive key 0x598BA50B2450B1AC damage 8");
    Check("dive: dive key (hex), and the words after it", s.diveKey == 0x598BA50B2450B1ACull &&
                                                              Near(s.damage, 8.0f));
    Check("dive: dive key 0 is refused", Parse(true, "dive key 0").diveKey == kDiveAsk);
    Check("dive: names", std::strcmp(StrikeMoveName(StrikeMove::Dive), "X") != 0 &&
                             std::strcmp(StrikeMoveName(StrikeMove::X), "X") == 0 &&
                             std::strstr(StrikeMoveName(StrikeMove::Own), "own") != nullptr);
    // The ask again: while nothing started, within kDiveAskMs and kDiveMostAsks.
    Check("dive: asked again while nothing started", AskDiveAgain(16, 1, false));
    Check("dive: not once it started", !AskDiveAgain(16, 1, true));
    Check("dive: not after kDiveAskMs", !AskDiveAgain(kDiveAskMs, 2, false));
    Check("dive: not past kDiveMostAsks", !AskDiveAgain(50, kDiveMostAsks, false));
    Check("dive: not before the first", !AskDiveAgain(0, 0, false));
    // In a counter window (2026-12-08): asked on every image while the slow motion lasts and
    // kDiveWindowGraceMs after, up to kDiveWindowMostMs; past the 200 ms of the plain ask.
    Check("window: asked on past 200 ms in the slow motion", AskDiveInWindow(300, 30, false, true, 0));
    Check("window: and just after it ends", AskDiveInWindow(450, 40, false, false, 150));
    Check("window: not past the grace", !AskDiveInWindow(450, 40, false, false, kDiveWindowGraceMs));
    Check("window: not past kDiveWindowMostMs", !AskDiveInWindow(kDiveWindowMostMs, 50, false, true, 0));
    Check("window: not once it started", !AskDiveInWindow(100, 5, true, true, 0));
    Check("window: not before the first", !AskDiveInWindow(0, 0, false, true, 0));
    Check("window: not past kDiveWindowMostAsks", !AskDiveInWindow(100, kDiveWindowMostAsks, false, true, 0));
    Check("window: longer than the plain ask, within the dive's 1.2 s to land",
          kDiveWindowMostMs > kDiveAskMs && kDiveWindowMostMs < 1200 &&
              kDiveWindowMostAsks > kDiveMostAsks);
    // The logged case: slow motion from the first ask to +360 ms; the game's own counter started
    // at +500 ms. Asked on every 11 ms image: still asked at +500, not after +560.
    {
        int asks = 1;
        uint64_t last = 0;
        for (uint64_t t = 11; t < 2000; t += 11) {
            const bool slow = t < 360;
            if (!AskDiveInWindow(t, asks, false, slow, slow ? 0 : t - 360)) break;
            ++asks;
            last = t;
        }
        Check("window: the logged dodge: asked until about +560 ms", last >= 500 && last < 560 &&
                                                                       asks > 40);
    }
    Check("dive rows: the four of C35806AF2D079700", DiveRow(kDiveMove) &&
                                                         DiveRow(0xE67A4894AAAB7606ull) &&
                                                         DiveRow(0x2F29C02A0D2562ABull) &&
                                                         DiveRow(0xA9200AE201B3E152ull) &&
                                                         !DiveRow(0x598BA50B2450B1ACull) &&
                                                         !DiveRow(0));

    // Jin's moves' stretch: 1 at his real speed, 1/scale slowed with the world.
    Check("stretch: at his real speed: 1", Near(MoveStretch(0.1f, 1.0f), 1.0f));
    Check("stretch: jin 0: ten times", Near(MoveStretch(0.1f, 0.0f), 10.0f));
    Check("stretch: halfway: about 3.16", std::fabs(MoveStretch(0.1f, 0.5f) - 3.1623f) < 0.01f);
    Check("stretch: no focus: 1", Near(MoveStretch(1.0f, 0.0f), 1.0f) &&
                                      Near(MoveStretch(0.0f, 0.0f), 1.0f));
    Check("stretch: at most 20", MoveStretch(0.01f, 0.0f) <= kJinMostFactor);

    // The chain's next target: never one this focus's strikes killed.
    StruckList struck;
    const Foe foes[] = {{150.0f, 0.0f}, {400.0f, 20.0f}, {600.0f, 0.0f}};
    const uintptr_t who[] = {0xA000, 0xB000, 0xC000};
    float apart = 0.0f;
    int skipped = -1;
    Check("chain: nobody struck: the nearest",
          PickNextDashTarget(foes, who, 3, struck, true, 0.0f, 800.0f, &apart, &skipped) == 0 &&
              skipped == 0 && std::fabs(apart - 150.0f) < 0.1f);
    struck.Add(0xA000);
    Check("chain: the dead one is left out: the next nearest",
          PickNextDashTarget(foes, who, 3, struck, true, 0.0f, 800.0f, &apart, &skipped) == 1 &&
              skipped == 1);
    struck.Add(0xB000);
    struck.Add(0xB000);
    Check("chain: twice is once", struck.size() == 2);
    Check("chain: then the third",
          PickNextDashTarget(foes, who, 3, struck, true, 0.0f, 800.0f) == 2);
    struck.Add(0xC000);
    Check("chain: all struck: none", PickNextDashTarget(foes, who, 3, struck, true, 0.0f, 800.0f) == -1);
    struck.Clear();
    Check("chain: a new focus: anyone", PickNextDashTarget(foes, who, 3, struck, true, 0.0f, 800.0f) == 0);
    struck.Add(0);
    Check("chain: nobody (0) is never listed", struck.size() == 0);
    for (uintptr_t i = 1; i <= 20; ++i) struck.Add(i);
    Check("chain: the list keeps the newest", struck.size() == StruckList::kMost && struck.Has(20) &&
                                                  !struck.Has(1));

    // The re-arm waits for the strike to be over (its move, its late hit). "settle 0": at once
    // then (the settle has its own checks, tests/mushin_chain_selftest.cpp).
    Settings t = Parse(true, "settle 0");
    Focus f;
    Start(f, t, 1000);
    FocusInput in = Ready(1100);
    in.stored = false;
    in.held = true;
    in.handSpeed = 500.0f;
    Check("chain: the draw-cut", f.Update(in, t).drawCut);
    in.now = 1200;
    in.handSpeed = 0.0f;
    in.struck = true;
    f.Update(in, t);
    in.struck = false;
    in.strikeBusy = true;
    in.now = 1200 + kAfterStrikeMs + 100;  // long past kRearmMs
    FocusOutput out = f.Update(in, t);
    Check("chain: not re-armed while the strike's move or late hit is on",
          !out.rearmed && !f.strikeArmed() && f.active());
    in.strikeBusy = false;
    in.now += 16;
    out = f.Update(in, t);
    Check("chain: re-armed once it is over", out.rearmed && f.strikeArmed());
    // Bout 212: not a fixed 1.5 s: as soon as the strike is over, but not before kRearmMs.
    {
        Focus q;
        Start(q, t, 1000);
        FocusInput qin = Ready(1100);
        qin.stored = false;
        qin.held = true;
        qin.struck = true;
        q.Update(qin, t);
        qin.struck = false;
        qin.now = 1100 + kRearmMs - 50;
        Check("chain: not before kRearmMs", !q.Update(qin, t).rearmed);
        qin.now = 1100 + kRearmMs;
        Check("chain: at kRearmMs once over (not 1.5 s)", q.Update(qin, t).rearmed &&
                                                              kRearmMs < kAfterStrikeMs);
    }

    // Timer mode: time stays slowed until the strike is over too.
    Settings timer = Parse(true, "timer");
    Focus g;
    Start(g, timer, 1000);
    FocusInput tin = Ready(1100);
    tin.stored = false;
    tin.held = true;
    tin.struck = true;
    g.Update(tin, timer);
    tin.struck = false;
    tin.strikeBusy = true;
    tin.now = 1100 + kAfterStrikeMs + 50;
    Check("timer: not over while the strike is busy", g.Update(tin, timer).ended == End::None);
    tin.strikeBusy = false;
    tin.now += 16;
    Check("timer: over once it is done", g.Update(tin, timer).ended == End::StrikeOver);
}

int main() {
    TestDive();
    TestToggle();
    TestName();
    TestSettings();
    TestKickEdge();
    TestDashPull();
    TestTrigger();
    TestLifetime();
    TestDrawCut();
    TestCooldown();
    TestResolve();
    TestSlot();
    TestDashTarget();
    TestStrike();
    TestNoAnimation();
    TestGuardCut();
    TestJinTime();
    TestEffects();
    std::printf("mushin: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
