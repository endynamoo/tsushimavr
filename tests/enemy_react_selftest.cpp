// Offline checks for EnemyAI's React part (src/game/EnemyAIReact.h; docs/ENEMY-REACTIONS.md,
// docs/ENEMY-AI-TRACE.md): the words of enemy_react.txt, each class's style and what it can show,
// the swing's shape, the answer at a swing's start (the game's own guard; the first blow lands; an
// alerted man's guard, soft parry or sidestep; out of reach; archers never guard or parry; the dodge
// gap; the chase), the one outcome at the blade's contact (never a guard or a parry that was not
// shown; no "safe" miss in a dodge), the stagger's refinement, the tally and the sidestep's reach;
// and his hurt (src/game/HurtReact.h): the way the blow drove him, what is done with the game's stun
// at his damage function, and the hit's sound.
//
//   build\bin\enemy_react_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/EnemyAIReact.h"
#include "game/HurtReact.h"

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

// A swordsman in reach, alerted or not by the caller's memory; every roll says yes unless set.
StartIn Start(uint32_t swing, uint64_t now) {
    StartIn in;
    in.who = Melee();
    in.style = Style::Sword;
    in.swing = swing;
    in.now = now;
    in.shape = Shape::LeftToRight;
    in.distanceCm = 200.0f;
    in.dodgeChance = 1.0f;
    in.dodgeCooldownMs = 900;
    in.dodgeRoll = 0.0f;
    in.parryRoll = 0.99f;
    in.defendRoll = 0.0f;
    in.pickRoll = 0.0f;
    return in;
}

// A memory with the blade on him `ago` ms before `now`: alerted.
Memory Alerted(uint64_t now, uint64_t ago = 1000) {
    Memory m;
    m.person = 1;
    Keep(m, 1, Outcome::Hurt, now - ago);
    return m;
}

void Words() {
    const Settings none = Parse("", false);
    Check("no file: on, the defaults", none.on && none.parry == kParryDefault && none.chase == 1 &&
                                           none.dodgeCm == kDodgeCmDefault && none.front &&
                                           none.reachCm == kReachDefault && none.alertMs == kAlertMsDefault &&
                                           none.safeMs == 0);
    const Settings empty = Parse("", true);
    Check("empty file: on, the defaults", empty == none);
    Check("off", !Parse("off\n", true).on);
    Check("no", !Parse("no", true).on);
    const Settings s = Parse("parry 0.3 repeat 0.2 most 0.9 chase 2 dodge_cm 320 safe 500 front no reach 250 "
                             "alert 6000 defend 0.6 archer 0.2 dodge_gap 4000 first 0.1\n",
                             true);
    Check("parry", Near(s.parry, 0.3f));
    Check("repeat", Near(s.repeat, 0.2f));
    Check("most", Near(s.most, 0.9f));
    Check("chase", s.chase == 2);
    Check("dodge_cm", Near(s.dodgeCm, 320.0f));
    Check("safe", s.safeMs == 500);
    Check("front no", !s.front && s.on);
    Check("reach", Near(s.reachCm, 250.0f));
    Check("alert", s.alertMs == 6000);
    Check("defend", Near(s.defend, 0.6f));
    Check("archer", Near(s.archer, 0.2f));
    Check("dodge_gap", s.dodgeGapMs == 4000);
    Check("first", Near(s.first, 0.1f));
    Check("front off keeps it on", Parse("front off", true).on && !Parse("front off", true).front);
    const Settings bad = Parse("parry 2 dodge_cm 50 chase 9 safe -1 most x reach 90 alert -5 defend 3 dodge_gap 20000", true);
    Check("out of range words are left", bad == none);
    Check("dodge_cm 0: the game's own", Parse("dodge_cm 0", true).dodgeCm == 0.0f);
    Check("reach 0: no reach gate", Parse("reach 0", true).reachCm == 0.0f);
    Check("a comment", Parse("parry 0.5 # parry 0.9", true).parry == 0.5f);
    Check("PARRY=0.4, case and =", Near(Parse("PARRY=0.4", true).parry, 0.4f));
}

Who Of(int32_t archetype) { return Classify(archetype, animal::Class::Step); }

