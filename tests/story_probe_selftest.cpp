// Offline checks for the story stamp's read-only probe (src/game/StoryProbe.h): story.txt's
// words, the same-graph test, the change list and its cap, the lines and snapshot rows, and the
// voice lines (`voices`: the file names, their kinds, the tally and the log line).
//
//   build\bin\story_probe_selftest.exe

#include <cstdio>
#include <string>
#include <vector>

#include "game/StoryProbe.h"

using namespace tsv::storyprobe;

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

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

void TestFile() {
    int bad = -1;
    Check("file: no file is off", !Parse("probe", false, &bad).probe && bad == 0);
    Check("file: an empty file is off (the stamp needs a word)", !Parse("", true, &bad).probe && bad == 0);
    Check("file: probe", Parse("probe\n", true, &bad).probe && bad == 0);
    Check("file: case-blind", Parse("PROBE", true, &bad).probe && bad == 0);
    Check("file: off after probe", !Parse("probe off", true, &bad).probe && bad == 0);
    Check("file: a comment", !Parse("# probe\n", true, &bad).probe && bad == 0);
    Check("file: probe# comment", Parse("probe# the task log", true, &bad).probe && bad == 0);
    Parse("probe stomp 12", true, &bad);
    Check("file: other words are not understood", bad == 2);
    Check("file: voices alone", Parse("voices", true, &bad).voices && !Parse("voices", true, &bad).probe &&
                                    bad == 0);
    Check("file: probe alone has no voices", !Parse("probe", true, &bad).voices);
    const Settings both = Parse("probe voices", true, &bad);
    Check("file: probe and voices", both.probe && both.voices && bad == 0);
    const Settings none = Parse("probe voices off", true, &bad);
    Check("file: off turns both off", !none.probe && !none.voices);
    Check("file: no file, no voices", !Parse("voices", false, &bad).voices);
}

void TestVoices() {
    VoiceLine v;
    Check("voice: a bark", ParseVoiceLine("b_combat_taunt~yuna+03", &v) &&
                               v.line == "b_combat_taunt" && v.speaker == "yuna" && v.take == 3);
    Check("voice: a folder and .wem", ParseVoiceLine("/b_buddy_help~yuna+07.wem", &v) &&
                                          v.line == "b_buddy_help" && v.speaker == "yuna" &&
                                          v.take == 7);
    Check("voice: a mission line, no take",
          ParseVoiceLine("m_gp_escape_mongolskilled-01~yuna", &v) &&
              v.line == "m_gp_escape_mongolskilled-01" && v.speaker == "yuna" && v.take == -1);
    Check("voice: a backslash folder", ParseVoiceLine("vo\\c_nag_call_hero~yuna+10.WEM", &v) &&
                                           v.line == "c_nag_call_hero" && v.take == 10);
    Check("voice: no tilde", !ParseVoiceLine("b_combat_taunt", &v));
    Check("voice: no speaker", !ParseVoiceLine("b_combat_taunt~", &v));
    Check("voice: no line", !ParseVoiceLine("~yuna", &v));
    Check("voice: not printable", !ParseVoiceLine(std::string("b_x~y\x01"), &v));
    Check("voice: a bad take is no take", ParseVoiceLine("b_x~yuna+ab", &v) && v.take == -1 &&
                                              v.speaker == "yuna");
    Check("kind: bark", KindOfLine("b_buddy_help") == LineKind::Bark);
    Check("kind: call", KindOfLine("c_nag_call_hero") == LineKind::Call);
    Check("kind: story", KindOfLine("m_gp_occupation_yuna_house-02") == LineKind::Story &&
                             KindOfLine("m_dp_backstab_new_start-07") == LineKind::Story);
    Check("kind: training", KindOfLine("m_tr_kunai_01") == LineKind::Training);
    Check("kind: other mission", KindOfLine("m_sp_otsuna_01") == LineKind::Mission);
    Check("kind: other", KindOfLine("x_line") == LineKind::Other);

    VoiceTally t;
    Check("tally: first", t.Note("a~b") == 1);
    Check("tally: again", t.Note("a~b") == 2 && t.Distinct() == 1);
    for (size_t i = 0; i < kMostVoiceNames + 3; ++i) t.Note("n" + std::to_string(i));
    Check("tally: capped", t.Distinct() == kMostVoiceNames && t.Dropped() == 4);
    Check("tally: a kept name still counts", t.Note("a~b") == 3);

    const std::string l = VoiceLogLine(3.25, "b_combat_taunt~yuna+03", 0xB636CB);
    Check("voice line: the name", Has(l, "3.2 s voice b_combat_taunt~yuna+03") ||
                                      Has(l, "3.3 s voice b_combat_taunt~yuna+03"));
    Check("voice line: the kind and speaker", Has(l, "bark, speaker yuna, take 3"));
    Check("voice line: the caller", Has(l, "from +0xB636CB"));
    Check("voice line: one line", l.back() == '\n' && l.find('\n') == l.size() - 1);
    Check("voice line: not line~speaker", Has(VoiceLogLine(1, "music_x", 0), "(not line~speaker)"));
}

