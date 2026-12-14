// Offline checks for Big Crunch 0.2's read-only probe (src/game/SystemicDump.h) and the pieces of
// the game's code it finds (src/game/GamePieces.h): systemic_dump.txt, the game's names, the
// masks, where a thing is from Jin, a task's running state, the task graph's globals, the CSV,
// and finding a piece at its place, by its pattern, or not at all.
//
//   build\bin\systemic_dump_selftest.exe

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "game/SystemicDump.h"

using namespace tsv::systemicdump;
namespace pieces = tsv::pieces;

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

bool Near(float a, float b) { return std::fabs(a - b) < 0.01f; }

void TestFile() {
    int bad = -1;
    Check("file: no file is off", !Parse("", false, &bad).on && bad == 0);
    Check("file: an empty file is on", Parse("", true, &bad).on && bad == 0);
    const Settings d = Parse("", true, nullptr);
    Check("file: the defaults", d.tasks && d.light && Near(d.radiusM, 300.0f));
    Check("file: off", !Parse("off\n", true, &bad).on && bad == 0);
    Check("file: off in a comment is not off", Parse("# off\n", true, &bad).on && bad == 0);
    Settings s = Parse("no_tasks no_light\nradius 150 # near\n", true, &bad);
    Check("file: the words", s.on && !s.tasks && !s.light && Near(s.radiusM, 150.0f) && bad == 0);
    s = Parse("RADIUS 2000\r\n", true, &bad);
    Check("file: any case, the most radius", Near(s.radiusM, 2000.0f) && bad == 0);
    s = Parse("radius 5000", true, &bad);
    Check("file: a radius out of range is not understood", Near(s.radiusM, 300.0f) && bad == 1);
    s = Parse("radius", true, &bad);
    Check("file: a radius with no number", Near(s.radiusM, 300.0f) && bad == 1);
    s = Parse("dump everything", true, &bad);
    Check("file: other words are counted", s.on && bad == 2);
}

void TestNames() {
    Check("names: spawn kinds", std::strcmp(SpawnKindName(1), "OnRoad") == 0 &&
                                    std::strcmp(SpawnKindName(3), "?") == 0);
    Check("names: site kinds", std::strcmp(SiteKindName(0), "Road") == 0 &&
                                   std::strcmp(SiteKindName(15), "InteractAmbush") == 0 &&
                                   std::strcmp(SiteKindName(31), "ResourceMountainSlope") == 0 &&
                                   std::strcmp(SiteKindName(32), "?") == 0);
    Check("names: encounter kinds", std::strcmp(EncounterKindName(3), "MongolOnly") == 0 &&
                                        std::strcmp(EncounterKindName(19), "HutBuilder") == 0 &&
                                        std::strcmp(EncounterKindName(-1), "?") == 0);
    Check("names: roads and time", std::strcmp(RoadKindName(2), "Hidden") == 0 &&
                                       std::strcmp(TimeOfDayName(3), "Night") == 0);
    Check("names: task states", std::strcmp(TaskStateName(0), "Unavailable") == 0 &&
                                    std::strcmp(TaskStateName(4), "Complete") == 0 &&
                                    std::strcmp(TaskStateName(5), "?") == 0);
    Check("masks: none", MaskNames(0, kSiteKinds, SiteKindName) == "-");
    Check("masks: two", MaskNames(1u | (1u << 15), kSiteKinds, SiteKindName) == "Road|InteractAmbush");
    Check("masks: past the names", MaskNames(1u << 20, kEncounterKinds, EncounterKindName) == "bit20");
    Check("masks: roads", MaskNames(7, 3, RoadKindName) == "Primary|Secondary|Hidden");
}

void TestRowState() {
    Check("row state: the low 4 bits", RowState(0x12) == 2 && RowState(0x31) == 1);
    Check("row state: signed", RowState(0xF) == -1 && RowState(0x8) == -8);
    Check("row state: names", std::strcmp(RowStateName(2), "complete") == 0 &&
                                  std::strcmp(RowStateName(1), "active") == 0 &&
                                  std::strcmp(RowStateName(-1), "other") == 0);
}

