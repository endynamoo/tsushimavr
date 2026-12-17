// Offline checks for dismemberment (src/game/Dismember.h, 2026-12-06):
// 1. dismember.txt's words, their ranges, `parts` and `row`.
// 2. The part by height, the bone the blade met, and the angle across the limb.
// 3. The swing's tests (killing, no thrust, power, across) and the victim's gates (Jin, allies,
//    horses, Kage-Kubi's target, the Blood option, rows, slots, pieces).
// 4. The row: the table, then the row whose groups hold the struck collider.
// 5. The push along the blade.
// 6. Finding the code: at its place, moved (by its signature), other bytes; the piece's hook
//    inside DISMEMBER; the Blood option through its writer and its name.
// 7. With the game's exe (argument 1, TSUSHIMAVR_GAME_EXE, or Steam's default folder): every
//    piece at its place on the pinned build, the unique signatures once, the natives' thunks
//    to their targets, and CDismemberFragment's vtable (+0x20 the kind 36, +0x178 the velocity
//    setter +0x93F840). Skipped without the exe.
// 9. 2026-12-11: decapitation stage 1 (TestDecap): the neck's own words, Mushin, the rules.
// 8. 2026-12-10: the game's group names (GameHash of "<mesh>_grp", as the game's own rows hide
//    them), HeadGroups.h (sorted, every kind), the plan of the mod's own head (heads first, the
//    stump, never a hand, DISMEMBER's limit of 64), `head_row own|game|off` and `groups`, and on
//    the pinned exe the group workers from DISMEMBER's own calls.

#define _CRT_SECURE_NO_WARNINGS  // std::getenv

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/Dismember.h"

using namespace tsv::dismember;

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

bool Near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

// --- 1. The words ------------------------------------------------------------------------------

void TestParse() {
    const Config d = Parse("");
    Check("no words: probe and cut on", d.probe && d.cut && !d.said);
    Check("defaults: power 1, across 45, push 0.3, most 900, lift 150, blood 1, max 6",
          d.power == 1.0f && d.across == 45.0f && d.push == 0.3f && d.pushMost == 900.0f &&
              d.lift == 150.0f && d.blood == 1.0f && d.most == 6);
    Check("defaults: no spot, the Blood option followed, all parts",
          !d.spot && !d.ignoreBloodOption && d.head && d.arms && d.legs && d.rowCount == 0);
    const Config off = Parse("off");
    Check("off: nothing", !off.probe && !off.cut);
    const Config noted = Parse("# the head pops off and flies further"+std::string("\npower 0.8\n"));
    Check("a comment's \"off\" is not read", noted.probe && noted.cut && noted.power == 0.8f);
    const Config probe = Parse("probe");
    Check("probe: the logs, no cut", probe.probe && !probe.cut);
    const Config on = Parse("ON");
    Check("on (any case): both", on.probe && on.cut && on.said);
    const Config quiet = Parse("on quiet");
    Check("quiet: the cut, no probe lines", !quiet.probe && quiet.cut);
    const Config n = Parse("power 1.4\nacross 60, push 0.5 push_most 1200 lift 0 blood 0.5 max 3");
    Check("numbers", n.power == 1.4f && n.across == 60.0f && n.push == 0.5f &&
                         n.pushMost == 1200.0f && n.lift == 0.0f && n.blood == 0.5f && n.most == 3);
    const Config bad = Parse("power 9 across 120 push -1 push_most x blood 2 max 50 lift 5000");
    Check("out of range: the defaults", bad.power == 1.0f && bad.across == 45.0f &&
                                            bad.push == 0.3f && bad.pushMost == 900.0f &&
                                            bad.blood == 1.0f && bad.most == 6 && bad.lift == 150.0f);
    const Config words = Parse("spot ignore_blood_option");
    Check("spot and ignore_blood_option", words.spot && words.ignoreBloodOption);
    const Config parts = Parse("parts head legs");
    Check("parts head legs", parts.head && !parts.arms && parts.legs);
    const Config arms = Parse("parts arms\nparts head");
    Check("parts twice: both lists", arms.head && arms.arms && !arms.legs);
    const Config rows = Parse("row 218BEF2E38174589 head row 0x3D1DB7463D0B575C arm_l row zz leg "
                              "row 1234 elbow");
    Check("row: two good ones", rows.rowCount == 2 && rows.rows[0].key == 0x218BEF2E38174589ULL &&
                                    rows.rows[0].part == Part::Head &&
                                    rows.rows[1].key == 0x3D1DB7463D0B575CULL &&
                                    rows.rows[1].part == Part::Arm &&
                                    rows.rows[1].side == Side::Left);
    Check("equal configs", Parse("power 1.4") == Parse("power 1.4") &&
                               !(Parse("power 1.4") == Parse("power 1.5")) &&
                               !(Parse("row 12 head") == Parse("row 12 leg")));
    char text[600];
    Check("described", DescribeConfig(d, text, sizeof(text)) > 0 &&
                           std::strstr(text, "the cut ON") && std::strstr(text, "Blood option"));
}

// --- 2. Parts, bones, across -------------------------------------------------------------------

void TestGeometry() {
    Check("height: head from 138", PartAtHeight(150.0f) == Part::Head &&
                                       PartAtHeight(138.0f) == Part::Head);
    Check("height: legs under 85", PartAtHeight(84.0f) == Part::Leg);
    Check("height: body between", PartAtHeight(110.0f) == Part::Body);
    Check("height: not known", PartAtHeight(NAN) == Part::None);

    const float a[3] = {0, 0, 0}, b[3] = {0, 0, 10};
    float t = -1.0f;
    const float p1[3] = {3, 0, 5};
    Check("segment: beside the middle", Near(SegmentDistance(p1, a, b, &t), 3.0f) && Near(t, 0.5f));
    const float p2[3] = {0, 4, 13};
    Check("segment: past the end", Near(SegmentDistance(p2, a, b, &t), 5.0f) && Near(t, 1.0f));
    Check("segment: a point", Near(SegmentDistance(p1, a, a, &t), std::sqrt(34.0f)) && t == 0.0f);

    // A body on Jin's rig: the neck upright at x 0, the left upper arm out along y.
    std::map<int, std::vector<float>> joints = {
        {12, {0, 0, 150}}, {17, {0, 0, 165}},   {499, {0, 20, 145}}, {505, {0, 48, 145}},
        {513, {0, 72, 145}}, {546, {0, -20, 145}}, {553, {0, -48, 145}}, {561, {0, -72, 145}},
        {595, {0, 10, 95}},  {596, {0, 10, 50}},  {597, {0, 10, 8}},  {616, {0, -10, 95}},
        {617, {0, -10, 50}}, {618, {0, -10, 8}},
    };
    const auto at = [&](int j, float out[3]) {
        const auto it = joints.find(j);
        if (it == joints.end()) return false;
        for (int k = 0; k < 3; ++k) out[k] = it->second[k];
        return true;
    };
    float dist = 0.0f, along = 0.0f;
    const float neck[3] = {4, 0, 157};
    int bone = PickBone(neck, at, &dist, &along);
    Check("bone: the neck", bone == 0 && kBones[bone].part == Part::Head && Near(dist, 4.0f));
    const float upper[3] = {0, 30, 150};
    bone = PickBone(upper, at, &dist, &along);
    Check("bone: the left upper arm (nearer than the neck)",
          bone >= 0 && kBones[bone].part == Part::Arm && kBones[bone].side == Side::Left &&
              std::strcmp(kBones[bone].name, "upper arm") == 0);
    const float shin[3] = {3, -10, 30};
    bone = PickBone(shin, at, &dist, &along);
    Check("bone: the right shin", bone >= 0 && kBones[bone].part == Part::Leg &&
                                       kBones[bone].side == Side::Right &&
                                       std::strcmp(kBones[bone].name, "shin") == 0);
    const float chest[3] = {25, 0, 120};
    Check("bone: none (the chest, off every bone)", PickBone(chest, at, &dist, &along) == -1 &&
                                                        std::isnan(dist));
    const auto none = [](int, float*) { return false; };
    Check("bone: no joints read", PickBone(neck, none, &dist, &along) == -1);

    const float up[3] = {0, 0, 1};
    bool known = false;
    const float bladeFlat[3] = {0, 90, 0}, moveFlat[3] = {3000, 0, 0};
    Check("across: a flat swing through an upright neck is 90",
          Near(AcrossDegrees(up, bladeFlat, moveFlat, &known), 90.0f, 0.1f) && known);
    const float bladeUp[3] = {0, 0, 90};
    Check("across: a blade held upright, moved sideways, slices along it: 0",
          Near(AcrossDegrees(up, bladeUp, moveFlat, &known), 0.0f, 0.1f) && known);
    const float moveDiag[3] = {2000, 0, -2000};
    Check("across: a 45-degree downward cut is 45",
          Near(AcrossDegrees(up, bladeFlat, moveDiag, &known), 45.0f, 0.1f) && known);
    const float moveAlong[3] = {0, 2000, 0};
    AcrossDegrees(up, bladeFlat, moveAlong, &known);
    Check("across: a blade moving along itself has no plane", !known);
    const float zero[3] = {0, 0, 0};
    AcrossDegrees(up, zero, moveFlat, &known);
    Check("across: no blade, not known", !known);
}

// --- 3. The decision -----------------------------------------------------------------------------

