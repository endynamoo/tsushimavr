// Native stereo's eyes in parallel (src/game/StereoAsync.h, docs/NATIVE-STEREO.md B13-async):
// the words, when step 46 helps, the bounds, the gather's clock and its top list, and the places
// in the game's exe when it is there (each found, the links, a changed byte refused).

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "core/ModSwitches.h"
#include "game/StereoAsync.h"

using namespace tsv::syncstereo;
using namespace tsv::syncstereo::nsasync;

namespace {

int g_checks = 0;
int g_failures = 0;

void Check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

void TestWords() {
    Words w = ParseWords(false, "jobs_help=1\ngather_log=1");
    Check(w.help == Help::None && !w.gatherLog, "no file: the defaults");
    w = ParseWords(true, "on\n");
    Check(w.help == Help::None && !w.gatherLog, "the file without the words: the defaults");
    w = ParseWords(true, "on\njobs_help=1\n");
    Check(w.help == Help::Both, "jobs_help=1: both");
    w = ParseWords(true, "JOBS_HELP = Right\n");
    Check(w.help == Help::Right, "case and spaces: right");
    w = ParseWords(true, "jobs_help both\n");
    Check(w.help == Help::Both, "key value: both");
    w = ParseWords(true, "jobs_help=right\njobs_help=0\n");
    Check(w.help == Help::None, "the last line wins");
    w = ParseWords(true, "jobs_help=right\njobs_help=maybe\n");
    Check(w.help == Help::Right, "an unknown value leaves it");
    w = ParseWords(true, "# jobs_help=1\n  jobs_help=1 # helps\r\ngather_log=on\r\n");
    Check(w.help == Help::Both && w.gatherLog, "comments and CRLF");
    w = ParseWords(true, "jobs_helper=1\ngather=1\n");
    Check(w.help == Help::None && !w.gatherLog, "other keys are not ours");
    Check(std::string(HelpName(Help::Right)) == "right" && std::string(HelpName(Help::Both)) == "1" &&
              std::string(HelpName(Help::None)) == "0",
          "the names");
}

void TestHelp() {
    Check(!HelpsNow(Help::None, false) && !HelpsNow(Help::None, true), "0: never");
    Check(!HelpsNow(Help::Right, false) && HelpsNow(Help::Right, true), "right: the second only");
    Check(HelpsNow(Help::Both, false) && HelpsNow(Help::Both, true), "1: both renders");
    Check(TakeAnother(5, 3, 0, 0.0), "jobs left: take");
    Check(!TakeAnother(5, 5, 0, 0.0), "all done: stop");
    Check(!TakeAnother(5, 3, kHelpMostJobs, 0.0), "the job bound");
    Check(!TakeAnother(5, 3, 1, kHelpMostMs), "the time bound");
    Check(TakeAnother(0, 7, 1, 0.1), "made != done either way (the game's own test)");
}

void TestClock() {
    GatherClock c;
    c.At(MarkKind::Module, 0x1000, 5);  // before a start: not counted
    Check(c.count == 0 && c.gathers == 0, "a mark before the start is ignored");
    c.At(MarkKind::Start, kPartKey + 0, 100);
    c.At(MarkKind::Module, 0x1000, 110);  // start part 10
    c.At(MarkKind::Module, 0x2000, 140);  // 0x1000: 30
    c.At(MarkKind::Module, 0x1000, 145);  // 0x2000: 5
    c.At(MarkKind::Part, kPartKey + 6, 165);  // 0x1000: +20
    c.At(MarkKind::End, 0, 200);  // part 6: 35
    Check(c.gathers == 1 && c.total == 100, "one gather of 100");
    Check(c.count == 4, "four keys");
    int64_t sum = 0;
    for (int i = 0; i < c.count; ++i) sum += c.ticks[i];
    Check(sum == 100, "the parts add up to the gather");
    int top[8];
    const int n = TopKeys(c, 8, top);
    Check(n == 4 && c.keys[top[0]] == 0x1000 && c.ticks[top[0]] == 50 && c.runs[top[0]] == 2,
          "the slowest: the module 0x1000 (50, twice)");
    Check(c.keys[top[1]] == kPartKey + 6 && c.keys[top[2]] == kPartKey + 0 &&
              c.keys[top[3]] == 0x2000,
          "then the part, the start, the other module");
    c.At(MarkKind::Module, 0x3000, 300);  // after the end, no start: ignored
    Check(c.count == 4, "a mark after the end is ignored");
    // A clear in the middle of a gather keeps it open.
    c.At(MarkKind::Start, kPartKey, 400);
    c.At(MarkKind::Module, 0x1000, 410);
    c.Clear();
    Check(c.count == 0 && c.gathers == 0 && c.started && c.open, "a clear keeps the open gather");
    c.At(MarkKind::End, 0, 450);
    Check(c.gathers == 1 && c.total == 50 && c.count == 1 && c.ticks[0] == 40,
          "and it ends in the next window");
    // A full table counts what it lost.
    GatherClock full;
    full.At(MarkKind::Start, kPartKey, 0);
    for (int i = 0; i < kMostKeys + 3; ++i) full.At(MarkKind::Module, 0x100 + i, 10 + i);
    full.At(MarkKind::End, 0, 1000);
    Check(full.count == kMostKeys && full.lost == 4, "a full table (the start part and 67 modules): the rest counted lost");
    // Ties keep the first seen.
    GatherClock tie;
    tie.Add(7, 10);
    tie.Add(8, 10);
    int t2[2];
    TopKeys(tie, 2, t2);
    Check(tie.keys[t2[0]] == 7, "ties by the first seen");
}

void TestTable() {
    bool ok = true;
    for (int i = 0; i < kMarkCount; ++i) {
        const Mark& m = kMarks[i];
        if (PatternSize(m.pattern) != m.len || m.len < 5) ok = false;
        if ((m.kind == MarkKind::Start || m.kind == MarkKind::Part) && !m.part) ok = false;
        if (m.kind == MarkKind::Module && m.reg != 1 && m.reg != 6 && m.reg != 14) ok = false;
        for (int j = 0; j < i; ++j) {
            if (kMarks[j].rva == m.rva) ok = false;
        }
    }
    Check(ok, "each mark: whole instructions of 5 bytes or more, a name, a register");
    Check(kMarks[0].kind == MarkKind::Start && kMarks[0].rva == 0x59FBC0,
          "the first mark is step 42's own entry");
    Check(kMarks[kMarkCount - 1].kind == MarkKind::End, "the last mark ends it");
    // Step 42 is the call the second render times as `42 renderables`.
    bool step42 = false;
    for (const Step& s : kRenderSteps) {
        if (s.target == kMarks[0].rva && std::string(s.name) == "42 renderables") step42 = true;
    }
    Check(step42, "the gather is step 42's target");
    bool step46 = false, step43 = false;
    for (const Step& s : kRenderSteps) {
        if (s.target == kWaitJobs && std::string(s.name) == "46 jobs" && s.arg == kScheduler) step46 = true;
        if (s.target == 0x748B40) step43 = true;
    }
    Check(step46, "the help's wait is step 46's target, on the scheduler");
    Check(step43, "step 43 (whose help we copy) is in the render half");
}

void TestGame(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    const std::vector<uint8_t> exe((std::istreambuf_iterator<char>(file)),
                                   std::istreambuf_iterator<char>());
    if (exe.empty()) {
        std::printf("skipped: no game exe at %s\n", path.c_str());
        return;
    }
    FileText text;
    Check(TextOfFile(exe.data(), exe.size(), &text), "the exe has a .text section");
    if (!text.data) return;
    if (exe.size() != tsv::modswitch::kPinnedSize) {
        std::printf("skipped: the exe is not the pinned build (%zu bytes)\n", exe.size());
        return;
    }
    const auto fetch = [&](uint32_t rva, size_t size) { return FetchText(text, rva, size); };
    const char* why = "";
    Check(HelpFound(fetch, &why), "the exe: the job help's places and links");
    if (*why) std::printf("  why: %s\n", why);
    int marks = 0;
    for (const Mark& m : kMarks) {
        if (MarkFound(m, fetch)) {
            ++marks;
        } else {
            std::printf("  mark not found: +0x%X\n", m.rva);
        }
    }
    Check(marks == kMarkCount, "the exe: every gather mark");
    // A byte changed: refused; put back: found.
    std::vector<uint8_t> copy(text.data, text.data + text.size);
    FileText moved = text;
    moved.data = copy.data();
    const auto fetchCopy = [&](uint32_t rva, size_t size) { return FetchText(moved, rva, size); };
    bool refused = true;
    for (const HelpPiece& p : kHelpPieces) {
        copy[p.rva + 1 - text.rva] ^= 0xFF;
        if (HelpFound(fetchCopy, nullptr)) refused = false;
        copy[p.rva + 1 - text.rva] ^= 0xFF;
        if (!HelpFound(fetchCopy, nullptr)) refused = false;
    }
    // A call moved: step 43's TryPop call one byte off.
    copy[kStep43Help + 0x10 - text.rva] ^= 0x01;
    if (HelpFound(fetchCopy, nullptr)) refused = false;
    copy[kStep43Help + 0x10 - text.rva] ^= 0x01;
    for (const Mark& m : kMarks) {
        copy[m.rva + 1 - text.rva] ^= 0xFF;
        if (MarkFound(m, fetchCopy)) refused = false;
        copy[m.rva + 1 - text.rva] ^= 0xFF;
        if (!MarkFound(m, fetchCopy)) refused = false;
    }
    Check(refused, "a byte changed at each place: refused; put back: found");
}

}  // namespace

int main(int argc, char** argv) {
    TestWords();
    TestHelp();
    TestClock();
    TestTable();
    std::string exe = argc > 1 ? argv[1] : "";
    if (exe.empty()) {
        const char* env = std::getenv("TSUSHIMAVR_GAME_EXE");
        exe = env ? env
                  : "C:\\Program Files (x86)\\Steam\\steamapps\\common\\"
                    "Ghost of Tsushima DIRECTOR'S CUT\\GhostOfTsushima.exe";
    }
    TestGame(exe);
    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