void Styles() {
    Check("Skirmisher: sword", StyleOf(0, Of(0)) == Style::Sword);
    Check("EliteSwordman: sword", StyleOf(41, Of(41)) == Style::Sword);
    Check("DualSword: two swords", StyleOf(25, Of(25)) == Style::Dual);
    Check("PirateDualSwordman: two swords", StyleOf(78, Of(78)) == Style::Dual);
    Check("IntroDualSwordman: two swords", StyleOf(67, Of(67)) == Style::Dual);
    Check("SpikeShieldman: shield", StyleOf(59, Of(59)) == Style::Shield);
    Check("Shieldman: shield", StyleOf(1, Of(1)) == Style::Shield);
    Check("Spearman: spear", StyleOf(2, Of(2)) == Style::Spear);
    Check("Halberdman: spear", StyleOf(27, Of(27)) == Style::Spear);
    Check("Pikeman: spear", StyleOf(42, Of(42)) == Style::Spear);
    Check("Eaglemaster: bow", StyleOf(34, Of(34)) == Style::Archer);
    Check("Archer: bow", StyleOf(3, Of(3)) == Style::Archer);
    Check("BanditArcher: bow", StyleOf(50, Of(50)) == Style::Archer);
    Check("Grenadier: bombs", StyleOf(26, Of(26)) == Style::Grenadier);
    Check("Brute: heavy", StyleOf(10, Of(10)) == Style::Heavy);
    Check("HeavyShieldman: heavy (his board stops blades)", StyleOf(28, Of(28)) == Style::Heavy);
    Check("Dog: none", StyleOf(4, Of(4)) == Style::None);
    Check("PedMale: none", StyleOf(14, Of(14)) == Style::None);
    // Who parries: swords and spears; never a bow, bombs, a shield, a heavy.
    Check("sword parries 1", ParryShare(Style::Sword, eliteboss::Rank::Normal) == 1.0f);
    Check("elite 1.5", ParryShare(Style::Dual, eliteboss::Rank::Elite) == 1.5f);
    Check("boss 2", ParryShare(Style::Spear, eliteboss::Rank::Boss) == 2.0f);
    Check("a bow never parries", ParryShare(Style::Archer, eliteboss::Rank::Boss) == 0.0f);
    Check("bombs never", ParryShare(Style::Grenadier, eliteboss::Rank::Normal) == 0.0f);
    Check("a shield never parries (it guards)", ParryShare(Style::Shield, eliteboss::Rank::Normal) == 0.0f);
    Check("a heavy never", ParryShare(Style::Heavy, eliteboss::Rank::Normal) == 0.0f);
    Check("a bow: no guard", CanOf(Style::Archer).guard == 0.0f && CanOf(Style::Archer).parry == 0.0f);
    Check("a shield: guard only", CanOf(Style::Shield).guard == 1.0f && CanOf(Style::Shield).dodge == 0.0f);
    const Settings s;
    Check("alerted sword: defend", Near(DefendChance(s, Style::Sword, eliteboss::Rank::Normal, true), s.defend));
    Check("alerted bow: archer", Near(DefendChance(s, Style::Archer, eliteboss::Rank::Normal, true), s.archer));
    Check("not alerted normal: first (0)", DefendChance(s, Style::Sword, eliteboss::Rank::Normal, false) == 0.0f);
    Check("not alerted elite: 0.3", Near(DefendChance(s, Style::Sword, eliteboss::Rank::Elite, false), 0.3f));
    Check("not alerted boss: 0.5", Near(DefendChance(s, Style::Sword, eliteboss::Rank::Boss, false), 0.5f));
    Check("heavy: 0", DefendChance(s, Style::Heavy, eliteboss::Rank::Boss, true) == 0.0f);
    // A parry of his own (bouts 366-399: the DualSword's Reversed 7249C15E..., Blocked 3085C082...; the
    // Eaglemaster's Reversed is the shared recoil 3085C082..., his Blocked D9645ABF...).
    Check("own parry: the DualSword's", OwnParry(0x7249C15E51E08C35ull, 0x3085C082E91FC119ull));
    Check("no own parry: the Eaglemaster's shared recoil", !OwnParry(kSharedRecoil, 0xD9645ABF38E7EF61ull));
    Check("no own parry: his Reversed is his Blocked", !OwnParry(0xBDA9C8B24DF952CFull, 0xBDA9C8B24DF952CFull));
    Check("no own parry: none", !OwnParry(0, 0xD9645ABF38E7EF61ull));
    Check("show: the mod's guard is his Blocked", ShowCode(Answer::Guard, Source::Mod) == kShowBlocked);
    Check("show: the game's guard shows nothing more", ShowCode(Answer::Guard, Source::Game) == -1);
    Check("show: a parry is his Reversed", ShowCode(Answer::Parry, Source::Mod) == kShowReversed);
    Check("show: a dodge is EnemyDodge's", ShowCode(Answer::Dodge, Source::Mod) == -1);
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
    // Not alerted: the game's sword class has no standing reaction: the first blow lands.
    Memory m;
    m.person = 1;
    StartIn in = Start(10, 100000);
    StartOut o = Plan(s, m, in);
    Check("a fresh swordsman takes the first swing", o.answer == Answer::None && !o.alerted &&
                                                       std::strstr(o.why, "first blow lands"));
    // Alerted (the blade on him 1 s ago): he defends, by his style's shares (pick 0: guard first).
    Memory a = Alerted(200000);
    in = Start(11, 200000);
    o = Plan(s, a, in);
    Check("alerted swordsman: his guard (the mod's)", o.answer == Answer::Guard && o.source == Source::Mod &&
                                                         o.alerted && a.plan == Answer::Guard);
    in = Start(12, 200100);
    in.pickRoll = 0.7f;  // 0.7 * (0.55 + 0.30 + 0.15) = 0.70: past the guard, in the parry
    o = Plan(s, a, in);
    Check("alerted swordsman: his soft parry", o.answer == Answer::Parry && o.source == Source::Mod);
    in = Start(13, 200200);
    in.pickRoll = 0.95f;
    o = Plan(s, a, in);
    Check("alerted swordsman: his sidestep", o.answer == Answer::Dodge);
    in = Start(14, 200300);
    in.defendRoll = 0.85f;  // over defend 0.8
    o = Plan(s, a, in);
    Check("alerted, the roll says no: none", o.answer == Answer::None && std::strstr(o.why, "roll said no"));
    Memory late = Alerted(300000, s.alertMs + 1);
    in = Start(15, 300000);
    Check("alerted too long ago: the first blow again", Plan(s, late, in).answer == Answer::None);
    // The game's own guard: his window is open.
    Memory g;
    in = Start(16, 400000);
    in.guardUp = true;
    o = Plan(s, g, in);
    Check("his guard window open: the game's guard", o.answer == Answer::Guard && o.source == Source::Game);
    // Out of reach: no dodge or parry (bouts 388-399: the median dodge at 380 cm).
    Memory r = Alerted(500000);
    in = Start(17, 500000);
    in.distanceCm = 380.0f;
    o = Plan(s, r, in);
    Check("out of reach: none", o.answer == Answer::None && o.outOfReach && std::strstr(o.why, "out of reach"));
    in.guardUp = true;
    // Bout 405 swing 142: a thrust from 406 cm met his open guard window, was told to the game, and the
    // game resolved it Blocked with no contact (an invisible guard). Out of reach comes first.
    o = Plan(s, r, in);
    Check("out of reach, his own guard up: none, not told (no invisible guard)",
          o.answer == Answer::None && o.outOfReach);
    Settings noReach;
    noReach.reachCm = 0.0f;
    in = Start(18, 500100);
    in.distanceCm = 380.0f;
    Check("reach 0: no gate", Plan(noReach, r, in).answer == Answer::Guard);
    // Who cannot answer.
    in = Start(20, 600000);
    in.attacking = true;
    Check("attacking: none", Plan(s, a, in).answer == Answer::None);
    in = Start(21, 600100);
    in.sees = false;
    Check("from behind: none", Plan(s, a, in).answer == Answer::None);
    in = Start(22, 600200);
    in.alive = false;
    Check("dead: none", Plan(s, a, in).answer == Answer::None);
    in = Start(23, 600300);
    in.bound = true;
    Check("bound: none", Plan(s, a, in).answer == Answer::None);
    in = Start(24, 600400);
    in.broken = true;
    Check("his guard broken: open, none", Plan(s, a, in).answer == Answer::None);
    // His own shown reaction is no attack of his: a swing 300 ms after the mod showed his guard.
    Memory own = Alerted(700000);
    Shown(own, 30, Answer::Guard, 699700);
    in = Start(31, 700000);
    in.attacking = true;
    Check("his move is the guard the mod started: he still answers", Plan(s, own, in).answer == Answer::Guard);
    in = Start(32, 700000 + kShownMs);
    in.attacking = true;
    Check("a real attack of his after it: none", Plan(s, own, in).answer == Answer::None);
    // A shield man: alerted, he guards; never a parry or a sidestep.
    Memory sh = Alerted(800000);
    for (uint32_t i = 0; i < 5; ++i) {
        in = Start(40 + i, 800000 + i * 10);
        in.style = Style::Shield;
        in.pickRoll = 0.2f * static_cast<float>(i);
        sh.guardedAt = 0;
        o = Plan(s, sh, in);
        Check("a shield man alerted: guard", o.answer == Answer::Guard);
    }
    // He guarded the last swing: his guard stays up (shown again).
    Memory gg;
    Keep(gg, 50, Outcome::Guarded, 900000);
    in = Start(51, 900500);
    in.defendRoll = 0.99f;
    o = Plan(s, gg, in);
    Check("guarded 500 ms ago: guard", o.answer == Answer::Guard && o.source == Source::Mod);
    // A heavy: nothing of his own (BrutePress).
    Memory h = Alerted(1000000);
    in = Start(60, 1000000);
    in.style = Style::Heavy;
    in.who.kind = Kind::Brute;
    in.parryRoll = 0.0f;
    o = Plan(s, h, in);
    Check("a heavy: none, even alerted", o.answer == Answer::None && std::strstr(o.why, "heavy"));
    // The soft parry by its own chance (a sword, not alerted): 0.15, identical swings raise it.
    Memory p;
    in = Start(70, 1100000);
    in.defendRoll = 0.99f;
    in.parryRoll = 0.1f;
    o = Plan(s, p, in);
    Check("a parry by chance", o.answer == Answer::Parry && !o.chased && Near(o.parryChance, 0.15f));
    Memory rr;
    for (uint32_t i = 0; i < 3; ++i) {
        in = Start(80 + i, 1200000 + i * 1000);
        in.defendRoll = 0.99f;
        o = Plan(s, rr, in);
    }
    Check("three identical: 0.45", Near(o.parryChance, 0.45f) && rr.same == 3);
    in = Start(90, 1200000 + 2500);
    in.shape = Shape::Down;
    in.defendRoll = 0.99f;
    o = Plan(s, rr, in);
    Check("another shape: back to 0.15", Near(o.parryChance, 0.15f) && rr.same == 1);
    for (uint32_t i = 0; i < 8; ++i) {
        in = Start(100 + i, 1300000 + i * 1000);
        in.defendRoll = 0.99f;
        o = Plan(s, rr, in);
    }
    Check("capped at most", Near(o.parryChance, s.most));
    in = Start(110, 1300000 + 7000 + kRepeatMs + 1);
    in.defendRoll = 0.99f;
    o = Plan(s, rr, in);
    Check("an identical swing too late is not in a row", rr.same == 1);
    // Elites defend a first swing sometimes; a boss more.
    Memory e;
    in = Start(120, 1400000);
    in.who.rank = eliteboss::Rank::Elite;
    in.defendRoll = 0.2f;
    o = Plan(s, e, in);
    Check("an elite, not alerted, roll 0.2 < 0.3: defends", o.answer == Answer::Guard && !o.alerted);
    in = Start(121, 1400100);
    in.who.rank = eliteboss::Rank::Elite;
    in.defendRoll = 0.4f;
    Check("an elite, roll 0.4: takes it", Plan(s, e, in).answer == Answer::None);
}

