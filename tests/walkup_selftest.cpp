// Offline checks for the walk-up interactions (src/game/Walkup.h): the btnk natives' byte check,
// the answers to the game's reads, the strike the script reads alone, the cut's direction, the
// text-id table, walkup.txt's words, bamboo repeat's pick, gate and reward guard; the interaction
// system's activity kind (Interaction.h PromptKind with the table); and the game's Collect prompt
// (its id in the table, `nocollect`, the shipped walkup.txt and its migration).
//
//   build\bin\walkup_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <string>

#include "core/ShippedDefaults.h"
#include "core/SwitchMigrate.h"
#include "game/Interaction.h"
#include "game/Walkup.h"

using namespace tsv::walkup;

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

void TestBtnks() {
    Check("btnks: strike A is BambooStrike1 (94)", BtnkOf(Strike::A) == 94 && BtnkOf(Strike::LB) == 98);
    Check("btnks: the exit is 99 (RT)", BtnkOf(Strike::Exit) == 99 && std::strcmp(PadName(Strike::Exit), "RT") == 0);
    Check("btnks: back from the btnk", StrikeOfBtnk(96) == Strike::Y && StrikeOfBtnk(93) == Strike::None &&
                                          StrikeOfBtnk(100) == Strike::None);
    Check("btnks: names", std::strcmp(BtnkName(97), "BambooStrike4") == 0 &&
                              std::strcmp(BtnkName(104), "OnsenChoice1") == 0);
}

void TestNatives() {
    // The native at +0xCF97E0 as it is in the exe: push rbx; sub rsp,20h; mov rbx,rdx; test r8b,2;
    // jne; mov dword [rdx+8],0; xorps xmm2,xmm2; mov edx,[rdx+4]; call +0x536970.
    const Native* n = nullptr;
    for (const Native& x : kNatives) {
        if (x.rva == 0xCF97E0) n = &x;
    }
    Check("natives: +0xCF97E0 listed", n != nullptr);
    if (!n) return;
    // 40534883ec20488bda41f6c002751ac74208000000000f57d28b5204e86fd183ff (build v1053.9.1110.1020)
    uint8_t code[0x24] = {0x40, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8B, 0xDA, 0x41, 0xF6, 0xC0,
                          0x02, 0x75, 0x1A, 0xC7, 0x42, 0x08, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x57,
                          0xD2, 0x8B, 0x52, 0x04, 0xE8, 0x6F, 0xD1, 0x83, 0xFF};
    const int32_t rel = static_cast<int32_t>(0x536970 - (0xCF97E0 + 0x1C + 5));
    int32_t inExe = 0;
    std::memcpy(&inExe, code + 0x1D, 4);
    Check("natives: the exe's rel32 is the callee's", inExe == rel);
    Check("natives: as in the exe", NativeMatches(*n, code));
    code[1] = 0x55;
    Check("natives: another head refused", !NativeMatches(*n, code));
    code[1] = 0x53;
    const int32_t other = rel + 0x10;
    std::memcpy(code + 0x1D, &other, 4);
    Check("natives: another callee refused", !NativeMatches(*n, code));
    bool distinct = true;
    for (int i = 0; i < kNativeCount; ++i) {
        for (int j = i + 1; j < kNativeCount; ++j) distinct = distinct && kNatives[i].rva != kNatives[j].rva;
    }
    Check("natives: each once", distinct && kNativeCount == 10);
}

void TestAnswers() {
    Answers a;
    Check("answers: nothing pressed: no", !a.Read(94, ReadKind::Pressed, false, 1000));
    Check("answers: another btnk refused", !a.Press(50, 1000) && !a.Press(106, 1000));
    Check("answers: press", a.Press(95, 1000) && a.Pending(95));
    Check("answers: down while held", a.Read(95, ReadKind::Down, false, 1010));
    Check("answers: not another btnk", !a.Read(94, ReadKind::Pressed, false, 1010));
    Check("answers: pressed, first read", a.Read(95, ReadKind::Pressed, false, 1012));
    Check("answers: pressed, same frame (peek)", a.Read(95, ReadKind::Pressed, false, 1020));
    Check("answers: pressed, a frame later: gone", !a.Read(95, ReadKind::Pressed, false, 1040));
    Check("answers: no release while down", !a.Read(95, ReadKind::Released, false, 1050));
    Check("answers: released once up", a.Read(95, ReadKind::Released, true, 1000 + kDownMs + 5));
    Check("answers: released cleared", !a.Read(95, ReadKind::Released, false, 1000 + kDownMs + 6));
    Check("answers: answered", a.Answered(95));
    int lapsed = -1;
    Check("answers: a read one is not lapsed", !a.Lapsed(1000 + kLapseMs + 1, &lapsed));
    Check("answers: done after its time", !a.Pending(95));

    Answers b;
    b.Press(96, 2000);
    Check("answers: a clearing read", b.Read(96, ReadKind::Pressed, true, 2005));
    Check("answers: cleared for the next read", !b.Read(96, ReadKind::Pressed, false, 2006));
    Check("answers: a new press after", b.Press(96, 3000) && b.Read(96, ReadKind::Pressed, true, 3001));

    Answers c;
    c.Press(99, 5000);
    Check("answers: no read in time: lapsed", !c.Lapsed(5000 + kLapseMs - 1, &lapsed) &&
                                                  c.Lapsed(5000 + kLapseMs, &lapsed) && lapsed == 99);
    Check("answers: lapsed is gone", !c.Pending(99) && !c.Answered(99));
}

void TestReads() {
    uint64_t last[kStrikes + 1] = {};
    Check("reads: never read: no session", !SessionOn(last, 10000));
    last[2] = 9800;
    Check("reads: one read: session", SessionOn(last, 10000));
    Check("reads: long ago: over", !SessionOn(last, 9800 + kSessionMs + 1));
    Check("reads: only Y read: Y expected", Expected(last, 10000) == Strike::Y);
    for (int i = 0; i < kStrikes; ++i) last[i] = 9990;
    Check("reads: all five read: none expected", Expected(last, 10000) == Strike::None);
    uint64_t exitOnly[kStrikes + 1] = {};
    exitOnly[kStrikes] = 9990;
    Check("reads: the exit alone: session, none expected",
          SessionOn(exitOnly, 10000) && Expected(exitOnly, 10000) == Strike::None);
    uint64_t race[kStrikes + 1] = {};
    race[0] = 10005;  // read on another thread after `now` was taken
    Check("reads: a read just after now counts", SessionOn(race, 10000) && Expected(race, 10000) == Strike::A);
}