void TestDecision() {
    const Config c = Parse("");
    Swing s;
    s.killed = true;
    s.power = 1.2f;
    s.across = 70.0f;
    s.acrossKnown = true;
    Check("swing: a firm killing cut across", JudgeSwing(c, s) == Why::Cut);
    Swing w = s;
    w.killed = false;
    Check("swing: not killing", JudgeSwing(c, w) == Why::NotKilled);
    w = s;
    w.thrust = true;
    Check("swing: a thrust", JudgeSwing(c, w) == Why::Thrust);
    w = s;
    w.power = 0.9f;
    Check("swing: weak", JudgeSwing(c, w) == Why::Weak);
    w.power = NAN;
    Check("swing: power not a number is weak", JudgeSwing(c, w) == Why::Weak);
    w = s;
    w.across = 30.0f;
    Check("swing: along the limb", JudgeSwing(c, w) == Why::Along);
    w.acrossKnown = false;
    Check("swing: no plane", JudgeSwing(c, w) == Why::NoPlane);
    Check("swing: `across 0` tests no angle", JudgeSwing(Parse("across 0"), w) == Why::Cut);

    Victim v;
    v.rows = 2;
    v.bloodOption = 1;
    Check("victim: an enemy with rows", JudgeVictim(c, v) == Why::Cut);
    Check("victim: off", JudgeVictim(Parse("off"), v) == Why::Off);
    Check("victim: probe only", JudgeVictim(Parse("probe"), v) == Why::ProbeOnly);
    Victim x = v;
    x.jin = true;
    Check("victim: Jin", JudgeVictim(c, x) == Why::Jin);
    x = v;
    x.ally = true;
    Check("victim: an ally", JudgeVictim(c, x) == Why::Ally);
    x = v;
    x.animal = true;
    x.horse = true;
    Check("victim: a horse, even with rows", JudgeVictim(c, x) == Why::Horse);
    x.horse = false;
    Check("victim: an animal with rows", JudgeVictim(c, x) == Why::Cut);
    x.rows = 0;
    Check("victim: an animal without rows", JudgeVictim(c, x) == Why::AnimalNoRows);
    x = v;
    x.rows = 0;
    Check("victim: a person without rows", JudgeVictim(c, x) == Why::NoRows);
    // Bout 369 (2026-12-17): a bandit's class has no row at all; his head is the mod's own, no row used.
    x.noSlot = true;
    Check("victim: a bandit's own head needs no row", JudgeVictim(c, x) == Why::Cut);
    x.animal = true;
    Check("victim: an animal's does not count", JudgeVictim(c, x) == Why::AnimalNoRows);
    x = v;
    x.kageKubi = true;
    Check("victim: Kage-Kubi's target", JudgeVictim(c, x) == Why::KageKubi);
    x = v;
    x.bloodOption = 0;
    Check("victim: Blood off", JudgeVictim(c, x) == Why::BloodOff);
    Check("victim: Blood off, ignored", JudgeVictim(Parse("ignore_blood_option"), x) == Why::Cut);
    x.bloodOption = -1;
    Check("victim: Blood not known", JudgeVictim(c, x) == Why::BloodUnknown);
    x = v;
    x.freeSlots = 0;
    Check("victim: slots full", JudgeVictim(c, x) == Why::SlotsFull);
    x = v;
    x.alreadyCut = true;
    Check("victim: cut already", JudgeVictim(c, x) == Why::AlreadyCut);
    x = v;
    x.piecesAlive = 6;
    Check("victim: too many pieces", JudgeVictim(c, x) == Why::TooMany);
    Check("victim: `max 7` allows a seventh", JudgeVictim(Parse("max 7"), x) == Why::Cut);
    x = v;
    x.codeFound = false;
    Check("victim: the code not found", JudgeVictim(c, x) == Why::CodeMissing);
    x = v;
    x.faulted = true;
    Check("victim: faulted earlier", JudgeVictim(c, x) == Why::Faulted);
    Check("every reason has words", std::strlen(WhyText(Why::Lived)) > 5 &&
                                        std::strlen(WhyText(Why::Downed)) > 5 &&
                                        std::strcmp(WhyText(Why::Cut), "cut") == 0);
    Check("parts allowed", PartAllowed(Parse("parts head"), Part::Head) &&
                               !PartAllowed(Parse("parts head"), Part::Arm) &&
                               !PartAllowed(c, Part::Body));
}

// --- 4. The row --------------------------------------------------------------------------------

void TestRows() {
    RowInfo rows[2];
    rows[0].key = 0x1111AAAA2222BBBBULL;
    rows[0].ranges = 1;
    rows[0].lo[0] = 10;
    rows[0].hi[0] = 14;
    rows[1].key = 0x3333CCCC4444DDDDULL;
    rows[1].ranges = 2;
    rows[1].lo[0] = 20;
    rows[1].hi[0] = 22;
    rows[1].lo[1] = 30;
    rows[1].hi[1] = 31;
    const Config c = Parse("");
    RowPick p = ChooseRow(c, rows, 2, Part::Head, Side::Any, 12);
    Check("row: learned from the collider", p.index == 0 && p.how == How::Collider &&
                                                p.part == Part::Head);
    p = ChooseRow(c, rows, 2, Part::Body, Side::Any, 30);
    Check("row: learned, a second range", p.index == 1 && p.how == How::Collider &&
                                              p.part == Part::Body);
    p = ChooseRow(c, rows, 2, Part::Arm, Side::Any, 14);
    Check("row: the range's end is not in it", p.index == -1 && p.how == How::None);
    p = ChooseRow(c, rows, 2, Part::Head, Side::Any, -1);
    Check("row: no collider, no table: the mod's own head (`head_row own`, the default)",
          p.index == -1 && p.own && p.how == How::Own && p.part == Part::Head);
    p = ChooseRow(Parse("head_row game"), rows, 2, Part::Head, Side::Any, -1);
    Check("row: `head_row game`: the head's guess, his first unnamed row",
          p.index == 0 && !p.own && p.how == How::Unnamed);
    p = ChooseRow(c, rows, 2, Part::Arm, Side::Any, -1);
    Check("row: no collider, no table: no arm", p.index == -1);
    const Config t = Parse("row 3333CCCC4444DDDD head row 1111AAAA2222BBBB arm_r");
    p = ChooseRow(t, rows, 2, Part::Head, Side::Any, 12);
    Check("row: the table first, over the collider", p.index == 1 && p.how == How::Table &&
                                                         p.part == Part::Head);
    p = ChooseRow(t, rows, 2, Part::Arm, Side::Right, -1);
    Check("row: the table, arm on the right side", p.index == 0 && p.how == How::Table &&
                                                       p.side == Side::Right);
    p = ChooseRow(t, rows, 2, Part::Arm, Side::Left, -1);
    Check("row: the table, not the other arm", p.index == -1);
    p = ChooseRow(t, rows, 2, Part::Arm, Side::Any, -1);
    Check("row: the table, an arm of an unknown side", p.index == 0);
    p = ChooseRow(t, rows, 2, Part::Body, Side::Any, 21);
    Check("row: by height only the body: no table, the collider's row named by the table",
          p.index == 1 && p.how == How::Collider && p.part == Part::Head);
    Check("row: holds", HoldsCollider(rows[1], 20) && !HoldsCollider(rows[1], 22) &&
                            !HoldsCollider(rows[1], -1));
    RowEntry e;
    Check("no built-in row for an unknown key", !TablePart(c, 0, &e) &&
                                                    !TablePart(c, rows[0].key, &e));
}

// --- 5. The push -------------------------------------------------------------------------------

void TestPush() {
    const Config c = Parse("");
    float v[3];
    const float move[3] = {2000, 0, 0};
    float speed = Push(c, move, v);
    Check("push: 0.3 of 20 m/s along it, and 1.5 m/s up",
          Near(v[0], 600.0f) && Near(v[1], 0.0f) && Near(v[2], 150.0f) &&
              Near(speed, std::sqrt(600.0f * 600.0f + 150.0f * 150.0f), 0.1f));
    const float fast[3] = {0, -6000, 0};
    Push(c, fast, v);
    Check("push: at most 900 cm/s along", Near(v[1], -900.0f) && Near(v[2], 150.0f));
    const float still[3] = {0, 0, 0};
    speed = Push(c, still, v);
    Check("push: no motion: only the lift", Near(v[0], 0.0f) && Near(v[2], 150.0f) &&
                                                Near(speed, 150.0f));
    speed = Push(Parse("push 0 lift 0"), move, v);
    Check("push: none at all", speed == 0.0f);
}

// --- 5b. The game's own pieces (2026-12-14) --------------------------------------------------------

void TestGamePieces() {
    const Config c = Parse("");
    Check("game pieces: drop, 1500 ms, 200 cm/s by default",
          c.dropPieces && c.pieceDropMs == 1500 && c.pieceAway == 200.0f);
    const Config k = Parse("game_pieces keep piece_drop_ms 500 piece_away 0");
    Check("game pieces: the words", !k.dropPieces && k.pieceDropMs == 500 && k.pieceAway == 0.0f);
    Check("game pieces: out of range keeps the default",
          Parse("piece_drop_ms 20000 piece_away -5").pieceDropMs == 1500 &&
              Parse("piece_away 5000").pieceAway == 200.0f);
    Check("game pieces: in equality", !(Parse("game_pieces keep") == c) && Parse("game_pieces drop") == c);
    char text[2048];
    DescribeConfig(c, text, sizeof(text));
    Check("game pieces: described", std::strstr(text, "game's own pieces") && std::strstr(text, "200 cm/s"));

    GamePieceSeen s;
    s.attached = true;
    s.ageMs = 100;
    Check("step: hanging on a living man: wait (the finisher's own)", NextPieceStep(c, s) == PieceStep::Wait);
    s.ragdolled = true;
    Check("step: hanging when the ragdoll takes him: drop", NextPieceStep(c, s) == PieceStep::Drop);
    s.ragdolled = false;
    s.dead = true;
    s.deadMs = 400;
    Check("step: hanging on a dead man, early: wait", NextPieceStep(c, s) == PieceStep::Wait);
    s.deadMs = 1500;
    Check("step: hanging on a dead man past piece_drop_ms: drop", NextPieceStep(c, s) == PieceStep::Drop);
    Check("step: `game_pieces keep`: left as it is", NextPieceStep(k, s) == PieceStep::Done);
    GamePieceSeen f;
    f.ageMs = 50;
    Check("step: flung by the game: push", NextPieceStep(c, f) == PieceStep::Push);
    f.pushed = true;
    Check("step: pushed once only", NextPieceStep(c, f) == PieceStep::Done);
    f.pushed = false;
    Check("step: no push with piece_away 0", NextPieceStep(k, f) == PieceStep::Done);
    s.ageMs = kGamePieceWatchMs + 1;
    Check("step: watched no longer than kGamePieceWatchMs", NextPieceStep(c, s) == PieceStep::Done);

    float v[3];
    const float body[3] = {0, 0, 100}, arm[3] = {40, 0, 120}, still[3] = {0, 0, 0};
    float speed = AwayVelocity(body, arm, still, 200.0f, 150.0f, 900.0f, v);
    Check("away: sideways off his body, and up", Near(v[0], 200.0f) && Near(v[1], 0.0f) && Near(v[2], 150.0f) &&
                                                     Near(speed, 250.0f, 0.1f));
    const float falling[3] = {0, 30, -400};
    AwayVelocity(body, arm, falling, 200.0f, 150.0f, 900.0f, v);
    Check("away: keeps its own way across, never down", Near(v[0], 200.0f) && Near(v[1], 30.0f) && Near(v[2], 150.0f));
    const float above[3] = {0, 0, 160};
    const float moving[3] = {0, -50, 0};
    AwayVelocity(body, above, moving, 200.0f, 150.0f, 900.0f, v);
    Check("away: right over his middle: its own way", Near(v[0], 0.0f) && Near(v[1], -250.0f));
    AwayVelocity(body, above, still, 200.0f, 150.0f, 900.0f, v);
    Check("away: no way at all: +X", Near(v[0], 200.0f) && Near(v[1], 0.0f));
    const float fast[3] = {2000, 0, 0};
    speed = AwayVelocity(body, arm, fast, 200.0f, 150.0f, 900.0f, v);
    Check("away: at most push_most", Near(speed, 900.0f, 0.1f));
    const float bad[3] = {NAN, 0, INFINITY};
    AwayVelocity(body, arm, bad, 200.0f, 150.0f, 900.0f, v);
    Check("away: a bad velocity read is none", std::isfinite(v[0] + v[1] + v[2]) && Near(v[0], 200.0f));
}

