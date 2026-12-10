// Offline checks for the interaction system (Interaction.h): the kinds, the overtuned tune block,
// the new words of auto_interact.txt, which kind a prompt is, the right trigger (its press, the
// kind it goes to, acting at once in range, the blockers, keeping it off the game's pad while
// taken), the call alternating with the button, and the hold a target asks for. The walking-in
// machine's older checks are auto_interact_selftest's. Run: build\bin\interaction_selftest.exe
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/AutoMount.h"
#include "game/Interaction.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}

using namespace tsv::interaction;

void TestKinds() {
    bool ordered = true;
    for (int i = 0; i < kKindCount; ++i) ordered = ordered && static_cast<int>(kKinds[i].kind) == i;
    Check("kinds: one entry per kind, in the enum's order", ordered && kKindCount == 7);
    Kind k = Kind::Count;
    Check("kinds: loot, talk, prompt by key", KindByKey("loot", &k) && k == Kind::Loot &&
                                                  KindByKey("talk", &k) && k == Kind::Talk &&
                                                  KindByKey("prompt", &k) && k == Kind::Prompt);
    bool prompts = !Info(Kind::Horse).prompt;
    for (int i = 1; i < kKindCount; ++i) prompts = prompts && kKinds[i].prompt;
    Check("kinds: the horse has its own detector, the rest are the game's prompts", prompts);
    Check("kinds: the older name is the same system", std::strcmp(kName, "interact") == 0);
}

void TestTune() {
    const Config c;
    const Rules& h = c[Kind::Horse];
    Check("tune: OVERTUNED by default", kOvertuned);
    Check("tune: horse zone 250 cm, 5 tries 0.5 s apart, no facing need",
          h.radius == 250.0f && h.tries == 5 && h.cooldown == 0.5f && h.facing == 90.0f &&
              h.face == 0.2f && h.speed == 5.0f);
    Check("tune: horse gate after a dismount 1 s shut, 1.5 s ease", h.shut == 1.0f && h.ease == 1.5f);
    Check("tune: horse: the game's mount asked first, RT 250 ms after",
          h.via == Via::Call && h.button == Button::RT && h.holdMs == 250);
    for (Kind k : {Kind::Squeeze, Kind::Crawl, Kind::Door, Kind::Loot, Kind::Talk, Kind::Prompt}) {
        const Rules& p = c[k];
        Check(k == Kind::Door ? "tune: door: on, 400 cm, 0.1 s, 1.5 s, 2 tries, Y"
                              : "tune: a prompt kind: on, 400 cm, 0.1 s, 1.5 s, 2 tries, Y",
              p.on && p.trigger && p.radius == 400.0f && p.dwell == 0.1f && p.cooldown == 1.5f &&
                  p.rearm == 0.5f && p.tries == 2 && p.speed == 20.0f && p.facing == 90.0f &&
                  p.button == Button::Y && p.via == Via::Pad);
    }
    Check("tune: walking in does the horse, squeezes, crawls and loot",
          h.autoOn && c[Kind::Squeeze].autoOn && c[Kind::Crawl].autoOn && c[Kind::Loot].autoOn);
    Check("tune: doors, talk and other prompts: the right trigger only",
          !c[Kind::Door].autoOn && !c[Kind::Talk].autoOn && !c[Kind::Prompt].autoOn);
    bool trigger = true;
    for (const Rules& r : c.rules) trigger = trigger && r.trigger && r.on;
    Check("tune: the right trigger on for every kind", trigger);
    const Config m(false);
    Check("measured: horse 150 cm by RT, 3 tries; doors off",
          m[Kind::Horse].radius == 150.0f && m[Kind::Horse].via == Via::Pad &&
              m[Kind::Horse].tries == 3 && !m[Kind::Door].on);
    Check("measured: walking in stays the same for the old kinds",
          m[Kind::Squeeze].autoOn && m[Kind::Crawl].autoOn && m[Kind::Squeeze].radius == 300.0f);
    char text[520];
    Describe(Kind::Horse, h, text, sizeof(text));
    Check("described: the trigger and the call", std::strstr(text, "right trigger on") &&
                                                     std::strstr(text, "the game's call, then RT"));
}