void TestClassify() {
    // Looking down -z (OpenXR's forward): right is +x.
    const float down[3] = {0.0f, -0.5f, -0.05f};
    const float up[3] = {0.05f, 0.5f, 0.0f};
    const float lr[3] = {0.6f, -0.1f, 0.0f};
    const float rl[3] = {-0.6f, 0.1f, 0.0f};
    const float thrust[3] = {0.05f, 0.0f, -0.5f};
    Check("classify: down = A", Classify(down, 0.0f, -1.0f) == Strike::A);
    Check("classify: rising = B", Classify(up, 0.0f, -1.0f) == Strike::B);
    Check("classify: left to right = X", Classify(lr, 0.0f, -1.0f) == Strike::X);
    Check("classify: right to left = Y", Classify(rl, 0.0f, -1.0f) == Strike::Y);
    Check("classify: thrust = LB", Classify(thrust, 0.0f, -1.0f) == Strike::LB);
    // Turned to face +x: right is +z.
    const float lrTurned[3] = {0.0f, 0.0f, 0.6f};
    Check("classify: turned, left to right = X", Classify(lrTurned, 1.0f, 0.0f) == Strike::X);
    const float pull[3] = {0.0f, 0.0f, 0.5f};  // toward the body: not a thrust
    Check("classify: pulled back is not a thrust", Classify(pull, 0.0f, -1.0f) != Strike::LB);
    Check("classify: no forward known", Classify(down, 0.0f, 0.0f) == Strike::None);
}

void TestCuts() {
    CutDetector d;
    float hand[3] = {0.0f, 1.5f, -0.4f};
    uint64_t t = 1000;
    CutOut out = d.Update(t, hand, true, true, 0.0f, -1.0f);
    Check("cuts: still: nothing", out.strike == Strike::None);
    // A downward cut: 3 m/s for 200 ms (60 cm), then it stops.
    bool got = false;
    for (int i = 0; i < 20; ++i) {
        t += 10;
        hand[1] -= 0.03f;
        out = d.Update(t, hand, true, true, 0.0f, -1.0f);
        got = got || out.strike != Strike::None;
    }
    Check("cuts: nothing until it stops", !got);
    t += 10;
    out = d.Update(t, hand, true, true, 0.0f, -1.0f);
    Check("cuts: the downward cut, once", out.strike == Strike::A && out.speed > 2.5f && out.path > 0.5f);
    t += 10;
    out = d.Update(t, hand, true, true, 0.0f, -1.0f);
    Check("cuts: not twice", out.strike == Strike::None);
    // A flick under the path: no strike.
    t += 500;
    d.Update(t, hand, true, true, 0.0f, -1.0f);
    for (int i = 0; i < 3; ++i) {
        t += 10;
        hand[0] += 0.03f;
        d.Update(t, hand, true, true, 0.0f, -1.0f);
    }
    t += 10;
    out = d.Update(t, hand, true, true, 0.0f, -1.0f);
    Check("cuts: a short flick is not a cut", out.strike == Strike::None);
    // Not armed (no blade in the hand): nothing.
    CutDetector e;
    float h2[3] = {0.0f, 1.5f, 0.0f};
    bool any = false;
    for (int i = 0; i < 30; ++i) {
        h2[0] += i < 20 ? 0.03f : 0.0f;
        any = any || e.Update(2000 + i * 10, h2, true, false, 0.0f, -1.0f).strike != Strike::None;
    }
    Check("cuts: no blade, no cut", !any);
    Check("strike for: the expected one", StrikeFor(Strike::A, Strike::B, false) == Strike::B);
    Check("strike for: direction only", StrikeFor(Strike::A, Strike::B, true) == Strike::A);
    Check("strike for: nothing expected: the cut's way", StrikeFor(Strike::X, Strike::None, false) == Strike::X);
    Check("strike for: no cut", StrikeFor(Strike::None, Strike::B, false) == Strike::None);
}

void TestConfig() {
    const Config none = Parse(false, "");
    Check("config: defaults", none.on && none.probe && none.bamboo && !none.repeat && !none.pad &&
                                  none.table && none.activities && none.cut == kCutStart);
    const Config c = Parse(true, "bamboo repeat\nBAMBOO direction\npad\ncut 2.5\nnoactivities\n"
                                 "text bamboo 1712299B53680FFA\ntext Shrine 988d64cd572740b8\n"
                                 "text nosuchrow 1234\ntext chest zz\n");
    Check("config: words", c.repeat && c.directionOnly && c.pad && c.cut == 2.5f && !c.activities);
    Check("config: text ids", c.ids == 2 && c.id[0] == 0x1712299B53680FFAull &&
                                  kRows[c.idRow[0]].act == Act::Start &&
                                  std::strcmp(kRows[c.idRow[1]].key, "shrine") == 0);
    Check("config: a cut out of range kept", Parse(true, "cut 9").cut == kCutStart);
    Check("config: off", !Parse(true, "off").on);
    Check("config: noprobe notable nobamboo", [] {
        const Config x = Parse(true, "noprobe notable nobamboo");
        return !x.probe && !x.table && !x.bamboo;
    }());
    Check("config: equality", none == Parse(true, "probe") && none != c);
    Check("config: row of an id", RowOf(c, 0x988D64CD572740B8ull) == RowByKey("shrine") &&
                                      RowOf(c, 0x5F40513EECEED428ull) == -1 && RowOf(c, 0) == -1);
    Config off = c;
    off.table = false;
    Check("config: notable: no row", RowOf(off, 0x988D64CD572740B8ull) == -1);
    Check("config: gestures of a row", GesturesFor(c, 0x988D64CD572740B8ull) == (kPray | kGrab));
    Check("config: gestures of an unknown prompt: all", GesturesFor(c, 0x42) == kAllGestures);
    char text[900];
    Describe(c, text, sizeof(text));
    Check("config: described", std::strstr(text, "BAMBOO REPEAT") != nullptr);
    bool keys = true;
    for (int i = 0; i < kRowCount; ++i) keys = keys && RowByKey(kRows[i].key) == i;
    Check("table: every key finds its row", keys);
    bool start = true;
    for (const char* k : {"bamboo", "shrine", "inari", "fox", "onsen", "haiku", "pillar", "lighthouse"}) {
        start = start && kRows[RowByKey(k)].act == Act::Start;
    }
    Check("table: the activities start", start);
    bool take = true;
    for (const char* k : {"collect", "chest", "body", "supplies", "record", "artifact", "banner", "cricket"}) {
        take = take && kRows[RowByKey(k)].act == Act::Take;
    }
    Check("table: loot and collectibles are taken", take);
    Check("table: talk and vendors never walk-up",
          kRows[RowByKey("talk")].act == Act::Talk && kRows[RowByKey("vendor")].act == Act::Talk);
}

