// Offline checks for the auto interactions (AutoInteract.h): the registry, the switch file and the
// older files' words, the gate after the opposite action, the shared machine (zone, approach, jump,
// stick, facing, dwell, cooldown, tries, re-arming, blockers, probe, the call), each kind's
// defaults, and one act at a time. Run: build\bin\auto_interact_selftest.exe
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/AutoInteract.h"
#include "game/AutoMount.h"

namespace {
int g_checks = 0;
int g_failed = 0;
void Check(const char* name, bool ok) {
    ++g_checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    g_failed += ok ? 0 : 1;
}
bool Near(float a, float b, float e = 0.01f) {
    return std::fabs(a - b) <= e;
}

using namespace tsv::autointeract;

void TestRegistry() {
    bool ordered = true;
    for (int i = 0; i < kKindCount; ++i) ordered = ordered && static_cast<int>(kKinds[i].kind) == i;
    Check("registry: one entry per kind, in the enum's order", ordered);
    Kind k = Kind::Count;
    Check("registry: keys", KindByKey("horse", &k) && k == Kind::Horse && KindByKey("squeeze", &k) &&
                                k == Kind::Squeeze && KindByKey("crawl", &k) && k == Kind::Crawl &&
                                KindByKey("door", &k) && k == Kind::Door && !KindByKey("ladder", &k));
    Check("registry: only the horse has an opposite action",
          Info(Kind::Horse).opposite != nullptr && Info(Kind::Squeeze).opposite == nullptr);
}

void TestDefaults() {
    const Config c(false);  // the measured tune (the tune block is interaction_selftest's)
    const Rules& h = c[Kind::Horse];
    Check("horse: on, 150 cm, 5 cm/s, a jump counts", h.on && !h.probe && h.radius == 150.0f &&
                                                          h.speed == 5.0f && h.jump);
    Check("horse: standing facing it 0.3 s within 45 deg counts", h.face == 0.3f && h.facing == 45.0f);
    Check("horse: after a dismount 1.5 s shut, 2.5 s ease, from 60% and 30 cm/s",
          h.shut == 1.5f && h.ease == 2.5f && h.hardScale == 0.6f && h.hardSpeed == 30.0f);
    Check("horse: RT held 250 ms, 3 tries 1.5 s apart, by the pad",
          h.button == Button::RT && h.holdMs == 250 && h.tries == 3 && h.cooldown == 1.5f &&
              h.via == Via::Pad);
    for (Kind k : {Kind::Squeeze, Kind::Crawl}) {
        const Rules& p = c[k];
        Check(k == Kind::Squeeze ? "squeeze: on, Y tapped, 40 cm/s or the stick, 0.2 s, 60 deg"
                                 : "crawl: on, Y tapped, 40 cm/s or the stick, 0.2 s, 60 deg",
              p.on && p.button == Button::RT && p.holdMs == 150 && p.speed == 40.0f && p.stick &&
                  p.dwell == 0.2f && p.facing == 60.0f && p.face < 0.0f && p.tries == 1 &&
                  p.cooldown == 3.0f && p.rearm == 1.0f && !p.jump && p.shut == 0.0f);
    }
    Check("door: off by default (an open hand's push opens doors)", !c[Kind::Door].on);
    char text[400];
    Describe(Kind::Horse, h, text, sizeof(text));
    Check("described: the horse", std::strstr(text, "horse mount") && std::strstr(text, "RT") &&
                                      std::strstr(text, "dismount"));
    Describe(Kind::Door, c[Kind::Door], text, sizeof(text));
    Check("described: off", std::strstr(text, "door: off") != nullptr);
}

void TestParse() {
    const Config d;
    Check("an empty file: the defaults", Parse("") == d);
    Check("off: every kind off", !Parse("off")[Kind::Horse].on && !Parse("OFF")[Kind::Crawl].on);
    const Config probe = Parse("probe\n");
    Check("probe: every kind on, logs only", probe[Kind::Door].on && probe[Kind::Door].probe &&
                                                 probe[Kind::Horse].probe);
    const Config c = Parse("horse radius 200 speed 0 face off  # a comment\n"
                           "squeeze speed 60, dwell=0.5 facing 30 button RT call\n"
                           "crawl off\n"
                           "door on cooldown 5 rearm 2 tries 2\n"
                           "horse shut 1 ease 0 button y pad\n");
    const Rules& h = c[Kind::Horse];
    Check("horse words", h.radius == 200.0f && h.speed == 0.0f && h.face < 0.0f && h.shut == 1.0f &&
                             h.ease == 0.0f && h.button == Button::RT && h.via == Via::Pad);
    const Rules& s = c[Kind::Squeeze];
    Check("squeeze words (commas and = are spaces)",
          s.speed == 60.0f && s.dwell == 0.5f && s.facing == 30.0f && s.button == Button::RT &&
              s.via == Via::Call);
    Check("crawl off", !c[Kind::Crawl].on);
    Check("door on with numbers", c[Kind::Door].on && c[Kind::Door].cooldown == 5.0f &&
                                      c[Kind::Door].rearm == 2.0f && c[Kind::Door].tries == 2);
    const Config wild = Parse("horse radius 9000 speed -3 tries 9 button Z face 0.5\n", Config(false));
    Check("out of range keeps the value; an unknown button is skipped",
          wild[Kind::Horse].radius == 150.0f && wild[Kind::Horse].speed == 5.0f &&
              wild[Kind::Horse].tries == 3 && wild[Kind::Horse].button == Button::RT &&
              wild[Kind::Horse].face == 0.5f);
    Check("a word on another line is not a kind's", Parse("radius 10\n", Config(false))[Kind::Horse].radius == 150.0f);
    Check("unknown kinds are skipped", Parse("ladder on\n") == d);
    Check("a later line wins", Parse("horse off\nhorse on\n")[Kind::Horse].on);
}

void TestOlderFiles() {
    Config c(false);
    ApplyMountFile("range 120 cooldown 2 ease 1\n", &c);
    Check("auto_mount.txt: range, cooldown (the shut), ease", c[Kind::Horse].radius == 120.0f &&
                                                                c[Kind::Horse].shut == 2.0f &&
                                                                c[Kind::Horse].ease == 1.0f);
    Config off;
    ApplyMountFile("off", &off);
    Check("auto_mount.txt: off", !off[Kind::Horse].on && off[Kind::Squeeze].on);
    Config probe(false);
    ApplyMountFile("probe range 9000", &probe);
    Check("auto_mount.txt: probe; an out-of-range range kept",
          probe[Kind::Horse].probe && probe[Kind::Horse].radius == 150.0f);
    Config t(false);
    ApplyTraverse(tsv::autotraverse::Parse(true, "setstate speed 60 reach 200 angle 45"), &t);
    Check("auto_traverse.txt: squeeze and crawl take its numbers and setstate (the call)",
          t[Kind::Squeeze].speed == 60.0f && t[Kind::Crawl].radius == 200.0f &&
              t[Kind::Crawl].facing == 45.0f && t[Kind::Squeeze].via == Via::Call &&
              t[Kind::Door].via == Via::Pad && t[Kind::Horse].speed == 5.0f);
    Config toff;
    ApplyTraverse(tsv::autotraverse::Parse(true, "off"), &toff);
    Check("auto_traverse.txt: off turns the squeeze and the crawl off",
          !toff[Kind::Squeeze].on && !toff[Kind::Crawl].on && toff[Kind::Horse].on);
    Config none;
    ApplyTraverse(tsv::autotraverse::Parse(false, ""), &none);
    Check("no auto_traverse.txt: the defaults", none == Config());
    Config over;
    ApplyMountFile("off", &over);
    over = Parse("horse on radius 180\n", over);
    Check("auto_interact.txt over the older files", over[Kind::Horse].on &&
                                                       over[Kind::Horse].radius == 180.0f);
}

void TestGate() {
    const Rules h = Config(false)[Kind::Horse];
    Check("gate: none this session: easy", GateAt(h, -1.0f).state == GateState::Easy &&
                                               GateAt(h, NAN).scale == 1.0f);
    const Gate shut = GateAt(h, 1.0f);
    Check("gate: 1 s after: shut", shut.state == GateState::Shut && shut.scale == 0.0f);
    const Gate open = GateAt(h, 1.5f);
    Check("gate: opens hard at 60% and 30 cm/s", open.state == GateState::Hard &&
                                                     Near(open.scale, 0.6f) &&
                                                     Near(open.speed, 30.0f));
    const Gate mid = GateAt(h, 1.5f + 1.25f);
    Check("gate: halfway eased", mid.state == GateState::Hard && Near(mid.eased, 0.5f) &&
                                     Near(mid.scale, 0.8f) && Near(mid.speed, 17.5f));
    const Gate easy = GateAt(h, 4.0f);
    Check("gate: easy after 4 s", easy.state == GateState::Easy && easy.scale == 1.0f &&
                                      easy.speed == 5.0f);
    const Rules p = Config(false)[Kind::Squeeze];
    Check("gate: a kind without one is always easy", GateAt(p, 0.0f).state == GateState::Easy);
}

// The horse, by its machine, at a place in its zone (reach) moving at it.
struct Run {
    Config c = Config(false);  // the measured tune
    Machine m;
    uint64_t now = 10000;
    Sample s;
    Blockers b;
    Run() {
        s.present = true;
        s.target = 1;
        s.moved = true;
        s.reach = 3.0f;  // far
    }
    Decision Step(uint64_t ms = 16, Kind k = Kind::Horse) {
        now += ms;
        const Decision d = m.Update(c[k], s, b, now);
        s.opposite = false;
        return d;
    }
    Decision For(uint64_t ms, Kind k = Kind::Horse) {
        Decision last, first;
        bool acted = false;
        for (uint64_t t = 0; t < ms; t += 16) {
            last = Step(16, k);
            if (!acted && (last.event == Event::Act || last.event == Event::Would)) {
                first = last;
                acted = true;
            }
        }
        return acted ? first : last;
    }
};

void TestHorse() {
    {
        Run r;
        Check("horse: far: nothing", r.Step().why == Why::OutOfZone);
        r.s.reach = 0.9f;
        r.s.approach = 6.0f;
        const Decision d = r.Step();
        Check("horse: in the 150 cm zone at 6 cm/s: RT at once",
              d.event == Event::Act && d.hold && d.tries == 1);
        Check("horse: RT held 250 ms", r.Step(200).hold && !r.Step(60).hold);
        r.s.approach = 0.0f;
        int retries = 0;
        bool spentSaid = false;
        for (int i = 0; i < 400; ++i) {
            const Decision d = r.Step();
            retries += d.event == Event::Retry ? 1 : 0;
            spentSaid = spentSaid || d.event == Event::Spent;
        }
        Check("horse: still there: two more tries without moving, 1.5 s apart, then spent",
              retries == 2 && spentSaid);
        const Decision spent = r.Step();
        Check("horse: 3 tries, then spent until he leaves", r.m.taken() == 1 && spent.why == Why::Taken);
        r.s.reach = 1.3f;
        r.Step();
        r.s.reach = 0.5f;
        r.s.approach = 10.0f;
        Check("horse: out past 1.25 of the zone and back: again", r.Step().event == Event::Act);
        r.s.done = true;
        r.s.present = false;
        Check("horse: in the saddle: done, no RT", r.For(400).why == Why::Done && !r.Step().hold);
    }
    {
        Run r;
        r.s.reach = 0.9f;
        r.s.approach = 3.0f;
        Check("horse: 3 cm/s is not approaching", r.Step().why == Why::Still);
        r.s.facingCos = std::cos(30.0f * 3.14159265f / 180.0f);
        Check("horse: facing it, not yet 0.3 s", r.Step().why == Why::Dwell);
        Check("horse: facing it 0.3 s: gets on", r.For(320).event == Event::Act);
    }
    {
        Run r;
        r.s.reach = 0.9f;
        r.s.facingCos = std::cos(60.0f * 3.14159265f / 180.0f);
        Check("horse: facing 60 deg away does not count", r.For(1000).event == Event::None);
        r.s.rise = 200.0f;
        r.s.approach = -10.0f;
        Check("horse: a jump not away from it counts", r.Step().event == Event::Act);
    }
    {
        Run r;
        r.s.reach = 0.9f;
        r.s.rise = -200.0f;
        r.s.approach = -50.0f;
        Check("horse: a jump away does not", r.For(500).event == Event::None);
    }
    {
        Run r;  // the gate after a dismount
        r.s.opposite = true;
        r.s.reach = 0.5f;
        r.s.approach = 100.0f;
        const Decision d = r.Step();
        Check("horse: a dismount: the gate shuts", d.event == Event::Opposite && d.why == Why::Shut);
        Check("horse: shut 1.5 s even running at it", r.For(1400).why == Why::Shut);
        r.s.approach = 0.0f;
        r.For(150);
        r.s.reach = 0.7f;
        r.s.approach = 20.0f;
        Check("horse: just open: 70% of the zone is out (60%)", r.Step().why == Why::OutOfZone);
        r.s.reach = 0.5f;
        Check("horse: just open: 20 cm/s is too slow (30)", r.Step().why == Why::Still);
        r.s.approach = 35.0f;
        Check("horse: just open: 35 cm/s at 50%: on", r.Step().event == Event::Act);
    }
    {
        Run r;  // standing facing it right after a dismount does not count
        r.s.opposite = true;
        r.Step();
        r.s.reach = 0.3f;
        r.s.facingCos = 1.0f;
        Check("horse: facing it while the gate is hard: no", r.For(3000).event == Event::None);
        Check("horse: once easy, facing it 0.3 s: on", r.For(1500).event == Event::Act);
    }
    {
        Run r;
        r.s.reach = 0.5f;
        r.s.approach = 50.0f;
        r.b.tooFast = true;
        const Decision d = r.Step();
        Check("horse: galloping: refused", d.event == Event::Refused && d.why == Why::TooFast);
        r.b.tooFast = false;
        r.b.busy = true;
        Check("horse: the sword out: refused", r.Step().why == Why::Busy);
        r.b.busy = false;
        r.b.fist = true;
        Check("horse: the fist stance: refused", r.Step().why == Why::Fist);
        r.b.fist = false;
        r.b.notPlay = true;
        Check("horse: a menu: refused", r.Step().why == Why::NotPlay);
        r.b.notPlay = false;
        Check("horse: and then on", r.Step().event == Event::Act);
    }
    {
        Run r;
        r.c[Kind::Horse].probe = true;
        r.s.reach = 0.5f;
        r.s.approach = 50.0f;
        const Decision d = r.Step();
        Check("horse: probe: would, no RT", d.event == Event::Would && !d.hold);
        Check("horse: probe: once per approach", r.For(5000).event == Event::None);
    }
    {
        Run r;
        r.c[Kind::Horse].on = false;
        r.s.reach = 0.5f;
        r.s.approach = 50.0f;
        Check("horse: off: nothing", r.Step().why == Why::Off && !r.Step().hold);
    }
}

void TestPrompts() {
    {
        Run r;  // a squeeze: the game's own zone (reach 0), walking into it
        r.s.target = 0xABC;
        r.s.reach = 0.0f;
        r.s.approach = 50.0f;
        Check("squeeze: walking in: the dwell first", r.Step(16, Kind::Squeeze).why == Why::Dwell);
        const Decision d = r.For(250, Kind::Squeeze);
        Check("squeeze: after 0.2 s: Y", d.event == Event::Act && d.target == 0xABC);
        Check("squeeze: once per approach", r.For(5000, Kind::Squeeze).why == Why::Taken);
        r.s.present = false;
        r.For(1100, Kind::Squeeze);
        r.s.present = true;
        Check("squeeze: off the prompt 1 s, back: taken again",
              r.For(400, Kind::Squeeze).event == Event::Act);
    }
    {
        Run r;
        r.s.target = 7;
        r.s.reach = 0.0f;
        r.s.approach = 10.0f;
        r.s.stick = 0.8f;
        Check("crawl: the stick pushed into it counts", r.For(300, Kind::Crawl).event == Event::Act);
    }
    {
        Run r;
        r.s.target = 7;
        r.s.reach = 0.0f;
        r.s.approach = 50.0f;
        r.s.facingCos = 0.2f;
        Check("squeeze: placed and facing away: not taken",
              r.For(500, Kind::Squeeze).why == Why::Away);
        r.s.facingCos = 0.9f;
        r.s.reach = 1.2f;
        Check("squeeze: placed out of reach: not taken",
              r.For(500, Kind::Squeeze).why == Why::OutOfZone);
    }
    {
        Run r;
        r.s.target = 7;
        r.s.reach = 0.0f;
        r.s.approach = 50.0f;
        r.b.fight = true;
        Check("squeeze: a fight: refused", r.For(400, Kind::Squeeze).why == Why::Fight);
        r.b.fight = false;
        r.b.riding = true;
        Check("squeeze: riding: refused", r.For(400, Kind::Squeeze).why == Why::Riding);
    }
    {
        Run r;
        r.c[Kind::Squeeze].via = Via::Call;
        r.s.target = 7;
        r.s.reach = 0.0f;
        r.s.approach = 50.0f;
        const Decision d = r.For(300, Kind::Squeeze);
        Check("squeeze: by the call: acts, holds no button", d.event == Event::Act && !d.hold);
    }
    {
        Run r;
        r.s.target = 7;
        r.s.reach = 0.0f;
        r.s.approach = 50.0f;
        Check("door: off by default: nothing", r.For(500, Kind::Door).why == Why::Off);
    }
}

void TestRegistryArbiter() {
    Config c(false);
    Registry reg;
    Frame f;
    Sample& h = f.sample[static_cast<int>(Kind::Horse)];
    h.present = true;
    h.target = 1;
    h.moved = true;
    h.reach = 0.5f;
    h.approach = 50.0f;
    Sample& s = f.sample[static_cast<int>(Kind::Squeeze)];
    s.present = true;
    s.target = 9;
    s.moved = true;
    s.reach = 0.0f;
    s.approach = 50.0f;
    Decision d[kKindCount];
    uint64_t now = 5000;
    reg.Update(c, f, now, d);
    Check("registry: the horse acts first", d[0].event == Event::Act && d[0].hold);
    bool waited = true, squeezed = false, sawOther = false;
    for (int i = 0; i < 60 && !squeezed; ++i) {
        now += 16;
        reg.Update(c, f, now, d);
        squeezed = d[1].event == Event::Act;
        if (d[0].hold && (squeezed || d[1].hold)) waited = false;
        sawOther = sawOther || d[1].why == Why::Other;
    }
    Check("registry: the squeeze waits while RT is held", waited && sawOther);
    Check("registry: then the squeeze takes its turn, alone", squeezed && !d[0].hold);
    Config off = c;
    off[Kind::Squeeze].on = false;
    Registry quiet;
    Frame g;
    g.sample[1] = s;
    for (int i = 0; i < 40; ++i) quiet.Update(off, g, now += 16, d);
    Check("registry: a kind off never acts", d[1].why == Why::Off && !d[1].hold);
}

// The horse's detector into its sample: AutoMount.h's Reach at the configured radius.
void TestHorseSample() {
    tsv::automount::Place p;
    p.known = true;
    p.forward = -139.0f;
    p.left = -12.0f;
    p.up = -186.0f;
    const float reach = tsv::automount::Reach(p, Config(false)[Kind::Horse].radius);
    Check("horse sample: 139 cm behind (missed in the logs) is in the new zone", reach <= 1.0f);
    Run r;
    r.s.reach = reach;
    r.s.approach = 5.0f;  // the logged 5 cm/s
    Check("horse sample: and 5 cm/s gets him on now", r.Step().event == Event::Act);
}

}  // namespace

int main() {
    TestRegistry();
    TestDefaults();
    TestParse();
    TestOlderFiles();
    TestGate();
    TestHorse();
    TestPrompts();
    TestRegistryArbiter();
    TestHorseSample();
    std::printf("\nauto_interact_selftest: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