void Archers() {
    const Settings s;
    // The owner: "an archer does an invisible guard". An archer has no guard and no parry of his
    // own: never a guard or a parry of the mod's, alerted, chased, or by chance.
    Memory a = Alerted(100000);
    for (uint32_t i = 0; i < 10; ++i) {
        StartIn in = Start(10 + i, 100000 + i);
        in.style = Style::Archer;
        in.who.kind = Kind::Archer;
        in.parryRoll = 0.0f;
        in.pickRoll = 0.1f * static_cast<float>(i);
        in.sinceDodgeMs = 0;  // his step back is not free: nothing else either
        const StartOut o = Plan(s, a, in);
        Check("an archer never guards or parries (the mod's)", o.answer == Answer::None);
    }
    // Alerted and his step back free: he steps back (chance `archer`).
    StartIn in = Start(30, 100500);
    in.style = Style::Archer;
    in.who.kind = Kind::Archer;
    in.defendRoll = 0.3f;
    StartOut o = Plan(s, a, in);
    Check("an alerted archer steps back", o.answer == Answer::Dodge && std::strstr(o.why, "step back"));
    in.defendRoll = 0.5f;  // over archer 0.4
    Check("an archer, the roll over 0.4: takes it", Plan(s, a, in).answer == Answer::None);
    // Chased: no parry for him.
    Memory c;
    NoteDodge(c, 200000);
    Keep(c, 40, Outcome::Hurt, 200500);
    in = Start(41, 201000);
    in.style = Style::Archer;
    in.who.kind = Kind::Archer;
    in.sinceDodgeMs = 1000;  // his gap: no second step back yet
    in.parryRoll = 0.0f;
    o = Plan(s, c, in);
    Check("a chased archer: no parry", o.answer == Answer::None && !o.chased);
    // His own guard window open (never seen for archers, but it is the game's): the game's guard.
    in.guardUp = true;
    Check("an archer's own guard window: the game's", Plan(s, c, in).source == Source::Game);
    // Not alerted: the first blow lands.
    Memory f;
    in = Start(50, 300000);
    in.style = Style::Archer;
    in.who.kind = Kind::Archer;
    Check("a fresh archer takes the first swing", Plan(s, f, in).answer == Answer::None);
}