void TestPromptKind() {
    namespace ia = tsv::interaction;
    const tsv::autotraverse::Config words;
    const ia::Config ic;
    const Config table = Parse(true, "text bamboo 1712299B53680FFA\ntext chest 7C5298E987FDEBEB\n"
                                     "text talk DD753B1A68B7EB62\n");
    tsv::autotraverse::Facts f;
    f.text = 0x1712299B53680FFAull;
    Check("kind: a bamboo stand is an activity", ia::PromptKind(words, f, ic, &table) == ia::Kind::Activity);
    f.text = 0x7C5298E987FDEBEBull;
    Check("kind: a chest is loot", ia::PromptKind(words, f, ic, &table) == ia::Kind::Loot);
    f.text = 0xDD753B1A68B7EB62ull;
    Check("kind: a talk row is a talk", ia::PromptKind(words, f, ic, &table) == ia::Kind::Talk);
    f.text = 0x1712299B53680FFAull;
    Check("kind: without the table: the game's prompt", ia::PromptKind(words, f, ic) == ia::Kind::Prompt);
    f.text = 0x5F40513EECEED428ull;
    Check("kind: an id no row names: the game's prompt", ia::PromptKind(words, f, ic, &table) == ia::Kind::Prompt);
    const ia::Rules& r = ic[ia::Kind::Activity];
    Check("kind: an activity walks up, by the game's call, standing facing it",
          r.on && r.autoOn && r.via == ia::Via::Call && r.face > 0.0f && r.dwell > 0.0f &&
              r.radius <= 200.0f);
    ia::Kind k;
    Check("kind: `activity` in auto_interact.txt", ia::KindByKey("activity", &k) && k == ia::Kind::Activity);
}

// The game's "Collect" prompt (2026-12-16, the owner at a reward in the headset: "it says 'Collect'
// -- this should be an auto-walk interaction"). Its id is the one he stood at, 14:34:50 to
// 14:36:06 (tsushimavr.1.log): known in the table itself, so every walkup.txt has it.
void TestCollect() {
    namespace ia = tsv::interaction;
    namespace mg = tsv::migrate;
    const int row = RowByKey("collect");
    Check("collect: a row of the table, taken by walking up",
          row >= 0 && kRows[row].act == Act::Take && kRows[row].text == kCollectText &&
              kCollectText == 0x988D64CD572740B8ull);
    int known = 0;
    for (const Row& r : kRows) known += r.text != 0 ? 1 : 0;
    Check("collect: the known rows: it and the bamboo stand", known == 2);
    const Config none = Parse(false, "");
    Check("collect: known with no walkup.txt", RowOf(none, kCollectText) == row);
    const Config owner = Parse(true, "probe\ntext haiku 211376D1A70D0282\nbamboo repeat\n");
    Check("collect: known with the owner's own walkup.txt (no collect line in it)",
          RowOf(owner, kCollectText) == row && RowOf(owner, 0x211376D1A70D0282ull) == RowByKey("haiku"));
    Check("collect: the hands' gesture is a grab", GesturesFor(none, kCollectText) == kGrab);
    Check("collect: notable or off: no row (the game's prompt, by the trigger)",
          RowOf(Parse(true, "notable"), kCollectText) == -1 &&
              RowOf(Parse(true, "off"), kCollectText) == -1);
    Check("collect: the file's own row for the id comes first",
          RowOf(Parse(true, "text chest 988D64CD572740B8"), kCollectText) == RowByKey("chest"));
    Check("collect: the ids no bout named stay the game's prompt",
          RowOf(none, 0x11B9A577026F1446ull) == -1 && RowOf(none, 0xBA786A1BEF97A24Aull) == -1 &&
              RowOf(none, 0x1712299B53680FFAull) == -1);

    // walkup.txt `nocollect` / `collect`.
    Check("collect: on with no file and with the old default", none.collect && Parse(true, "probe\n").collect);
    const Config no = Parse(true, "probe nocollect");
    Check("collect: nocollect", !no.collect && no != none && Parse(true, "nocollect collect").collect);
    const Config line = Parse(true, "nocollect\ntext collect 1234\n");
    Check("collect: `text collect <id>` is an id line, not the word",
          !line.collect && line.ids == 1 && line.id[0] == 0x1234ull && line.idRow[0] == row);
    char text[900];
    Describe(no, text, sizeof(text));
    Check("collect: described when not walked up", std::strstr(text, "loot by walking up no (`nocollect`)") != nullptr);
    Describe(none, text, sizeof(text));
    Check("collect: described: 2 rows known, walked up",
          std::strstr(text, "2 row(s) known") != nullptr &&
              std::strstr(text, "loot by walking up yes") != nullptr);

    // A Collect prompt as every live one reads (container 0, icon -1, the class unread) is loot.
    const tsv::autotraverse::Config words;
    const ia::Config ic;
    tsv::autotraverse::Facts f;
    f.text = kCollectText;
    Check("collect: the prompt is loot (pick up)", ia::PromptKind(words, f, ic, &none) == ia::Kind::Loot);
    Check("collect: with the owner's file too", ia::PromptKind(words, f, ic, &owner) == ia::Kind::Loot);
    Check("collect: without the table: the game's prompt (trigger only)",
          ia::PromptKind(words, f, ic) == ia::Kind::Prompt);
    Check("collect: loot walks up (and the trigger still takes it)",
          ic[ia::Kind::Loot].autoOn && ic[ia::Kind::Loot].trigger && !ic[ia::Kind::Prompt].autoOn);

    // The shipped walkup.txt, and a player's old default brought up to it.
    std::string shippedText;
    bool shipped = false;
    for (const tsv::shipped::Default& d : tsv::shipped::All()) {
        if (std::wcscmp(d.file, L"walkup.txt") == 0) {
            shipped = true;
            shippedText = d.text;
        }
    }
    const Config s = Parse(true, shippedText);
    Check("collect: shipped walkup.txt: the probe and the Collect id",
          shipped && s.on && s.probe && s.collect && s.ids == 1 && s.id[0] == kCollectText &&
              s.idRow[0] == row && !s.repeat && s.table && s.activities);
    const std::vector<std::string> past = mg::PastTexts("walkup.txt");
    const mg::Result old = mg::Decide("probe\n", shippedText, past);
    Check("collect: a player's old default walkup.txt is replaced by today's",
          old.outcome == mg::Outcome::Replaced && old.text == shippedText);
    Check("collect: today's walkup.txt is in the history (current)",
          mg::Decide(shippedText, shippedText, past).outcome == mg::Outcome::Current);
    Check("collect: the owner's own walkup.txt is left alone",
          mg::Decide("probe\ntext haiku 211376D1A70D0282\nbamboo repeat\n", shippedText, past).outcome ==
              mg::Outcome::Custom);
}

