// Offline checks for EnemyAI's React part (src/game/EnemyAIReact.h; docs/ENEMY-REACTIONS.md): the
// words of enemy_react.txt, the swing's shape, who parries, the answer at a swing's start (guard,
// dodge, soft parry by chance and out of a chase), the one outcome at the blade's contact (kept for
// the swing), the stagger's refinement, the tally and the sidestep's reach.
//
//   build\bin\enemy_react_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/EnemyAIReact.h"

using namespace tsv;
using namespace tsv::enemyai;
using namespace tsv::enemyai::react;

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

bool Near(float a, float b, float e = 1e-3f) { return std::fabs(a - b) <= e; }

Who Melee() {
    Who w;
    w.kind = Kind::Melee;
    return w;
}

StartIn Start(uint32_t swing, uint64_t now) {
    StartIn in;
    in.who = Melee();
    in.swing = swing;
    in.now = now;
    in.shape = Shape::LeftToRight;
    in.distanceCm = 300.0f;
    in.dodgeChance = 1.0f;
    in.dodgeCooldownMs = 900;
    in.dodgeRoll = 0.0f;
    in.parryRoll = 0.99f;
    return in;
}

void Words() {
    const Settings none = Parse("", false);
    Check("no file: on, the defaults", none.on && none.parry == kParryDefault && none.chase == 1 &&
                                           none.dodgeCm == kDodgeCmDefault && none.front);
    const Settings empty = Parse("", true);
    Check("empty file: on, the defaults", empty == none);
    Check("off", !Parse("off\n", true).on);
    Check("no", !Parse("no", true).on);
    const Settings s = Parse("parry 0.3 repeat 0.2 most 0.9 chase 2 dodge_cm 320 safe 500 front no\n", true);
    Check("parry", Near(s.parry, 0.3f));
    Check("repeat", Near(s.repeat, 0.2f));
    Check("most", Near(s.most, 0.9f));
    Check("chase", s.chase == 2);
    Check("dodge_cm", Near(s.dodgeCm, 320.0f));
    Check("safe", s.safeMs == 500);
    Check("front no", !s.front && s.on);
    Check("front off keeps it on", Parse("front off", true).on && !Parse("front off", true).front);
    const Settings bad = Parse("parry 2 dodge_cm 50 chase 9 safe -1 most x", true);
    Check("out of range words are left", bad == none);
    Check("dodge_cm 0: the game's own", Parse("dodge_cm 0", true).dodgeCm == 0.0f);
    Check("a comment", Parse("parry 0.5 # parry 0.9", true).parry == 0.5f);
    Check("PARRY=0.4, case and =", Near(Parse("PARRY=0.4", true).parry, 0.4f));
}

void Shares() {
    Who w = Melee();
    Check("melee 1", ParryShare(w) == 1.0f);
    w.rank = eliteboss::Rank::Elite;
    Check("elite 1.5", ParryShare(w) == 1.5f);
    w.rank = eliteboss::Rank::Boss;
    Check("boss 2", ParryShare(w) == 2.0f);
    w = Who{};
    w.kind = Kind::Archer;
    Check("archer 0.5", ParryShare(w) == 0.5f);
    w.kind = Kind::Brute;
    Check("brute never", ParryShare(w) == 0.0f);
    w.kind = Kind::Beast;
    Check("beast never", ParryShare(w) == 0.0f);
    w.kind = Kind::Villager;
    Check("villager never", ParryShare(w) == 0.0f);
}

