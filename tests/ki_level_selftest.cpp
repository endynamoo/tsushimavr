// Offline checks for Ki levels (src/game/KiLevel.h, src/game/KiSense.h, docs/KI-LEVELS.md):
// ki_levels.txt's words, the onryō's level from the gear, an enemy's from his place, class and
// held place, the delta's scales with the perfect-play exemptions, Ki sense's up/down/even and its
// marks in an image, and the drops' levels.
//
//   build\bin\ki_level_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

#include "game/KiLevel.h"
#include "game/KiSense.h"

using namespace tsv;
using namespace tsv::kilevel;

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

void TestParse() {
    const Config none = Parse("", false);
    Check("parse: no file is off", !none.on);
    Check("parse: an empty file is off too (the word is needed)", !Parse("", true).on);
    const Config on = Parse("on\n", true);
    Check("parse: on", on.on && on.scale && on.sense == SenseMode::Focus);
    const Config scaleOff = Parse("on\nscale off\n", true);
    Check("parse: scale off keeps the file on", scaleOff.on && !scaleOff.scale);
    const Config senseOff = Parse("sense off\non", true);
    Check("parse: sense off keeps the file on", senseOff.on && senseOff.sense == SenseMode::Off);
    Check("parse: sense always", Parse("on sense always", true).sense == SenseMode::Always);
    // The owner, 2026-12-18: Ki sense only during the focused hearing (the grip at the right ear).
    const SenseMode plain = Parse("on\n", true).sense;
    Check("sense: `on` alone shows nothing without the focus grip", !SenseShown(plain, false, -1));
    Check("sense: `on` alone shows the marks while a grip holds the focus", SenseShown(plain, false, 1) &&
                                                                              SenseShown(plain, false, 0));
    Check("sense: `sense focus` is the same", Parse("on\nsense focus\n", true).sense == SenseMode::Focus);
    Check("sense: always without the grip", SenseShown(SenseMode::Always, false, -1));
    Check("sense: off never, even gripping", !SenseShown(SenseMode::Off, false, 1));
    Check("sense: the jutsu's cast whatever the word", SenseShown(SenseMode::Off, true, -1) &&
                                                          SenseShown(SenseMode::Focus, true, -1));
    Check("parse: off after on", !Parse("on\noff\n", true).on);
    Check("parse: a comment is not a word", !Parse("# on\n", true).on && Parse("# off\non", true).on);
    const Config band = Parse("on\nband toyotama 35 75\nband kamiagata 90 80\n", true);
    Check("parse: band", Near(band.band[1][0], 35.0f) && Near(band.band[1][1], 75.0f));
    Check("parse: a band upside down is refused", Near(band.band[2][0], 70.0f) && Near(band.band[2][1], 100.0f));
    const Config cls = Parse("on class boss 30 class oni_brute=15 class nobody 9", true);
    Check("parse: class", Near(cls.cls[static_cast<int>(hitskill::Kind::Boss)], 30.0f) &&
                              Near(cls.cls[static_cast<int>(hitskill::Kind::OniBrute)], 15.0f) &&
                              Near(cls.cls[0], 0.0f));
    const Config khan = Parse("on\nkhan 100 6000 1500 20\n", true);
    Check("parse: the Khan's ring", khan.khan && Near(khan.khanM[1], 6000.0f) && Near(khan.khanKi, 20.0f));
    Check("parse: the Khan's ring needs all four", !Parse("on khan 100 6000 1500", true).khan);
    const Config bad = Parse("on dealt 2 0.3 taken 0.5 2 cap 500 sense_radius 1", true);
    Check("parse: out-of-range numbers are refused", Near(bad.dealt, 0.85f) && Near(bad.taken, 1.15f) &&
                                                        Near(bad.cap, 120.0f) && Near(bad.senseRadiusM, 30.0f));
    const Config tuned = Parse("on\ndealt 0.8 0.4\ntaken_down 0.9 0.7\nopening 3\neven 5\nbare 20\n", true);
    Check("parse: tuned", Near(tuned.dealt, 0.8f) && Near(tuned.dealtLeast, 0.4f) && Near(tuned.takenDown, 0.9f) &&
                              Near(tuned.takenLeast, 0.7f) && Near(tuned.openingS, 3.0f) && Near(tuned.even, 5.0f) &&
                              Near(tuned.bare, 20.0f));
}