void TestRepeat() {
    Stand s[3];
    s[0].kind = kBambooKind;
    s[0].placed = true;
    s[0].pos[0] = 1000.0f;
    s[0].pos[1] = 0.0f;
    s[0].state[0] = kRawComplete;
    s[1].kind = 10;  // a haiku spot, complete
    s[1].placed = true;
    s[1].state[0] = kRawComplete;
    s[2].kind = kBambooKind;  // not complete
    s[2].placed = true;
    s[2].pos[0] = 200.0f;
    s[2].state[0] = 2;
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    Pick p = PickRepeat(s, 3, jin);
    Check("repeat: the completed bamboo stand", p.index == 0 && p.slot == 0 && p.distance == 1000.0f);
    const float far[3] = {-2000.0f, 0.0f, 0.0f};
    Check("repeat: too far: none", PickRepeat(s, 3, far).index == -1);
    s[0].state[0] = 2;
    s[0].state[1] = kRawComplete;
    p = PickRepeat(s, 3, jin);
    Check("repeat: its complete slot", p.index == 0 && p.slot == 1);
    RepeatGate g;
    Check("repeat: the gate is open at first", g.Allows(s[0].pos, jin));
    g.Asked(s[0].pos);
    Check("repeat: once per approach", !g.Allows(s[0].pos, jin));
    Check("repeat: another stand is free", g.Allows(s[2].pos, jin));
    const float away[3] = {1000.0f + kRepeatAway, 0.0f, 0.0f};
    g.Watch(away);
    Check("repeat: open again after walking away", g.Allows(s[0].pos, jin));
    Check("repeat: the guard writes only a rise", GuardWrites(1.0f, 2.0f) && !GuardWrites(2.0f, 2.0f) &&
                                                     !GuardWrites(2.0f, 1.0f));
}