void Shapes() {
    const float toJin[2] = {-100.0f, 0.0f};  // Jin west of him: he faces -x, his left is -y
    const float thrust[3] = {800.0f, 50.0f, -30.0f};
    Check("thrust", ShapeOf(thrust, toJin) == Shape::Thrust);
    const float down[3] = {100.0f, 200.0f, -900.0f};
    Check("down", ShapeOf(down, toJin) == Shape::Down);
    const float up[3] = {0.0f, 100.0f, 700.0f};
    Check("up", ShapeOf(up, toJin) == Shape::Up);
    // Facing -x, counterclockwise of the front is -y: moving toward -y goes toward his left.
    const float toLeft[3] = {0.0f, -900.0f, 100.0f};
    Check("toward his left: from his right", ShapeOf(toLeft, toJin) == Shape::RightToLeft);
    const float toRight[3] = {0.0f, 900.0f, 100.0f};
    Check("toward his right: from his left", ShapeOf(toRight, toJin) == Shape::LeftToRight);
    const float slow[3] = {10.0f, 10.0f, 0.0f};
    Check("too slow: unknown", ShapeOf(slow, toJin) == Shape::Unknown);
    const float none[2] = {0.0f, 0.0f};
    Check("on top of him: unknown", ShapeOf(thrust, none) == Shape::Unknown);
}

void Answers() {
    const Settings s;
    Memory m;
    m.person = 1;
    StartIn in = Start(10, 100000);
    StartOut o = Plan(s, m, in);
    Check("a free melee man dodges (chance 1)", o.answer == Answer::Dodge && m.plan == Answer::Dodge &&
                                                    m.planSwing == 10);
    in = Start(11, 100100);
    in.attacking = true;
    Check("attacking: none", Plan(s, m, in).answer == Answer::None);
    in = Start(12, 100200);
    in.guardUp = true;
    o = Plan(s, m, in);
    Check("his guard up: guard, no sidestep", o.answer == Answer::Guard);
    in = Start(13, 100300);
    in.sees = false;
    Check("from behind: none", Plan(s, m, in).answer == Answer::None);
    in = Start(14, 100400);
    in.alive = false;
    Check("dead: none", Plan(s, m, in).answer == Answer::None);
    in = Start(15, 100500);
    in.bound = true;
    Check("bound: none", Plan(s, m, in).answer == Answer::None);
    // He guarded the last swing.
    Memory g;
    Keep(g, 20, Outcome::Guarded, 200000);
    in = Start(21, 200500);
    Check("guarded 500 ms ago: guard", Plan(s, g, in).answer == Answer::Guard);
    in = Start(22, 201000);
    Check("guarded 1000 ms ago: free again", Plan(s, g, in).answer == Answer::Dodge);
    // Cooldown.
    in = Start(23, 300000);
    in.sinceDodgeMs = 300;
    o = Plan(s, g, in);
    Check("in his cooldown: none", o.answer == Answer::None && std::strstr(o.why, "cooldown"));
    // Parry by chance: 0.15 for one swing; the roll under it parries.
    Memory p;
    in = Start(30, 400000);
    in.parryRoll = 0.1f;
    o = Plan(s, p, in);
    Check("a parry by chance", o.answer == Answer::Parry && !o.chased && Near(o.parryChance, 0.15f));
    // Identical swings raise it: the third in a row has 0.15 + 2 * 0.15.
    Memory r;
    for (uint32_t i = 0; i < 3; ++i) {
        in = Start(40 + i, 500000 + i * 1000);
        in.parryRoll = 0.99f;
        in.dodgeChance = 0.0f;
        o = Plan(s, r, in);
    }
    Check("three identical: 0.45", Near(o.parryChance, 0.45f) && r.same == 3);
    in = Start(50, 500000 + 2500);
    in.shape = Shape::Down;
    in.dodgeChance = 0.0f;
    o = Plan(s, r, in);
    Check("another shape: back to 0.15", Near(o.parryChance, 0.15f) && r.same == 1);
    for (uint32_t i = 0; i < 8; ++i) {
        in = Start(60 + i, 600000 + i * 1000);
        in.dodgeChance = 0.0f;
        o = Plan(s, r, in);
    }
    Check("capped at most", Near(o.parryChance, s.most));
    in = Start(70, 600000 + 7000 + kRepeatMs + 1);
    in.dodgeChance = 0.0f;
    o = Plan(s, r, in);
    Check("an identical swing too late is not in a row", r.same == 1);
    // A brute never parries, even chased.
    Memory b;
    NoteDodge(b, 700000);
    Keep(b, 80, Outcome::Hurt, 700500);
    in = Start(81, 701000);
    in.who.kind = Kind::Brute;
    in.parryRoll = 0.0f;
    o = Plan(s, b, in);
    Check("a brute: no parry, even chased", o.answer != Answer::Parry);
}