// --- 6. Finding the code -------------------------------------------------------------------------

std::vector<uint8_t> Bytes(const char* pattern, uint8_t fill = 0x11) {
    tsv::sigs::Pattern p;
    tsv::sigs::Parse(pattern, p);
    std::vector<uint8_t> out(p.bytes.size());
    for (size_t i = 0; i < out.size(); ++i) out[i] = p.keep[i] ? p.bytes[i] : fill;
    return out;
}

struct Image {
    std::map<uint32_t, std::vector<uint8_t>> pieces;
    void Put(uint32_t rva, const std::vector<uint8_t>& b) { pieces[rva] = b; }
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const auto& [start, bytes] : pieces) {
            if (rva >= start && rva + size <= start + bytes.size()) return bytes.data() + (rva - start);
        }
        return nullptr;
    }
};

// The writer: movzx r8d, [rip + X] then lea rdx, [rip + Y], X and Y given.
std::vector<uint8_t> Writer(uint32_t at, uint32_t option, uint32_t name) {
    std::vector<uint8_t> b = {0x44, 0x0F, 0xB6, 0x05, 0, 0, 0, 0, 0x48, 0x8D, 0x15, 0, 0, 0, 0};
    const int32_t d1 = static_cast<int32_t>(option - (at + 8));
    const int32_t d2 = static_cast<int32_t>(name - (at + 15));
    std::memcpy(&b[4], &d1, 4);
    std::memcpy(&b[11], &d2, 4);
    return b;
}

void TestLocate() {
    Image img;
    img.Put(kSetup.rva, Bytes(kSetup.pattern));
    std::vector<uint8_t> dis = Bytes(kDismember.pattern);
    dis.resize(kPieceCallFrom + 12, 0x90);
    const std::vector<uint8_t> call = Bytes(kPieceMadePattern);
    std::memcpy(&dis[kPieceCallFrom], call.data(), call.size());
    img.Put(kDismember.rva, dis);
    img.Put(kBloodLevel.rva, Bytes(kBloodLevel.pattern));
    img.Put(kBloodAt.rva, Bytes(kBloodAt.pattern));
    img.Put(kGroups.rva, Bytes(kGroups.pattern));
    img.Put(kBloodOption.rva, Writer(kBloodOption.rva, kBloodOptionByte, 0x1133160));
    img.Put(0x1133160, std::vector<uint8_t>(kBloodOptionName, kBloodOptionName + sizeof(kBloodOptionName)));
    const auto fetch = [&](uint32_t rva, size_t size) { return img.At(rva, size); };
    const auto nowhere = [](const char*) -> uint32_t { return 0; };
    Found f = Locate(fetch, nowhere);
    Check("found at their places", f.setup == kSetup.rva && f.dismember == kDismember.rva &&
                                       f.bloodLevel == kBloodLevel.rva && f.bloodAt == kBloodAt.rva &&
                                       f.groups == kGroups.rva && f.cut());
    Check("the piece's hook inside DISMEMBER", f.pieceHook == 0x68F6EE);
    Check("the Blood option through its writer", f.bloodOption == kBloodOptionByte);

    // Moved: SETUP elsewhere, found by its signature; other bytes at DISMEMBER's call.
    Image moved = img;
    moved.pieces.erase(kSetup.rva);
    moved.Put(0x700000, Bytes(kSetup.pattern));
    moved.pieces[kDismember.rva][kPieceCallFrom + 5] = 0x90;
    moved.Put(0x1133160, std::vector<uint8_t>{'s', 'h', 'o', 'w', '_', 'g', 'o', 'r', 'e', 0, 0});
    const auto fetch2 = [&](uint32_t rva, size_t size) { return moved.At(rva, size); };
    const auto find = [](const char* pattern) -> uint32_t {
        return std::strcmp(pattern, kSetup.pattern) == 0 ? 0x700000u : 0u;
    };
    f = Locate(fetch2, find);
    Check("moved: SETUP by its signature", f.setup == 0x700000 && f.cut());
    Check("other bytes at the piece's call: no hook", f.pieceHook == 0);
    Check("another name at the writer's lea: the option not known", f.bloodOption == 0);

    Image empty;
    const auto fetch3 = [&](uint32_t rva, size_t size) { return empty.At(rva, size); };
    f = Locate(fetch3, nowhere);
    Check("nothing found: no cut", !f.cut() && !f.pieceHook && !f.bloodLevel && !f.bloodOption);
}

// --- 7. The game's exe ---------------------------------------------------------------------------

struct Exe {
    std::vector<uint8_t> file;
    uint64_t imageBase = 0;
    struct Section {
        char name[9];
        uint32_t rva, size, raw, rawSize;
    };
    std::vector<Section> sections;
    const uint8_t* At(uint32_t rva, size_t size) const {
        for (const Section& s : sections) {
            const uint32_t n = s.size < s.rawSize ? s.size : s.rawSize;
            if (rva >= s.rva && rva + size <= s.rva + n) return file.data() + s.raw + (rva - s.rva);
        }
        return nullptr;
    }
    const Section* Text() const {
        for (const Section& s : sections) {
            if (std::strcmp(s.name, ".text") == 0) return &s;
        }
        return nullptr;
    }
};