void TestRealCut() {
    // The tilt: level, straight down, 45 degrees.
    const float level[3] = {0.5f, 0.0f, 0.0f}, down[3] = {0.0f, -0.6f, 0.0f}, diag[3] = {0.4f, -0.4f, 0.0f};
    Check("real cut: tilt level 0", std::fabs(CutTilt(level)) < 0.5f);
    Check("real cut: tilt straight down 90", std::fabs(CutTilt(down) - 90.0f) < 0.5f);
    Check("real cut: tilt diagonal 45", std::fabs(CutTilt(diag) - 45.0f) < 0.5f);
    // The verdicts.
    CutOut c;
    c.strike = Strike::X;
    c.speed = 3.8f;  // the 12:02:02 log's cut
    c.path = 0.21f;
    Check("real cut: 3.8 m/s across is clean", JudgeCut(c, kBambooSpeed) == CutVerdict::Clean);
    c.speed = 2.0f;
    Check("real cut: 2.0 m/s is too slow", JudgeCut(c, kBambooSpeed) == CutVerdict::TooSlow);
    c.speed = 5.0f;
    c.strike = Strike::LB;
    Check("real cut: a thrust is no cut", JudgeCut(c, kBambooSpeed) == CutVerdict::Thrust);
    CutOut s;
    s.tooShort = true;
    s.speed = 3.0f;
    Check("real cut: a fast flick is too short", JudgeCut(s, kBambooSpeed) == CutVerdict::TooShort);
    s.speed = 2.0f;
    Check("real cut: a slow flick is nothing", JudgeCut(s, kBambooSpeed) == CutVerdict::None);
    Check("real cut: no cut", JudgeCut(CutOut{}, kBambooSpeed) == CutVerdict::None);
    // The detector gives the short flick and the cut's ends.
    CutDetector d;
    float hand[3] = {0.0f, 1.0f, -0.4f};
    uint64_t t = 1000;
    d.Update(t, hand, true, true, 0.0f, -1.0f);
    bool flick = false;
    for (int i = 0; i < 4; ++i) {
        t += 10;
        hand[0] += i < 3 ? 0.03f : 0.0f;
        flick = flick || d.Update(t, hand, true, true, 0.0f, -1.0f).tooShort;
    }
    Check("real cut: the detector says a flick was short", flick);
    t += 500;
    d.Update(t, hand, true, true, 0.0f, -1.0f);
    CutOut out;
    for (int i = 0; i < 22 && out.strike == Strike::None; ++i) {
        t += 10;
        if (i < 20) {
            hand[0] += 0.03f;
            hand[1] -= 0.03f;
        }
        out = d.Update(t, hand, true, true, 0.0f, -1.0f);
    }
    Check("real cut: a diagonal cut ends with its ends", out.strike != Strike::None && !out.tooShort &&
                                                          out.from[1] > out.to[1] + 0.5f);

    // The sheathe gate: the 11:50:30 start (the sword out before, read as stored 168 ms in) does
    // not leave; a sheathe after the katana was seen drawn does.
    SheatheGate g;
    g.Begin(10000);
    Check("sheathe: the start's 'stored' is no exit", !g.Update(10168, true, false, true));
    Check("sheathe: not known is nothing", !g.Update(12000, false, false, true));
    Check("sheathe: sheathed at the start, still sheathed: no exit", !g.Update(12100, true, false, true));
    Check("sheathe: drawn during it", !g.Update(12500, true, true, false) && g.Drawn());
    Check("sheathe: then put away: exit, once", g.Update(13000, true, false, true) &&
                                                   !g.Update(13010, true, false, true));
    SheatheGate early;
    early.Begin(0);
    early.Update(100, true, true, false);  // drawn in the grace
    Check("sheathe: drawn only in the grace is not seen", !early.Update(1600, true, false, true));

    // The run: three clean cuts, the exit, then Complete when the reads stop.
    BambooRun r;
    RunStep st = r.Update(0, true, false, false, 3);
    Check("run: began", st.began && !st.exit && r.Now() == BambooRun::State::Playing);
    r.Update(100, true, true, false, 3);
    st = r.Update(200, true, true, false, 3);
    Check("run: two cuts, still playing", !st.exit && r.Cuts() == 2);
    st = r.Update(300, true, true, false, 3);
    Check("run: the third cut: the exit", st.exit && st.done && !st.complete);
    st = r.Update(400, true, true, false, 3);
    Check("run: no second exit", !st.exit && !st.complete);
    st = r.Update(1900, false, false, false, 3);
    Check("run: the reads stop: Complete, ended", st.complete && st.ended && r.Now() == BambooRun::State::Idle);
    st = r.Update(2000, false, false, false, 3);
    Check("run: nothing after", !st.complete && !st.ended && !st.began);
    // The exit unread: Complete after kExitWaitMs while the reads go on.
    BambooRun u;
    u.Update(0, true, false, false, 1);
    st = u.Update(10, true, true, false, 1);
    Check("run: one cut needed", st.exit && st.done);
    Check("run: still read: wait", !u.Update(10 + kExitWaitMs - 1, true, false, false, 1).complete);
    Check("run: still read after the wait: Complete", u.Update(10 + kExitWaitMs, true, false, false, 1).complete);
    // Left by a sheathe: the exit, never Complete.
    BambooRun l;
    l.Update(0, true, false, false, 3);
    l.Update(10, true, true, false, 3);
    st = l.Update(20, true, false, true, 3);
    Check("run: a sheathe leaves", st.exit && st.left && !st.done);
    st = l.Update(2000, false, false, false, 3);
    Check("run: left: no Complete", st.ended && !st.complete);
    // A new strike starts afresh.
    st = l.Update(5000, true, false, false, 3);
    Check("run: a new strike", st.began && l.Cuts() == 0);

    // The stand to complete.
    Stand stands[2];
    stands[0].kind = kBambooKind;
    stands[0].placed = true;
    stands[0].pos[0] = 300.0f;
    stands[0].state[0] = kRawComplete;
    stands[0].state[1] = 3;  // Active
    stands[1].kind = kBambooKind;
    stands[1].placed = true;
    stands[1].pos[0] = 3000.0f;
    stands[1].state[0] = 2;
    const float jin[3] = {0.0f, 0.0f, 0.0f};
    Pick p = PickComplete(stands, 2, jin);
    Check("complete: the near stand's Active slot", p.index == 0 && p.slot == 1);
    stands[0].state[1] = kRawComplete;
    Check("complete: complete already, the far one too far: none", PickComplete(stands, 2, jin).index == -1);

    // The words.
    const Config dflt = Parse(false, "");
    Check("real cut: defaults", dflt.bambooSpeed == kBambooSpeed && dflt.bambooCuts == kBambooCuts &&
                                     !dflt.strikes && dflt.complete);
    const Config w = Parse(true, "bamboo_speed 3.2\nbamboo_cuts=1\nbamboo strikes\nbamboo nocomplete\n");
    Check("real cut: words", w.bambooSpeed == 3.2f && w.bambooCuts == 1 && w.strikes && !w.complete);
    const Config bad = Parse(true, "bamboo_speed 20 bamboo_cuts 0 bamboo_cuts 2.5 bamboo_speed x");
    Check("real cut: out of range kept", bad.bambooSpeed == kBambooSpeed && bad.bambooCuts == kBambooCuts);
    Check("real cut: config differs", dflt != w);
    char text[900];
    Describe(w, text, sizeof(text));
    Check("real cut: described", std::strstr(text, "3.2 m/s") != nullptr &&
                                     std::strstr(text, "nocomplete") != nullptr);
}

BladeMeet Swing(uint32_t swing, float speed, float mx = 1.0f, float mz = -0.5f) {
    BladeMeet m;
    m.swing = swing;
    m.whole = true;
    m.speed = speed;
    m.move[0] = mx;
    m.move[2] = mz;
    m.blade[1] = 1.0f;
    return m;
}

constexpr float kFour = 4.0f;  // m/s