void Chase() {
    const Settings s;
    // He dodged, the blade caught him after it: his next answer is the soft parry.
    Memory m;
    StartIn in = Start(100, 1000000);
    Check("first: a dodge", Plan(s, m, in).answer == Answer::Dodge);
    NoteDodge(m, 1000020);
    Keep(m, 101, Outcome::Hurt, 1001400);  // caught
    in = Start(102, 1002000);
    StartOut o = Plan(s, m, in);
    Check("caught after his dodge: chased into a parry", o.answer == Answer::Parry && o.chased &&
                                                             std::strstr(o.why, "caught"));
    // The player closed in again after his dodge, with no hit.
    Memory c;
    NoteDodge(c, 2000000);
    in = Start(110, 2001500);
    in.distanceCm = 150.0f;
    o = Plan(s, c, in);
    Check("closed in after his dodge: parry", o.answer == Answer::Parry && o.chased &&
                                                  std::strstr(o.why, "closed in"));
    in = Start(111, 2001600);
    in.distanceCm = 400.0f;
    Memory far;
    NoteDodge(far, 2000000);
    Check("far after his dodge: no chase", Plan(s, far, in).answer == Answer::Dodge);
    // Too long ago: no chase.
    Memory old;
    NoteDodge(old, 3000000);
    Keep(old, 120, Outcome::Hurt, 3000500);
    in = Start(121, 3000000 + kChainMs + 600);
    in.distanceCm = 100.0f;
    Check("a chase over 5 s ago is no chase", Plan(s, old, in).answer == Answer::Dodge);
    // chase 2: two dodges needed.
    Settings two;
    two.chase = 2;
    Memory t;
    NoteDodge(t, 4000000);
    Keep(t, 130, Outcome::Hurt, 4000500);
    in = Start(131, 4001000);
    Check("chase 2, one dodge: still a dodge", Plan(two, t, in).answer == Answer::Dodge);
    NoteDodge(t, 4001100);
    Keep(t, 132, Outcome::Hurt, 4001900);
    in = Start(133, 4002500);
    Check("chase 2, two dodges caught: parry", Plan(two, t, in).answer == Answer::Parry);
    // chase 0: never out of a chase.
    Settings never;
    never.chase = 0;
    Memory n;
    NoteDodge(n, 5000000);
    Keep(n, 140, Outcome::Hurt, 5000500);
    in = Start(141, 5001000);
    Check("chase 0: no chased parry", Plan(never, n, in).answer == Answer::Dodge);
    // Not twice so soon: just parried, the chase does not parry again.
    Memory q;
    NoteDodge(q, 6000000);
    Keep(q, 150, Outcome::Hurt, 6000500);
    Keep(q, 151, Outcome::Parried, 6001000);
    in = Start(152, 6001500);
    in.distanceCm = 100.0f;
    Check("parried 500 ms ago: no second parry", Plan(s, q, in).answer != Answer::Parry);
    // Off.
    Settings off;
    off.on = false;
    Memory z;
    in = Start(160, 7000000);
    Check("off: none", Plan(off, z, in).answer == Answer::None);
}

ContactIn Contact(uint32_t swing, uint64_t now) {
    ContactIn c;
    c.swing = swing;
    c.now = now;
    c.front = true;
    return c;
}

