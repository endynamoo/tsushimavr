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
    Check("collect: the one known row", known == 1);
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
    Check("collect: described: 1 row known, walked up",
          std::strstr(text, "1 row(s) known") != nullptr &&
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

}  // namespace

int main() {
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
    std::printf("walkup_selftest: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