gear::Item Piece(gear::Kind kind, int level, uint32_t id) {
    gear::Item i;
    i.id = id;
    i.kind = kind;
    i.level = level;
    return i;
}

void TestOnryo() {
    const Config c = Parse("on", true);
    const Onryo bare = OnryoLevel(c, nullptr, 0);
    Check("onryo: no gear read: every place bare (10)", bare.level == 10 && bare.pieces == 0);
    gear::Inventory inv;
    Check("onryo: nothing worn is bare too", OnryoLevel(c, &inv, 0).level == 10);
    inv.equipped[static_cast<int>(gear::Slot::Katana)] = Piece(gear::Kind::Katana, 60, 1);
    inv.equipped[static_cast<int>(gear::Slot::Chest)] = Piece(gear::Kind::Armour, 40, 2);
    const Onryo two = OnryoLevel(c, &inv, 0);
    // (3*60 + 2*40 + 8 bare places*10) / 13 = 26.2
    Check("onryo: weighted average (katana x3, chest x2)", two.level == 26 && two.pieces == 2 &&
                                                               Near(two.gearAverage, 340.0f / 13.0f));
    Check("onryo: Hara 2 ranks +4", OnryoLevel(c, &inv, 2).level == 30 && Near(OnryoLevel(c, &inv, 2).haraKi, 4.0f));
    inv.equipped[static_cast<int>(gear::Slot::MaskHalf)] = Piece(gear::Kind::Armour, 20, 3);
    inv.equipped[static_cast<int>(gear::Slot::MaskFull)] = Piece(gear::Kind::Armour, 70, 4);
    const Onryo masks = OnryoLevel(c, &inv, 0);
    Check("onryo: the higher mask counts, once", Near(masks.gearAverage, (180.0f + 80.0f + 70.0f + 70.0f) / 13.0f) &&
                                                     masks.pieces == 3);
    for (int s = 0; s < gear::kSlots; ++s) inv.equipped[s] = Piece(gear::Kind::Charm, 120, 10 + s);
    Check("onryo: everything at 120 is 120", OnryoLevel(c, &inv, 0).level == 120);
    const Onryo capped = OnryoLevel(Parse("on cap 90", true), &inv, 3);
    Check("onryo: the cap", capped.level == 90 && capped.capped);
    inv.equipped[0].level = 999;
    Check("onryo: a piece's level is held to the gear's 120", OnryoLevel(c, &inv, 0).level == 120);
}

