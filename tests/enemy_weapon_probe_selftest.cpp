// Offline checks for the enemy weapons' probe, its pure part (src/game/EnemyWeaponProbe.h,
// captures/ENEMY-WEAPONS-RESEARCH-2026-12-07.md phase E0, 2026-12-08):
// 1. enemy_weapons.txt's words.
// 2. Every guarding weapon type and shield type has a class; bows and unknown kinds are Other.
// 3. A box's length (20 to 400 cm).
// 4. The game's grip: the hand in the weapon's frame round-trips, also with a scaled matrix.
// 5. A followed weapon's life: held, let go, Dynamic, falling, at rest, moved, gone.
// 6. The force pull's item: a loose enemy weapon pointed at is the target; beyond reach not.

#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/EnemyWeaponProbe.h"

using namespace tsv::enemyweapons;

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

void TestWords() {
    Check("words: no file is off", !ParseSwitch(false, "pull").on && !ParseSwitch(false, "pull").pull);
    const Switch e = ParseSwitch(true, "");
    Check("words: an empty file is on, read only, no pull", e.on && !e.pull && e.range == 1500.0f && e.most == 8);
    const Switch s = ParseSwitch(true, "PULL range 20 watch 300 every 2 max 4");
    Check("words: all", s.on && s.pull && s.range == 2000.0f && s.watch == 300.0f && s.every == 2.0f && s.most == 4);
    Check("words: off clears pull", !ParseSwitch(true, "pull off").pull);
    const Switch bad = ParseSwitch(true, "max 99 every 0 range 500");
    Check("words: out of range ignored", bad.most == 8 && bad.every == 1.0f && bad.range == 1500.0f);
    char text[320];
    Check("words: described", DescribeSwitch(s, text, sizeof(text)) > 0 && std::strstr(text, "SEES") != nullptr);
}

void TestTypes() {
    bool all = true;
    for (int t = 0; t < 64; ++t) {
        const Class c = ClassOfType(t, 100.0f);
        if (tsv::enemyguard::IsWeapon(t) && (c == Class::Other || c == Class::Shield)) all = false;
        if (tsv::enemyguard::IsShield(t) && c != Class::Shield) all = false;
        if (!tsv::enemyguard::IsWeapon(t) && !tsv::enemyguard::IsShield(t) && c != Class::Other) all = false;
    }
    Check("types: every guarding type has its class", all);
    Check("types: swords", ClassOfType(7, 100) == Class::Sword && ClassOfType(8, 107) == Class::Sword &&
                               ClassOfType(49, 110) == Class::Sword);
    Check("types: poles", ClassOfType(15, 262) == Class::Pole && ClassOfType(16, 187) == Class::Pole &&
                              ClassOfType(48, 300) == Class::Pole);
    Check("types: heavy", ClassOfType(50, 120) == Class::Heavy && ClassOfType(33, 90) == Class::Heavy);
    Check("types: the bow and the archers' 20", ClassOfType(10, 150) == Class::Other && ClassOfType(20, 100) == Class::Other);
    Check("types: pullable", Pullable(Class::Sword) && Pullable(Class::Pole) && Pullable(Class::Heavy) &&
                                 !Pullable(Class::Shield) && !Pullable(Class::Other));
    Check("types: named", std::strcmp(TypeName(16), "halberd") == 0 && std::strcmp(ClassName(Class::Pole), "pole") == 0);
}

void TestBox() {
    const float low[4] = {-3, -3, -22, 1}, high[4] = {3, 3, 85, 1};
    Check("box: a sword's 107 cm", Near(BoxLength(low, high), 107.0f, 1e-4f));
    const float tiny[4] = {0, 0, -10, 1};  // 12 cm
    Check("box: too short", std::isnan(BoxLength(low, tiny)));
    const float huge[4] = {0, 0, 500, 1};
    Check("box: too long", std::isnan(BoxLength(low, huge)));
    const float nan[4] = {0, 0, NAN, 1};
    Check("box: NaN", std::isnan(BoxLength(low, nan)));
}

// A rigid row-major 4x4 turned `a` about Z then `b` about X, at `p`, times `s`.
void Frame(float a, float b, const float p[3], float s, float m[16]) {
    const float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
    // rows: X, Y, Z of Rz(a) then Rx(b), row vectors
    const float r[9] = {ca, sa, 0, -sa * cb, ca * cb, sb, sa * sb, -ca * sb, cb};
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) m[i * 4 + j] = r[i * 3 + j] * s;
        m[i * 4 + 3] = 0.0f;
    }
    m[12] = p[0];
    m[13] = p[1];
    m[14] = p[2];
    m[15] = 1.0f;
}

