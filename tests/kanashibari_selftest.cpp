// Offline checks for Shuradō: Kanashibari, the secret jutsu (src/game/Kanashibari.h):
// kanashibari.txt, the ring and its spacing, the slide, the frontal parry, Ki per kill, why the
// realm closes, the Shura look's writes and ease, and the sign, spell row and Ki row.

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "core/ShippedDefaults.h"
#include "game/HandSigns.h"
#include "game/Jutsu.h"
#include "game/Kanashibari.h"
#include "game/Ki.h"
#include "render/FgOverlayHold.h"
#include "render/RealmMath.h"

namespace kb = tsv::kanashibari;
namespace hs = tsv::handsigns;
namespace rm = tsv::realm;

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

bool Near(float a, float b, float tolerance = 0.05f) { return std::fabs(a - b) <= tolerance; }

float AngleGap(float a, float b) {
    float d = std::fabs(kb::Wrap360(a) - kb::Wrap360(b));
    return d > 180.0f ? 360.0f - d : d;
}

void TestSettings() {
    const kb::Settings none = kb::Parse(false, "");
    Check("settings: no file, nothing", !none.on);
    const kb::Settings d = kb::Parse(true, "");
    Check("settings: the defaults", d.on && Near(d.reachCm, 1500.0f) && Near(d.ringCm, 300.0f) && d.pullMs == 1000 &&
                                        d.most == kb::kMostBound && Near(d.leaveCm, 3000.0f) && d.poseMs == 350 && d.freeze &&
                                        !d.parry && d.sky && Near(d.skyStrength, 1.0f) && d.badLines == 0);
    const kb::Settings s = kb::Parse(true,
                                     "reach 20\nring 4.5\npull 0.5\nmost 3\nleave 50\npose 0\nfreeze no\nparry no\n"
                                     "sky none\nsky strength 0.5  # half\n");
    Check("settings: every word", s.on && Near(s.reachCm, 2000.0f) && Near(s.ringCm, 450.0f) && s.pullMs == 500 &&
                                      s.most == 3 && Near(s.leaveCm, 5000.0f) && s.poseMs == 0 && !s.freeze &&
                                      !s.parry && !s.sky && Near(s.skyStrength, 0.5f) && s.badLines == 0);
    Check("settings: off", !kb::Parse(true, "off\n").on);
    const kb::Settings bad = kb::Parse(true, "reach 99\nmost 2.5\nring\nfly\n");
    Check("settings: bad lines kept out", bad.on && bad.badLines == 4 && bad.firstBad == "reach 99" &&
                                              Near(bad.reachCm, 1500.0f) && bad.most == kb::kMostBound);
}

void TestRing() {
    Check("gap: one", kb::GapFor(1) == 0.0f);
    Check("gap: room for 40", Near(kb::GapFor(4), 40.0f));
    Check("gap: twelve share it", Near(kb::GapFor(12), 30.0f));
    // Two on the same side: spread to 40 degrees apart, round where they were.
    float b[2] = {10.0f, 12.0f};
    kb::SpreadBearings(b, 2);
    Check("spread: two pushed apart", AngleGap(b[0], b[1]) >= 39.9f && AngleGap(b[0], 11.0f) <= 21.0f);
    // Across 0/360.
    float w[2] = {359.0f, 1.0f};
    kb::SpreadBearings(w, 2);
    Check("spread: across north", AngleGap(w[0], w[1]) >= 39.9f && AngleGap(w[0], 0.0f) <= 21.0f);
    // Already apart: untouched.
    float far[3] = {0.0f, 120.0f, 240.0f};
    kb::SpreadBearings(far, 3);
    Check("spread: apart already, kept", Near(far[0], 0.0f) && Near(far[1], 120.0f) && Near(far[2], 240.0f));
    // Twelve in a heap: every pair at least 30 apart.
    float heap[12];
    for (int i = 0; i < 12; ++i) heap[i] = 90.0f + static_cast<float>(i);
    kb::SpreadBearings(heap, 12);
    float least = 360.0f;
    for (int i = 0; i < 12; ++i)
        for (int j = i + 1; j < 12; ++j) least = std::fmin(least, AngleGap(heap[i], heap[j]));
    Check("spread: twelve in a heap, 30 apart", least >= 29.5f);

    const float center[3] = {1000.0f, 2000.0f, 50.0f};
    const float places[3][3] = {{1000.0f + 800.0f, 2000.0f, 60.0f},   // east, 8 m
                                {1000.0f, 2000.0f - 1200.0f, 40.0f},  // south, 12 m
                                {1000.0f + 500.0f, 2000.0f + 20.0f, 55.0f}};  // east again, 5 m
    kb::Spot spots[3];
    kb::PlanRing(center, places, 3, 300.0f, spots);
    bool onRing = true;
    for (const kb::Spot& s : spots) {
        const float r = std::hypot(s.at[0] - center[0], s.at[1] - center[1]);
        onRing = onRing && Near(r, 300.0f, 0.5f);
    }
    Check("ring: every one 3 m from the middle", onRing);
    Check("ring: each keeps its height", Near(spots[0].at[2], 60.0f) && Near(spots[1].at[2], 40.0f));
    Check("ring: the south one stays south", spots[1].at[1] < center[1] - 250.0f);
    const float b0 = std::atan2(spots[0].at[1] - center[1], spots[0].at[0] - center[0]) * 180.0f / kb::kPi;
    const float b2 = std::atan2(spots[2].at[1] - center[1], spots[2].at[0] - center[0]) * 180.0f / kb::kPi;
    Check("ring: the two east ones spread apart", AngleGap(b0, b2) >= 39.0f);
    // Each faces the middle.
    bool facing = true;
    for (const kb::Spot& s : spots) {
        const float to = std::atan2(center[1] - s.at[1], center[0] - s.at[0]) * 180.0f / kb::kPi;
        facing = facing && AngleGap(to, s.yaw) < 0.5f;
    }
    Check("ring: each faces the middle", facing);
    // One standing on the middle: put somewhere on the ring all the same.
    const float on[1][3] = {{1000.0f, 2000.0f, 50.0f}};
    kb::Spot one;
    kb::PlanRing(center, on, 1, 300.0f, &one);
    Check("ring: one on the middle still placed", Near(std::hypot(one.at[0] - center[0], one.at[1] - center[1]), 300.0f, 0.5f));
}