void TestBlade() {
    Check("blade: fast across the stalk: clean", JudgeBlade(Swing(1, 3333.0f), kFour) == BladeVerdict::Clean);
    Check("blade: 308 cm/s (bout 368's second swing): too slow",
          JudgeBlade(Swing(1, 308.0f), kFour) == BladeVerdict::TooSlow);
    Check("blade: at the least speed", JudgeBlade(Swing(1, 400.0f), kFour) == BladeVerdict::Clean);
    Check("blade: not finite: nothing", JudgeBlade(Swing(1, NAN), kFour) == BladeVerdict::None);
    BladeMeet m = Swing(1, 1500.0f);
    m.whole = false;
    Check("blade: a flick", JudgeBlade(m, kFour) == BladeVerdict::NotThrough);
    m = Swing(1, 1500.0f);
    m.thrust = true;
    Check("blade: a thrust", JudgeBlade(m, kFour) == BladeVerdict::Thrust);
    Check("blade: straight down the stalk", JudgeBlade(Swing(1, 1500.0f, 0.1f, -1.0f), kFour) == BladeVerdict::Along);
    Check("blade: a 45 deg cut", JudgeBlade(Swing(1, 1500.0f, 1.0f, -1.0f), kFour) == BladeVerdict::Clean);
    m = Swing(1, 1500.0f);
    m.blade[1] = 0.1f;
    m.blade[2] = 1.0f;
    Check("blade: the blade along the stalk", JudgeBlade(m, kFour) == BladeVerdict::Along);
    Check("blade: every miss has the player's line", MissText(BladeVerdict::TooSlow)[0] && MissText(BladeVerdict::NotThrough)[0] &&
                                                         MissText(BladeVerdict::Thrust)[0] && MissText(BladeVerdict::Along)[0] &&
                                                         !MissText(BladeVerdict::Clean)[0]);

    // One verdict a swing, whatever it goes through.
    SwingCuts s;
    BladeCut c;
    Check("swings: nothing yet", !s.Take(1000, &c));
    s.Meet(Swing(5, 3333.0f), 4.0f, 1000);
    s.Meet(Swing(5, 3300.0f), 4.0f, 1000);
    s.Meet(Swing(5, 3200.0f), 4.0f, 1010);
    Check("swings: three stalks, one cut, at once", s.Take(1010, &c) && c.verdict == BladeVerdict::Clean && !s.Take(1010, &c));
    Check("swings: and no more of it", !s.Take(2000, &c));
    // A slow touch waits; the same swing's clean contact makes it a cut.
    s.Meet(Swing(6, 300.0f), 4.0f, 3000);
    Check("swings: a slow touch waits", !s.Take(3100, &c));
    s.Meet(Swing(6, 900.0f), 4.0f, 3120);
    Check("swings: then clean", s.Take(3120, &c) && c.verdict == BladeVerdict::Clean && c.meet.speed == 900.0f);
    Check("swings: no miss after it", !s.Take(4000, &c));
    // A slow swing is one miss, its fastest contact's.
    s.Meet(Swing(7, 300.0f), 4.0f, 5000);
    s.Meet(Swing(7, 350.0f), 4.0f, 5030);
    s.Meet(Swing(7, 280.0f), 4.0f, 5060);
    Check("swings: a miss after the wait", !s.Take(5300, &c) && s.Take(5310, &c) && c.verdict == BladeVerdict::TooSlow &&
                                               c.meet.speed == 350.0f);
    s.Meet(Swing(7, 300.0f), 4.0f, 5400);
    Check("swings: one miss a swing", !s.Take(6000, &c));
    s.Meet(Swing(7, 800.0f), 4.0f, 6010);
    Check("swings: a miss may still become a cut", s.Take(6010, &c) && c.verdict == BladeVerdict::Clean);
    // The next swing closes the last one's miss.
    s.Meet(Swing(8, 300.0f), 4.0f, 7000);
    s.Meet(Swing(9, 2000.0f), 4.0f, 7050);
    Check("swings: the miss first, then the cut", s.Take(7050, &c) && c.verdict == BladeVerdict::TooSlow &&
                                                      s.Take(7050, &c) && c.verdict == BladeVerdict::Clean);
    // Back and forth without resting: the swing path's number goes on.
    s.Meet(Swing(9, 2000.0f, 1.0f), 4.0f, 7200);
    Check("swings: the same way again is the same cut", !s.Take(7900, &c));
    s.Meet(Swing(9, 2000.0f, -1.0f), 4.0f, 7200);
    Check("swings: back too soon: the same", !s.Take(7900, &c));
    s.Meet(Swing(9, 2000.0f, -1.0f), 4.0f, 7400);
    Check("swings: back the other way: a new cut", s.Take(7400, &c) && c.verdict == BladeVerdict::Clean);
}

StandIn At(bool offered = true) {
    StandIn in;
    in.offered = offered;
    in.need = 3;
    return in;
}

void TestStand() {
    StandRun r;
    StandIn in = At();
    Check("stand: passing by begins nothing", !r.Update(1000, in).began);
    in.facing = true;
    Check("stand: facing it, not yet", !r.Update(1100, in).began);
    Check("stand: facing it 0.3 s begins", !r.Update(1300, in).began && r.Update(1400, in).began);
    in.cut = true;
    StandOut o = r.Update(2000, in);
    Check("stand: one", o.counted && !o.done && r.Cuts() == 1);
    o = r.Update(2500, in);
    Check("stand: two", o.counted && !o.done && r.Cuts() == 2);
    o = r.Update(3000, in);
    Check("stand: three: done, once", o.counted && o.done && r.Now() == StandRun::State::Done);
    o = r.Update(3100, in);
    Check("stand: nothing after it", !o.counted && !o.done && !o.began);
    in = At(false);  // complete
    o = r.Update(60000, in);
    Check("stand: complete: never again by itself", !o.again && r.Now() == StandRun::State::Done);
    in.away = true;
    r.Update(61000, in);
    Check("stand: walked off: idle", r.Now() == StandRun::State::Idle);

    // The trigger; a cut with no beginning; not offered.
    StandRun t;
    in = At();
    in.trigger = true;
    Check("stand: the trigger begins it at once", t.Update(1000, in).began);
    StandRun u;
    in = At();
    in.cut = true;
    o = u.Update(1000, in);
    Check("stand: the first cut begins it and counts", o.began && o.counted && u.Cuts() == 1);
    StandRun v;
    in.offered = false;
    Check("stand: not offered: nothing", !v.Update(1000, in).began && v.Cuts() == 0);

    // Leaving: each way, and what begins it again.
    for (int way = 0; way < 3; ++way) {
        StandRun l;
        in = At();
        in.facing = true;
        l.Update(1000, in);
        l.Update(1300, in);
        Check("stand: open", l.Now() == StandRun::State::Open);
        (way == 0 ? in.sheathed : way == 1 ? in.button : in.away) = true;
        o = l.Update(2000, in);
        Check("stand: left", o.ended == (way == 0 ? StandEnd::Sheathed : way == 1 ? StandEnd::Button : StandEnd::Away) &&
                                 l.Now() == StandRun::State::Idle);
        in = At();
        in.facing = true;
        const bool soon = l.Update(2100, in).began;
        const bool again = l.Update(9000, in).began || soon;
        Check("stand: standing there begins it again only after walking off", again == (way == 2));
        if (way == 2) continue;
        in.cut = true;
        Check("stand: a cut does", l.Update(9100, in).began);
    }
    StandRun i;
    in = At();
    in.trigger = true;
    i.Update(1000, in);
    in.trigger = false;
    Check("stand: kept while it is looked at", i.Update(60000, in).ended == StandEnd::None);
    Check("stand: 60 s without a cut", i.Update(61000, in).ended == StandEnd::Idle);

    // The completion fails, or does not take.
    StandRun f;
    in = At();
    in.cut = true;
    in.need = 1;
    Check("stand: one is enough when asked", f.Update(1000, in).done);
    f.Failed();
    Check("stand: failed: cut it again", f.Update(1100, in).done);
    in.cut = false;
    Check("stand: still offered 45 s later: again", !f.Update(40000, in).again && f.Update(46200, in).again);
}

