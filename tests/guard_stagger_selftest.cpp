// Offline checks for guards that wear, react and break (src/game/GuardStagger.h, the owner
// 2026-12-17: "re-implement stagger and force animation reacts when we hit shields"): how many
// swings break whom, the reactions' grades and ladders, the break's opening and the recovery, what
// a shield bearer reads, the shield's side, the finisher, and guard_stagger.txt's words.
//
//   build\bin\guard_stagger_selftest.exe

#include <cmath>
#include <cstdio>
#include <string>

#include "game/GuardStagger.h"

using namespace tsv;
using namespace tsv::guardstagger;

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
bool Near(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }

const Config kDefault = Parse("", true);

// The swings of `power` that break a whole guard.
int SwingsToBreak(const Config& c, Foe foe, float most, float power, bool heavy, Met met = Met::Guard) {
    broken::Guard g{most, most, 200.0f};
    for (int n = 1; n <= 100; ++n) {
        const Blow b = Judge(c, foe, g, power, heavy, met);
        if (b.breaks) return n;
        g.left = b.after;
    }
    return 0;
}

void TestWear() {
    const Config& c = kDefault;
    Check("wear: a brute breaks in 5 x1 swings", SwingsToBreak(c, Foe::Brute, 175.0f, 1.0f, false) == 5);
    for (float p = 0.8f; p <= 1.25f; p += 0.05f) {
        const int n = SwingsToBreak(c, Foe::Brute, 175.0f, p, false);
        Check("wear: a brute breaks in 4 to 6 solid swings", n >= 4 && n <= 6);
    }
    for (float p = 1.25f; p <= 2.0f; p += 0.05f) {
        const int n = SwingsToBreak(c, Foe::Brute, 175.0f, p, true);
        Check("wear: a brute breaks in 2 or 3 heavy swings", n == 2 || n == 3);
    }
    Check("wear: taps take many", SwingsToBreak(c, Foe::Brute, 175.0f, 0.4f, false) >= 11);
    Check("wear: a normal enemy breaks in 3", SwingsToBreak(c, Foe::Normal, 50.0f, 1.0f, false) == 3);
    Check("wear: a normal enemy breaks in 2 heavy ones", SwingsToBreak(c, Foe::Normal, 50.0f, 1.25f, true) == 2);
    Check("wear: a boss takes more than a brute", SwingsToBreak(c, Foe::Boss, 175.0f, 1.0f, false) >= 9);
    Check("wear: past his guard, half", Near(Share(c, Foe::Brute, 1.0f, false, Met::Landed), 0.10f));
    Check("wear: through it, the whole", Near(Share(c, Foe::Brute, 1.0f, false, Met::Through), 0.20f));
    Check("wear: no power, none", Share(c, Foe::Brute, 0.0f, false, Met::Guard) == 0.0f);
    Check("wear: nonsense, none", Share(c, Foe::Brute, NAN, false, Met::Guard) == 0.0f);
    Check("wear: never more than the whole", Share(c, Foe::Normal, 50.0f, true, Met::Guard) == 1.0f);

    const Blow b = Judge(c, Foe::Brute, broken::Guard{175.0f, 30.0f, 200.0f}, 1.0f, false, Met::Guard);
    Check("break: the last swing breaks", b.breaks && b.grade == Grade::Break && b.after == 0.0f);
    Check("break: its block damage is enough for the game's branch", b.wear >= 30.0f);
    const Blow none = Judge(c, Foe::Brute, broken::Guard{175.0f, 0.0f, 200.0f}, 1.0f, false, Met::Guard);
    Check("break: a broken guard is not broken again", !none.breaks && none.wear == 0.0f);
    const Blow people = Judge(c, Foe::Normal, broken::Guard{0.0f, 0.0f, 50.0f}, 1.0f, false, Met::Guard);
    Check("break: a person with no guard points has nothing to break", !people.breaks && people.wear == 0.0f);
    const Config off = Parse("", false);
    const Blow no = Judge(off, Foe::Brute, broken::Guard{175.0f, 30.0f, 200.0f}, 1.0f, true, Met::Guard);
    Check("off: nothing", !off.on && !no.breaks && no.wear == 0.0f && no.grade == Grade::None);
}