void TestSlide() {
    const float a[3] = {0.0f, 0.0f, 0.0f}, b[3] = {100.0f, -200.0f, 10.0f};
    float at[3];
    kb::Slide(a, b, 0.0f, at);
    Check("slide: starts where he was", Near(at[0], 0.0f) && Near(at[1], 0.0f));
    kb::Slide(a, b, 0.5f, at);
    Check("slide: half way at half", Near(at[0], 50.0f) && Near(at[1], -100.0f) && Near(at[2], 5.0f));
    kb::Slide(a, b, 2.0f, at);
    Check("slide: ends on the ring", Near(at[0], 100.0f) && Near(at[1], -200.0f));
    kb::Slide(a, b, 0.1f, at);
    Check("slide: eased (slow at first)", at[0] < 10.0f && at[0] > 0.0f);
    Check("pull share", Near(kb::PullShare(500, 1000), 0.5f) && kb::PullShare(1500, 1000) == 1.0f &&
                            kb::PullShare(0, 0) == 1.0f);
}

void TestParry() {
    const float place[3] = {0.0f, 0.0f, 0.0f};
    const float ahead[3] = {100.0f, 0.0f, 120.0f}, behind[3] = {-100.0f, 0.0f, 120.0f};
    const float side[3] = {0.0f, 100.0f, 120.0f}, nearSide[3] = {30.0f, 100.0f, 0.0f};
    Check("parry: from the front", kb::FromFront(0.0f, place, ahead));
    Check("parry: not from behind", !kb::FromFront(0.0f, place, behind));
    Check("parry: not from the side (90 deg)", !kb::FromFront(0.0f, place, side));
    Check("parry: within 80 deg of the front", kb::FromFront(0.0f, place, nearSide));
    Check("parry: turned, behind is his front", kb::FromFront(180.0f, place, behind));
    Check("parry: a blade on him counts as the front", kb::FromFront(90.0f, place, place));
    Check("parry: NAN is no parry", !kb::FromFront(NAN, place, ahead));
}

void TestKi() {
    // A full bar of 5, 1 a kill: 5 kills, the fifth closes it.
    float have = 5.0f;
    int kills = 0;
    bool closed = false;
    while (!closed && kills < 20) {
        const kb::KillCost k = kb::OnKill(have, 1.0f, false);
        have -= k.pay;
        ++kills;
        closed = k.close;
    }
    Check("ki: five kills from a full bar", kills == 5 && closed && Near(have, 0.0f));
    // Half a key left: it is taken, and the realm closes.
    const kb::KillCost half = kb::OnKill(0.5f, 1.0f, false);
    Check("ki: the last half key taken, closed", Near(half.pay, 0.5f) && half.close);
    // Ibuki between kills: Ki full again, it goes on.
    const kb::KillCost after = kb::OnKill(5.0f, 1.0f, false);
    Check("ki: refilled, open", Near(after.pay, 1.0f) && !after.close);
    const kb::KillCost free = kb::OnKill(0.0f, 1.0f, true);
    Check("ki: free costs nothing, never closes", free.pay == 0.0f && !free.close);
    Check("ki: out between kills", kb::KiOut(0.0f, true, false) && !kb::KiOut(0.2f, true, false) &&
                                       !kb::KiOut(0.0f, false, false) && !kb::KiOut(0.0f, true, true));
}

void TestClose() {
    kb::Watch w;
    w.bound = 3;
    Check("close: nothing", kb::WhyClose(w) == kb::Close::None);
    w.apartCm = 2900.0f;
    Check("close: inside the realm", kb::WhyClose(w) == kb::Close::None);
    w.apartCm = 3100.0f;
    Check("close: left the realm", kb::WhyClose(w) == kb::Close::Left);
    w.apartCm = NAN;
    w.bound = 0;
    Check("close: empty", kb::WhyClose(w) == kb::Close::Empty);
    w.kiOut = true;
    Check("close: Ki before empty", kb::WhyClose(w) == kb::Close::KiOut);
    w.sign = true;
    Check("close: the sign", kb::WhyClose(w) == kb::Close::Sign);
    w.down = true;
    Check("close: down", kb::WhyClose(w) == kb::Close::Down);
    w.cutscene = true;
    Check("close: cutscene, hard", kb::WhyClose(w) == kb::Close::Cutscene && kb::HardClose(kb::Close::Cutscene));
    w.load = true;
    Check("close: a load", kb::WhyClose(w) == kb::Close::Load);
    Check("close: the sign eases", !kb::HardClose(kb::Close::Sign) && !kb::HardClose(kb::Close::KiOut));
    {
        // 2026-12-15: never stuck. No onryo or no camera update: lost, a hard close.
        kb::Watch l;
        l.bound = 3;
        l.apartCm = 100.0f;
        l.lost = true;
        Check("close: lost", kb::WhyClose(l) == kb::Close::Lost && kb::HardClose(kb::Close::Lost) &&
                                 std::string(kb::CloseName(kb::Close::Lost)) != "?");
        l.down = true;
        Check("close: lost before down", kb::WhyClose(l) == kb::Close::Lost);
        l.load = true;
        Check("close: a load before lost", kb::WhyClose(l) == kb::Close::Load);
    }
    Check("stale: never run is not stale", !kb::Stale(0, 100000));
    Check("stale: 2 s is not, 2.1 s is", !kb::Stale(10000, 12000) && kb::Stale(10000, 12100));
    Check("stale: a clock behind is not", !kb::Stale(10000, 9000));
    Check("pose: fresh within 0.5 s", kb::PoseFresh(10000, 10000) && kb::PoseFresh(10000, 10500) &&
                                          !kb::PoseFresh(10000, 10501));
    Check("pose: never run is not fresh", !kb::PoseFresh(0, 5));
    Check("pose: stops before the realm closes", kb::kPoseFreshMs < kb::kStaleMs);
    Check("close: every reason named", std::string(kb::CloseName(kb::Close::Left)) != "?" &&
                                           std::string(kb::CloseName(kb::Close::Count)) == "?");
}