// Where his feet were (13:24 to 13:28, today's log) when RT was pressed and the game did not take
// it: all within the overtuned zone; the far one (13:24:30.565) out of it.
void TestTuneOnTheLog() {
    const float places[][3] = {{-37, -96, -188}, {-48, -140, -187}, {-85, -132, -183},
                               {-67, -90, -185}, {-32, -114, -189}, {-43, -114, -189},
                               {-73, -93, -182}, {-12, -116, -194}, {-36, 115, -188},
                               {76, 88, -207}};
    bool inside = true;
    for (const auto& at : places) {
        tsv::automount::Place p;
        p.known = true;
        p.forward = at[0];
        p.left = at[1];
        p.up = at[2];
        inside = inside && tsv::automount::Reach(p, Config()[Kind::Horse].radius) <= 0.7f;
    }
    Check("log: every press from the live failures is well inside the 250 cm zone", inside);
    tsv::automount::Place far;
    far.known = true;
    far.forward = 53;
    far.left = -284;
    far.up = -197;
    Check("log: 2.8 m to the side is still out of it",
          tsv::automount::Reach(far, Config()[Kind::Horse].radius) > 1.0f);
}

void TestWords() {
    const Config c = Parse("horse trigger off\nloot auto off\ntalk manual icon 42 text 1A2B\n"
                           "door hold 900 auto on\nprompt trigger 0\n");
    Check("words: horse trigger off", !c[Kind::Horse].trigger && c[Kind::Horse].autoOn);
    Check("words: loot auto off", !c[Kind::Loot].autoOn && c[Kind::Loot].trigger);
    Check("words: talk manual and its ids", !c[Kind::Talk].autoOn && c.talkIcons == 1 &&
                                                c.talkIcon[0] == 42 && c.talkTexts == 1 &&
                                                c.talkText[0] == 0x1A2Bull);
    Check("words: door hold 900 ms, walking in", c[Kind::Door].holdMs == 900 && c[Kind::Door].autoOn);
    Check("words: prompt trigger 0", !c[Kind::Prompt].trigger);
    const Config all = Parse("trigger off\nauto off\n");
    bool none = true;
    for (const Rules& r : all.rules) none = none && !r.trigger && !r.autoOn && r.on;
    Check("words: trigger off, auto off: every kind, still on", none);
    Check("words: `auto` alone is on", Parse("loot auto off\nloot auto\n")[Kind::Loot].autoOn);
    Check("words: the talk ids count", Parse("talk icon 1 icon 2\n") != Config());
    Check("words: no file: the tune", Parse("") == Config());
    Check("words: icon is not a word of other kinds", Parse("loot icon 5\n").talkIcons == 0);
    Check("words: hold out of range kept", Parse("door hold 9\n")[Kind::Door].holdMs == 150);
}

void TestPromptKind() {
    const tsv::autotraverse::Config words;
    Config c = Parse("talk icon 7\n");
    tsv::autotraverse::Facts f;
    Check("prompt: nothing known: the game's prompt", PromptKind(words, f, c) == Kind::Prompt);
    f.door = true;
    Check("prompt: a door's", PromptKind(words, f, c) == Kind::Door);
    f.door = false;
    f.navigation = 1;
    Check("prompt: a traversal: squeeze", PromptKind(words, f, c) == Kind::Squeeze);
    f.crawlspace = true;
    Check("prompt: a crawlspace: crawl", PromptKind(words, f, c) == Kind::Crawl);
    f = {};
    f.container = true;
    f.navigation = 0;
    Check("prompt: a container: loot", PromptKind(words, f, c) == Kind::Loot);
    f = {};
    f.icon = 7;
    Check("prompt: a listed icon: talk", PromptKind(words, f, c) == Kind::Talk);
    f.icon = 8;
    Check("prompt: another icon: the game's prompt", PromptKind(words, f, c) == Kind::Prompt);
}