void TestGrades() {
    const Config& c = kDefault;
    const broken::Guard g{175.0f, 175.0f, 200.0f};
    const auto grade = [&](float p, bool heavy, Met met) { return Judge(c, Foe::Brute, g, p, heavy, met).grade; };
    Check("grade: a tap gets none", grade(0.4f, false, Met::Guard) == Grade::None);
    Check("grade: a solid one, light", grade(0.8f, false, Met::Guard) == Grade::Light);
    Check("grade: a hard one, heavy", grade(1.4f, false, Met::Guard) == Grade::Heavy);
    Check("grade: Jin's heavy, heavy", grade(1.25f, true, Met::Guard) == Grade::Heavy);
    Check("grade: a light one that landed plays the hit's own", grade(1.0f, false, Met::Landed) == Grade::None);
    Check("grade: a heavy one that landed staggers", grade(1.25f, true, Met::Landed) == Grade::Heavy);
    Check("ladder: the break starts with his own break", LadderFor(c, Grade::Break).asks[0] == Ask::BreakAnim);
    Check("ladder: none for none", LadderFor(c, Grade::None).asks[0] == Ask::None);
    Check("ladder: a boss is never made to stumble",
          !AllowedFor(Foe::Boss, Ask::Stumble) && !AllowedFor(Foe::Boss, Ask::BreakAnim) &&
              AllowedFor(Foe::Boss, Ask::Tag) && AllowedFor(Foe::Boss, Ask::Blocked));
    Check("ladder: a brute is", AllowedFor(Foe::Brute, Ask::Stumble));

    State s;
    Check("gap: the first is asked", MayReact(c, s, Grade::Light, 1000));
    NoteReact(c, s, Grade::Light, 1000);
    Check("gap: not another light at once", !MayReact(c, s, Grade::Light, 1200));
    Check("gap: a heavy one over it", MayReact(c, s, Grade::Heavy, 1200));
    Check("gap: a light one after the gap", MayReact(c, s, Grade::Light, 1500));
    Check("down: a light one leaves his guard", !Down(&s, 1001));
    NoteReact(c, s, Grade::Heavy, 2000);
    Check("down: a heavy one knocks it down", Down(&s, 2000) && Down(&s, 2899) && !Down(&s, 2900));
    Check("down: nobody known", !Down(nullptr, 5));
}

void TestTick() {
    const Config& c = kDefault;
    State s;
    s.who = 0x1000;
    broken::Guard g{100.0f, 100.0f, 200.0f};
    uint64_t t = 10000;
    Check("tick: a whole guard is left alone", !Tick(c, s, g, t).set);
    g.left = 60.0f;  // worn
    Check("recover: not at once", !Tick(c, s, g, t += 100).set);
    Check("recover: not before the rest", !Tick(c, s, g, t += 3900).set);
    Step st = Tick(c, s, g, t += 200);
    Check("recover: then a step", st.set && Near(st.to, 63.0f) && !st.closes);
    g.left = st.to;
    Check("recover: one step each half second", !Tick(c, s, g, t += 100).set);
    for (int i = 0; i < 200 && g.left < g.most; ++i) {
        st = Tick(c, s, g, t += 500);
        if (st.set) g.left = st.to;
    }
    Check("recover: up to the whole", g.left == 100.0f);
    Check("recover: and no further", !Tick(c, s, g, t += 500).set);
    g.left = 50.0f;
    Tick(c, s, g, t += 500);
    g.left = 40.0f;  // hit again just before the rest is over
    Tick(c, s, g, t += 3900);
    Check("recover: a new hit starts the rest again", !Tick(c, s, g, t += 3900).set);

    g.left = 0.0f;
    st = Tick(c, s, g, t += 10);
    Check("break: seen once", st.justBroke && !st.set && Down(&s, t));
    const uint64_t broke = t;
    st = Tick(c, s, g, broke + 2999);
    Check("break: open for `open`", !st.set && !st.justBroke && Down(&s, broke + 2999));
    st = Tick(c, s, g, broke + 3000);
    Check("break: then whole again", st.set && st.closes && st.to == 100.0f && !Down(&s, broke + 3000));
    g.left = 0.0f;
    Tick(c, s, g, broke + 4000);
    g.left = 100.0f;  // the game gave it back itself
    st = Tick(c, s, g, broke + 4100);
    Check("break: the game may close it itself", !st.set && !Down(&s, broke + 4100));
    g.health = 0.0f;
    g.left = 0.0f;
    Check("dead: nothing", !Tick(c, s, g, broke + 9000).set && s.brokenMs == 0);
}

void TestReads() {
    const Config& c = kDefault;
    State s;
    s.who = 0x38A72C6D000;
    int read = 0;
    for (uint32_t n = 0; n < 2000; ++n) read += Reads(c, &s, s.who, n, 1000) ? 1 : 0;
    Check("reads: about 70 in 100", read > 1300 && read < 1500);
    bool same = true;
    for (uint32_t n = 0; n < 50; ++n) same = same && Reads(c, &s, s.who, n, 1000) == Reads(c, &s, s.who, n, 1040);
    Check("reads: the same all through a swing", same);
    Config all = c;
    all.reads = 1.0f;
    Check("reads: 1 reads all", Reads(all, &s, s.who, 7, 1000));
    s.downUntil = 2000;
    Check("reads: none while his guard is knocked down", !Reads(all, &s, s.who, 7, 1500) && Reads(all, &s, s.who, 7, 2000));
    uint64_t t = 5000;
    for (; t <= 7400; t += 50) NoteWindow(s, true, t);
    Check("hold: still reads", Reads(all, &s, s.who, 7, 7400));
    NoteWindow(s, false, 7450);  // a frame of a closed tag
    for (t = 7500; t <= 7600; t += 50) NoteWindow(s, true, t);
    Check("hold: enough guarding, he reads none", UpFor(s, 7600) == 2600 && !Reads(all, &s, s.who, 7, 7600));
    for (t = 7650; t <= 8100; t += 50) NoteWindow(s, false, t);
    Check("hold: down again, he reads", UpFor(s, 8100) == 0 && Reads(all, &s, s.who, 7, 8100));
    Config off = c;
    off.on = false;
    off.reads = 0.0f;
    Check("off: all are read", Reads(off, &s, s.who, 7, 8100));
}