bool Load(const std::string& path, Exe& e) {
    std::ifstream f(path, std::ios::binary);
    e.file.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    auto u16 = [&](size_t o) { uint16_t v; std::memcpy(&v, &e.file[o], 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; std::memcpy(&v, &e.file[o], 4); return v; };
    if (e.file.size() < 0x400 || e.file[0] != 'M' || e.file[1] != 'Z') return false;
    const size_t pe = u32(0x3C);
    if (pe + 24 > e.file.size() || u32(pe) != 0x00004550) return false;
    const uint16_t count = u16(pe + 6);
    const size_t optional = pe + 24;
    std::memcpy(&e.imageBase, &e.file[optional + 24], 8);
    const size_t first = optional + u16(pe + 20);
    for (uint16_t i = 0; i < count; ++i) {
        const size_t s = first + i * 40;
        if (s + 40 > e.file.size()) return false;
        Exe::Section sec{};
        std::memcpy(sec.name, &e.file[s], 8);
        sec.size = u32(s + 8);
        sec.rva = u32(s + 12);
        sec.rawSize = u32(s + 16);
        sec.raw = u32(s + 20);
        e.sections.push_back(sec);
    }
    return true;
}

void TestGame(const std::string& path) {
    Exe exe;
    if (!Load(path, exe)) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    const Exe::Section* text = exe.Text();
    Check("the exe has a .text section", text != nullptr);
    if (!text) return;
    const bool pinned = exe.file.size() == tsv::modswitch::kPinnedSize;
    const uint8_t* textData = exe.At(text->rva, 1);
    const size_t textSize = text->size < text->rawSize ? text->size : text->rawSize;
    const auto count = [&](const char* pattern, uint32_t* at) {
        tsv::sigs::Pattern p;
        size_t where[2] = {};
        const size_t n = tsv::sigs::Parse(pattern, p)
                             ? tsv::sigs::FindAll(textData, textSize, p, where, 1)
                             : 0;
        *at = n == 1 ? text->rva + static_cast<uint32_t>(where[0]) : 0;
        return n;
    };
    const auto fetch = [&](uint32_t rva, size_t size) { return exe.At(rva, size); };
    const auto find = [&](const char* pattern) -> uint32_t {
        uint32_t at = 0;
        return count(pattern, &at) == 1 ? at : 0;
    };
    const Found f = Locate(fetch, find);
    std::printf("game exe (%s build): SETUP +0x%X, DISMEMBER +0x%X, the piece's hook +0x%X, "
                "SET_BLOOD_LEVEL +0x%X, ADD_BLOOD_AT_POS_JOINT +0x%X, the groups +0x%X, the "
                "Blood option +0x%X\n",
                pinned ? "the pinned" : "another", f.setup, f.dismember, f.pieceHook, f.bloodLevel,
                f.bloodAt, f.groups, f.bloodOption);
    if (!pinned) return;
    Check("pinned: everything at its place",
          f.setup == kSetup.rva && f.dismember == kDismember.rva && f.pieceHook == 0x68F6EE &&
              f.bloodLevel == kBloodLevel.rva && f.bloodAt == kBloodAt.rva &&
              f.groups == kGroups.rva && f.bloodOption == kBloodOptionByte);
    Check("pinned: the group workers from DISMEMBER's own calls",
          f.isRemoved == kIsRemoved && f.removeGroup == kRemoveGroup && f.addGroup == kAddGroup &&
              f.ownHead());
    Check("pinned: DROP_DISMEMBER_FRAGMENT's worker found at its place", f.drop == kDrop.rva);
    // DISMEMBER keeps the person in r15 and saves its joint and the slot's data where the piece's
    // hook reads them (Dismember.h kHook*), and attaches the piece to that joint (+0x93E340, 0x13).
    Check("pinned: DISMEMBER's frame for the hook",
          Matches(exe.At(0x68F3F1, 3), "4C 8B F9") && Matches(exe.At(0x68F3F4, 8), "4C 89 84 24 20 01 00 00") &&
              Matches(exe.At(0x68F404, 8), "48 89 84 24 10 01 00 00") &&
              Matches(exe.At(0x68F792, 8), "48 8B 84 24 20 01 00 00"));
    Check("pinned: DROP walks his children at +0x2C8 (next +0x40)",
          Matches(exe.At(0x68FD53, 7), "48 8B 9B C8 02 00 00") && Matches(exe.At(0x68FDB8, 4), "48 8B 5B 40"));
    for (const Piece* p : {&kSetup, &kDismember, &kBloodLevel, &kBloodAt, &kGroups, &kDrop}) {
        uint32_t at = 0;
        const size_t n = count(p->pattern, &at);
        char name[160];
        std::snprintf(name, sizeof(name), "pinned: %s's signature once, at its place", p->name);
        Check(name, n == 1 && at == p->rva);
    }
    // The natives' thunks jump to the targets.
    const auto rel = [&](uint32_t insn, size_t dispAt, size_t size) -> uint32_t {
        const uint8_t* b = exe.At(insn, size);
        return b ? Target(insn, b, dispAt, size) : 0;
    };
    Check("pinned: DISMEMBER attaches the piece to the joint (0x13), else flings it",
          Matches(exe.At(0x68F7B0, 20), "41 B9 13 00 00 00 44 8B C0 49 8B D7 49 8B CE E8 ?? ?? ?? ??") &&
              rel(0x68F7BF, 1, 5) == 0x93E340);
    Check("pinned: REMOVE_GROUP (+0x58F150) and ADD_GROUP (+0x587700) end in the two workers",
          rel(0x58F16E, 1, 5) == kRemoveGroup && rel(0x58771E, 1, 5) == kAddGroup);
    Check("pinned: DISMEMBER's native (both ways) to +0x68F3D0",
          rel(kDismemberThunk + 0x13, 1, 5) == kDismember.rva &&
              rel(kDismemberThunk + 0x1E, 1, 5) == kDismember.rva);
    Check("pinned: SETUP_DISMEMBERMENT's native to +0x6A1010", rel(kSetupThunk + 6, 1, 5) == kSetup.rva);
    Check("pinned: SET_BLOOD_LEVEL's native to +0x591870 with mode 1",
          rel(kBloodLevelThunk + 9, 1, 5) == kBloodLevel.rva &&
              Matches(exe.At(kBloodLevelThunk, 9), "F3 0F 10 12 BA 01 00 00 00"));
    Check("pinned: ADD_BLOOD_AT_POS_JOINT's native calls +0x587250",
          rel(kBloodAtThunk + 0x86, 1, 5) == kBloodAt.rva);
    Check("pinned: the piece's call is to +0x9D4D00", rel(kDismember.rva + kPieceCallFrom, 1, 5) == 0x9D4D00);
    // CDismemberFragment's vtable.
    const auto slot = [&](uint32_t vt, uint32_t at) -> uint32_t {
        const uint8_t* b = exe.At(vt + at, 8);
        uint64_t va = 0;
        if (b) std::memcpy(&va, b, 8);
        return va > exe.imageBase ? static_cast<uint32_t>(va - exe.imageBase) : 0;
    };
    const uint32_t kind = slot(kPieceVtable, 0x20);
    const uint32_t velocity = slot(kPieceVtable, 0x178);
    Check("pinned: the piece's vtable +0x20 says 36 (CDismemberFragment)",
          Matches(exe.At(kind, 6), kPieceKindGetter));
    const uint8_t* v = exe.At(velocity, PatternSize(kPieceVelocityPattern));
    Check("pinned: its +0x178 is the velocity thunk", velocity == 0x591F50 &&
                                                         Matches(v, kPieceVelocityPattern));
    const uint32_t setter = v ? Target(velocity + kPieceVelocityCall, v + kPieceVelocityCall, 1, 5) : 0;
    Check("pinned: which calls the setter +0x93F840",
          setter == kSetVelocity && Matches(exe.At(setter, PatternSize(kSetVelocityPattern)),
                                            kSetVelocityPattern));
    // The setter stores at the piece's +0x1E0: movups [rcx+0x1E0], xmm3.
    const uint8_t* store = exe.At(kSetVelocity + 0x5D, 7);
    Check("pinned: the setter stores the velocity at +0x1E0",
          store && Matches(store, "0F 11 99 E0 01 00 00"));
    // The game's own push: 50 (cm/s) at +0x113E370.
    const uint8_t* fifty = exe.At(0x113E370, 4);
    float game = 0.0f;
    if (fifty) std::memcpy(&game, fifty, 4);
    Check("pinned: the game's own push is 50", game == 50.0f);
}

}  // namespace

// Bout 227: a killing cut that qualifies beats the game's finisher; `head_row` picks the head.
void TestFinisherCut() {
    RowInfo rows[2];
    rows[0].key = 0x1111AAAA2222BBBBULL;
    rows[1].key = 0x3333CCCC4444DDDDULL;
    const Config none = Parse("power 0.8");
    Check("head_row: none by default", none.headRow == -1);
    Check("head_row: no row named: the mod's own head by default",
          ChooseRow(none, rows, 2, Part::Head, Side::Any, -1).how == How::Own);
    Check("head_row game: no row named: the first unnamed row, a guess",
          ChooseRow(Parse("head_row game"), rows, 2, Part::Head, Side::Any, -1).how ==
              How::Unnamed);
    const Config hr = Parse("power 0.8 head_row 1");
    RowPick p = ChooseRow(hr, rows, 2, Part::Head, Side::Any, -1);
    Check("head_row 1: a neck cut takes row 1 (and means `game`)",
          hr.headRow == 1 && hr.headMode == HeadRowMode::Game && p.index == 1 &&
              p.how == How::HeadRow && p.part == Part::Head);
    Check("head_row: not for a leg", ChooseRow(hr, rows, 2, Part::Leg, Side::Any, -1).index < 0);
    const Config named = Parse("row 1111AAAA2222BBBB head head_row 1");
    p = ChooseRow(named, rows, 2, Part::Head, Side::Any, -1);
    Check("head_row: a row named head wins", p.index == 0 && p.how == How::Table);
    Check("head_row: out of range is ignored", Parse("head_row 40").headRow == -1);
    Check("head_row: in equality", !(Parse("head_row 0") == Parse("head_row 1")));

    Swing s;
    s.killed = true;
    s.power = 0.99f;
    s.across = 70.0f;
    s.acrossKnown = true;
    Victim v;
    v.rows = 2;
    v.bloodOption = 1;
    const Config c = Parse("power 0.8 row 1111AAAA2222BBBB head");
    const RowPick head = ChooseRow(c, rows, 2, Part::Head, Side::Any, -1);
    Check("finisher cut: a firm neck cut takes the head",
          JudgeFinisherCut(c, s, v, Part::Head, head) == Why::Cut);
    Swing weak = s;
    weak.power = 0.5f;
    Check("finisher cut: a weak cut stays the finisher",
          JudgeFinisherCut(c, weak, v, Part::Head, head) == Why::WeakNeck);
    Swing thrust = s;
    thrust.thrust = true;
    Check("finisher cut: a thrust stays the finisher",
          JudgeFinisherCut(c, thrust, v, Part::Head, head) == Why::Thrust);
    Swing along = s;
    along.across = 20.0f;
    Check("finisher cut: along the neck stays the finisher",
          JudgeFinisherCut(c, along, v, Part::Head, head) == Why::AlongNeck);
    const RowPick body = ChooseRow(c, rows, 2, Part::Body, Side::Any, -1);
    Check("finisher cut: the body has no row", JudgeFinisherCut(c, s, v, Part::Body, body) ==
                                                   Why::NoRow);
    RowPick learned;
    learned.index = 1;
    learned.how = How::Collider;
    learned.part = Part::Body;
    Check("finisher cut: a learned row on the body is no limb",
          JudgeFinisherCut(c, s, v, Part::Body, learned) == Why::NotLimb);
    Victim off = v;
    off.bloodOption = 0;
    Check("finisher cut: the Blood option off stays the finisher",
          JudgeFinisherCut(c, s, off, Part::Head, head) == Why::BloodOff);
    const Config noHead = Parse("power 0.8 row 1111AAAA2222BBBB head parts arms legs");
    Check("finisher cut: the head not in parts",
          JudgeFinisherCut(noHead, s, v, Part::Head, head) == Why::PartOff);
    Check("finisher cut: the reason has words", std::strlen(WhyText(Why::NotLimb)) > 10);
}