void Dodges() {
    const Settings s;
    // The gap: no second dodge within dodge_gap (3 s), whatever enemy_dodge.txt's cooldown (900).
    Memory a = Alerted(100000);
    StartIn in = Start(10, 100000);
    in.style = Style::Dual;
    in.pickRoll = 0.99f;  // the sidestep's share
    in.sinceDodgeMs = 1500;
    StartOut o = Plan(s, a, in);
    Check("in his dodge gap: no sidestep", o.answer != Answer::Dodge);
    in.sinceDodgeMs = 3000;
    o = Plan(s, a, in);
    Check("past the gap: his sidestep", o.answer == Answer::Dodge);
    in.dodgeChance = 0.0f;
    o = Plan(s, a, in);
    Check("enemy_dodge.txt off: no sidestep, his parry or guard", o.answer == Answer::Parry || o.answer == Answer::Guard);
    // A shield man never sidesteps.
    in = Start(11, 100100);
    in.style = Style::Shield;
    in.pickRoll = 0.99f;
    a.guardedAt = 0;
    Check("a shield man: no sidestep", Plan(s, a, in).answer == Answer::Guard);
}

void Chase() {
    const Settings s;
    // He dodged, the blade caught him after it: his next answer is the soft parry.
    Memory m;
    NoteDodge(m, 1000020);
    Keep(m, 101, Outcome::Hurt, 1001400);  // caught
    StartIn in = Start(102, 1002000);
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
    Memory far;
    NoteDodge(far, 2000000);
    in = Start(111, 2001600);
    in.distanceCm = 250.0f;
    in.defendRoll = 0.99f;
    Check("not caught, not close after his dodge: no chase", !Plan(s, far, in).chased);
    // Too long ago: no chase.
    Memory old;
    NoteDodge(old, 3000000);
    Keep(old, 120, Outcome::Hurt, 3000500);
    in = Start(121, 3000000 + kChainMs + 600);
    in.distanceCm = 100.0f;
    Check("a chase over 5 s ago is no chase", !Plan(s, old, in).chased);
    // chase 2: two dodges needed.
    Settings two;
    two.chase = 2;
    Memory t;
    NoteDodge(t, 4000000);
    Keep(t, 130, Outcome::Hurt, 4000500);
    in = Start(131, 4001000);
    in.pickRoll = 0.0f;
    Check("chase 2, one dodge: no chase", !Plan(two, t, in).chased);
    NoteDodge(t, 4001100);
    Keep(t, 132, Outcome::Hurt, 4001900);
    in = Start(133, 4002500);
    Check("chase 2, two dodges caught: parry", Plan(two, t, in).chased);
    // chase 0: never out of a chase.
    Settings never;
    never.chase = 0;
    Memory n;
    NoteDodge(n, 5000000);
    Keep(n, 140, Outcome::Hurt, 5000500);
    in = Start(141, 5001000);
    Check("chase 0: no chased parry", !Plan(never, n, in).chased);
    // Not twice so soon: just parried, the chase does not parry again.
    Memory q;
    NoteDodge(q, 6000000);
    Keep(q, 150, Outcome::Hurt, 6000500);
    Keep(q, 151, Outcome::Parried, 6001000);
    in = Start(152, 6001500);
    in.distanceCm = 100.0f;
    in.pickRoll = 0.6f;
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
    // The guard pose covers the front (the game's own pose, his window open).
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
    // The dodge: no "safe" miss by default (the blade touched him: it touched him).
    c = Contact(3, 3000);
    c.dodging = true;
    c.dodgeAgeMs = 300;
    o = Decide(s, m, c);
    Check("in his dodge, the blade reaches him: caught, hurt", o.outcome == Outcome::Hurt && o.caught);
    Settings safe;
    safe.safeMs = 700;
    Check("safe 700: early in his dodge, dodged", Decide(safe, m, c).outcome == Outcome::Dodged);
    c.dodgeAgeMs = 900;
    Check("safe 700, late in his dodge: caught", Decide(safe, m, c).caught);
    c.dodgeAgeMs = 3;
    Check("safe 700, the blade there as his dodge starts: caught", Decide(safe, m, c).caught);
    // His shield's board stops it whatever his guard.
    c = Contact(31, 3100);
    c.board = true;
    Check("his shield's board: guarded", Decide(s, m, c).outcome == Outcome::Guarded);
    c.dodging = true;
    c.dodgeAgeMs = 900;
    o = Decide(s, m, c);
    Check("his board, in his dodge: guarded, and the dodge let go", o.outcome == Outcome::Guarded && o.caught);
    // The soft parry: only shown (his Reversed started at the swing's start).
    Memory p;
    p.planSwing = 4;
    p.plan = Answer::Parry;
    c = Contact(4, 4000);
    Check("planned parry, NOT shown: hurt (never an unseen parry)", Decide(s, p, c).outcome == Outcome::Hurt);
    Shown(p, 4, Answer::Parry, 3900);
    Check("planned parry, shown, from in front: parried", Decide(s, p, c).outcome == Outcome::Parried);
    c.attacking = true;
    Check("shown parry: his shown move is no attack", Decide(s, p, c).outcome == Outcome::Parried);
    c.attacking = false;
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
    // The mod's guard: only shown (his Blocked started at the swing's start).
    Memory g;
    g.planSwing = 6;
    g.plan = Answer::Guard;
    g.source = Source::Mod;
    c = Contact(6, 6000);
    Check("the mod's guard, NOT shown: hurt", Decide(s, g, c).outcome == Outcome::Hurt);
    Shown(g, 6, Answer::Guard, 5900);
    o = Decide(s, g, c);
    Check("the mod's guard, shown: guarded", o.outcome == Outcome::Guarded && o.byPose);
    c.cutsThrough = true;
    Check("the mod's guard, a firm swing: cut through", Decide(s, g, c).outcome == Outcome::CutThrough);
    c.cutsThrough = false;
    c.front = false;
    Check("the mod's guard, from behind: hurt", Decide(s, g, c).outcome == Outcome::Hurt);
    NotShown(g, 6);
    c.front = true;
    Check("NotShown takes the plan back", g.plan == Answer::None);
    // The carry: the told swing (its wind-up) met nobody, its cut is the next swing number.
    {
        Memory w = Alerted(20000);
        StartIn in = Start(20, 20000);
        in.pickRoll = 0.7f;  // his soft parry
        Check("carry: planned a parry", Plan(s, w, in).answer == Answer::Parry);
        Shown(w, 20, Answer::Parry, 20000);
        ContactIn cut = Contact(21, 20300);
        Check("carry: the cut (swing 21) 300 ms later gets his parry",
              PlanApplies(w, 21, 20300) && Decide(s, w, cut).outcome == Outcome::Parried);
        Keep(w, 21, Outcome::Parried, 20300);
        Check("carry: spent on swing 21", w.planUsed == 21 && !PlanApplies(w, 22, 20400));
        Check("carry: swing 21 again (a later image) still his", PlanApplies(w, 21, 20350));
        Memory late = Alerted(30000);
        in = Start(30, 30000);
        in.pickRoll = 0.0f;
        Plan(s, late, in);
        Shown(late, 30, Answer::Guard, 30000);
        Check("carry: too late (900 ms): not his", !PlanApplies(late, 31, 30000 + kCarryMs + 100) &&
                                                     Decide(s, late, Contact(31, 30000 + kCarryMs + 100)).outcome ==
                                                         Outcome::Hurt);
        Check("carry: three numbers on: not his", !PlanApplies(late, 33, 30100));
        Keep(late, 30, Outcome::Guarded, 30100);
        Check("carry: the told swing met him itself: the next is not his", !PlanApplies(late, 31, 30200));
    }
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
    t.Ask(Answer::Guard, false, Source::Game);
    Check("tally total", t.Total() == 3);
    Check("tally due", !t.Due(9999) && t.Due(10000));
    char text[480];
    t.Format(text, sizeof(text));
    Check("tally text", std::strstr(text, "3 outcome(s): guarded 1, parried 0, dodged 0, hurt 2") != nullptr &&
                            std::strstr(text, "soft parry 1 (1 of them chased)") != nullptr &&
                            std::strstr(text, "guard 1 (1 of them the game's own)") != nullptr);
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

// --- His hurt (HurtReact.h) -------------------------------------------------------------------

// Bout 405, 18:15:06.165: swing 134 HURT him; swing 135, the tail of the same cut, was told 69 ms later
// and "alerted (the blade on him 79 ms ago)" started his Blocked over his hurt.
void HurtHold() {
    const Settings s;
    Memory m;
    m.person = 1;
    Keep(m, 134, Outcome::Hurt, 100165);
    StartIn in = Start(135, 100234);
    in.style = Style::Shield;
    StartOut o = Plan(s, m, in);
    Check("hurt hold: the tail of the cut that hit him raises no guard",
          o.answer == Answer::None && o.inHurt && std::strstr(o.why, "his hurt plays"));
    in.guardUp = true;
    in.now = 100317;  // 152 ms, bout 405 18:14:17.813
    in.swing = 136;
    Check("hurt hold: nor is he told it with his window open", Plan(s, m, in).inHurt);
    Check("hurt hold: InHurt says the same to the telling", InHurt(s, m, 100317) && !InHurt(s, m, 100415));
    in.guardUp = false;
    in.now = 100473;  // 308 ms: a real second cut (bout 403, 17:57:15.650)
    in.swing = 137;
    o = Plan(s, m, in);
    Check("hurt hold: over, the next cut finds him defending", o.answer == Answer::Guard && o.alerted && !o.inHurt);
    Memory g;
    g.person = 2;
    Keep(g, 1, Outcome::Guarded, 200000);
    in = Start(2, 200060);
    Check("hurt hold: a guard that held is no hurt: it stays up", Plan(s, g, in).answer == Answer::Guard);
    Memory b;
    b.person = 3;
    Keep(b, 1, Outcome::Guarded, 300000);
    Keep(b, 1, Outcome::Broken, 300000);  // the guard stagger's refinement
    Check("hurt hold: a broken guard is a hurt", InHurt(s, b, 300100));
    Settings off = Parse("hurt_hold 0", true);
    Check("hurt hold: 0 is off", off.hurtHoldMs == 0 && !InHurt(off, m, 100200) && !(off == s));
    Check("hurt hold: its word", Parse("hurt_hold 400", true).hurtHoldMs == 400 &&
                                     Parse("hurt_hold 5000", true).hurtHoldMs == kHurtHoldMsDefault);
    Check("hurt hold: never with enemy_react.txt off", !InHurt(Parse("off", true), m, 100200));
    Check("hurt hold: nobody hit yet", !InHurt(s, Memory{}, 50));
}

void HurtWords() {
    const Settings d = Parse("", false);
    Check("hurt: shipped on", d.hurtWay && d.hurtSound == kHurtSoundMissing && d.flinchBelow == 0.0f);
    const Settings e = Parse("", true);
    Check("hurt: an empty file is the defaults", e.hurtWay && e.hurtSound == kHurtSoundMissing);
    const Settings no = Parse("hurt_way no hurt_sound off", true);
    Check("hurt_way no keeps the file on", no.on && !no.hurtWay);
    Check("hurt_sound off keeps the file on", no.on && no.hurtSound == kHurtSoundOff);
    Check("hurt_sound always", Parse("hurt_sound always", true).hurtSound == kHurtSoundAlways);
    Check("hurt_sound yes", Parse("hurt_sound yes", true).hurtSound == kHurtSoundMissing);
    Check("hurt_way 0", !Parse("hurt_way 0", true).hurtWay);
    Check("flinch 0.6", Near(Parse("flinch 0.6", true).flinchBelow, 0.6f));
    Check("flinch out of range is left", Parse("flinch 9", true).flinchBelow == 0.0f);
    Check("off still turns it all off", !Parse("hurt_way yes off", true).on);
    Check("the settings compare the hurt words", !(Parse("hurt_way no", true) == Parse("", true)));
}

void HurtAim() {
    using namespace tsv::hurtreact;
    // He stands at the origin facing +x (toward Jin at +x 200): his left is +y.
    Blow b;
    b.forward[0] = 1.0f;
    b.jin[0] = 200.0f;
    b.at[0] = 20.0f;
    b.at[2] = 140.0f;
    b.feet[2] = 0.0f;
    // A cut across him from his left to his right: the blade moves -y.
    b.move[1] = -1200.0f;
    Aim a = AimOf(b);
    Check("aim: a cut from his left is the blade's way", a.from == From::Blade);
    Check("aim: from his left", a.side == Side::Left && Near(a.deg, 90.0f, 0.5f));
    Check("aim: drives him to his right", a.toward == Side::Right && Near(a.way[0], 0.0f) && Near(a.way[1], -1.0f));
    // From his right.
    b.move[1] = 900.0f;
    a = AimOf(b);
    Check("aim: from his right", a.side == Side::Right && Near(a.deg, -90.0f, 0.5f) && a.toward == Side::Left);
    // A thrust from the front: the blade moves -x, he is driven back.
    b.move[0] = -1500.0f;
    b.move[1] = 0.0f;
    a = AimOf(b);
    Check("aim: a thrust from his front", a.side == Side::Front && a.toward == Side::Back && Near(a.deg, 0.0f, 0.5f));
    // From behind: the blade moves +x (Jin behind him: he faces away).
    b.move[0] = 1000.0f;
    a = AimOf(b);
    Check("aim: a cut from behind drives him forward", a.side == Side::Back && a.toward == Side::Front);
    // 37 deg from his front, to his left: still his front (up to 45).
    b.move[0] = -800.0f;
    b.move[1] = -600.0f;
    a = AimOf(b);
    Check("aim: 37 deg is his front", a.side == Side::Front && Near(a.deg, 36.87f, 0.5f));
    b.move[0] = -500.0f;
    b.move[1] = -900.0f;
    Check("aim: 61 deg is his left", AimOf(b).side == Side::Left);
    // A chop straight down: no way on the ground; the contact on his left side names it.
    b.move[0] = 30.0f;
    b.move[1] = 0.0f;
    b.move[2] = -2000.0f;
    b.at[0] = 0.0f;
    b.at[1] = 25.0f;
    a = AimOf(b);
    Check("aim: a chop goes by the contact", a.from == From::Point && a.side == Side::Left && a.toward == Side::Right);
    // A chop in his middle: away from Jin (the game's own).
    b.at[1] = 2.0f;
    a = AimOf(b);
    Check("aim: a chop in his middle is the game's own way", a.from == From::Jin && a.side == Side::Front &&
                                                                  Near(a.way[0], -1.0f));
    // A slow flat way under the share of a fast downward blade: not the blade's.
    b.move[0] = 200.0f;
    b.move[2] = -3000.0f;
    Check("aim: a mostly downward blade is not the blade's way", AimOf(b).from != From::Blade);
    // His facing unknown: toward Jin is his front.
    Blow u;
    u.jin[1] = 300.0f;
    u.move[0] = 1000.0f;  // the blade moves +x: across him from his left (facing +y, his left is -x)
    a = AimOf(u);
    Check("aim: no facing, toward Jin is his front", a.side == Side::Left && a.toward == Side::Right);
    // Nothing known.
    Blow z;
    Check("aim: nothing known", AimOf(z).from == From::None);
    Check("side: wraps", SideOfDeg(-200.0f) == Side::Back && SideOfDeg(330.0f) == Side::Front &&
                             SideOfDeg(135.0f) == Side::Back && SideOfDeg(-100.0f) == Side::Right);
}

void HurtHook() {
    using namespace tsv::hurtreact;
    using namespace tsv::knockdown;
    HookIn in;
    in.flags = kModHitFlag | kStumbleFlag | 0x41u;
    in.aimKnown = true;
    in.power = 0.9f;
    Check("hook: the mod's Stumble is aimed", AtDamage(in).act == Act::AimStumble);
    HookIn off = in;
    off.wayOn = false;
    Check("hook: hurt_way no", AtDamage(off).act == Act::Leave);
    HookIn game = in;
    game.flags = kStumbleFlag;
    Check("hook: not the mod's hit", AtDamage(game).act == Act::Leave);
    HookIn k = in;
    k.killed = true;
    Check("hook: a kill is left to his death", AtDamage(k).act == Act::Leave);
    HookIn dn = in;
    dn.down = true;
    Check("hook: down", AtDamage(dn).act == Act::Leave);
    HookIn bd = in;
    bd.bound = true;
    Check("hook: bound", AtDamage(bd).act == Act::Leave && std::strstr(AtDamage(bd).why, "Kanashibari"));
    HookIn pr = in;
    pr.inPair = true;
    Check("hook: in a pair", AtDamage(pr).act == Act::Leave);
    HookIn st = in;
    st.staggerAsked = true;
    Check("hook: the guard stagger's own", AtDamage(st).act == Act::Leave);
    HookIn na = in;
    na.aimKnown = false;
    Check("hook: no way", AtDamage(na).act == Act::Leave);
    HookIn th = in;
    th.flags |= kThrowFlag;
    Check("hook: a throw is left", AtDamage(th).act == Act::Leave);
    HookIn fl = in;
    fl.flinchBelow = 1.0f;
    Check("hook: under `flinch` the Stumble becomes a Flinch", AtDamage(fl).act == Act::ToFlinch);
    fl.power = 1.2f;
    Check("hook: over `flinch` it stays a Stumble", AtDamage(fl).act == Act::AimStumble);
    HookIn gf = in;
    gf.flags = kModHitFlag | kFlinchFlag;
    Check("hook: the game's own Flinch is aimed", AtDamage(gf).act == Act::AimFlinch);
    HookIn none = in;
    none.flags = kModHitFlag;
    Check("hook: no stun", AtDamage(none).act == Act::Leave);
    const uint32_t f = FlinchFlags(kModHitFlag | kStumbleFlag | 0x41u);
    Check("flinch flags: the Stumble gone, the Flinch set, the rest kept",
          !(f & kStumbleFlag) && (f & kFlinchFlag) && (f & kModHitFlag) && (f & 0x41u));
    Check("flinch flags: the stun skill reads a Flinch", KindOf(f) == knockdown::Kind::Flinch);
}

void HurtSound() {
    using namespace tsv::hurtreact;
    const SoundPlan light = SoundFor(false, 400.0f);
    Check("sound: a light cut", std::strcmp(light.cue, kCutCue) == 0 && !light.layer);
    const SoundPlan firm = SoundFor(false, 1500.0f);
    Check("sound: a firm cut adds the wet layer", firm.layer && std::strcmp(firm.layer, kWetCue) == 0);
    Check("sound: a thrust", std::strcmp(SoundFor(true, 300.0f).cue, kStabCue) == 0);
    Check("sound: the flesh cue is flesh", FleshName(fxcat::NameHash("wpn_hero_katana_hit_flesh")) != nullptr);
    Check("sound: case does not matter", FleshName(fxcat::NameHash("WPN_Hero_Katana_Hit_Flesh")) != nullptr);
    Check("sound: the wet layer alone is not the hit", !FleshName(fxcat::NameHash(kWetCue)));
    Check("sound: a whoosh is not flesh", !FleshName(fxcat::NameHash("wpn_hero_katana_whoosh_light")));
    Check("sound: missing and heard: none", !ShouldPlay(Sound::Missing, true));
    Check("sound: missing and not heard: play", ShouldPlay(Sound::Missing, false));
    Check("sound: always", ShouldPlay(Sound::Always, true));
    Check("sound: off", !ShouldPlay(Sound::Off, false));
    const float at[3] = {100.0f, 0.0f, 140.0f};
    const float near[3] = {150.0f, 60.0f, 120.0f};
    const float far[3] = {400.0f, 0.0f, 140.0f};
    Check("sound: on him", AtBlow(0x5000, 0x5000, 0, false, far, at) && AtBlow(0x5000, 0x9000, 0x5000, false, far, at));
    Check("sound: placed near", AtBlow(0x5000, 0x9000, 0, true, near, at));
    Check("sound: placed far", !AtBlow(0x5000, 0x9000, 0, true, far, at));
    Check("sound: not placed, not his", !AtBlow(0x5000, 0x9000, 0, false, near, at));
}

}  // namespace