void TestLook() {
    // A blended set with every parameter at its own number, floats 1 and colours (1 1 1).
    namespace lw = tsv::legendsworld;
    static uint8_t set[lw::kSetCount * lw::kEntry];
    std::memset(set, 0, sizeof(set));
    for (int id = 0; id < lw::kSetCount; ++id) {
        uint8_t* e = set + static_cast<size_t>(id) * lw::kEntry;
        std::memcpy(e + lw::kIdAt, &id, 4);
        int32_t type = lw::kFloat;
        for (const lw::Red& r : kb::kShuraLook)
            if (r.id == id) type = r.type;
        std::memcpy(e + lw::kTypeAt, &type, 4);
        const float one[4] = {1.0f, 1.0f, 1.0f, 1.0f};
        std::memcpy(e, one, sizeof(one));
    }
    bool named = true;
    for (const lw::Red& r : kb::kShuraLook) named = named && *lw::NameOf(r.id);
    Check("look: every parameter is one the game names", named);
    Check("look: nothing at weight 0", kb::ApplyLook(set, 0.0f) == 0);
    Check("look: every entry written", kb::ApplyLook(set, 1.0f) == kb::kShuraLookCount);
    float sky = 0.0f, overlay[3] = {};
    std::memcpy(&sky, set + 8 * lw::kEntry, 4);
    std::memcpy(overlay, set + 44 * lw::kEntry, sizeof(overlay));
    Check("look: the sky darker", Near(sky, 0.35f));
    Check("look: the wash red", overlay[0] > 0.4f && overlay[1] < 0.05f && overlay[2] < 0.05f);
    // The ease: in over 1 s, out over 1.5 s, at once on a cut.
    kb::Ease e;
    float w = e.Step(true, false, 1000, 1000, 1500);
    for (uint64_t t = 1016; t <= 1500; t += 16) w = e.Step(true, false, t, 1000, 1500);
    Check("ease: half way in after half a second", w > 0.4f && w < 0.6f);
    for (uint64_t t = 1516; t <= 2200; t += 16) w = e.Step(true, false, t, 1000, 1500);
    Check("ease: full", Near(w, 1.0f));
    for (uint64_t t = 2216; t <= 2950; t += 16) w = e.Step(false, false, t, 1000, 1500);
    Check("ease: half way out after 0.75 s", w > 0.4f && w < 0.6f);
    w = e.Step(false, true, 2966, 1000, 1500);
    Check("ease: a cut, at once", w == 0.0f);
}

void TestSpellAndSign() {
    tsv::jutsu::Spell spell = tsv::jutsu::Spell::Count;
    Check("spell: its effect id", tsv::jutsu::SpellOfId("kanashibari", &spell) &&
                                      spell == tsv::jutsu::Spell::Kanashibari);
    const tsv::jutsu::SpellInfo* info = tsv::jutsu::InfoOf(tsv::jutsu::Spell::Kanashibari);
    Check("spell: its row", info && info->secret && info->twoHandsOnly &&
                                std::string(info->icon) == "\xE2\x9B\xA9" &&
                                std::string(info->name) == "Shurad\xC5\x8D: Kanashibari");
    Check("spell: its words are gender-neutral",
          info && std::string(info->says).find(" he ") == std::string::npos &&
              std::string(info->says).find("Jin") == std::string::npos &&
              std::string(info->says).find("onry\xC5\x8D") != std::string::npos);
    bool rows = true;
    for (int i = 0; i < tsv::jutsu::kSpells; ++i) {
        const tsv::jutsu::SpellInfo* r = tsv::jutsu::InfoOf(static_cast<tsv::jutsu::Spell>(i));
        rows = rows && r && r->id && *r->id && r->name && *r->name;
    }
    Check("spell: every spell has its row", rows && tsv::jutsu::InfoOf(tsv::jutsu::Spell::Count) == nullptr);
    const tsv::jutsu::Rule r = tsv::jutsu::DefaultRule(tsv::jutsu::Spell::Kanashibari);
    Check("spell: the gate asks one kill's Ki, spends nothing", Near(r.cost, 1.0f) && r.selfPays && r.cooldownS == 0.0f);
    // The gate: with 0 Ki it is refused; with 1 it opens and spends nothing here.
    tsv::jutsu::Config c;
    tsv::jutsu::Book book;
    tsv::jutsu::Situation in;
    in.resolveKnown = true;
    in.resolve = 0.5f;
    Check("gate: under a key, refused",
          book.Decide(tsv::jutsu::Spell::Kanashibari, c, in).refusal == tsv::jutsu::Refusal::Resolve);
    in.resolve = 1.0f;
    const tsv::jutsu::Decision d = book.Decide(tsv::jutsu::Spell::Kanashibari, c, in);
    Check("gate: a key, opens, nothing spent here", d.refusal == tsv::jutsu::Refusal::None &&
                                                        d.pay == tsv::jutsu::Pay::Effect && d.resolve == 0.0f);
    tsv::ki::Ability a = tsv::ki::Ability::Count;
    Check("ki: kanashibari, 1 a kill", tsv::ki::AbilityOfId("kanashibari", &a) && a == tsv::ki::Ability::Kanashibari &&
                                           Near(tsv::ki::DefaultCost(a).ki, 1.0f));
    // The sign in the shipped table, and the shipped switch.
    const hs::Config t = hs::Parse(true, hs::kBetaTable);
    bool found = false;
    for (const hs::Spell& s : t.spells) {
        if (s.id != "kanashibari") continue;
        found = s.effect == "kanashibari" && s.signs.size() == 3 && hs::SignText(s.signs[0], t.step) == "L+90R-90" &&
                hs::SignText(s.signs[1]) == "out" && hs::SignText(s.signs[2]) == "in";
    }
    Check("sign: L+90R-90 out in (2026-12-15: no double flip)", found);
    bool shipped = false;
    for (const tsv::shipped::Default& def : tsv::shipped::All()) {
        if (std::wstring(def.file) == L"kanashibari.txt") shipped = kb::Parse(true, def.text).on;
    }
    Check("shipped: kanashibari.txt, the defaults", shipped);
}

