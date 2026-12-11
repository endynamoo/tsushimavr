// Offline checks for the story task graph's gate (src/feature/TaskGraphGate.h): the story
// stamp's hold blocks the other writers and not itself, expiry frees it, queued writes come back
// in order once it is free (and only of their world), the refusal reasons, one log line per
// kind; and that no source file but the gate's glue calls the graph's funnel directly.
//   build\bin\task_graph_gate_selftest.exe [repo root]

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "feature/TaskGraphGate.h"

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

using namespace tsv::feature::taskgraph;

void TestFree() {
    Gate g;
    for (int w = 0; w < static_cast<int>(Writer::Count); ++w) {
        const Decision d = g.Request(static_cast<Writer>(w), 0x1000, 1, 0);
        Check("free: every writer granted", d.granted() && !d.holder);
    }
    Check("free: a run granted", g.RequestRun(Writer::Fortress, 0).granted());
    Check("free: allows all", g.Allows(Writer::Overrun, 0) && g.Allows(Writer::StoryStamp, 0));
}

void TestHold() {
    Gate g;
    Check("hold: taken", g.Hold(Writer::StoryStamp, 0, 1000).granted());
    Check("hold: holder", g.Holder(1) == Writer::StoryStamp);
    Check("hold: the owner allowed", g.Allows(Writer::StoryStamp, 1));
    Check("hold: the owner granted", g.Request(Writer::StoryStamp, 0x10, 2, 1).granted());
    Check("hold: the owner's run granted", g.RequestRun(Writer::StoryStamp, 1).granted());
    for (Writer w : {Writer::Tutorials, Writer::Fortress, Writer::Overrun, Writer::Occupation}) {
        Check("hold: others not allowed", !g.Allows(w, 1));
        const Decision d = g.Request(w, 0x20, 1, 1);
        Check("hold: others refused", d.verdict == Verdict::Refused && d.why == Why::Held);
        Check("hold: the holder named", d.holder == Writer::StoryStamp);
        Check("hold: others' runs refused", g.RequestRun(w, 1).verdict == Verdict::Refused);
    }
    Check("hold: another cannot take it", !g.Hold(Writer::Overrun, 2, 5000).granted());
    Check("hold: released", g.Release(Writer::StoryStamp) && !g.Holder(3));
    Check("hold: free again", g.Request(Writer::Overrun, 0x20, 1, 3).granted());
}

void TestExpiry() {
    Gate g;
    g.Hold(Writer::StoryStamp, 0, 1000);
    g.Hold(Writer::StoryStamp, 900, 1900);  // renewed each image
    Check("expiry: renewed holds", g.Request(Writer::Fortress, 1, 1, 1500).verdict == Verdict::Refused);
    Check("expiry: a stuck holder lapses", g.Request(Writer::Fortress, 1, 1, 1900).granted());
    Check("expiry: no holder", !g.Holder(2000));
}

void TestQueue() {
    Gate g;
    g.Hold(Writer::StoryStamp, 0, 10000);
    Check("queue: queued", g.Request(Writer::Overrun, 0xA, 1, 1, Wait::Queue, 7).verdict == Verdict::Queued);
    g.Request(Writer::Fortress, 0xB, 2, 2, Wait::Queue, 7);
    g.RequestRun(Writer::Overrun, 3, Wait::Queue, 7);
    g.Request(Writer::Tutorials, 0xC, 2, 4, Wait::Queue, 6);  // an older world
    Check("queue: four held", g.QueuedCount() == 4);
    Check("queue: nothing while held", g.TakeQueued(5, 7).empty() && g.QueuedCount() == 4);
    g.Release(Writer::StoryStamp);
    size_t dropped = 0;
    const std::vector<Write> out = g.TakeQueued(6, 7, &dropped);
    Check("queue: three of this world", out.size() == 3);
    Check("queue: in order", out.size() == 3 && out[0].task == 0xA && out[0].who == Writer::Overrun &&
                                 out[1].task == 0xB && out[1].state == 2 && out[2].run);
    Check("queue: the old world's dropped", dropped == 1 && g.Counts().dropped == 1);
    Check("queue: emptied", g.QueuedCount() == 0);

    Gate full;
    full.Hold(Writer::StoryStamp, 0, 10000);
    for (size_t i = 0; i < Gate::kMostQueued; ++i) full.Request(Writer::Overrun, i, 1, 1, Wait::Queue);
    const Decision d = full.Request(Writer::Overrun, 999, 1, 1, Wait::Queue);
    Check("queue: full refuses", d.verdict == Verdict::Refused && d.why == Why::QueueFull);
}