void TestEnemy() {
    const Config c = Parse("on jitter 0", true);
    // docs/WAR-TABLE.md: Komoda town (-1190, -3295) m; Omi village y +1830 m.
    Check("region: Komoda town is Izuhara", RegionOf(c, -329500.0f) == Region::Izuhara);
    Check("region: Omi village is Toyotama", RegionOf(c, 183000.0f) == Region::Toyotama);
    Check("region: the north is Kamiagata", RegionOf(c, 500000.0f) == Region::Kamiagata);
    Check("band: the south end is Izuhara's low", Near(BandKi(c, kSouthM * 100.0f), 10.0f));
    Check("band: the north end is Kamiagata's high", Near(BandKi(c, kNorthM * 100.0f), 100.0f));
    Check("band: Izuhara's north border is Toyotama's low", Near(BandKi(c, c.borderM[0] * 100.0f), 40.0f));
    bool rising = true;
    float last = -1.0f;
    for (float y = kSouthM - 500.0f; y <= kNorthM + 500.0f; y += 100.0f) {
        const float b = BandKi(c, y * 100.0f);
        rising = rising && b >= last - 1e-3f;
        last = b;
    }
    Check("band: never falls going north (toward the Khan)", rising);
    const Held held[2] = {{0.0f, 0.0f, 3, true}, {50000.0f, 0.0f, 1, false}};
    int fort = -9;
    Check("fort: in a level-3 fortress", Near(FortKi(c, 1000.0f, 0.0f, held, 2, &fort), 20.0f) && fort == 3);
    Check("fort: the nearer place counts", Near(FortKi(c, 45000.0f, 0.0f, held, 2, &fort), 5.0f) && fort == 1);
    Check("fort: out of every one", Near(FortKi(c, 0.0f, 90000.0f, held, 2, &fort), 0.0f) && fort == -1);
    const Enemy plain = EnemyLevel(c, hitskill::Kind::Normal, 0.0f, -329500.0f, nullptr, 0, 0x1234);
    const Enemy boss = EnemyLevel(c, hitskill::Kind::Boss, 0.0f, -329500.0f, nullptr, 0, 0x1234);
    Check("enemy: a boss is 20 over a plain one at the same place", boss.level - plain.level == 20);
    const Enemy fortBrute = EnemyLevel(c, hitskill::Kind::Brute, 1000.0f, 0.0f, held, 2, 0x1234);
    Check("enemy: the held place adds", Near(fortBrute.fort, 20.0f) && fortBrute.fortLevel == 3);
    const Enemy top = EnemyLevel(c, hitskill::Kind::Boss, 0.0f, kNorthM * 100.0f, held, 0, 0x99);
    Check("enemy: a boss at the north end", top.level == 120);
    const Config k = Parse("on jitter 0 khan 0 6000 1000 30", true);
    const Enemy atKhan = EnemyLevel(k, hitskill::Kind::Boss, 0.0f, 600000.0f, nullptr, 0, 0x99);
    const Enemy offKhan = EnemyLevel(k, hitskill::Kind::Boss, 0.0f, 400000.0f, nullptr, 0, 0x99);
    Check("enemy: the Khan's ring", Near(atKhan.khan, 30.0f) && Near(offKhan.khan, 0.0f) && atKhan.level <= kMost);
    const Config j = Parse("on", true);
    bool steady = true, inRange = true, varied = false;
    for (uint64_t who = 0x10000; who < 0x10000 + 64 * 0x40; who += 0x40) {
        const float a = JitterKi(j, who);
        steady = steady && a == JitterKi(j, who);
        inRange = inRange && a >= -3.0f && a <= 3.0f;
        varied = varied || a != JitterKi(j, 0x10000);
    }
    Check("jitter: steady, within 3, and not all the same", steady && inRange && varied);
    char text[200];
    Describe(fortBrute, text, sizeof(text));
    Check("describe", std::strstr(text, "Ki ") && std::strstr(text, "Toyotama") && std::strstr(text, "fortify 3"));
}

void TestDelta() {
    const Config c = Parse("on", true);
    Check("sense: +11 up", SenseOf(c, 11) == Sense::Up);
    Check("sense: +10 even", SenseOf(c, 10) == Sense::Even);
    Check("sense: 0 even", SenseOf(c, 0) == Sense::Even);
    Check("sense: -10 even", SenseOf(c, -10) == Sense::Even);
    Check("sense: -11 down", SenseOf(c, -11) == Sense::Down);
    Check("sense: glyphs", std::strcmp(SenseGlyph(Sense::Up), "^") == 0 && std::strcmp(SenseGlyph(Sense::Down), "v") == 0 &&
                               std::strcmp(SenseGlyph(Sense::Even), "-") == 0);
    Check("dealt: even is x1", Near(DealtScale(c, 0), 1.0f));
    Check("dealt: 10 above x0.85", Near(DealtScale(c, 10), 0.85f));
    Check("dealt: 30 above x0.614", Near(DealtScale(c, 30), 0.614125f));
    Check("dealt: far above held at 0.35", Near(DealtScale(c, 100), 0.35f));
    Check("dealt: 10 below x1.08", Near(DealtScale(c, -10), 1.08f));
    Check("dealt: far below held at 1.25", Near(DealtScale(c, -100), 1.25f));
    bool falls = true;
    for (int d = -60; d < 80; ++d) falls = falls && DealtScale(c, d + 1) <= DealtScale(c, d) + 1e-6f;
    Check("dealt: never more as he rises", falls);
    const Strike perfect[] = {Strike::Opening, Strike::PerfectCounter, Strike::Iai, Strike::Finisher,
                              Strike::Assassination, Strike::Jutsu};
    bool exempt = true;
    for (Strike s : perfect) exempt = exempt && Near(DealtScale(c, 60, s), 1.0f) && Near(DealtScale(c, -60, s), 1.0f);
    Check("dealt: perfect play ignores the delta", exempt);
    Check("taken: 10 above x1.15", Near(TakenScale(c, 10), 1.15f));
    Check("taken: far above held at 2.5", Near(TakenScale(c, 100), 2.5f));
    Check("taken: 10 below x0.92", Near(TakenScale(c, -10), 0.92f));
    Check("taken: far below held at 0.6", Near(TakenScale(c, -100), 0.6f));
    // A normal enemy (5 strikes) 30 above: about 8 strikes; 65 above: about 14 (the least).
    Check("strikes to kill: 30 above", Near(StrikesToKill(5, DealtScale(c, 30)), 8.14f, 0.01f));
    Check("strikes to kill: far above", Near(StrikesToKill(5, DealtScale(c, 100)), 14.29f, 0.01f));
}