// --- 2026-12-16: who it takes, and the realm's look ---------------------------------------------

void TestRealmWords() {
    const kb::Settings d = kb::Parse(true, "");
    Check("realm words: the defaults", d.engaged && Near(d.radiusCm, 4000.0f) && d.realm && Near(d.realmDark, 0.55f) &&
                                           Near(d.enemyRed[0], 1.0f) && Near(d.enemyRed[1], 0.08f) &&
                                           Near(d.enemyRed[2], 0.05f) && d.crows == 24 && d.leaves == 64 && d.smoke &&
                                           d.most == 16);
    const kb::Settings s = kb::Parse(true,
                                     "kana_targets near\nkana_radius 25\nkana_realm off\nkana_realm_dark 0.8\n"
                                     "kana_enemy_red 0.9 0.2 0.1\nkana_crows 8\nkana_leaves 0\nkana_smoke off\n");
    Check("realm words: every word", !s.engaged && Near(s.radiusCm, 2500.0f) && !s.realm && Near(s.realmDark, 0.8f) &&
                                         Near(s.enemyRed[0], 0.9f) && Near(s.enemyRed[1], 0.2f) &&
                                         Near(s.enemyRed[2], 0.1f) && s.crows == 8 && s.leaves == 0 && !s.smoke &&
                                         s.badLines == 0);
    const kb::Settings bad = kb::Parse(true,
                                       "kana_targets all\nkana_radius 99\nkana_realm_dark 0.2\nkana_enemy_red 1 0\n"
                                       "kana_crows 33\nkana_leaves 2.5\nkana_smoke maybe\n");
    Check("realm words: bad ones kept out", bad.badLines == 7 && bad.engaged && Near(bad.radiusCm, 4000.0f) &&
                                                Near(bad.realmDark, 0.55f) && bad.crows == 24 && bad.leaves == 64 &&
                                                bad.smoke && Near(bad.enemyRed[1], 0.08f));
    Check("realm words: the reach by mode", Near(kb::TargetReachCm(d), 4000.0f) && Near(kb::TargetReachCm(s), 1500.0f));
}

kb::Candidate Foe(uintptr_t who, float m, bool aware, bool alive = true, bool read = true) {
    kb::Candidate c;
    c.who = who;
    c.flatCm = m * 100.0f;
    c.aware = aware;
    c.alive = alive;
    c.read = read;
    return c;
}

void TestTargets() {
    // A fight of four (one an archer at 35 m), an unaware guard 8 m off, one in the fight but 52 m
    // off, a dead one and one gone.
    const kb::Candidate c[] = {Foe(1, 35.0f, true),  Foe(2, 3.0f, true),        Foe(3, 8.0f, false),
                               Foe(4, 12.0f, true),  Foe(5, 52.0f, true),       Foe(6, 6.0f, true),
                               Foe(7, 2.0f, true, false), Foe(8, 4.0f, true, true, false)};
    const int n = static_cast<int>(sizeof(c) / sizeof(c[0]));
    kb::Skip why[8];
    int taken[8] = {};
    int got = kb::SelectTargets(c, n, true, 4000.0f, 16, why, taken);
    Check("targets engaged: the four in the fight, the archer at 35 m too", got == 4);
    Check("targets engaged: nearest first", got == 4 && c[taken[0]].who == 2 && c[taken[1]].who == 6 &&
                                                c[taken[2]].who == 4 && c[taken[3]].who == 1);
    Check("targets engaged: the unaware left", why[2] == kb::Skip::NotEngaged);
    Check("targets engaged: past the radius left", why[4] == kb::Skip::TooFar);
    Check("targets engaged: the dead and the gone left", why[6] == kb::Skip::Down && why[7] == kb::Skip::NotRead);
    got = kb::SelectTargets(c, n, true, 4000.0f, 2, why, taken);
    Check("targets engaged: the cap takes the nearest", got == 2 && c[taken[0]].who == 2 && c[taken[1]].who == 6 &&
                                                            why[3] == kb::Skip::OverCap && why[0] == kb::Skip::OverCap);
    got = kb::SelectTargets(c, n, false, 1500.0f, 16, why, taken);
    Check("targets near: every living one within reach, aware or not", got == 4 && why[2] == kb::Skip::Taken &&
                                                                          why[0] == kb::Skip::TooFar &&
                                                                          why[4] == kb::Skip::TooFar);
    Check("targets: none", kb::SelectTargets(c, 0, true, 4000.0f, 16, why, taken) == 0);
    Check("targets: names", std::strcmp(kb::SkipName(kb::Skip::NotEngaged), "not in the fight (unaware)") == 0);
}