void TestShield() {
    const Config& c = kDefault;
    Check("shield: none cuts through it", ShieldHolds(c, 5.0f));
    Check("shield: `shield_cut 1.5`", ShieldHolds(Parse("shield_cut 1.5", true), 1.4f) &&
                                          !ShieldHolds(Parse("shield_cut 1.5", true), 1.5f));
    const float place[3] = {100, 200, 0}, forward[3] = {1, 0, 0};
    const float shield[3] = {130, 230, 110};  // in front, to his left (45 degrees)
    const auto from = [&](float deg) {
        static float at[3];
        at[0] = place[0] + 150.0f * std::cos(deg * 3.14159265f / 180.0f);
        at[1] = place[1] + 150.0f * std::sin(deg * 3.14159265f / 180.0f);
        at[2] = 120.0f;
        return at;
    };
    Check("side: from in front", Covers(place, forward, shield, from(0), c.arc));
    Check("side: from the shield's side", Covers(place, forward, shield, from(100), c.arc));
    Check("side: not from his open side", !Covers(place, forward, shield, from(-60), c.arc));
    Check("side: not from behind", !Covers(place, forward, shield, from(180), c.arc));
    const float middle[3] = {101, 200, 110};
    Check("side: a shield at his middle covers his front",
          Covers(place, forward, middle, from(60), c.arc) && Covers(place, forward, middle, from(-60), c.arc) &&
              !Covers(place, forward, middle, from(120), c.arc));
    const float bad[3] = {NAN, 0, 0};
    Check("side: unreadable covers", Covers(place, bad, bad, from(180), c.arc));
}

void TestFinish() {
    const Config& c = kDefault;
    Check("finish: a broken brute at 60 of 200", Finishes(c, Foe::Brute, true, 60.0f, 200.0f, 1.0f));
    Check("finish: not at 100", !Finishes(c, Foe::Brute, true, 100.0f, 200.0f, 1.0f));
    Check("finish: not with his guard whole", !Finishes(c, Foe::Brute, false, 10.0f, 200.0f, 1.0f));
    Check("finish: not a tap", !Finishes(c, Foe::Brute, true, 10.0f, 200.0f, 0.4f));
    Check("finish: never a boss", !Finishes(c, Foe::Boss, true, 10.0f, 200.0f, 1.0f));
    Check("finish: his most health not known", !Finishes(c, Foe::Brute, true, 10.0f, NAN, 1.0f));
}

void TestWords() {
    Check("words: no file is off", !Parse("", false).on);
    Check("words: an empty file is the defaults", Parse("", true) == Config{});
    Check("words: off", !Parse("off", true).on);
    const Config c = Parse(
        "brute 0.3 normal=0.5\nheavy 2 landed 0 solid 0.6\nheavy_at 1.1 gap 300, down 400 open 5000\n"
        "rest 1000 recover 0.2 shield_cut 1.5 arc 60 reads 0.5 hold 0 finish 0.5\n"
        "light flinch\nstrong none\nbreak stumble tag\nelite 0.4 boss 0.05",
        true);
    Check("words: the shares", Near(c.share[1], 0.3f) && Near(c.share[0], 0.5f) && Near(c.share[2], 0.4f) &&
                                   Near(c.share[3], 0.05f));
    Check("words: the numbers", c.heavy == 2.0f && c.landed == 0.0f && Near(c.solid, 0.6f) &&
                                    Near(c.heavyAt, 1.1f) && c.gapMs == 300 && c.downMs == 400 &&
                                    c.openMs == 5000 && c.restMs == 1000 && Near(c.recover, 0.2f) &&
                                    c.shieldCut == 1.5f && c.arc == 60.0f && c.reads == 0.5f && c.holdMs == 0 &&
                                    c.finish == 0.5f);
    Check("words: the ladders", c.light.asks[0] == Ask::Flinch && c.light.asks[1] == Ask::None &&
                                    c.strong.asks[0] == Ask::None && c.broke.asks[0] == Ask::Stumble &&
                                    c.broke.asks[1] == Ask::Tag && c.broke.asks[2] == Ask::None);
    const Config bad = Parse("brute 7 heavy x reads -1 open light wrong finish", true);
    Check("words: out of range or missing keep the defaults", bad == Config{});
}

void TestBook() {
    Book b;
    for (int i = 1; i <= Book::kMost; ++i) b.Of(static_cast<uintptr_t>(i), 100 + i);
    b.Of(1, 1000);
    b.Of(99, 1001);
    Check("book: the one seen longest ago goes", !b.Find(2) && b.Find(1) && b.Find(99) && b.Find(3));
    Check("book: nobody", !b.Find(0) && !b.Of(0, 1));
}

}  // namespace

int main() {
    TestWear();
    TestGrades();
    TestTick();
    TestReads();
    TestShield();
    TestFinish();
    TestWords();
    TestBook();
    std::printf("guard_stagger_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