void TestDrops() {
    Check("drop: a Rare is his level", DropLevel(40, gear::Rarity::Rare, 0.5f, 120.0f) == 40);
    Check("drop: a Common 6 under", DropLevel(40, gear::Rarity::Common, 0.5f, 120.0f) == 34);
    Check("drop: a Legendary 6 over", DropLevel(40, gear::Rarity::Legendary, 0.5f, 120.0f) == 46);
    Check("drop: the roll -2..+2", DropLevel(40, gear::Rarity::Rare, 0.0f, 120.0f) == 38 &&
                                       DropLevel(40, gear::Rarity::Rare, 1.0f, 120.0f) == 42);
    Check("drop: near the cap", DropLevel(100, gear::Rarity::Legendary, 0.9f, 50.0f) == 55);
    Check("drop: within the gear's 1..120", DropLevel(1, gear::Rarity::Common, 0.0f, 120.0f) == 1 &&
                                                DropLevel(150, gear::Rarity::Legendary, 1.0f, 200.0f) == 120);
}

// Stage 2 (docs/KI-LEVELS.md 6, 7, 5): the words, the Ki-slot perk, the menu's and the banner's lines.
void TestStage2() {
    const Config d = Parse("on\n", true);
    Check("stage 2: defaults", d.drops && Near(d.slotEpic, 0.25f) && Near(d.slotLegendary, 0.5f) &&
                                   Near(d.senseJutsuS, 15.0f) && Near(d.senseJutsuM, 40.0f) && Near(d.senseCloseM, 8.0f));
    const Config w = Parse("on\ndrops off\nki_slot 0.1 0.9\nsense_jutsu 20 50\nsense_close 0\n", true);
    Check("stage 2: the words", w.on && !w.drops && Near(w.slotEpic, 0.1f) && Near(w.slotLegendary, 0.9f) &&
                                    Near(w.senseJutsuS, 20.0f) && Near(w.senseJutsuM, 50.0f) && Near(w.senseCloseM, 0.0f));
    Check("stage 2: drops off keeps the file on", Parse("on\ndrops off\n", true).on);
    const Config bad = Parse("on\nki_slot 2 0.5\nsense_jutsu 0 40\nsense_close 99\n", true);
    Check("stage 2: out of range kept at the defaults", Near(bad.slotEpic, 0.25f) && Near(bad.senseJutsuS, 15.0f) &&
                                                            Near(bad.senseCloseM, 8.0f));

    gear::Item epic;
    epic.id = 1;
    epic.kind = gear::Kind::Charm;
    epic.rarity = gear::Rarity::Epic;
    gear::Item legend = epic;
    legend.rarity = gear::Rarity::Legendary;
    gear::Item rare = epic;
    rare.rarity = gear::Rarity::Rare;
    gear::Item katana = legend;
    katana.kind = gear::Kind::Katana;
    Check("ki slot: an Epic at its chance", RollKiSlot(d, epic, 0.2f) && !RollKiSlot(d, epic, 0.3f));
    Check("ki slot: a Legendary at its", RollKiSlot(d, legend, 0.45f) && !RollKiSlot(d, legend, 0.55f));
    Check("ki slot: never on a Rare or a katana", !RollKiSlot(d, rare, 0.0f) && !RollKiSlot(d, katana, 0.0f));
    Check("ki slot: not a number is none", !RollKiSlot(d, legend, NAN));

    gear::Inventory inv;
    Check("ki slots: none worn", GearKiSlots(inv) == 0);
    epic.kiSlots = 1;
    inv.equipped[static_cast<int>(gear::Slot::Charm1)] = epic;
    Check("ki slots: one worn", GearKiSlots(inv) == 1);
    inv.equipped[static_cast<int>(gear::Slot::Charm2)] = epic;
    inv.equipped[static_cast<int>(gear::Slot::Charm3)] = epic;
    Check("ki slots: at most 2", GearKiSlots(inv) == kMostGearSlots && kMostGearSlots == 2);
    gear::Inventory carried;
    carried.satchel.push_back(epic);
    Check("ki slots: the satchel's add nothing", GearKiSlots(carried) == 0);
    gear::Inventory forged;
    rare.kiSlots = 1;  // a perk where it may not be (a hand-edited save) is not counted
    forged.equipped[static_cast<int>(gear::Slot::Charm1)] = rare;
    Check("ki slots: not from a Rare", GearKiSlots(forged) == 0);

    Onryo o;
    o.level = 34;
    o.gearAverage = 32.4f;
    o.haraKi = 2.0f;
    Check("menu: the line", MenuLine(o, 0) == "Your Ki 34 (gear 32.4, Hara +2)");
    Check("menu: with the slots", MenuLine(o, 1) == "Your Ki 34 (gear 32.4, Hara +2); +1 Ki slot from your gear" &&
                                      MenuLine(o, 2).find("+2 Ki slots") != std::string::npos);
    o.haraKi = 0.0f;
    o.capped = true;
    Check("menu: no Hara, at the cap", MenuLine(o, 0) == "Your Ki 34 (gear 32.4, at the cap)");
    Check("banner: a change", ChangeLine(32, 36) == "Your Ki: 32 -> 36");
    Check("banner: close, stronger", CloseLine(d, 47, 32) == "Ki 47: stronger (yours 32)");
    Check("banner: close, weaker and even", CloseLine(d, 20, 32) == "Ki 20: weaker (yours 32)" &&
                                                CloseLine(d, 40, 32) == "Ki 40: even (yours 32)");
}