void TestLeaver() {
    GameLeaver l;
    Check("leaver: no minigame", l.Update(1000, false) == 0 && !l.On());
    Check("leaver: 0.2 s in", l.Update(2000, true) == 0 && l.Update(2100, true) == 0 && l.Update(2200, true) == 1);
    Check("leaver: not each frame", l.Update(2210, true) == 0);
    Check("leaver: again while it runs", l.Update(3000, true) == 2 && l.Update(3800, true) == 3 && l.Tries() == 3);
    Check("leaver: over", l.Update(4000, false) == 0 && l.Tries() == 0);
    Check("leaver: the next one afresh", l.Update(5000, true) == 0 && l.Update(5200, true) == 1);
}

void TestOwnStand() {
    const Config c = Parse(false, "");
    Check("own: the default", OwnStand(c) && !c.game && c.one == kOneStalk && c.step == kStalkStep);
    Check("own: the stand's id is known", RowOf(c, kBambooText) == RowByKey("bamboo"));
    Check("own: its prompt is not the game's", OwnStandPrompt(c, 0x559A67D85125C073ull) && !OwnStandPrompt(c, kCollectText) &&
                                                   !OwnStandPrompt(c, 0));
    Check("own: an id from the file too", OwnStandPrompt(Parse(true, "text bamboo 1234"), 0x1234));
    Check("own: without the table", OwnStandPrompt(Parse(true, "notable"), kBambooText));
    const Config g = Parse(true, "bamboo game\nbamboo_one 6 bamboo_step 3");
    Check("own: `bamboo game` (dev) gives the minigame back", g.game && !OwnStand(g) && !OwnStandPrompt(g, kBambooText) &&
                                                                  g.one == 6.0f && g.step == 3.0f && g != c);
    Check("own: off, nobamboo", !OwnStand(Parse(true, "off")) && !OwnStand(Parse(true, "nobamboo")));
    Check("own: the owner's file", OwnStand(Parse(true, "probe\ntext haiku 211376D1A70D0282\ntext collect 988D64CD572740B8\nbamboo repeat\n")));
    Check("own: out of range kept", Parse(true, "bamboo_one 60 bamboo_one 1").one == kOneStalk && Parse(true, "bamboo_step -1").step == kStalkStep);
    Check("own: no hand gesture takes it", GesturesFor(c, kBambooText) == 0);
    char text[1100];
    Describe(c, text, sizeof(text));
    Check("own: described whole", std::strstr(text, "in normal play") != nullptr && std::strstr(text, "probe yes") != nullptr);
}

}  // namespace

// One clean cut, faster for more stalks (the owner, 2026-12-17).
void TestOneCut() {
    Check("one cut: 8, 16 and 24 m/s for one, three and five",
          SpeedFor(1, kOneStalk, kStalkStep) == 8.0f && SpeedFor(3, kOneStalk, kStalkStep) == 16.0f &&
              SpeedFor(5, kOneStalk, kStalkStep) == 24.0f && SpeedFor(9, kOneStalk, kStalkStep) == 24.0f &&
              SpeedFor(0, kOneStalk, kStalkStep) == 8.0f);
    Check("one cut: how many a speed goes through",
          StalksThrough(7.9f, kOneStalk, kStalkStep) == 0 && StalksThrough(8.0f, kOneStalk, kStalkStep) == 1 &&
              StalksThrough(15.0f, kOneStalk, kStalkStep) == 2 && StalksThrough(33.0f, kOneStalk, kStalkStep) == 5 &&
              StalksThrough(NAN, kOneStalk, kStalkStep) == 0);
    StandRun r;
    StandIn in;
    in.offered = in.cut = true;
    in.need = 1;
    const StandOut o = r.Update(1000, in);
    Check("one cut: the first clean cut begins it and completes it", o.began && o.counted && o.done);
}