void TestOneLinePerKind() {
    Gate g;
    g.Hold(Writer::StoryStamp, 0, 10000);
    Check("log: the first refusal", g.Request(Writer::Overrun, 1, 1, 1).firstOfKind);
    Check("log: not the second", !g.Request(Writer::Overrun, 2, 1, 2).firstOfKind);
    Check("log: not a run of the same kind", !g.RequestRun(Writer::Overrun, 3).firstOfKind);
    Check("log: another writer's first", g.Request(Writer::Fortress, 1, 1, 4).firstOfKind);
    Check("log: another reason's first", g.Request(Writer::Overrun, 1, 1, 5, Wait::Queue).firstOfKind);
    g.Release(Writer::StoryStamp);
    g.Hold(Writer::StoryStamp, 10, 10000);
    Check("log: again in the next hold", g.Request(Writer::Overrun, 1, 1, 11).firstOfKind);
    const Gate::Totals t = g.Counts();
    Check("log: counts", t.refused == 5 && t.queued == 1 && t.granted == 0);
}

void TestNames() {
    Check("names", std::string(WriterName(Writer::StoryStamp)) == "story stamp" &&
                       std::string(VerdictName(Verdict::Refused)) == "REFUSED" &&
                       std::string(WhyText(Why::Held)).find("holds") != std::string::npos);
}

// Only the gate's glue calls the graph's funnel (occupation::RequestState/RunRequests).
void TestOneFunnel(const std::string& root) {
    namespace fs = std::filesystem;
    int files = 0, direct = 0;
    for (const auto& e : fs::recursive_directory_iterator(fs::path(root) / "src")) {
        if (!e.is_regular_file()) continue;
        const std::string ext = e.path().extension().string();
        if (ext != ".cpp" && ext != ".h") continue;
        ++files;
        const std::string name = e.path().filename().string();
        if (name == "TaskGraphGateGame.cpp") continue;
        std::ifstream f(e.path(), std::ios::binary);
        const std::string s((std::istreambuf_iterator<char>(f)), {});
        if (s.find("occupation::RequestState(") != std::string::npos ||
            s.find("occupation::RunRequests(") != std::string::npos) {
            ++direct;
            std::printf("  calls the graph directly: %s\n", name.c_str());
        }
    }
    Check("funnel: sources read", files > 100);
    Check("funnel: only the gate calls the graph", direct == 0);
    std::ifstream f(fs::path(root) / "src" / "game" / "OccupationGame.cpp", std::ios::binary);
    const std::string occ((std::istreambuf_iterator<char>(f)), {});
    Check("funnel: crunch_occupy asks the gate", occ.find("taskgate::Admit(") != std::string::npos &&
                                                     occ.find("taskgate::AdmitRun(") != std::string::npos);
}

}  // namespace

int main(int argc, char** argv) {
    TestFree();
    TestHold();
    TestExpiry();
    TestQueue();
    TestOneLinePerKind();
    TestNames();
#ifdef TSUSHIMAVR_SOURCE_DIR
    TestOneFunnel(argc > 1 ? argv[1] : TSUSHIMAVR_SOURCE_DIR);
#else
    if (argc > 1) TestOneFunnel(argv[1]);
#endif
    std::printf("task_graph_gate_selftest: %d checks, %d failed\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