void TestStrike() {
    Check("strike: one kills", Near(kb::StrikeAmount(-14.1f, 75.0f, false, 0), -(75.0f + kb::kKillMargin)));
    Check("strike: a light touch kills too", kb::StrikeAmount(-0.5f, 120.0f, false, 0) < -120.0f);
    Check("strike: a boss takes two", Near(kb::StrikeAmount(-20.0f, 400.0f, true, 0), -200.0f) &&
                                          kb::StrikeAmount(-20.0f, 200.0f, true, 1) < -200.0f);
    Check("strike: a boss's first never less than the hit", Near(kb::StrikeAmount(-300.0f, 400.0f, true, 0), -300.0f));
    Check("strike: no damage, no change", kb::StrikeAmount(0.0f, 75.0f, false, 0) == 0.0f &&
                                              kb::StrikeAmount(5.0f, 75.0f, false, 0) == 5.0f &&
                                              kb::StrikeAmount(-5.0f, 0.0f, false, 0) == -5.0f);
    const float launches[2][3] = {{1000.0f, 0.0f, 0.0f}, {0.0f, 2000.0f, 500.0f}};
    const float archer[3] = {1200.0f, 100.0f, 0.0f};
    const float other[3] = {1500.0f, 0.0f, 0.0f};
    Check("launch: an archer who shot", kb::NearLaunch(archer, launches, 2) && !kb::NearLaunch(other, launches, 2) &&
                                            !kb::NearLaunch(archer, launches, 0));
    const kb::Settings yes = kb::Parse(true, "parry yes\n");
    Check("parry: none by default, `parry yes` brings it back", yes.parry && yes.badLines == 0);
}

void TestFrozenTime() {
    Check("frozen time: x0.01 by default", Near(kb::Parse(true, "").frozenTime, 0.01f, 1e-6f));
    const kb::Settings s = kb::Parse(true, "kana_frozen_time 0.2\nkana_frozen_time 0\n");
    Check("frozen time: the word, 0 refused", Near(s.frozenTime, 0.2f, 1e-6f) && s.badLines == 1);
    kb::TimePlan p = kb::PlanTime(true, -1, false, 0, 1000);
    Check("frozen time: put on", p.hold && !p.release);
    p = kb::PlanTime(true, 7, true, 1000, 1500);
    Check("frozen time: kept between renewals", !p.hold && !p.release);
    p = kb::PlanTime(true, 7, true, 1000, 1000 + kb::kTimeRenewMs);
    Check("frozen time: renewed before it lapses (the new one, then the old away)", p.hold && p.release &&
                                                                                       kb::kTimeRenewMs < kb::kTimeHoldS * 1000.0f);
    p = kb::PlanTime(true, 7, false, 1000, 1200);
    Check("frozen time: put on again when the game cleared it (a load)", p.hold && p.release);
    p = kb::PlanTime(false, 7, true, 1000, 1200);
    Check("frozen time: taken away when let go", !p.hold && p.release);
    p = kb::PlanTime(false, -1, false, 0, 1200);
    Check("frozen time: nothing to do", !p.hold && !p.release);
}

void TestFade() {
    Check("fade: never opened", rm::Weight(0, 0, false, 5000) == 0.0f);
    Check("fade: at the cast", Near(rm::Weight(1000, 0, false, 1000), 0.0f, 1e-4f));
    Check("fade: halfway in at 100 ms", Near(rm::Weight(1000, 0, false, 1100), 0.5f, 1e-3f));
    Check("fade: in by 200 ms", Near(rm::Weight(1000, 0, false, 1200), 1.0f, 1e-4f) &&
                                    Near(rm::Weight(1000, 0, false, 9000), 1.0f, 1e-4f));
    Check("fade: easing (slow at its ends)", rm::Weight(1000, 0, false, 1020) < 0.05f);
    Check("fade: held at the close", Near(rm::Weight(1000, 5000, false, 5000), 1.0f, 1e-4f));
    Check("fade: halfway out at 200 ms", Near(rm::Weight(1000, 5000, false, 5200), 0.5f, 1e-3f));
    Check("fade: out by 400 ms", rm::Weight(1000, 5000, false, 5400) == 0.0f &&
                                     rm::Weight(1000, 5000, false, 9000) == 0.0f);
    // Closed while still coming in: out from where it got to.
    Check("fade: closed halfway in", Near(rm::Weight(1000, 1100, false, 1100), 0.5f, 1e-3f) &&
                                         rm::Weight(1000, 1100, false, 1300) < 0.5f &&
                                         rm::Weight(1000, 1100, false, 1500) == 0.0f);
    Check("fade: a hard close is at once", rm::Weight(1000, 5000, true, 5001) == 0.0f);
    Check("fade: a killed one's red", Near(rm::DyingWeight(0), 1.0f) && rm::DyingWeight(350) > 0.3f &&
                                          rm::DyingWeight(350) < 0.7f && rm::DyingWeight(rm::kDyingMs) == 0.0f);
    // Monotonic both ways, no flashing.
    float last = -1.0f;
    bool rising = true;
    for (uint64_t t = 1000; t <= 1300; t += 5) {
        const float w = rm::Weight(1000, 0, false, t);
        rising = rising && w >= last;
        last = w;
    }
    bool falling = true;
    last = 2.0f;
    for (uint64_t t = 5000; t <= 5500; t += 5) {
        const float w = rm::Weight(1000, 5000, false, t);
        falling = falling && w <= last;
        last = w;
    }
    Check("fade: in only rises, out only falls", rising && falling);
}