// 2026-12-10: the head. The basic classes' two rows are the arms; the neck is told by his own
// joints; a neck cut takes a head row (named, or his unnamed row) and rides the game's finisher;
// brutes keep their heads.
void TestHead() {
    // The game's name hash, as the probe's logs and EffectCatalogue.h have it.
    Check("hash: c_head is enemies' joint 14 (0xF49650839C)", GameHash("c_head") == 0xF49650839CULL);
    Check("hash: c_neck4 (0x607F72FB42DB) and c_hips (0xF4965128FA)",
          GameHash("c_neck4") == 0x607F72FB42DBULL && GameHash("C_HIPS") == 0xF4965128FAULL);
    Check("hash: the head joint constant", kHeadJoint == 0xF49650839CULL &&
                                               kNeckJoints[kNeckJointCount - 1] == 0x607F72FB42DBULL);
    // The arm rows: their first groups differ by 'l' against 'r' five letters from the end.
    const uint64_t left = 0x71FDF2A39879982AULL, right = 0x71FDF2A3BDB09BD0ULL;
    uint64_t pow4 = 101ULL * 101ULL * 101ULL * 101ULL;
    Check("arms: the groups differ by ('r' - 'l') * 101^4", right - left == 6ULL * pow4);
    const Config c = Parse("power 0.8");
    RowEntry e;
    Check("arms: 218BEF2E38174589 is the left arm, built in",
          TablePart(c, 0x218BEF2E38174589ULL, &e) && e.part == Part::Arm && e.side == Side::Left &&
              e.verified);
    Check("arms: 3D1DB7463D0B575C is the right arm, built in",
          TablePart(c, 0x3D1DB7463D0B575CULL, &e) && e.part == Part::Arm && e.side == Side::Right);
    // The deployed dismember.txt named the left arm the head: overruled.
    const Config wrong = Parse("row 218BEF2E38174589 head power 0.8");
    Check("arms: dismember.txt cannot name an arm the head",
          TablePart(wrong, 0x218BEF2E38174589ULL, &e) && e.part == Part::Arm &&
              Overruled(wrong.rows[0]) != nullptr);
    Check("arms: naming it an arm is no overrule", Overruled(Parse("row 218BEF2E38174589 arm").rows[0]) ==
                                                       nullptr);
    Check("arms: the wrong side is an overrule",
          Overruled(Parse("row 218BEF2E38174589 arm_r").rows[0]) != nullptr);

    // A basic swordsman: two arms, no head row.
    RowInfo basic[2];
    basic[0].key = 0x218BEF2E38174589ULL;
    basic[1].key = 0x3D1DB7463D0B575CULL;
    RowPick p = ChooseRow(wrong, basic, 2, Part::Head, Side::Any, 4);
    Check("head: a swordsman has no head row, even with the old dismember.txt: the mod's own",
          p.index < 0 && p.own);
    p = ChooseRow(Parse("head_row game"), basic, 2, Part::Head, Side::Any, 4);
    Check("head: `head_row game`: a swordsman has no head row", p.index < 0 && !p.own);
    p = ChooseRow(Parse("head_row 0"), basic, 2, Part::Head, Side::Any, -1);
    Check("head: `head_row` never takes an arm", p.index < 0 && !p.own);
    p = ChooseRow(c, basic, 2, Part::Arm, Side::Right, -1);
    Check("arms: a right arm cut takes the right arm", p.index == 1 && p.how == How::Table);
    // The Halberdman: 0F7FD04893972489 (piece kind 14) and the two arms.
    RowInfo halberd[3];
    halberd[0].key = 0x0F7FD04893972489ULL;
    halberd[1].key = 0x218BEF2E38174589ULL;
    halberd[2].key = 0x3D1DB7463D0B575CULL;
    p = ChooseRow(Parse("head_row game"), halberd, 3, Part::Head, Side::Any, 4);
    Check("head: `head_row game`: the Halberdman's unnamed row is the head's guess",
          p.index == 0 && p.how == How::Unnamed && p.part == Part::Head);
    // Its groups are "mongols_06_head_grp" and the warlord's helmet: a head row by name.
    halberd[0].heads = 1;
    p = ChooseRow(c, halberd, 3, Part::Head, Side::Any, 4);
    Check("head: the Halberdman's row is the game's head row, by its groups' names",
          p.index == 0 && p.how == How::HeadGroups && p.part == Part::Head && !p.own);
    p = ChooseRow(c, halberd, 3, Part::Arm, Side::Left, -1);
    Check("head: an arm cut never takes the unnamed row", p.index == 1);
    p = ChooseRow(c, halberd, 3, Part::Body, Side::Any, -1);
    Check("head: the body takes no row", p.index < 0);
    p = ChooseRow(Parse("row 0F7FD04893972489 leg"), halberd, 3, Part::Head, Side::Any, -1);
    Check("head: a row named a leg is no head", p.index < 0);
    p = ChooseRow(Parse("row 0F7FD04893972489 head"), halberd, 3, Part::Head, Side::Any, -1);
    Check("head: a row named head is the table's", p.index == 0 && p.how == How::Table);

    // The decision: a firm neck cut.
    Swing s;
    s.killed = true;
    s.power = 1.2f;
    s.across = 70.0f;
    s.acrossKnown = true;
    Victim v;
    v.rows = 3;
    v.bloodOption = 1;
    v.freeSlots = 0;  // the game armed all three
    v.rowArmed = true;
    const RowPick head = ChooseRow(c, halberd, 3, Part::Head, Side::Any, -1);
    Check("head: the Halberdman's head, his slots all armed by the game",
          JudgeFinisherCut(c, s, v, Part::Head, head) == Why::Cut);
    Victim full = v;
    full.rowArmed = false;
    Check("head: all slots taken and the row not armed: slots full",
          JudgeFinisherCut(c, s, full, Part::Head, head) == Why::SlotsFull);
    Victim brute = v;
    brute.brute = true;
    Check("head: a brute keeps his head", JudgeFinisherCut(c, s, brute, Part::Head, head) ==
                                              Why::Brute);
    Check("head: `skip_brutes off` cuts a brute's head too",
          JudgeFinisherCut(Parse("power 0.8 skip_brutes off"), s, brute, Part::Head, head) ==
              Why::Cut);
    const RowPick arm = ChooseRow(c, halberd, 3, Part::Arm, Side::Left, -1);
    Check("head: a brute's arm is still cut", JudgeFinisherCut(c, s, brute, Part::Arm, arm) ==
                                                  Why::Cut);
    const RowPick own = ChooseRow(c, basic, 2, Part::Head, Side::Any, -1);
    Victim sw = v;
    sw.rows = 2;
    sw.rowArmed = false;
    sw.noSlot = true;  // as DismemberGame sets it for the mod's own head
    Check("head: a swordsman's neck cut: the mod's own head, no slot needed",
          own.own && JudgeFinisherCut(c, s, sw, Part::Head, own) == Why::Cut);
    Victim slotted = sw;
    slotted.noSlot = false;
    Check("head: without noSlot his armed slots would refuse it",
          JudgeFinisherCut(c, s, slotted, Part::Head, own) == Why::SlotsFull);
    const Config game = Parse("power 0.8 head_row game");
    const RowPick none = ChooseRow(game, basic, 2, Part::Head, Side::Any, -1);
    Check("head: `head_row game`: a swordsman's neck cut: no head row",
          JudgeFinisherCut(game, s, sw, Part::Head, none) == Why::NoHeadRow);
    const Config off = Parse("power 0.8 head_row off");
    const RowPick offPick = ChooseRow(off, halberd, 3, Part::Head, Side::Any, -1);
    Check("head: `head_row off`: no row, even the Halberdman's",
          offPick.index < 0 && !offPick.own &&
              JudgeFinisherCut(off, s, v, Part::Head, offPick) == Why::HeadRowOff);
    Check("head: `head_row off` leaves the arms",
          JudgeFinisherCut(off, s, v, Part::Arm, ChooseRow(off, halberd, 3, Part::Arm, Side::Left,
                                                           -1)) == Why::Cut);
    Check("head: `head off`", JudgeFinisherCut(Parse("power 0.8 head off"), s, v, Part::Head,
                                               head) == Why::PartOff);
    Check("head: the reasons have words", std::strlen(WhyText(Why::NoHeadRow)) > 20 &&
                                              std::strlen(WhyText(Why::Brute)) > 10);
    Check("brutes: by name", IsBrute("Brute") && IsBrute("OniBrute") && IsBrute("OniBruteElite") &&
                                 IsBrute("BloodBrute") && !IsBrute("Halberdman") &&
                                 !IsBrute("HeavyShieldman") && !IsBrute(nullptr));

    // The words.
    Check("words: head on, skip_brutes on, finisher keep by default",
          c.head && c.skipBrutes && c.keepFinisher);
    const Config w = Parse("head off skip_brutes off finisher replace");
    Check("words: head off, skip_brutes off, finisher replace",
          !w.head && !w.skipBrutes && !w.keepFinisher && w.arms && w.legs);
    Check("words: head on after parts", Parse("parts arms head on").head);
    Check("words: `parts head arms` still a list", Parse("parts head arms").head &&
                                                     Parse("parts head arms").arms &&
                                                     !Parse("parts head arms").legs);
    Check("words: in equality", !(Parse("skip_brutes off") == Parse("")) &&
                                    !(Parse("finisher replace") == Parse("")) &&
                                    !(Parse("head off") == Parse("")));
    char text[1400];
    const int n = DescribeConfig(c, text, sizeof(text));
    Check("words: described", n > 0 && n < static_cast<int>(sizeof(text)) &&
                                  std::strstr(text, "never on a brute") &&
                                  std::strstr(text, "finisher kept"));

    // The slot: the one armed with the row, else a free one with SETUP.
    const uint64_t armed[kSlots] = {0xA0, 0xB0, 0xC0};
    SlotPick sp = PickSlot(armed, 0xC0);
    Check("slot: the row's own armed slot, no SETUP", sp.slot == 2 && !sp.setup);
    sp = PickSlot(armed, 0xD0);
    Check("slot: none free, not armed", sp.slot < 0);
    const uint64_t two[kSlots] = {0xA0, 0xB0, 0};
    sp = PickSlot(two, 0xD0);
    Check("slot: the free one, with SETUP", sp.slot == 2 && sp.setup);

    // The neck by joints: base at 140 cm, head joint at 158 cm.
    const float neck[3] = {0, 0, 140}, top[3] = {0, 0, 158};
    float d = 0.0f, axis[3] = {};
    const float atNeck[3] = {8, 0, 148};
    Check("neck: 8 cm beside the neck", AtNeck(atNeck, neck, top, &d, axis) && Near(d, 8.0f) &&
                                            Near(axis[2], 18.0f));
    const float atCrown[3] = {0, 5, 166};
    Check("neck: the top of the head", AtNeck(atCrown, neck, top, &d, axis));
    const float atShoulder[3] = {22, 0, 146};
    Check("neck: a shoulder at the head's height is not the neck",
          !AtNeck(atShoulder, neck, top, &d, axis) && Near(d, 22.0f));
    const float atChest[3] = {0, 6, 125};
    Check("neck: the chest below the neck", !AtNeck(atChest, neck, top, &d, axis));
    Check("neck: no base, within 18 cm of the head joint",
          AtNeck(atNeck, nullptr, top, &d, axis) && Near(axis[2], 1.0f) &&
              !AtNeck(atChest, nullptr, top, &d, axis));
}