void TestEdge() {
    TriggerEdge e;
    Check("edge: a light touch is not a press", !e.Update(0.3f) && !e.Update(0.55f));
    Check("edge: past 0.6: a press, once", e.Update(0.7f) && !e.Update(0.9f) && !e.Update(0.5f));
    Check("edge: under 0.35 lets go; again: a press", !e.Update(0.2f) && e.Update(0.8f));
    Check("edge: not finite is let go", !e.Update(NAN) && e.Update(1.0f));
}

// One kind's machine with the trigger.
struct Run {
    Config c;
    Machine m;
    uint64_t now = 10000;
    Sample s;
    Blockers b;
    Run() {
        s.present = true;
        s.target = 1;
        s.moved = true;
        s.reach = 0.8f;
    }
    Decision Step(Kind k, bool pressed = false, uint64_t ms = 16) {
        now += ms;
        const Decision d = m.Update(c[k], s, b, now, false, pressed);
        s.opposite = false;
        return d;
    }
};

void TestMachineTrigger() {
    {
        Run r;
        r.c[Kind::Horse].via = Via::Pad;
        Check("trigger: standing still in the zone: walking in does nothing",
              r.Step(Kind::Horse).event == Event::None);
        const Decision d = r.Step(Kind::Horse, true);
        Check("trigger: pressed in range: RT at once", d.event == Event::Act && d.byTrigger &&
                                                          d.hold && d.holdMs == 250);
    }
    {
        Run r;
        r.c[Kind::Horse].via = Via::Pad;
        r.s.opposite = true;
        r.Step(Kind::Horse);
        Check("trigger: just after a dismount the gate is shut for walking in",
              r.Step(Kind::Horse).why == Why::Shut);
        Check("trigger: but the trigger gets on", r.Step(Kind::Horse, true).event == Event::Act);
    }
    {
        Run r;
        r.s.reach = 1.2f;
        const Decision d = r.Step(Kind::Horse, true);
        Check("trigger: out of the zone: not for it", !d.byTrigger && d.event != Event::Act);
    }
    {
        Run r;
        r.b.busy = true;
        const Decision d = r.Step(Kind::Horse, true);
        Check("trigger: the sword out: refused, the trigger stays the game's",
              d.byTrigger && d.event == Event::Refused && d.why == Why::Busy && !d.hold);
        r.b.busy = false;
        r.b.fight = true;
        Check("trigger: a fight does not stop the player's own press",
              r.Step(Kind::Horse, true).event == Event::Act);
    }
    {
        Run r;
        r.s.target = 0xBEEF;
        r.s.reach = 0.0f;
        r.s.approach = 80.0f;
        r.s.hold = 1.0f;
        bool walked = false;
        for (int i = 0; i < 100; ++i) walked = walked || r.Step(Kind::Talk).event == Event::Act;
        Check("talk: walking at it does not talk", !walked && r.Step(Kind::Talk).why == Why::Manual);
        const Decision d = r.Step(Kind::Talk, true);
        Check("talk: the trigger: Y held the prompt's 1 s and a quarter more",
              d.event == Event::Act && d.hold && d.holdMs == 1250 && d.target == 0xBEEF);
    }
    {
        Run r;  // the horse by its call: the call, then the button, then the call
        const Decision one = r.Step(Kind::Horse, true);
        Check("call: try 1 is the game's call, no RT", one.event == Event::Act && one.call && !one.hold);
        bool cooled = false;
        for (int i = 0; i < 30; ++i) {
            const Decision d = r.Step(Kind::Horse, true);
            if (d.event == Event::Retry) {
                cooled = true;
                Check("call: try 2 is RT", !d.call && d.hold && d.tries == 2);
                break;
            }
        }
        Check("call: the trigger's own cooldown is short (0.3 s)", cooled);
        Check("call: CallThisTry alternates", CallThisTry(r.c[Kind::Horse], 3) &&
                                                   !CallThisTry(r.c[Kind::Horse], 4) &&
                                                   !CallThisTry(Config(false)[Kind::Horse], 1));
    }
    {
        Run r;
        r.c[Kind::Horse].probe = true;
        const Decision d = r.Step(Kind::Horse, true);
        Check("trigger: probe: would, no RT", d.event == Event::Would && !d.hold && d.byTrigger);
    }
    {
        Sample s;
        s.hold = 30.0f;
        Check("hold: at most 6 s", HoldMs(Config()[Kind::Loot], s) == kMostHoldMs);
        s.hold = 0.0f;
        Check("hold: a tap is the kind's", HoldMs(Config()[Kind::Loot], s) == 150);
    }
}