void TestMarks() {
    // An eye at the origin looking along +x (rows forward, left, up, position).
    float camera[16] = {};
    camera[0] = 1.0f;   // forward +x
    camera[5] = 1.0f;   // left +y
    camera[10] = 1.0f;  // up +z
    camera[15] = 1.0f;
    const float tan = 1.0f;
    kisense::Mark m;
    m.feet[0] = 1000.0f;
    m.feet[2] = -170.0f;  // his feet under the eye
    m.strength = 1.0f;
    glow::Glow g;
    m.sense = Sense::Up;
    Check("mark: up shown", kisense::Project(m, camera, tan, tan, &g));
    const float mid = g.point[glow::kPoints / 2][1], end = g.point[0][1];
    Check("mark: up's middle above its ends", mid > end && std::fabs(g.point[0][1] - g.point[glow::kPoints - 1][1]) < 1e-5f);
    Check("mark: over his head, in the middle", Near(g.point[glow::kPoints / 2][0], 0.0f) && end > 0.0f);
    Check("mark: up is the orange", Near(g.hue, 0.0f) && Near(g.fill, 1.0f) && Near(g.strength, 1.0f));
    m.sense = Sense::Down;
    kisense::Project(m, camera, tan, tan, &g);
    Check("mark: down's middle under its ends", g.point[glow::kPoints / 2][1] < g.point[0][1] && Near(g.hue, 2.0f));
    m.sense = Sense::Even;
    kisense::Project(m, camera, tan, tan, &g);
    bool flat = true;
    for (int i = 1; i < glow::kPoints; ++i) flat = flat && Near(g.point[i][1], g.point[0][1]);
    Check("mark: even is a dash", flat && Near(g.hue, 1.0f) && g.point[glow::kPoints - 1][0] > g.point[0][0]);
    bool lit = true;
    for (int i = 0; i < glow::kPoints; ++i) lit = lit && g.point[i][2] > 0.0f && Near(g.point[i][3], 1.0f);
    Check("mark: every point drawn", lit);
    m.feet[0] = -1000.0f;
    Check("mark: behind the eye is not shown", !kisense::Project(m, camera, tan, tan, &g) && g.strength == 0.0f);
    m.feet[0] = 1000.0f;
    m.strength = 0.0f;
    Check("mark: strength 0 is not shown", !kisense::Project(m, camera, tan, tan, &g));
    // Its size is nearly constant: 3 m and 30 m away within the finder's angles.
    m.strength = 1.0f;
    m.sense = Sense::Up;
    m.feet[0] = 300.0f;
    kisense::Project(m, camera, tan, tan, &g);
    const float nearWide = g.point[glow::kPoints - 1][0] - g.point[0][0];
    m.feet[0] = 3000.0f;
    kisense::Project(m, camera, tan, tan, &g);
    const float farWide = g.point[glow::kPoints - 1][0] - g.point[0][0];
    Check("mark: near and far within the finder's angles", nearWide > 0.0f && farWide > 0.0f &&
                                                             nearWide / farWide < 1.1f / 0.45f + 0.01f);
}