// He breaks his attack off to defend (the owner, 2026-12-28: "I can spam attacks and the enemy should be able to soft
// parry me or dodge and counter attack me"; 49 of that session's answers were "he is attacking").
void TestBreakOff() {
    const auto ask = [](const Settings& s, Style style, float roll, bool striking, bool sees, float cm, Memory* m = nullptr) {
        Memory own;
        StartIn in = Start(900, 900000);
        in.style = style;
        in.attacking = true;
        in.striking = striking;
        in.sees = sees;
        in.distanceCm = cm;
        in.breakRoll = roll;
        return Plan(s, m ? *m : own, in);
    };
    Settings s;
    const StartOut yes = ask(s, Style::Sword, 0.1f, false, true, 180.0f);
    Check("break off: a sword man parries out of his attack", yes.answer == Answer::Parry && yes.brokeOff && yes.source == Source::Mod);
    Check("break off: a shield man guards", ask(s, Style::Shield, 0.1f, false, true, 180.0f).answer == Answer::Guard);
    Check("break off: the roll says no: his attack goes on", ask(s, Style::Sword, 0.99f, false, true, 180.0f).answer == Answer::None);
    Check("break off: never as his blade strikes", ask(s, Style::Sword, 0.0f, true, true, 180.0f).answer == Answer::None);
    Check("break off: not from behind", ask(s, Style::Sword, 0.0f, false, false, 180.0f).answer == Answer::None);
    Check("break off: not for a swing out of reach", ask(s, Style::Sword, 0.0f, false, true, 400.0f).answer == Answer::None);
    Check("break off: a heavy and an archer have nothing to show", ask(s, Style::Heavy, 0.0f, false, true, 180.0f).answer == Answer::None &&
                                                                    ask(s, Style::Archer, 0.0f, false, true, 180.0f).answer == Answer::None);
    Memory lately;
    lately.parriedAt = 900000 - 500;
    Check("break off: just parried, so he guards", ask(s, Style::Sword, 0.1f, false, true, 180.0f, &lately).answer == Answer::Guard);
    Memory again;
    again.shape = Shape::Unknown;
    Settings never;
    never.breakOff = 0.0f;
    Check("break_off 0: as before", ask(never, Style::Sword, 0.0f, false, true, 180.0f).answer == Answer::None);
    // The same cut again and again: surer each time, never past `most`.
    Memory m;
    int first = 0, tenth = 0;
    for (int k = 1; k <= 10; ++k) {
        StartIn in = Start(1000 + k, 1000000 + 100 * k);
        in.style = Style::Shield;
        in.attacking = true;
        in.distanceCm = 180.0f;
        in.shape = Shape::Down;
        in.breakRoll = 0.65f;
        const bool off = Plan(s, m, in).brokeOff;
        if (k == 1) first = off;
        if (k == 10) tenth = off;
    }
    Check("break off: a repeated cut is read", !first && tenth);
    const Settings words = Parse("break_off 0.8\ncounter 0.25", true);
    Check("break_off and counter: read", words.breakOff == 0.8f && words.counter == 0.25f);
    Check("break_off and counter: out of range left alone", Parse("break_off 2 counter -1", true) == Settings{});
}

int main() {
    Words();
    TestBreakOff();
    Styles();
    Shapes();
    Answers();
    Archers();
    Dodges();
    Chase();
    Outcomes();
    Memories();
    Tallies();
    Reach();
    HurtHold();
    HurtWords();
    HurtAim();
    HurtHook();
    HurtSound();
    std::printf("enemy_react_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