rm::Body Standing(float x, float y) {
    rm::Body b;
    const float j[rm::kJoints][3] = {
        {x, y, 100}, {x, y, 155}, {x, y, 170},            // hips, neck, head
        {x, y + 18, 150}, {x, y + 22, 122}, {x, y + 24, 98},  // left arm
        {x, y - 18, 150}, {x, y - 22, 122}, {x, y - 24, 98},  // right arm
        {x, y + 10, 95}, {x, y + 11, 52}, {x, y + 12, 10},    // left leg
        {x, y - 10, 95}, {x, y - 11, 52}, {x, y - 12, 10}};   // right leg
    std::memcpy(b.joint, j, sizeof(j));
    for (bool& k : b.known) k = true;
    b.feet[0] = x;
    b.feet[1] = y;
    b.feetKnown = true;
    return b;
}

void TestBodies() {
    rm::Cap caps[rm::kBodyCaps];
    rm::Body b = Standing(300, 0);
    Check("bodies: every limb", rm::BodyCaps(b, 3, caps) == rm::kBodyCaps && caps[0].body == 3 &&
                                    Near(caps[0].r, rm::kTorsoR));
    // The head's capsule reaches over the head joint.
    Check("bodies: the head over its joint", caps[1].b[2] > 170.0f);
    rm::Body noLimbs = b;
    for (int k = rm::LUpper; k < rm::kJoints; ++k) noLimbs.known[k] = false;
    Check("bodies: no limbs: the torso, the head and feet to hips", rm::BodyCaps(noLimbs, 0, caps) == 3 &&
                                                                       Near(caps[2].a[2], 0.0f));
    rm::Body noHead = noLimbs;
    noHead.known[rm::Head] = false;
    Check("bodies: no head joint: one over the neck", rm::BodyCaps(noHead, 0, caps) == 3 && Near(caps[1].b[2], 180.0f));
    rm::Body none = b;
    none.known[rm::Hips] = false;
    Check("bodies: no hips: nothing", rm::BodyCaps(none, 0, caps) == 0);
}