void TestWhere() {
    const float jin[3] = {1000.0f, 2000.0f, 50.0f};
    const float east[3] = {1100.0f, 2000.0f, 150.0f};
    Relative r = From(jin, east);
    Check("where: 1 m along +X is 90 deg", Near(r.distM, 1.0f) && Near(r.bearingDeg, 90.0f) &&
                                               Near(r.upM, 1.0f));
    const float south[3] = {1000.0f, 1000.0f, 50.0f};
    r = From(jin, south);
    Check("where: along -Y is 180 deg", Near(r.distM, 10.0f) && Near(r.bearingDeg, 180.0f));
    const float west[3] = {0.0f, 2000.0f, 50.0f};
    Check("where: along -X is 270 deg", Near(From(jin, west).bearingDeg, 270.0f));
    Check("where: the text", RelativeText(From(jin, east)) == "1 m at 90 deg, +1 m up");
}

void TestPieces() {
    for (const pieces::Piece& p : kPieces) {
        const size_t n = pieces::PatternSize(p.pattern);
        Check("pieces: the pattern parses", n >= 6);
        if (p.dataAt >= 0) {
            Check("pieces: the global's instruction is in the pattern",
                  static_cast<size_t>(p.dataAt) + p.insnSize <= n && p.dispAt + 4u <= p.insnSize);
            Check("pieces: the global on the pinned build is named", p.dataRva != 0);
        }
    }
    Check("pieces: the manager", kPieces[kManagerStore].dataRva == 0x34EEDA0);
    Check("pieces: the roads", kPieces[kRoadStore].dataRva == 0x35059C0);
    Check("pieces: the spawn sites", kPieces[kSiteAppend].dataRva == 0x34EEDC8);
    Check("pieces: the time of day", kPieces[kTimeOfDay].dataRva == 0x180AF30);
    Check("pieces: the spawn hook is the function's start", kPieces[kSpawn].rva == 0x9FA9F0);
    GraphGlobals g;
    g.tasks = kPieces[kTaskWords].dataRva;
    g.rows = kPieces[kTaskRowState].dataRva;
    g.nodes = kPieces[kTaskNodes].dataRva;
    g.states = kPieces[kTaskRawState].dataRva;
    g.wordCount = kPieces[kTaskRowCount].dataRva;
    g.slotCount = kPieces[kTaskSlotCount].dataRva;
    g.ready = kPieces[kGraphReadyRead].dataRva;
    uint32_t graph = 0;
    Check("graph: the pinned build's globals agree", Consistent(g, &graph) && graph == 0x33C9CF0);
    g.nodes += 8;
    Check("graph: one off is refused", !Consistent(g, &graph));
}

// A small image: a piece at its place, moved, twice, or missing.
void TestLocate() {
    std::vector<uint8_t> image(0x200, 0xCC);
    const uint8_t code[] = {0x48, 0x8B, 0x05, 0x10, 0x00, 0x00, 0x00, 0xC3};  // mov rax, [rip+0x10]
    const pieces::Piece p{"test", 0x40, "48 8B 05 ?? ?? ?? ?? C3", 0, 3, 7, 0x57};
    auto fetch = [&](uint32_t rva, size_t n) -> const uint8_t* {
        return rva + n <= image.size() ? image.data() + rva : nullptr;
    };
    auto find = [&](const char* pattern) -> uint32_t {
        tsv::sigs::Pattern pat;
        size_t where[2] = {};
        if (!tsv::sigs::Parse(pattern, pat)) return 0;
        return tsv::sigs::FindAll(image.data(), image.size(), pat, where, 2) == 1
                   ? static_cast<uint32_t>(where[0])
                   : 0;
    };
    std::memcpy(image.data() + 0x40, code, sizeof(code));
    pieces::Found f = pieces::Locate(p, fetch, find);
    Check("locate: at its place", f.at == 0x40 && !f.moved && f.data == 0x57 && f.ok(p));
    std::fill(image.begin(), image.end(), 0xCC);
    std::memcpy(image.data() + 0x80, code, sizeof(code));
    f = pieces::Locate(p, fetch, find);
    Check("locate: moved, by its pattern", f.at == 0x80 && f.moved && f.data == 0x97 && f.ok(p));
    std::memcpy(image.data() + 0x100, code, sizeof(code));
    f = pieces::Locate(p, fetch, find);
    Check("locate: twice is not found", f.at == 0 && !f.ok(p));
    std::fill(image.begin(), image.end(), 0xCC);
    f = pieces::Locate(p, fetch, find);
    Check("locate: missing", f.at == 0 && !f.ok(p));
    const pieces::Piece bad{"bad", 0x40, "48 8B 0"};
    Check("locate: a bad pattern finds nothing", pieces::Locate(bad, fetch, find).at == 0);
}