void Outcomes() {
    const Settings s;
    Memory m;
    ContactIn c = Contact(1, 1000);
    Check("nothing in the way: hurt", Decide(s, m, c).outcome == Outcome::Hurt);
    c.met = true;
    Check("met his weapon, guard down: hurt", Decide(s, m, c).outcome == Outcome::Hurt);
    c.guardUp = true;
    Check("met his raised guard: guarded", Decide(s, m, c).outcome == Outcome::Guarded);
    c.cutsThrough = true;
    Check("firm: cut through", Decide(s, m, c).outcome == Outcome::CutThrough);
    // The guard pose covers the front (the "disconnected guard").
    c = Contact(2, 2000);
    c.windowNow = true;
    ContactOut o = Decide(s, m, c);
    Check("his pose up, blade past the weapon: guarded by the pose", o.outcome == Outcome::Guarded && o.byPose);
    c.front = false;
    Check("his pose up, from behind: hurt", Decide(s, m, c).outcome == Outcome::Hurt);
    c.front = true;
    c.attacking = true;
    Check("his attack's own frames: hurt", Decide(s, m, c).outcome == Outcome::Hurt);
    Settings noFront;
    noFront.front = false;
    c.attacking = false;
    Check("front no: the pose alone does not guard", Decide(noFront, m, c).outcome == Outcome::Hurt);
    // The dodge.
    c = Contact(3, 3000);
    c.dodging = true;
    c.dodgeAgeMs = 300;
    c.met = c.guardUp = true;
    Check("early in his dodge: dodged, not guarded", Decide(s, m, c).outcome == Outcome::Dodged);
    c.dodgeAgeMs = 900;
    o = Decide(s, m, c);
    Check("late in his dodge: caught, hurt", o.outcome == Outcome::Hurt && o.caught);
    c.dodgeAgeMs = 3;
    o = Decide(s, m, c);
    Check("the blade there as his dodge starts: caught", o.outcome == Outcome::Hurt && o.caught);
    Settings noSafe;
    noSafe.safeMs = 0;
    c.dodgeAgeMs = 10;
    Check("safe 0: every dodge is caught", Decide(noSafe, m, c).caught);
    // His shield's board stops it whatever his guard; early in a dodge the blade still misses.
    c = Contact(31, 3100);
    c.board = true;
    Check("his shield's board: guarded", Decide(s, m, c).outcome == Outcome::Guarded);
    c.dodging = true;
    c.dodgeAgeMs = 900;
    o = Decide(s, m, c);
    Check("his board, late in his dodge: guarded, and the dodge let go", o.outcome == Outcome::Guarded && o.caught);
    c.dodgeAgeMs = 100;
    Check("his board, early in his dodge: dodged", Decide(s, m, c).outcome == Outcome::Dodged);
    // The planned soft parry.
    Memory p;
    p.planSwing = 4;
    p.plan = Answer::Parry;
    c = Contact(4, 4000);
    Check("planned parry, from in front: parried", Decide(s, p, c).outcome == Outcome::Parried);
    c.cutsThrough = true;
    Check("a firm swing breaks through his parry", Decide(s, p, c).outcome == Outcome::Hurt);
    c.cutsThrough = false;
    c.front = false;
    Check("from behind: no parry", Decide(s, p, c).outcome == Outcome::Hurt);
    c = Contact(5, 5000);
    Check("the parry was for another swing", Decide(s, p, c).outcome == Outcome::Hurt);
    c = Contact(4, 4000);
    c.mayGuard = false;
    Check("he cannot guard: no parry", Decide(s, p, c).outcome == Outcome::Hurt);
    // Kept: one outcome a swing.
    Memory k;
    Keep(k, 7, Outcome::Hurt, 7000);
    c = Contact(7, 7080);
    c.met = c.guardUp = true;
    o = Decide(s, k, c);
    Check("landed, then the blade meets his guard: still hurt, kept", o.outcome == Outcome::Hurt && o.kept);
    Check("a new swing is decided anew", Decide(s, k, Contact(8, 8000)).outcome == Outcome::Hurt &&
                                             !Decide(s, k, Contact(8, 8000)).kept);
    Keep(k, 9, Outcome::Guarded, 9000);
    c = Contact(9, 9050);
    Check("guarded, then a later image would land: still guarded", Decide(s, k, c).outcome == Outcome::Guarded);
    // Off: the guard verdict alone.
    Settings off;
    off.on = false;
    c = Contact(10, 10000);
    c.dodging = true;
    c.met = c.guardUp = true;
    Check("off: no dodge rule, the guard verdict", Decide(off, m, c).outcome == Outcome::Guarded);
}