void TestRegistryTrigger() {
    Config c;
    c[Kind::Horse].via = Via::Pad;
    c[Kind::Horse].autoOn = false;  // only the trigger here
    Registry reg;
    Frame f;
    Decision d[kKindCount];
    uint64_t now = 1000;
    TriggerIn t;
    Result res = reg.Update(c, f, now, d, t);
    Check("registry: nothing there: nothing in range", res.inRange < 0 && !res.took);
    t.value = 1.0f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: a press with nothing in range is the game's", res.pressed && !res.took &&
                                                                     res.by < 0);
    t.value = 0.0f;
    reg.Update(c, f, now += 16, d, t);
    Sample& h = f.sample[static_cast<int>(Kind::Horse)];
    h.present = true;
    h.target = 1;
    h.reach = 0.6f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: the horse in range", res.inRange == static_cast<int>(Kind::Horse) && !res.took);
    t.value = 0.9f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: pressed: the horse takes it, RT held, the trigger is ours",
          res.by == 0 && d[0].event == Event::Act && d[0].hold && res.took);
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: held on: still ours", res.took && !res.pressed);
    t.value = 0.1f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: let go: the game's again", !res.took);
    // The game's prompt goes first.
    Sample& p = f.sample[static_cast<int>(Kind::Loot)];
    p.present = true;
    p.target = 0x77;
    p.reach = 0.0f;
    res = reg.Update(c, f, now += 400, d, t);
    Check("registry: a prompt and the horse: the prompt", res.inRange == static_cast<int>(Kind::Loot));
    // A fist is no interaction.
    t.value = 1.0f;
    t.fist = true;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: the fist (grip and trigger): not a press", !res.pressed && !res.took);
    t.value = 0.0f;
    t.fist = false;
    reg.Update(c, f, now += 16, d, t);
    // Busy: the press goes to the kind, refused, the trigger stays the game's.
    f.blockers[static_cast<int>(Kind::Loot)].busy = true;
    t.value = 1.0f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: a weapon in hand: refused, not taken",
          res.by == static_cast<int>(Kind::Loot) && d[4].event == Event::Refused && !res.took);
    t.value = 0.0f;
    f.blockers[static_cast<int>(Kind::Loot)].busy = false;
    reg.Update(c, f, now += 16, d, t);
    // A press during the trigger's cooldown waits (the latch), then acts.
    t.value = 1.0f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: loot taken by the trigger", d[4].event == Event::Act && res.took);
    t.value = 0.0f;
    for (int i = 0; i < 12; ++i) reg.Update(c, f, now += 16, d, t);  // Y up (150 ms)
    t.value = 1.0f;
    res = reg.Update(c, f, now += 16, d, t);
    Check("registry: pressed again within 0.3 s: waits", d[4].event != Event::Retry && res.took);
    bool later = false;
    for (int i = 0; i < 30 && !later; ++i) {
        res = reg.Update(c, f, now += 16, d, t);
        later = d[4].event == Event::Retry;
    }
    Check("registry: a quick second press waits out the cooldown, then acts", later && res.took);
    // The walking-in registry call still works and never sees the trigger.
    Registry plain;
    Decision e[kKindCount];
    plain.Update(c, f, 5000, e);
    Check("registry: walking in only: no trigger", !e[0].byTrigger && !e[4].byTrigger);
}

}  // namespace

int main() {
    TestKinds();
    TestTune();
    TestTuneOnTheLog();
    TestWords();
    TestPromptKind();
    TestEdge();
    TestMachineTrigger();
    TestRegistryTrigger();
    std::printf("\ninteraction_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