void TestGrip() {
    const float wp[3] = {500, -300, 20}, hp[3] = {3, 4, 5};
    float weapon[16], rel[16], hand[16], back[16];
    Frame(0.7f, -0.4f, wp, 1.0f, weapon);
    Frame(1.9f, 0.3f, hp, 1.0f, rel);
    Mul(rel, weapon, hand);  // the hand = rel x weapon
    Check("grip: the hand in the weapon's frame", HandInWeapon(hand, weapon, back));
    float worst = 0.0f;
    for (int i = 0; i < 16; ++i) worst = std::fmax(worst, std::fabs(back[i] - rel[i]));
    Check("grip: round trip", worst < 1e-3f);
    float scaled[16];
    Frame(0.7f, -0.4f, wp, 1.2f, scaled);
    float inv[16], id[16];
    Check("grip: a scaled weapon's inverse", InverseRigid(scaled, inv));
    Mul(scaled, inv, id);
    bool ident = true;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) ident = ident && Near(id[r * 4 + c], r == c ? 1.0f : 0.0f, 1e-4f);
    }
    Check("grip: m x m^-1 = 1", ident);
    float flat[16] = {};
    Check("grip: flat refused", !InverseRigid(flat, inv));
}

Look At(bool readable, uintptr_t parent, int kind, float z, float speed) {
    Look l;
    l.readable = readable;
    l.parent = parent;
    l.kind = kind;
    l.place[0] = 100.0f;
    l.place[1] = 200.0f;
    l.place[2] = z;
    l.speed = speed;
    return l;
}

void TestLife() {
    Life life;
    Check("life: held", life.Update(0.0f, At(true, 0x1234, 1, 150, 0)) == Event::None && !life.Loose());
    Check("life: let go", life.Update(0.14f, At(true, 0, 1, 150, 300)) == Event::LetGo && life.Loose());
    Check("life: Dynamic", life.Update(0.15f, At(true, 0, 2, 148, 300)) == Event::Dynamic &&
                               Near(life.dynamic(), 0.15f, 1e-6f));
    Event e = Event::None;
    float t = 0.16f;
    for (; t < 1.3f; t += 0.033f) e = life.Update(t, At(true, 0, 2, 100, 200));
    Check("life: falling is nothing new", e == Event::None && !life.AtRest());
    Event rest = Event::None;
    for (int i = 0; i < 20 && rest == Event::None; ++i, t += 0.033f) rest = life.Update(t, At(true, 0, 2, 20, 1.0f));
    Check("life: at rest after 0.3 s still", rest == Event::Rest && life.AtRest() && life.rest() > 1.2f);
    Look kicked = At(true, 0, 2, 20, 1.0f);
    kicked.place[0] += 25.0f;
    Check("life: moved again", life.Update(t + 0.1f, kicked) == Event::Moved && !life.AtRest());
    Check("life: gone", life.Update(t + 5.0f, At(false, 0, -1, 0, 0)) == Event::Gone && life.Gone() &&
                            !life.Loose() && Near(life.gone(), t + 5.0f, 1e-4f));
    Check("life: nothing after gone", life.Update(t + 6.0f, At(true, 0, 2, 20, 0)) == Event::None);

    Life early;
    Check("life: gone at once", early.Update(0.0f, At(false, 0, -1, 0, 0)) == Event::Gone);
    Life dynamicFirst;
    Check("life: Dynamic while still parented counts as loose",
          dynamicFirst.Update(0.1f, At(true, 0x1234, 2, 100, 50)) == Event::Dynamic && dynamicFirst.Loose());
}

void TestPull() {
    using namespace tsv::weapon;
    PullItem items[kMostItems];
    items[0].name = "katana";
    items[0].loose = false;
    PullGate gate;
    // A sword 120 cm away, the fingers pointing 10 degrees off it.
    items[1] = AsPullItem("an enemy weapon", 120.0f, std::cos(10.0f * 0.0174533f));
    PullVerdict v = Choose(items, 2, gate);
    Check("pull: a loose enemy weapon pointed at is taken", v.target == 1);
    items[1] = AsPullItem("an enemy weapon", 260.0f, 1.0f);
    v = Choose(items, 2, gate);
    Check("pull: beyond reach", v.target < 0 && v.why[1] == Why::OutOfReach);
    items[1] = AsPullItem("an enemy weapon", 120.0f, std::cos(80.0f * 0.0174533f));
    v = Choose(items, 2, gate);
    Check("pull: aimed wide", v.target < 0 && v.why[1] == Why::AimWide);
    // A loose katana nearer and pointed at beats it.
    items[0] = AsPullItem("katana", 60.0f, 1.0f);
    items[1] = AsPullItem("an enemy weapon", 150.0f, std::cos(5.0f * 0.0174533f));
    v = Choose(items, 2, gate);
    Check("pull: the nearer katana beats it", v.target == 0 && v.why[1] == Why::Beaten);
    float distance = 0.0f, aim = 0.0f;
    const float wrist[3] = {0, 0, 100}, fingers[3] = {1, 0, 0}, from[3] = {140, -10, 100}, to[3] = {140, 10, 100};
    Measure(wrist, fingers, from, to, &distance, &aim);
    Check("pull: measured to its handle", Near(distance, 140.0f, 1e-3f) && Near(aim, 1.0f, 1e-5f));
}

}  // namespace

int main() {
    TestWords();
    TestTypes();
    TestBox();
    TestGrip();
    TestLife();
    TestPull();
    std::printf("enemy_weapon_probe_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