void TestSprites() {
    const float center[3] = {1000.0f, -500.0f, 200.0f};
    const float feet[2][3] = {{1300.0f, -500.0f, 200.0f}, {700.0f, -500.0f, 200.0f}};
    rm::Look look;
    static rm::Particle p[rm::kMostParticles];
    Check("sprites: the default counts", rm::Spawn(look, center, feet, 2, 3.0f, 0.0f, p) == 24 + 64 + rm::kSmokePuffs);
    look.smoke = false;
    Check("sprites: kana_smoke off", rm::Spawn(look, center, feet, 2, 3.0f, 0.0f, p) == 24 + 64);
    look.crows = 99;
    look.leaves = -3;
    Check("sprites: counts clamped", rm::Spawn(look, center, feet, 2, 3.0f, 0.0f, p) == rm::kMostCrows);
    look = rm::Look();
    const float bad[3] = {NAN, 0.0f, 0.0f};
    Check("sprites: no middle, none", rm::Spawn(look, bad, feet, 2, 3.0f, 0.0f, p) == 0);
    // 16:00 (the owner: "in the sky ... 10 times bigger"): over 40 s, the defaults (x10, crows round
    // 40 m up, leaves from 30 m) and a small realm (x1, the first one's).
    for (const float scale : {10.0f, 1.0f}) {
        look = rm::Look();
        look.sky.scale = scale;
        const float sky = look.sky.skyCm, crow = look.sky.crowCm;
        bool ring = true, up = true, leaves = true, low = true, high = true, kinds = true, moving = true;
        int highSmoke = 0, lowSmoke = 0;
        for (float t = 0.0f; t < 40.0f; t += 0.37f) {
            const int n = rm::Spawn(look, center, feet, 2, t, 0.0f, p);
            static rm::Particle later[rm::kMostParticles];
            rm::Spawn(look, center, feet, 2, t + 0.1f, 0.0f, later);
            for (int i = 0; i < n; ++i) {
                const float dx = p[i].at[0] - center[0], dy = p[i].at[1] - center[1];
                const float flat = std::sqrt(dx * dx + dy * dy);
                const float h = p[i].at[2] - center[2];
                if (p[i].kind == rm::Kind::Crow) {
                    ring = ring && flat >= rm::kCrowNearCm * scale * 0.87f && flat <= rm::kCrowFarCm * scale * 1.13f;
                    up = up && h > crow * 0.55f && h < crow * 1.6f;
                    const float mx = later[i].at[0] - p[i].at[0], my = later[i].at[1] - p[i].at[1];
                    moving = moving && std::sqrt(mx * mx + my * my) > 40.0f;  // 6.5 m/s and more
                } else if (p[i].kind == rm::Kind::Leaf) {
                    leaves = leaves && flat <= rm::kLeafDiscCm * scale + 110.0f * std::sqrt(scale) && h >= 15.0f &&
                             h <= sky + 25.0f && p[i].alpha >= 0.0f && p[i].alpha <= 1.0f;
                } else if (h < 300.0f) {
                    ++lowSmoke;
                    low = low && p[i].alpha >= 0.0f && p[i].alpha <= 0.3f + 1e-4f;
                } else {
                    ++highSmoke;
                    high = high && p[i].alpha >= 0.0f && p[i].alpha <= 0.35f + 1e-4f && h >= sky * 0.65f &&
                           h <= sky * 1.3f + 20.0f * scale + 1.0f && flat <= rm::kSmokeRingFarCm * scale * 1.5f;
                }
                kinds = kinds && p[i].size > 0.0f;
            }
        }
        char label[128];
        std::snprintf(label, sizeof(label), "sprites x%.0f: the crows circle 5 to 15 m times the scale out", scale);
        Check(label, ring);
        std::snprintf(label, sizeof(label), "sprites x%.0f: the crows fly round their height up", scale);
        Check(label, up);
        std::snprintf(label, sizeof(label), "sprites x%.0f: the crows fly on", scale);
        Check(label, moving);
        std::snprintf(label, sizeof(label), "sprites x%.0f: the leaves fall from the sky height in their disc", scale);
        Check(label, leaves);
        std::snprintf(label, sizeof(label), "sprites x%.0f: smoke low at the bound's feet and high in the sky", scale);
        Check(label, low && high && lowSmoke > 0 && highSmoke > 0);
        std::snprintf(label, sizeof(label), "sprites x%.0f: every one has a size", scale);
        Check(label, kinds);
    }
    // Far ones drawn larger: a crow of the x10 realm is scale^0.6 the size of the x1 realm's.
    look = rm::Look();
    rm::Spawn(look, center, feet, 2, 5.0f, 0.0f, p);
    const int firstCrow = rm::kSmokePuffs + look.leaves;
    static rm::Particle small[rm::kMostParticles];
    rm::Look one;
    one.sky.scale = 1.0f;
    rm::Spawn(one, center, feet, 2, 5.0f, 0.0f, small);
    Check("sprites: far crows drawn larger", Near(p[firstCrow].size / small[firstCrow].size, std::pow(10.0f, 0.6f), 0.01f));
    // As it closes the crows fly off.
    static rm::Particle off[rm::kMostParticles];
    rm::Spawn(look, center, feet, 2, 5.0f, 1.0f, off);
    const float before = std::hypot(p[firstCrow].at[0] - center[0], p[firstCrow].at[1] - center[1]);
    const float after = std::hypot(off[firstCrow].at[0] - center[0], off[firstCrow].at[1] - center[1]);
    Check("sprites: the crows scatter as it closes", after > before + 1500.0f * look.sky.scale);
    // The same on every call: both eyes, both images of a pair.
    static rm::Particle again[rm::kMostParticles];
    rm::Spawn(look, center, feet, 2, 5.0f, 0.0f, again);
    Check("sprites: the same each time", std::memcmp(p, again, sizeof(rm::Particle) * 50) == 0);
}

void TestSkyWords() {
    const kb::Settings d = kb::Parse(true, "");
    Check("sky words: the defaults", Near(d.radiusScale, 10.0f) && Near(d.skyCm, 3000.0f) && Near(d.crowCm, 4000.0f));
    const kb::Settings s = kb::Parse(true, "kana_radius_scale 4\nkana_sky_height 60\nkana_crow_height 25\n");
    Check("sky words: each", Near(s.radiusScale, 4.0f) && Near(s.skyCm, 6000.0f) && Near(s.crowCm, 2500.0f) &&
                                 s.badLines == 0);
    const kb::Settings bad = kb::Parse(true, "kana_radius_scale 0.5\nkana_sky_height 300\nkana_crow_height x\n");
    Check("sky words: out of range kept out", bad.badLines == 3 && Near(bad.radiusScale, 10.0f));
    // The fog wall thinned as many times as the realm is wider.
    const tsv::legendsworld::Red* wall = nullptr;
    for (const auto& r : kb::kShuraLook) {
        if (r.id == kb::kFogWallId) wall = &r;
    }
    Check("sky words: the fog wall thinned by the scale", wall && Near(kb::Scaled(*wall, 10.0f).v[0], wall->v[0] / 10.0f) &&
                                                             Near(kb::Scaled(*wall, 1.0f).v[0], wall->v[0]));
}

// A camera at the origin looking along +X, +Y on its left, +Z up.
constexpr float kCam[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 160, 1};

rm::Scene SceneAhead() {
    rm::Scene sc;
    sc.strength = 1.0f;
    sc.time = 2.0f;
    const rm::Body b = Standing(300, 0);
    sc.capCount = rm::BodyCaps(b, 0, sc.cap);
    sc.bodyWeight[0] = 1.0f;
    // The onryō's own forearm, 50 cm ahead.
    rm::Cap& dim = sc.cap[sc.capCount++];
    const float a[3] = {20, -20, 120}, c[3] = {50, -15, 125};
    std::memcpy(dim.a, a, sizeof(a));
    std::memcpy(dim.b, c, sizeof(c));
    dim.r = 9.0f;
    dim.body = rm::kDimBody;
    sc.bodyWeight[rm::kDimBody] = 1.0f;
    const float center[3] = {0, 0, 0};
    sc.particleCount = rm::Spawn(sc.look, center, nullptr, 0, 2.0f, 0.0f, sc.particle);
    return sc;
}