void Memories() {
    Memory m;
    Keep(m, 1, Outcome::Hurt, 100);
    Keep(m, 1, Outcome::Hurt, 120);
    Check("the same outcome twice counts one hit", m.hits[0] == 100 && m.hits[1] == 0);
    Keep(m, 2, Outcome::Staggered, 200);
    Check("a stagger is a hit", m.hits[0] == 200 && m.hits[1] == 100);
    Keep(m, 2, Outcome::Broken, 210);
    Check("refined on the same swing: still one hit", m.hits[0] == 200 && m.hits[1] == 100 &&
                                                          m.outcome == Outcome::Broken);
    Keep(m, 3, Outcome::Guarded, 300);
    Check("guarded noted", m.guardedAt == 300);
    Keep(m, 4, Outcome::Parried, 400);
    Check("parried noted", m.parriedAt == 400);
    Keep(m, 5, Outcome::Dodged, 500);
    Check("dodged is no hit", m.hits[0] == 200);
    for (int i = 0; i < 6; ++i) NoteDodge(m, 1000 + i);
    Check("dodges kept newest first", m.dodges[0] == 1005 && m.dodges[kKept - 1] == 1002);
    Check("within", Within(m.dodges, 1005, 2) == 3);
    Check("refine: a break", Refine(Outcome::Guarded, 3) == Outcome::Broken);
    Check("refine: heavy staggers a landed hit", Refine(Outcome::Hurt, 2) == Outcome::Staggered);
    Check("refine: light keeps guarded", Refine(Outcome::Guarded, 1) == Outcome::Guarded);
    Check("refine: a parry stays", Refine(Outcome::Parried, 3) == Outcome::Parried);
    Book book;
    Memory* a = book.Of(0xA0, 10);
    Check("book: a new one", a && a->person == 0xA0);
    Check("book: found again", book.Find(0xA0) == a);
    for (uintptr_t i = 1; i <= Book::kMost; ++i) book.Of(0x1000 + i, 100 + i);
    Check("book: the oldest went", book.Find(0xA0) == nullptr);
    Check("book: null", book.Of(0, 5) == nullptr);
}

void Tallies() {
    Tally t;
    t.Clear(0);
    t.Add(Outcome::Guarded);
    t.Add(Outcome::Hurt);
    t.Add(Outcome::Hurt);
    t.Ask(Answer::Parry, true);
    t.Ask(Answer::Dodge, false);
    Check("tally total", t.Total() == 3);
    Check("tally due", !t.Due(9999) && t.Due(10000));
    char text[400];
    t.Format(text, sizeof(text));
    Check("tally text", std::strstr(text, "3 outcome(s): guarded 1, parried 0, dodged 0, hurt 2") != nullptr &&
                            std::strstr(text, "soft parry 1 (1 of them chased)") != nullptr);
}

void Reach() {
    const float back[2] = {-1.0f, 0.0f};
    const float low[2] = {-120.0f, -80.0f}, high[2] = {60.0f, 80.0f};
    Check("reach backward", Near(ReachCm(back, low, high), 120.0f));
    const float fwd[2] = {1.0f, 0.0f};
    Check("reach forward", Near(ReachCm(fwd, low, high), 60.0f));
    const float diag[2] = {-0.6f, 0.8f};
    Check("reach diagonal", Near(ReachCm(diag, low, high), std::sqrt(72.0f * 72.0f + 64.0f * 64.0f), 0.01f));
    const float zero[2] = {0.0f, 0.0f};
    Check("no reach read", ReachCm(back, zero, zero) == 0.0f);
    Check("stretch 280 over 120", Near(Stretch(280.0f, 120.0f), 280.0f / 120.0f));
    Check("stretch never shorter", Stretch(100.0f, 140.0f) == 1.0f);
    Check("stretch at most 3", Stretch(600.0f, 100.0f) == kMostStretch);
    Check("stretch: no reach, 1", Stretch(280.0f, 0.0f) == 1.0f && Stretch(280.0f, 10.0f) == 1.0f);
    Check("stretch: nothing wanted, 1", Stretch(0.0f, 120.0f) == 1.0f);
}

}  // namespace

int main() {
    Words();
    Shares();
    Shapes();
    Answers();
    Chase();
    Outcomes();
    Memories();
    Tallies();
    Reach();
    std::printf("enemy_react_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