std::vector<TaskState> Graph(int n) {
    std::vector<TaskState> g(n);
    for (int i = 0; i < n; ++i) {
        g[i].id = 0x1000 + i;
        g[i].slot = static_cast<int16_t>(i);
        g[i].graph = 0;
        g[i].row = 0;
    }
    return g;
}

void TestDiff() {
    const std::vector<TaskState> a = Graph(10);
    std::vector<TaskState> b = a;
    Check("graph: the same", SameGraph(a, b));
    Check("graph: empty is never the same", !SameGraph({}, {}));
    Check("graph: another count", !SameGraph(a, Graph(11)));
    b[3].id = 0x9999;
    Check("graph: another id", !SameGraph(a, b));
    b = a;
    size_t total = 99;
    Check("diff: nothing", Diff(a, b, 10, &total).empty() && total == 0);
    b[2].graph = 4;
    b[7].row = 2;
    std::vector<Change> c = Diff(a, b, 10, &total);
    Check("diff: two", c.size() == 2 && total == 2 && c[0].word == 2 && c[1].word == 7);
    Check("diff: before and after", c[0].before.graph == 0 && c[0].after.graph == 4 &&
                                        c[1].before.row == 0 && c[1].after.row == 2);
    c = Diff(a, b, 1, &total);
    Check("diff: the cap", c.size() == 1 && total == 2);
}

void TestLines() {
    Change c;
    c.word = 5;
    c.before.graph = 2;
    c.before.row = 0;
    c.after.id = 0xABCDEF;
    c.after.graph = 4;
    c.after.row = 2;
    Where w;
    w.seconds = 12.5;
    w.haveJin = true;
    w.jin[0] = -1000.0f;
    w.jin[1] = 2000.0f;
    w.jin[2] = 30.0f;
    const std::string l = ChangeLine(c, 0x77, w);
    Check("line: where", Has(l, "12.5 s world Jin (-1000, 2000, 30)"));
    Check("line: the task", Has(l, "word 5 0x0000000000ABCDEF mission 0x0000000000000077"));
    Check("line: the states", Has(l, "Available/none -> Complete/complete"));
    Check("line: one line", l.back() == '\n' && l.find('\n') == l.size() - 1);
    w.title = true;
    w.haveJin = false;
    Check("line: the title, no Jin", Has(ChangeLine(c, 0, w), "title no Jin") &&
                                         Has(ChangeLine(c, 0, w), "mission -"));
    TaskState t;
    t.id = 0x10;
    t.slot = 3;
    t.graph = -9;
    t.row = 1;
    const std::string row = SnapshotRow(9, t, 0);
    Check("snapshot: the row", row == "9,0x0000000000000010,3,-,-9,-,1,active\n");
    Check("snapshot: the header has the row's columns",
          std::string(kSnapshotHeader).find("word,id,slot,mission") == 0);
}

}  // namespace

int main() {
    TestFile();
    TestDiff();
    TestLines();
    TestVoices();
    std::printf("story_probe_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
