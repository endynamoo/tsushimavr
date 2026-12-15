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

namespace kb = tsv::kanashibari;
namespace hs = tsv::handsigns;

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
                                        d.most == 8 && Near(d.leaveCm, 3000.0f) && d.poseMs == 350 && d.freeze &&
                                        d.parry && d.sky && Near(d.skyStrength, 1.0f) && d.badLines == 0);
    const kb::Settings s = kb::Parse(true,
                                     "reach 20\nring 4.5\npull 0.5\nmost 3\nleave 50\npose 0\nfreeze no\nparry no\n"
                                     "sky none\nsky strength 0.5  # half\n");
    Check("settings: every word", s.on && Near(s.reachCm, 2000.0f) && Near(s.ringCm, 450.0f) && s.pullMs == 500 &&
                                      s.most == 3 && Near(s.leaveCm, 5000.0f) && s.poseMs == 0 && !s.freeze &&
                                      !s.parry && !s.sky && Near(s.skyStrength, 0.5f) && s.badLines == 0);
    Check("settings: off", !kb::Parse(true, "off\n").on);
    const kb::Settings bad = kb::Parse(true, "reach 99\nmost 2.5\nring\nfly\n");
    Check("settings: bad lines kept out", bad.on && bad.badLines == 4 && bad.firstBad == "reach 99" &&
                                              Near(bad.reachCm, 1500.0f) && bad.most == 8);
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
        found = s.effect == "kanashibari" && s.signs.size() == 4 && hs::SignText(s.signs[0], t.step) == "L+90R-90" &&
                hs::SignText(s.signs[1], t.step) == "L-90R+90" && hs::SignText(s.signs[2]) == "out" &&
                hs::SignText(s.signs[3]) == "in";
    }
    Check("sign: L+90R-90 L-90R+90 out in", found);
    bool shipped = false;
    for (const tsv::shipped::Default& def : tsv::shipped::All()) {
        if (std::wstring(def.file) == L"kanashibari.txt") shipped = kb::Parse(true, def.text).on;
    }
    Check("shipped: kanashibari.txt, the defaults", shipped);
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
    std::printf("kanashibari_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