// 2026-12-10: the head's groups by name, the mod's own head, `head_row` and `groups`.
void TestOwnHead() {
    // The game's group names (the game's own rows hide these, docs/DISMEMBER.md).
    Check("names: mongols_06_head_grp is the Halberdman's head row's group",
          GameHash("mongols_06_head_grp") == 0xF4AEE7C1FBD7F609ULL);
    Check("names: the warlord's helmet, his row's other group",
          GameHash("mongols_warlord_leader_helmet_grp") == 0x54CBAF97647B9B43ULL);
    Check("names: the left arm row's hand and fingers",
          GameHash("mongols_body_l_hand_grp") == 0xC60389A33098BD01ULL &&
              GameHash("mongols_body_l_fingers_grp") == 0x8B24E4F8810B0E94ULL);
    Check("names: the right arm row's hand and fingers",
          GameHash("mongols_body_r_hand_grp") == 0x2114D7672729799FULL &&
              GameHash("mongols_body_r_fingers_grp") == 0x6321E1D9CCA24B7AULL);
    Check("names: the forearms (the 137-group class)",
          GameHash("mongols_body_l_forearm_grp") == 0xE6CF4DF3762B6052ULL &&
              GameHash("mongols_body_r_forearm_grp") == 0xBECC4AD4C1C29D38ULL);
    Check("names: the neck stump", GameHash("mongols_neck_stump_grp") == 0xD8C1096B7661018BULL);

    // The table: sorted, every kind, the known ones.
    bool sorted = kHeadGroupCount > 100;
    int kinds[5] = {};
    for (int i = 0; i < kHeadGroupCount; ++i) {
        if (i > 0 && !(kHeadGroups[i - 1].hash < kHeadGroups[i].hash)) sorted = false;
        ++kinds[static_cast<int>(kHeadGroups[i].kind)];
    }
    Check("table: over 100 groups, sorted, no duplicates", sorted);
    Check("table: heads, hair, gear and stumps", kinds[1] > 20 && kinds[2] > 20 && kinds[3] > 20 &&
                                                     kinds[4] >= 1 && kinds[0] == 0);
    Check("table: head 06 is a head", HeadKindOf(0xF4AEE7C1FBD7F609ULL) == HeadKind::Head);
    Check("table: the six mongol heads", HeadKindOf(GameHash("mongols_01_head_grp")) ==
                                                 HeadKind::Head &&
                                             HeadKindOf(GameHash("mongols_05_head_grp")) ==
                                                 HeadKind::Head);
    Check("table: the warlord's helmet is gear", HeadKindOf(0x54CBAF97647B9B43ULL) == HeadKind::Gear);
    Check("table: a costume's helmet is gear",
          HeadKindOf(GameHash("mongols_melee_tribe_02_helmet_grp")) == HeadKind::Gear);
    Check("table: a beard is hair", HeadKindOf(GameHash("mongols_facial_hair_v1_grp")) ==
                                        HeadKind::Hair);
    Check("table: the neck stump", HeadKindOf(0xD8C1096B7661018BULL) == HeadKind::Stump);
    Check("table: hands, fingers and the torso are not the head",
          HeadKindOf(0xC60389A33098BD01ULL) == HeadKind::None &&
              HeadKindOf(0x8B24E4F8810B0E94ULL) == HeadKind::None &&
              HeadKindOf(GameHash("mongols_body_torso_grp")) == HeadKind::None &&
              HeadKindOf(GameHash("mongols_body_bust_grp")) == HeadKind::None);
    Check("table: no zero hash", HeadKindOf(0) == HeadKind::None);

    // A basic swordsman (149 groups): six heads 24..29, a helmet 14, a beard 53, the stump 68,
    // the rest other names.
    std::vector<uint64_t> sw(149);
    for (int i = 0; i < 149; ++i) sw[i] = 0x1000 + static_cast<uint64_t>(i);
    const char* heads[] = {"mongols_01_head_grp", "mongols_02_head_grp", "mongols_03_head_grp",
                           "mongols_04_head_grp", "mongols_05_head_grp", "mongols_06_head_grp"};
    for (int i = 0; i < 6; ++i) sw[24 + i] = GameHash(heads[i]);
    sw[14] = GameHash("mongols_melee_tribe_02_helmet_grp");
    sw[53] = GameHash("mongols_facial_hair_v1_grp");
    sw[68] = GameHash("mongols_neck_stump_grp");
    sw[37] = 0xC60389A33098BD01ULL;  // the left hand
    HeadPlan plan = PlanHead(sw.data(), 149);
    Check("plan: six heads, a beard, a helmet", plan.heads == 6 && plan.hairs == 1 &&
                                                    plan.gears == 1 && plan.hideCount == 8);
    Check("plan: the heads first, then hair, then gear",
          plan.hide[0] == 24 && plan.hide[5] == 29 && plan.hide[6] == 53 && plan.hide[7] == 14);
    Check("plan: the stump", plan.stumpCount == 1 && plan.stump[0] == 68 && plan.stumps == 1);
    bool noHand = true;
    for (int k = 0; k < plan.hideCount; ++k) noHand &= plan.hide[k] != 37;
    Check("plan: never his hand", noHand);
    Check("own: cut when a head is shown", JudgeOwnHead(plan, 1) == Why::Cut);
    Check("own: none shown: gone already", JudgeOwnHead(plan, 0) == Why::HeadGone);
    const HeadPlan bare = PlanHead(sw.data(), 14);  // no head among the first 14
    Check("own: no head group: none of his own", bare.heads == 0 && bare.hideCount == 0 &&
                                                     JudgeOwnHead(bare, 1) == Why::NoHeadGroups);
    std::vector<uint64_t> many(70, GameHash("mongols_02_head_grp"));
    const HeadPlan over = PlanHead(many.data(), 70);
    Check("own: more than DISMEMBER's 64: refused", over.hideCount == kMostGroups &&
                                                        over.over == 6 &&
                                                        JudgeOwnHead(over, 1) == Why::NoHeadGroups);
    Check("own: no groups at all", PlanHead(nullptr, 0).hideCount == 0);
    // 2026-12-16 16:04 (bout 366, EliteSwordman2, the game's head row 0F7FD04893972489): the row
    // hides the groups it names (mongols_06_head, the leader's helmet) and its piece flies with
    // them, but this man showed his own head (C72640E0008F97BA), hair (8444EAAF36273C50) and a
    // helmet: they stayed on his shoulders over the stump ("an extra flying head"). After the row,
    // his own plan (OwnHeadAfterRow) takes every head, hair and gear group he shows, and his stump.
    {
        std::vector<uint64_t> elite(145);
        for (int i = 0; i < 145; ++i) elite[i] = 0x2000 + static_cast<uint64_t>(i);
        elite[27] = GameHash("mongols_06_head_grp");                // the row's head (hidden by the row)
        elite[21] = GameHash("mongols_warlord_leader_helmet_grp");  // the row's helmet
        elite[20] = 0xC72640E0008F97BAULL;                          // his own head (the log's #20 HEAD)
        elite[42] = 0x8444EAAF36273C50ULL;                          // his hair (the log's #42 hair)
        elite[66] = GameHash("mongols_neck_stump_grp");             // the row's stump 66
        const HeadPlan after = PlanHead(elite.data(), 145);
        bool ownHead = false, ownHair = false, rowHead = false;
        for (int k = 0; k < after.hideCount; ++k) {
            ownHead |= after.hide[k] == 20;
            ownHair |= after.hide[k] == 42;
            rowHead |= after.hide[k] == 27;
        }
        Check("366: his own head and hair are cleared after the head row", ownHead && ownHair);
        Check("366: the row's own groups too (already hidden: skipped by the worker's test)", rowHead);
        Check("366: his stump shown", after.stumpCount == 1 && after.stump[0] == 66);
        Check("366: a head still shown: cut", JudgeOwnHead(after, 1) == Why::Cut);
    }
    // 2026-12-17 (bout 368): the head row 0F7FD04893972489 is the leader's head and helmet. The leader
    // (58E48D9A000, 08:07:04: 0 of his groups left after the row) keeps it; the shieldman of his class
    // in a fur helmet of his own (58E48DB3000, 08:06:11: 5 left) flew as a bare head.
    {
        const uint64_t row[2] = {GameHash("mongols_06_head_grp"), GameHash("mongols_warlord_leader_helmet_grp")};
        uint64_t first = 1;
        const uint64_t leader[2] = {row[0], row[1]};
        Check("368: the leader wears the row's head and helmet", NotTheRows(leader, 2, row, 2, &first) == 0 && first == 0);
        const uint64_t bareLeader[2] = {row[0], GameHash("mongols_facial_hair_v1_grp")};
        Check("368: hair alone is still the row's head", NotTheRows(bareLeader, 2, row, 2, &first) == 0);
        const uint64_t fur = GameHash("mongols_melee_tribe_05_costume_helmet_grp");
        const uint64_t shieldman[4] = {row[0], GameHash("mongols_eyebrows_lieukane_grp"), fur,
                                       GameHash("mongols_facial_hair_v2_grp")};
        Check("368: another helmet is not the row's", NotTheRows(shieldman, 4, row, 2, &first) == 1 && first == fur);
        const uint64_t other[2] = {GameHash("mongols_03_head_grp"), fur};
        Check("368: another head and helmet", NotTheRows(other, 2, row, 2, &first) == 2 &&
                                                  first == GameHash("mongols_03_head_grp"));
        Check("368: his helmet is gear by name", HeadKindOf(fur) == HeadKind::Gear);
        Check("368: nothing shown", NotTheRows(nullptr, 0, row, 2, &first) == 0);
        Check("368: a body part never counts", [&] {
            const uint64_t hand[1] = {GameHash("mongols_body_l_hand_grp")};
            return NotTheRows(hand, 1, row, 2, &first) == 0;
        }());
    }
    // The whole way for a bandit (bout 369: 08:42:25, BanditArcher, 0 rows): a neck kill picks the mod's
    // own head and nothing refuses it; an arm has no row, so it stays (AimMushin takes the head instead).
    {
        const Config bc = Parse("power 0.8");
        const RowPick head = ChooseRow(bc, nullptr, 0, Part::Head, Side::Any, 4);
        Check("369: a bandit's neck: the mod's own head", head.own && head.part == Part::Head && head.index < 0);
        Victim bandit;
        bandit.rows = 0;
        bandit.bloodOption = 1;
        bandit.noSlot = head.own;
        Check("369: and it is cut", JudgeVictim(bc, bandit) == Why::Cut && JudgeHead(bc, bandit, 5000, 0) == Why::Cut);
        const RowPick arm = ChooseRow(bc, nullptr, 0, Part::Arm, Side::Left, 11);
        bandit.noSlot = arm.own;
        Check("369: his arm has no row", !arm.own && arm.index < 0 && JudgeVictim(bc, bandit) == Why::NoRows);
        // The packages' names: the bandits' and ronin's heads, hats and stump.
        Check("369: a bandit's head, hat and stump by name",
              HeadKindOf(GameHash("jpm_04_head_grp")) == HeadKind::Head &&
                  HeadKindOf(GameHash("jpm_merchant_straw_hat_grp")) == HeadKind::Gear &&
                  HeadKindOf(GameHash("jpm_01_neck_decapitated_grp")) == HeadKind::Stump);
        Check("369: a ronin's straw hats are gear",
              HeadKindOf(GameHash("samurai_male_ronin_straw_hat1_grp")) == HeadKind::Gear &&
                  HeadKindOf(GameHash("samurai_male_ronin_straw_hat6_grp")) == HeadKind::Gear);
    }
    Check("own: the reasons have words", std::strlen(WhyText(Why::NoHeadGroups)) > 20 &&
                                             std::strlen(WhyText(Why::HeadGone)) > 10 &&
                                             std::strlen(WhyText(Why::HeadRowOff)) > 5);

    // The words.
    Check("words: head_row own and no group probe by default",
          Parse("").headMode == HeadRowMode::Own && !Parse("").groups);
    Check("words: head_row game|off|own", Parse("head_row game").headMode == HeadRowMode::Game &&
                                             Parse("head_row off").headMode == HeadRowMode::Off &&
                                             Parse("head_row off head_row own").headMode ==
                                                 HeadRowMode::Own);
    Check("words: head_row -1 keeps the mode", Parse("head_row -1").headMode == HeadRowMode::Own &&
                                                   Parse("head_row -1").headRow == -1);
    Check("words: groups", Parse("groups").groups && Parse("groups").cut && Parse("groups").probe);
    Check("words: in equality", !(Parse("head_row game") == Parse("")) &&
                                    !(Parse("groups") == Parse("")));
    char text[2048];
    const int n = DescribeConfig(Parse("groups head_row game"), text, sizeof(text));
    Check("words: described", n > 0 && n < static_cast<int>(sizeof(text)) &&
                                  std::strstr(text, "head_row game") &&
                                  std::strstr(text, "the group probe ON"));
}