void TestProject() {
    static rm::Scene sc = SceneAhead();
    static rm::Shown shown;
    Check("project: shown", rm::Project(sc, kCam, 1.0f, 1.0f, &shown) && shown.strength == 1.0f);
    Check("project: every capsule", shown.capCount == sc.capCount);
    // The torso 3 m ahead, 60 cm down to 5 cm up: in the middle of the image, under the eye.
    Check("project: the torso in the middle", Near(shown.cap[0][0], 0.0f, 0.01f) && shown.cap[0][1] < 0.0f &&
                                                  shown.cap[0][3] > shown.cap[0][1]);
    Check("project: its radius", Near(shown.capLook[0][0], rm::kTorsoR / 300.0f, 0.01f));
    const float* range = shown.bodyRange[0];
    Check("project: his depth round 3 m", range[0] < 300.0f && range[1] > 300.0f && range[0] > 200.0f &&
                                              range[1] < 400.0f && Near(range[2], 1.0f));
    const float* own = shown.bodyRange[rm::kDimBody];
    Check("project: the onryo's own is near the eye", own[0] == 0.0f && own[1] <= rm::kDimFarCm && own[2] == 1.0f);
    Check("project: no third body", shown.bodyRange[1][2] == 0.0f);
    int seen = 0, behind = 0;
    for (int i = 0; i < shown.particleCount; ++i) {
        const bool ahead = sc.particle[i].at[0] > 5.0f;
        if (shown.particleLook[i][2] > 0.0f) {
            ++seen;
            behind += !ahead;
        }
    }
    Check("project: the sprites ahead shown, none behind the eye", seen > 0 && behind == 0);
    float box[4];
    Check("project: his box", rm::BodyBox(shown, 0, box) && box[0] < 0.0f && box[2] > 0.0f && box[1] < box[3]);
    rm::Scene closed = sc;
    closed.strength = 0.0f;
    Check("project: nothing when faded", !rm::Project(closed, kCam, 1.0f, 1.0f, &shown) && shown.strength == 0.0f);
    // The black sun: toward +X, up 0.2: in the middle, 0.2 up (tanV 1), 3 degrees across.
    rm::Scene withSun = sc;
    const float len = std::sqrt(1.0f + 0.04f);
    withSun.sun[0] = 1.0f / len;
    withSun.sun[2] = 0.2f / len;
    withSun.sunKnown = true;
    rm::Project(withSun, kCam, 1.0f, 1.0f, &shown);
    Check("project: the black sun where the sun is", shown.sun[3] == 1.0f && Near(shown.sun[0], 0.0f, 1e-4f) &&
                                                         Near(shown.sun[1], 0.2f, 1e-4f) &&
                                                         Near(shown.sun[2], std::tan(rm::kSunDeg * rm::kPi / 180.0f), 1e-4f));
    withSun.sun[0] = -withSun.sun[0];
    rm::Project(withSun, kCam, 1.0f, 1.0f, &shown);
    Check("project: no sun behind the eye", shown.sun[3] == 0.0f);
    Check("project: the target's light", Near(rm::ToTarget(0.5f, true), 0.2176f, 1e-3f) &&
                                             rm::ToTarget(0.5f, false) == 0.5f);
}

void TestPairAndHold() {
    rm::ForPair pair;
    Check("pair: the first needs a scene", pair.Need(7));
    pair.Fill(7).strength = 0.5f;
    Check("pair: the second image of the pair keeps it", !pair.Need(7) && pair.scene().strength == 0.5f);
    Check("pair: the next pair a new one", pair.Need(8) && pair.Need(0));
    // Over a made frame: halfway between the eye's two real images.
    static rm::Scene sc = SceneAhead();
    static rm::Shown a, b, out;
    float cam2[16];
    std::memcpy(cam2, kCam, sizeof(cam2));
    cam2[13] = 6.0f;  // the eye moved 6 cm left
    rm::Project(sc, kCam, 1.0f, 1.0f, &a);
    rm::Project(sc, cam2, 1.0f, 1.0f, &b);
    tsv::fgoverlay::Counts n;
    tsv::fgoverlay::Shift none;
    tsv::fgoverlay::HoldRealm(a, b, 0.5f, none, 1.0f, 1.0f, &out, &n);
    Check("hold: the marks halfway", Near(out.cap[0][0], 0.5f * (a.cap[0][0] + b.cap[0][0]), 1e-4f) && n.held == 1);
    int i = 0;
    while (i < b.particleCount && !(b.particleLook[i][2] > 0.0f && a.particleLook[i][2] > 0.0f)) ++i;
    Check("hold: the sprites halfway", i < b.particleCount &&
                                           Near(out.particle[i][0], 0.5f * (a.particle[i][0] + b.particle[i][0]), 1e-4f));
    tsv::fgoverlay::Shift shift;
    shift.ok = true;
    shift.x = 0.1f;
    rm::Shown empty;
    tsv::fgoverlay::Counts m;
    tsv::fgoverlay::HoldRealm(empty, b, 0.5f, shift, 1.0f, 1.0f, &out, &m);
    Check("hold: new ones moved by the camera's turn", Near(out.cap[0][0], b.cap[0][0] + 0.1f, 1e-4f) && m.shifted == 1);
}

}  // namespace

int main() {
    TestSettings();
    TestRing();
    TestSlide();
    TestParry();
    TestKi();
    TestClose();
    TestLook();
    TestSpellAndSign();
    TestRealmWords();
    TestTargets();
    TestStrike();
    TestFrozenTime();
    TestFade();
    TestBodies();
    TestSprites();
    TestSkyWords();
    TestProject();
    TestPairAndHold();
    std::printf("kanashibari_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