// fix/ki-marks (2026-12-18): each glow in its own box, the Ki over a close mark, the stable places.
void TestMarkCost() {
    float camera[16] = {};
    camera[0] = 1.0f;   // forward +X
    camera[5] = 1.0f;   // left +Y
    camera[10] = 1.0f;  // up +Z
    camera[15] = 1.0f;
    const float tan = 1.0f;
    const float w = 2688.0f, h = 2880.0f;
    kisense::Mark m;
    m.feet[0] = 1000.0f;
    m.feet[2] = -170.0f;
    m.strength = 1.0f;
    m.sense = Sense::Up;
    glow::Glow g;
    kisense::Project(m, camera, tan, tan, &g);
    glow::PixelBox box;
    Check("box: a mark has one", glow::BoxOf(g, w, h, &box));
    bool inside = true;
    for (int i = 0; i < glow::kPoints; ++i) {
        const float px = (g.point[i][0] / g.aspect + 1.0f) * 0.5f * w;
        const float py = (1.0f - g.point[i][1]) * 0.5f * h;
        // The soft edge in pixels: a Y unit is half the height, an X unit half the width over the aspect.
        const float rx = 1.5f * g.point[i][2] * 0.5f * w / g.aspect, ry = 1.5f * g.point[i][2] * 0.5f * h;
        inside = inside && px - rx >= box.left - 1 && px + rx <= box.right + 1 && py - ry >= box.top - 1 &&
                 py + ry <= box.bottom + 1;
    }
    Check("box: holds every point and its soft edge", inside);
    Check("box: a mark is a sliver of the eye (under 1%)", box.Pixels() > 0 && box.Pixels() < 0.01 * w * h);
    glow::Glow off = g;
    off.strength = 0.0f;
    Check("box: nothing for a glow that is off", !glow::BoxOf(off, w, h, &box) && box.Pixels() == 0);
    glow::Glow aside = g;
    for (auto& p : aside.point) p[0] += 5.0f;  // far right of the image
    Check("box: nothing for a glow out of the image", !glow::BoxOf(aside, w, h, &box));
    glow::Glow one;
    one.strength = 1.0f;
    one.point[3][2] = 0.1f, one.point[3][3] = 1.0f;  // one point alone: no part, nothing lit
    Check("box: one point alone lights nothing", !glow::BoxOf(one, w, h, &box));
    glow::Glow big = g;
    for (auto& p : big.point) p[2] = 50.0f;  // huge: clipped to the image
    Check("box: clipped to the image", glow::BoxOf(big, w, h, &box) && box.left == 0 && box.top == 0 &&
                                           box.right == static_cast<int>(w) && box.bottom == static_cast<int>(h));

    // The digits.
    int d[kisense::kDigitsPerMark] = {};
    Check("digits: 35", kisense::DigitsOf(35, d) == 2 && d[0] == 3 && d[1] == 5);
    Check("digits: 120", kisense::DigitsOf(120, d) == 3 && d[0] == 1 && d[1] == 2 && d[2] == 0);
    Check("digits: 7 and 0", kisense::DigitsOf(7, d) == 1 && d[0] == 7 && kisense::DigitsOf(0, d) == 1 && d[0] == 0);
    Check("digits: none", kisense::DigitsOf(-1, d) == 0 && kisense::DigitsOf(1000, d) == 0);
    bool paths = true;
    for (int k = 0; k <= 9; ++k) {
        const kisense::DigitPath p = kisense::DigitOf(k);
        paths = paths && p.count >= 2 && p.count <= glow::kPoints;
        for (int i = 0; i < p.count; ++i) {
            paths = paths && p.p[i][0] >= 0.0f && p.p[i][0] <= 1.0f && p.p[i][1] >= 0.0f && p.p[i][1] <= 1.0f;
        }
    }
    Check("digits: every figure one stroke in its cell", paths && kisense::DigitOf(8).count == glow::kPoints);
    glow::Glow digits[kisense::kDigitsPerMark];
    Check("digits: none without a Ki", kisense::ProjectDigits(m, camera, tan, tan, digits) == 0 &&
                                           digits[0].strength == 0.0f && digits[2].strength == 0.0f);
    m.ki = 35;
    Check("digits: 35 is two glows", kisense::ProjectDigits(m, camera, tan, tan, digits) == 2 &&
                                         digits[0].strength > 0.0f && digits[1].strength > 0.0f &&
                                         digits[2].strength == 0.0f);
    float markTop = -1e9f, digitFoot = 1e9f, left = 1e9f, right = -1e9f;
    for (int i = 0; i < glow::kPoints; ++i) markTop = std::fmax(markTop, g.point[i][1] + g.point[i][2]);
    for (int j = 0; j < 2; ++j) {
        for (int i = 0; i < glow::kPoints; ++i) {
            if (!(digits[j].point[i][3] > 0.0f)) continue;
            digitFoot = std::fmin(digitFoot, digits[j].point[i][1] - digits[j].point[i][2]);
            left = std::fmin(left, digits[j].point[i][0]);
            right = std::fmax(right, digits[j].point[i][0]);
        }
    }
    const float cx = g.point[glow::kPoints / 2][0];
    Check("digits: over the chevron, clear of it", digitFoot > markTop);
    Check("digits: centred over it", std::fabs(0.5f * (left + right) - cx) < 0.02f * (right - left) + 1e-6f);
    Check("digits: the mark's colour, filled", Near(digits[0].hue, g.hue) && Near(digits[1].fill, 1.0f));
    glow::PixelBox db;
    Check("digits: each in a small box", glow::BoxOf(digits[0], w, h, &db) && db.Pixels() < 0.01 * w * h);
    m.ki = 120;
    Check("digits: 120 is three", kisense::ProjectDigits(m, camera, tan, tan, digits) == 3 && digits[2].strength > 0.0f);
    m.feet[0] = -1000.0f;
    Check("digits: none behind the eye", kisense::ProjectDigits(m, camera, tan, tan, digits) == 0 &&
                                             digits[0].strength == 0.0f);

    // The places: an enemy keeps its own while it stays marked.
    uint64_t held[kisense::kMostMarks] = {}, freed[kisense::kMostMarks] = {};
    int place[kisense::kMostMarks] = {};
    const uint64_t abc[3] = {0xA, 0xB, 0xC};
    Check("places: the first ones in order", kisense::Places(held, freed, abc, 3, 100, place) == 3 && place[0] == 0 &&
                                                place[1] == 1 && place[2] == 2);
    const uint64_t ca[2] = {0xC, 0xA};  // another order, B gone
    Check("places: kept whatever the order", kisense::Places(held, freed, ca, 2, 200, place) == 3 && place[0] == 2 &&
                                                 place[1] == 0 && held[1] == 0 && freed[1] == 200);
    const uint64_t dca[3] = {0xD, 0xC, 0xA};
    Check("places: a new one takes the place free the longest, not B's just freed",
          kisense::Places(held, freed, dca, 3, 300, place) == 4 && place[0] == 3 && place[1] == 2 && place[2] == 0);
    Check("places: none at all frees them", kisense::Places(held, freed, nullptr, 0, 400, place) == 0 && held[0] == 0 &&
                                                held[2] == 0 && held[3] == 0);
    uint64_t eight[kisense::kMostMarks];
    for (int i = 0; i < kisense::kMostMarks; ++i) eight[i] = 0x100 + static_cast<uint64_t>(i);
    bool distinct = kisense::Places(held, freed, eight, kisense::kMostMarks, 500, place) == kisense::kMostMarks;
    for (int i = 0; i < kisense::kMostMarks; ++i) {
        for (int j = i + 1; j < kisense::kMostMarks; ++j) distinct = distinct && place[i] != place[j];
    }
    Check("places: eight at once, each its own", distinct);
}

}  // namespace

int main() {
    TestParse();
    TestOnryo();
    TestEnemy();
    TestDelta();
    TestDrops();
    TestStage2();
    TestMarks();
    TestMarkCost();
    std::printf("ki_level_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