// 2026-12-11, decapitation stage 1 (docs/DECAPITATION.md "The trigger"): the neck's own words
// (`head_across`, `head_power`, `head_gap`), Mushin's strike, brutes, bosses and animals, the rate
// limit, and Kage-Kubi's kill as a neck cut (no row named: the mod's own head; the Halberdman's
// head row by name: the game's).
void TestDecap() {
    const Config d = Parse("");
    Check("decap: defaults head_across 30, head_power = power, head_gap 750",
          d.headAcross == 30.0f && d.headPower < 0.0f && d.headGapMs == 750 &&
              PowerFor(d, Part::Head) == d.power && AcrossFor(d, Part::Head) == 30.0f &&
              AcrossFor(d, Part::Arm) == d.across);
    const Config w = Parse("power 0.8 head_across 20 head_power 0.6 head_gap 1200");
    Check("decap: the words", w.headAcross == 20.0f && Near(w.headPower, 0.6f) &&
                                  w.headGapMs == 1200 && Near(PowerFor(w, Part::Head), 0.6f) &&
                                  Near(PowerFor(w, Part::Leg), 0.8f));
    const Config bad = Parse("head_across 95 head_power 4 head_gap -5 head_gap 20000");
    Check("decap: out of range keeps the defaults",
          bad.headAcross == 30.0f && bad.headPower < 0.0f && bad.headGapMs == 750);
    Check("decap: `head_gap 0` turns the limit off", Parse("head_gap 0").headGapMs == 0);
    Check("decap: in equality", !(Parse("head_across 40") == d) &&
                                    !(Parse("head_power 1") == d) && !(Parse("head_gap 9") == d));

    const Config c = Parse("power 0.8");
    Swing s;
    s.killed = true;
    s.power = 0.9f;
    s.across = 38.0f;  // the Halberdman's refusal of 2026-12-10, under the limbs' 45
    s.acrossKnown = true;
    Check("decap: 38 deg across the neck is a cut", JudgeSwing(c, s, Part::Head) == Why::Cut);
    Check("decap: 38 deg across an arm is not", JudgeSwing(c, s, Part::Arm) == Why::Along);
    Swing a = s;
    a.across = 25.0f;
    Check("decap: 25 deg is along the neck", JudgeSwing(c, a, Part::Head) == Why::AlongNeck);
    Swing weak = s;
    weak.power = 0.44f;  // the Skirmisher's refusal
    Check("decap: power 0.44 under 0.8", JudgeSwing(c, weak, Part::Head) == Why::WeakNeck);
    Check("decap: `head_power 0.4` takes it",
          JudgeSwing(Parse("power 0.8 head_power 0.4"), weak, Part::Head) == Why::Cut);
    Check("decap: `head_power` leaves the limbs alone",
          JudgeSwing(Parse("power 0.8 head_power 0.4"), weak, Part::Arm) == Why::Weak);
    Swing mushin = weak;
    mushin.mushin = true;
    mushin.acrossKnown = false;
    Check("decap: Mushin's strike qualifies without power or a plane",
          JudgeSwing(c, mushin, Part::Head) == Why::Cut);
    Swing mushinThrust = mushin;
    mushinThrust.thrust = true;
    Check("decap: Mushin's thrust is a cut too (`mushin always`, mushin-dismember)",
          JudgeSwing(c, mushinThrust, Part::Head) == Why::Cut);
    Check("decap: Mushin's thrust is still a thrust under `mushin rules`",
          JudgeSwing(Parse("power 0.8 mushin rules"), mushinThrust, Part::Head) == Why::Thrust);
    Swing mushinAlive = mushin;
    mushinAlive.killed = false;
    Check("decap: Mushin's strike must kill", JudgeSwing(c, mushinAlive, Part::Head) ==
                                                  Why::NotKilled);

    Victim v;
    v.rows = 2;
    v.bloodOption = 1;
    Check("decap: a basic enemy", JudgeHead(c, v, 5000, 0) == Why::Cut);
    Victim brute = v;
    brute.brute = true;
    Check("decap: a brute keeps his head", JudgeHead(c, brute, 5000, 0) == Why::Brute);
    Check("decap: `skip_brutes off`", JudgeHead(Parse("skip_brutes off"), brute, 5000, 0) ==
                                          Why::Cut);
    Victim boss = v;
    boss.boss = true;
    Check("decap: a boss or duelist keeps his head", JudgeHead(c, boss, 5000, 0) == Why::Boss);
    Check("decap: even with `skip_brutes off`",
          JudgeHead(Parse("skip_brutes off"), boss, 5000, 0) == Why::Boss);
    Victim beast = v;
    beast.animal = true;
    Check("decap: an animal keeps his head", JudgeHead(c, beast, 5000, 0) == Why::AnimalHead);
    Check("decap: within head_gap", JudgeHead(c, v, 5000, 4400) == Why::HeadGap);
    Check("decap: past head_gap", JudgeHead(c, v, 5000, 4250) == Why::Cut);
    Check("decap: `head_gap 0`", JudgeHead(Parse("head_gap 0"), v, 5000, 4999) == Why::Cut);
    Check("decap: a clock that went back is no gap", JudgeHead(c, v, 100, 4000) == Why::Cut);

    RowInfo rows[3];
    rows[0].key = 0x218BEF2E38174589ULL;  // the left arm
    rows[1].key = 0x3D1DB7463D0B575CULL;  // the right arm
    rows[2].key = 0x0F7FD04893972489ULL;  // the Halberdman's head
    rows[2].heads = 1;
    Check("decap: a swordsman's neck kill is the mod's own head",
          ChooseRow(c, rows, 2, Part::Head, Side::Any, -1).how == How::Own);
    const RowPick halberd = ChooseRow(c, rows, 3, Part::Head, Side::Any, -1);
    Check("decap: the Halberdman's is the game's head row (it flies, with the helmet)",
          halberd.index == 2 && halberd.how == How::HeadGroups && halberd.part == Part::Head);
    Check("decap: a brute in the finisher's test",
          JudgeFinisherCut(c, s, brute, Part::Head, halberd) == Why::Brute);
    Check("decap: a boss in the finisher's test",
          JudgeFinisherCut(c, s, boss, Part::Head, halberd) == Why::Boss);
    Check("decap: a boss's arm is not the neck's rule",
          JudgeFinisherCut(Parse("power 0.8 across 30"), s, boss, Part::Arm,
                           ChooseRow(c, rows, 2, Part::Arm, Side::Left, -1)) == Why::Cut);
    Victim kage = v;
    kage.kageKubi = true;
    Check("decap: a blade's hit on Kage-Kubi's target waits for its cut",
          JudgeVictim(c, kage) == Why::KageKubi);
    for (const Why why : {Why::WeakNeck, Why::AlongNeck, Why::Boss, Why::AnimalHead, Why::HeadGap}) {
        Check("decap: the reason has words", std::strlen(WhyText(why)) > 10);
    }
    Check("decap: the reasons name their words",
          std::strstr(WhyText(Why::WeakNeck), "head_power") &&
              std::strstr(WhyText(Why::AlongNeck), "head_across") &&
              std::strstr(WhyText(Why::HeadGap), "head_gap"));
    char text[2048];
    const int n = DescribeConfig(w, text, sizeof(text));
    Check("decap: described", n > 0 && n < static_cast<int>(sizeof(text)) &&
                                  std::strstr(text, "20 deg or more across the neck") &&
                                  std::strstr(text, "power 0.60 or more") &&
                                  std::strstr(text, "1200 ms"));
    const int m = DescribeConfig(d, text, sizeof(text));
    Check("decap: the default description fits", m > 0 && m < 1600);
}