void TestCsv() {
    TaskRow t;
    t.word = 7;
    t.id = 0x1085E9F04A374F5Dull;
    t.index8 = 7;
    t.slot = 12;
    t.graphState = 4;
    t.rowState = 2;
    t.running = true;
    t.nodeType = 0;
    t.mission = t.id;
    const std::string row = TaskCsv(t);
    Check("csv: a row", row == "7,0x1085E9F04A374F5D,7,12,0,0x1085E9F04A374F5D,4,Complete,2,complete,1\n");
    const auto commas = [](const std::string& s) {
        int n = 0;
        for (char c : s) n += c == ',';
        return n;
    };
    Check("csv: as many fields as the header", commas(row) == commas(kTaskCsvHeader));
    TaskRow unread;
    Check("csv: unread states", TaskCsv(unread).find(",-9,-,-9,-,0\n") != std::string::npos);
}

void TestZones() {
    int bad = 0;
    Check("zones: not without the word", !Parse("", true, &bad).zones);
    const Settings z = Parse("zones\n", true, &bad);
    Check("zones: the word", z.on && z.zones && bad == 0);
    Check("zones: off wins", !Parse("zones off", true, nullptr).on);
    Check("zones: the pawn count is not read where more_enemies hooks",
          kPieces[kPawnCount].rva != 0x9FA639 && kPieces[kPawnCount].dataRva == 0x33C9648);
    Check("zones: one at a time is 1..3", SingleInstance(1) && SingleInstance(3) &&
                                              !SingleInstance(0) && !SingleInstance(4) &&
                                              !SingleInstance(-1));
    Check("zones: the code patterns parse", pieces::PatternSize(kProxyInstantiateCode) == 37 &&
                                                pieces::PatternSize(kProxySingleCode) == 29);

    ProxyTally t;
    Check("tally: none", t.Text() == "none");
    t.Add(3, false, true);
    t.Add(3, true, true);
    t.Add(2, false, false);
    t.Add(99, false, false);
    Check("tally: by kind",
          t.Text() == "JapaneseDead 1 free of 1 (0 live, 0 one at a time); MongolOnly 1 free of 2 "
                      "(1 live, 2 one at a time); ? 1 free of 1 (0 live, 0 one at a time)");

    static SlotWatch w;
    SlotWatch::Gone g;
    Check("watch: a free slot is not watched", !w.See(1, 0, 0, -1.0f, 0, &g) && w.Watched() == 0);
    Check("watch: a group appears", !w.See(1, 0, 0x1000, 130.0f, 1000, &g) && w.Watched() == 1);
    Check("watch: it moves away", !w.See(1, 0, 0x1000, 170.0f, 2000, &g));
    Check("watch: it goes", w.See(1, 0, 0, -1.0f, 31000, &g) && g.pool == 1 && g.slot == 0 &&
                                g.lastM == 170.0f && g.ageS == 30.0f);
    Check("watch: gone once", !w.See(1, 0, 0, -1.0f, 32000, &g));
    w.See(1, 0, 0x2000, 120.0f, 40000, &g);
    Check("watch: replaced in one look", w.See(1, 0, 0x3000, 125.0f, 41000, &g) && g.lastM == 120.0f);
    Check("watch: bad slots ignored", !w.See(-1, 0, 0x1000, 1.0f, 0, &g) && !w.See(1, 5000, 0x1000, 1.0f, 0, &g));
    w.Clear();
    Check("watch: cleared", w.Watched() == 0);
}

}  // namespace

int main() {
    TestFile();
    TestNames();
    TestRowState();
    TestWhere();
    TestPieces();
    TestLocate();
    TestCsv();
    TestZones();
    std::printf("systemic_dump_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