// The stalks cut on the blade's plane (BambooCut.h).
void TestFall() {
    using namespace tsv::bamboocut;
    const Config d = Parse(true, "");
    Check("fall: on by default", d.fall.on && d.fall == Fall{});
    const Config w = Parse(true, "bamboo nofall bamboo_push 0.2\nbamboo_gone=5 bamboo_tilt 0 bamboo_follow 3 bamboo_spin x bamboo repeat");
    Check("fall: its words", !w.fall.on && w.fall.push == 0.2f && w.fall.gone == 5.0f && w.fall.tilt == 0.0f && w != d);
    Check("fall: out of range or no number: as before, and the next word read",
          w.fall.follow == 1.0f && w.fall.spin == Fall{}.spin && w.repeat);
    Check("fall: the seven stalks' slopes, and another's", SlopeOf(0x89D47E1669413BA0ull) == 1.118f && SlopeOf(1) == kSlopeUsual);

    // A leaning stalk, its foot 40 cm under the game's cut, met from the side by a slanting blade.
    Frame f;
    const float lean[3] = {0.1f, -0.05f, 1.0f};
    for (int k = 0; k < 3; ++k) f.z[k] = lean[k];
    Unit(f.z);
    const float east[3] = {1.0f, 0.0f, 0.0f};
    Cross(f.z, east, f.y);
    Unit(f.y);
    Cross(f.y, f.z, f.x);
    f.at[0] = 1000.0f;
    f.at[1] = -2000.0f;
    f.at[2] = 190.0f;
    Shape s;
    s.low = -40.0f;
    s.high = 56.0f;
    s.slope = 0.683f;
    Blade b;
    b.at[0] = 1004.0f;
    b.at[1] = -2003.0f;
    b.at[2] = 205.0f;
    b.move[0] = 20.0f;
    b.move[1] = 5.0f;
    b.move[2] = -6.0f;
    b.edge[1] = 70.0f;
    b.edge[2] = 15.0f;
    b.speed = 2500.0f;
    Cut c = Plan(f, s, b, Fall{}, 0);
    float n[3], rows[16];
    Cross(b.edge, b.move, n);
    Unit(n);
    StumpRows(c, rows);
    float off = 0.0f, sunk = 0.0f;
    for (int i = 0; i < 12; ++i) {
        const float a = 0.5236f * static_cast<float>(i), x = 5.0f * std::cos(a), y = 5.0f * std::sin(a);
        const float face[3] = {x, y, -s.slope * y}, foot[3] = {x, y, s.low};
        float to[3], down = 0.0f;
        for (int k = 0; k < 3; ++k) {
            to[k] = face[0] * rows[k] + face[1] * rows[4 + k] + face[2] * rows[8 + k] + rows[12 + k] - b.at[k];
            down += (foot[0] * rows[k] + foot[1] * rows[4 + k] + foot[2] * rows[8 + k] + rows[12 + k] - f.at[k]) * f.z[k];
        }
        off = std::fmax(off, std::fabs(Dot(n, to)));
        sunk = std::fmax(sunk, down - s.low);
    }
    Check("fall: the stump's face lies on the blade's plane", c.ok && off < 0.05f);
    Check("fall: its foot is never half a cm above the peg", sunk < 0.5f);
    Check("fall: the cut is on the stalk's axis, at the blade's height", std::fabs(c.height - c.wanted) < 0.01f && c.height > 45.0f && c.height < 65.0f);
    Check("fall: the top is what is left", std::fabs(c.top * s.high - (s.high - s.low - c.height)) < 0.01f);
    Check("fall: its frame is a frame", std::fabs(Dot(c.frame.x, c.frame.y)) < 1e-4f && std::fabs(Dot(c.frame.y, c.frame.z)) < 1e-4f);
    const float level = std::hypot(c.velocity[0], c.velocity[1]);
    Check("fall: the top goes with the swing, as hard as it was", std::fabs(level - 200.0f) < 0.1f && c.velocity[0] > 190.0f && c.velocity[2] == 60.0f);
    float tip[3];
    Cross(c.spin, f.z, tip);
    Check("fall: and tips over that way", tip[0] > 2.0f);

    Fall own;
    own.follow = own.tilt = 0.0f;
    c = Plan(f, s, b, own, 1);
    Check("fall: follow 0, tilt 0: the game's own cut, turned", c.ok && c.stump == 1.0f && c.top == 1.0f && c.shear == 0.0f && c.slope == s.slope);
    b.at[2] = 400.0f;  // over the stalk's top
    c = Plan(f, s, b, Fall{}, 0);
    Check("fall: kept on the stalk", c.ok && std::fabs(c.height - (96.0f - kTopLeast)) < 0.01f && c.wanted > 200.0f);
    b.at[2] = 0.0f;
    c = Plan(f, s, b, Fall{}, 0);
    Check("fall: and above its foot", c.ok && std::fabs(c.height - kStumpLeast) < 0.01f);
    b.speed = 9000.0f;
    c = Plan(f, s, b, Fall{}, 0);
    Check("fall: the push has a most", std::fabs(std::hypot(c.velocity[0], c.velocity[1]) - 220.0f) < 0.1f);
    for (int k = 0; k < 3; ++k) b.edge[k] = b.move[k];
    Check("fall: no plane: the game's own cut", !Plan(f, s, b, Fall{}, 0).ok && Plan(f, s, b, Fall{}, 0).why[0]);
    Check("fall: no stalk's shape", !Plan(f, Shape{}, b, Fall{}, 0).ok);

    FrameRows(f, rows);
    Frame back;
    Check("fall: the game's matrix read", FrameOf(rows, &back) && std::fabs(back.at[1] - f.at[1]) < 1e-3f);
    for (int k = 8; k < 11; ++k) rows[k] *= 2.0f;
    Check("fall: a scaled one is not", !FrameOf(rows, &back));
    char text[600];
    DescribeFall(Fall{}, text, sizeof(text));
    Check("fall: described whole", std::strstr(text, "(bamboo_gone)") != nullptr);
}

// Someone to talk to: the prompt, and whose the right trigger is.
void TestTalkGate() {
    using namespace tsv::walkup;
    TalkGate g;
    TalkIn in;
    TalkOut o = g.Update(in);
    Check("talk: nobody there", !o.show && !o.take && !o.begin && !o.came);
    in.trigger = 1.0f;
    Check("talk: the trigger is the game's then", !g.Update(in).take);
    in.who = 7;
    o = g.Update(in);
    Check("talk: a trigger held on the way there is not ours", o.show && o.came && !o.take && !o.begin);
    in.trigger = 0.0f;
    o = g.Update(in);
    Check("talk: let go: only the prompt", o.show && !o.came && !o.take);
    in.trigger = 0.2f;
    o = g.Update(in);
    Check("talk: a light squeeze is ours already, and asks nothing", o.take && !o.begin);
    in.trigger = 0.7f;
    Check("talk: squeezed: asked", g.Update(in).begin);
    in.trigger = 0.9f;
    Check("talk: once a squeeze", !g.Update(in).begin && g.keeping());
    in.blocked = true;  // the page opened
    o = g.Update(in);
    Check("talk: kept from the game until it is let go", o.take && !o.show && !o.begin);
    in.blocked = false;
    in.who = 0;
    Check("talk: also with nobody there any more", g.Update(in).take);
    in.trigger = 0.05f;
    Check("talk: let go", !g.Update(in).take && !g.keeping());
    // What goes before a talk.
    const auto begins = [&](TalkIn t) {
        TalkGate x;
        t.who = 7;
        t.trigger = 0.0f;
        x.Update(t);
        t.trigger = 1.0f;
        const TalkOut r = x.Update(t);
        return r.begin || r.take;
    };
    TalkIn t;
    Check("talk: from rest in one frame", begins(t));
    t.theirs = true;
    Check("talk: loot, a door or the horse first", !begins(t));
    t = TalkIn{};
    t.busy = true;
    Check("talk: not with the bow or in the saddle", !begins(t));
    t = TalkIn{};
    t.fight = true;
    Check("talk: not in a fight", !begins(t));
    t = TalkIn{};
    t.blocked = true;
    Check("talk: not in a menu", !begins(t));
    t = TalkIn{};
    t.blade = true;
    TalkGate b;
    TalkIn blade = t;
    blade.who = 7;
    Check("talk: with a blade out the prompt says so, the trigger stays the game's", !begins(t) && b.Update(blade).sheathe);
    // Two people side by side.
    TalkGate two;
    TalkIn a;
    a.who = 1;
    two.Update(a);
    a.who = 2;
    Check("talk: someone else: a new tick", two.Update(a).came && !two.Update(a).came);
}

int main() {
    TestFall();
    TestTalkGate();
    TestOneCut();
    TestBtnks();
    TestNatives();
    TestAnswers();
    TestReads();
    TestClassify();
    TestCuts();
    TestConfig();
    TestPromptKind();
    TestCollect();
    TestRepeat();
    TestRealCut();
    TestBlade();
    TestStand();
    TestLeaver();
    TestOwnStand();
    std::printf("walkup_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