// mushin-dismember (2026-12-14, the owner: "Mushin should dismember every time"): `mushin always`,
// every kill in the focus takes the nearest part that comes off, past the brute, boss, `head_gap`
// and `max` refusals; the arm falls back to the head where the game will not cut it.
MushinBody Standing() {
    // An enemy facing +Y at the origin, feet at 0: shoulders at 145 cm, arms hanging at his sides.
    MushinBody b;
    const float joints[2][3][3] = {
        {{-20.0f, 0.0f, 145.0f}, {-24.0f, 0.0f, 116.0f}, {-26.0f, 0.0f, 92.0f}},
        {{20.0f, 0.0f, 145.0f}, {24.0f, 0.0f, 116.0f}, {26.0f, 0.0f, 92.0f}},
    };
    std::memcpy(b.joint, joints, sizeof(joints));
    b.arm[0] = b.arm[1] = true;
    b.armRow[0] = b.armRow[1] = true;
    b.struck = Part::Body;
    return b;
}
MushinBody At(MushinBody b, float x, float y, float z) {
    b.at[0] = x;
    b.at[1] = y;
    b.at[2] = z;
    b.height = z;
    return b;
}

void TestMushin() {
    const Config d = Parse("");
    Check("mushin: `mushin always` is the default", d.mushinAlways);
    Check("mushin: `mushin rules`", !Parse("mushin rules").mushinAlways);
    Check("mushin: `mushin always off` (and the cut stays on)",
          !Parse("mushin always off").mushinAlways && Parse("mushin always off").cut);
    Check("mushin: `mushin always on`", Parse("mushin rules mushin always on").mushinAlways);
    Check("mushin: `mushin_always off`", !Parse("mushin_always off").mushinAlways &&
                                             Parse("mushin_always off").cut);
    Check("mushin: in equality", !(Parse("mushin rules") == d));
    char text[2048];
    DescribeConfig(d, text, sizeof(text));
    Check("mushin: described", std::strstr(text, "EVERY kill in its focus") != nullptr);
    DescribeConfig(Parse("mushin rules"), text, sizeof(text));
    Check("mushin: `rules` described", std::strstr(text, "`mushin rules`") != nullptr);

    // The swing: every kill, a thrust too; still a kill.
    Swing s;
    s.killed = true;
    s.thrust = true;
    s.power = 0.1f;
    s.mushin = true;
    Check("mushin: a weak thrust that kills is a cut", JudgeSwing(d, s, Part::Body) == Why::Cut);
    s.killed = false;
    Check("mushin: no kill, no cut", JudgeSwing(d, s, Part::Head) == Why::NotKilled);

    // The victim and the head's refusals.
    Victim v;
    v.rows = 2;
    v.bloodOption = 1;
    v.mushin = true;
    v.piecesAlive = 50;
    Check("mushin: `max` does not refuse", JudgeVictim(d, v) == Why::Cut);
    v.piecesAlive = 0;
    Victim brute = v;
    brute.brute = true;
    Check("mushin: a brute loses his head", JudgeHead(d, brute, 5000, 0) == Why::Cut);
    Victim boss = v;
    boss.boss = true;
    Check("mushin: a boss or duelist too", JudgeHead(d, boss, 5000, 0) == Why::Cut);
    Check("mushin: no `head_gap` (a chain is fast)", JudgeHead(d, v, 5000, 4900) == Why::Cut);
    Victim beast = v;
    beast.animal = true;
    Check("mushin: an animal still keeps its head (no head groups)",
          JudgeHead(d, beast, 5000, 0) == Why::AnimalHead);
    Victim jin = v;
    jin.jin = true;
    Check("mushin: never Jin", JudgeVictim(d, jin) == Why::Jin);
    Victim ally = v;
    ally.ally = true;
    Check("mushin: never an ally", JudgeVictim(d, ally) == Why::Ally);
    Victim blood = v;
    blood.bloodOption = 0;
    Check("mushin: the player's Blood option still rules", JudgeVictim(d, blood) == Why::BloodOff);
    Victim none = v;
    none.rows = 0;
    Check("mushin: no rows, no cut", JudgeVictim(d, none) == Why::NoRows);
    Victim plain = v;
    plain.mushin = false;
    plain.brute = true;
    Check("mushin: outside it a brute keeps his head", JudgeHead(d, plain, 5000, 0) == Why::Brute);

    // The aim.
    const MushinBody body = Standing();
    MushinAim a = AimMushin(d, At(body, 0.0f, 5.0f, 150.0f));
    Check("mushin: above the shoulders: the head", a.part == Part::Head);
    MushinBody neck = At(body, 0.0f, 5.0f, 140.0f);
    neck.struck = Part::Head;
    Check("mushin: the neck struck: the head", AimMushin(d, neck).part == Part::Head);
    a = AimMushin(d, At(body, -30.0f, 3.0f, 118.0f));
    Check("mushin: at the left elbow: the left arm",
          a.part == Part::Arm && a.side == Side::Left && a.armDistance < 10.0f);
    a = AimMushin(d, At(body, 33.0f, 0.0f, 100.0f));
    Check("mushin: by the right forearm: the right arm", a.part == Part::Arm && a.side == Side::Right);
    a = AimMushin(d, At(body, 0.0f, 12.0f, 110.0f));
    Check("mushin: the belly (24 cm from an arm): the head, the signature",
          a.part == Part::Head && std::strstr(a.why, "signature"));
    a = AimMushin(d, At(body, 5.0f, 5.0f, 60.0f));
    Check("mushin: the legs: the head", a.part == Part::Head);
    MushinBody noRow = At(body, -30.0f, 3.0f, 118.0f);
    noRow.armRow[0] = false;
    a = AimMushin(d, noRow);
    Check("mushin: near an arm with no row: the head", a.part == Part::Head &&
                                                          std::strstr(a.why, "no row"));
    a = AimMushin(Parse("parts head"), At(body, -30.0f, 3.0f, 118.0f));
    Check("mushin: arms not in `parts`: the head", a.part == Part::Head);
    a = AimMushin(Parse("parts arms"), At(body, 0.0f, 5.0f, 150.0f));
    Check("mushin: the head not in `parts`: an arm with a row", a.part == Part::Arm);
    MushinBody noArms = At(body, 0.0f, 5.0f, 150.0f);
    noArms.armRow[0] = noArms.armRow[1] = false;
    Check("mushin: neither: nothing", AimMushin(Parse("parts arms"), noArms).part == Part::None);
    Check("mushin: `parts legs`: nothing",
          AimMushin(Parse("parts legs"), At(body, 0.0f, 5.0f, 150.0f)).part == Part::None);
    // No arm joints read: the neck's height.
    MushinBody blind = At(MushinBody(), 0.0f, 0.0f, 140.0f);
    blind.struck = Part::Body;
    Check("mushin: no joints, 140 cm: the head", AimMushin(d, blind).part == Part::Head);
    blind = At(blind, 0.0f, 0.0f, 100.0f);
    Check("mushin: no joints, 100 cm: the head (signature)",
          AimMushin(d, blind).part == Part::Head && std::isnan(AimMushin(d, blind).armDistance));
    // Jin's own rig: the bone the blade met on an arm.
    MushinBody bone = At(body, 0.0f, 12.0f, 110.0f);
    bone.struck = Part::Arm;
    bone.struckSide = Side::Right;
    a = AimMushin(d, bone);
    Check("mushin: Jin's arm bone struck: that arm", a.part == Part::Arm && a.side == Side::Right);

    Check("mushin: an arm with no row falls back", MushinFallsBack(Why::NoRow));
    Check("mushin: full slots fall back", MushinFallsBack(Why::SlotsFull));
    Check("mushin: the Blood option does not", !MushinFallsBack(Why::BloodOff));
    Check("mushin: a fault does not", !MushinFallsBack(Why::Faulted));
    Check("mushin: the arm joints' names are Jin's (Appearance.h)",
          kArmJoints[0][0] == 0x00000002A3C30A8FULL && kArmJoints[0][1] == 0x105F6BA47A774F13ULL &&
              kArmJoints[0][2] == 0x0000010A9C5E9216ULL && kArmJoints[1][0] == 0x00000002C8FA0E35ULL &&
              kArmJoints[1][1] == 0x11463EC9E75CDC59ULL && kArmJoints[1][2] == 0x000001194B130294ULL);
}

int main(int argc, char** argv) {
    TestParse();
    TestGeometry();
    TestDecision();
    TestRows();
    TestFinisherCut();
    TestHead();
    TestOwnHead();
    TestDecap();
    TestMushin();
    TestPush();
    TestGamePieces();
    TestLocate();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        if (const char* env = std::getenv("TSUSHIMAVR_GAME_EXE")) exe = env;
    }
    if (exe.empty()) {
        exe = "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Ghost of Tsushima DIRECTOR'S "
              "CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("dismember_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
