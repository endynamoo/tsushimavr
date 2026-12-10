#include "game/TutorialsGame.h"

#include <windows.h>

#include <atomic>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/ModSaveGame.h"
#include "game/OccupationGame.h"
#include "game/StoryProbe.h"
#include "game/StoryProbeGame.h"
#include "game/TaskGraphGateGame.h"
#include "game/Tutorials.h"
#include "platform/CrashGuard.h"

namespace tsv::tutorials {
namespace {

std::atomic<int> g_mode{static_cast<int>(Mode::Off)};
std::atomic<bool> g_gate{false};  // the mod's save folder in use, not safe mode

// The game's thread only.
uint64_t g_next = 0;
size_t g_graphWords = 0;
uint64_t g_graphFirst = 0;        // the first word's id: a new graph has another count or order
std::vector<uint8_t> g_asked;     // by word, in this graph
int g_askedTotal = 0;
bool g_saidHeld = false;

}  // namespace

namespace {
void Pass(bool fromStamp);
}  // namespace

void NoteImage() { Pass(false); }

// HOTFIX 2026-12-09 (bout 262, orchestrator): the spirit start's fade lifted, the game put up a
// tutorial card that stops its time, prompt_stop pressed A and lifted the pause, and this pass
// ran 0.7 s later: the card's lock on Jin's moves stayed (no sword, no game movement, only room
// scale). So the stamp calls this right after its read-back, still under the black, so the
// trainers are complete before any card can show. It writes as the stamp, through the task
// graph's gate the stamp holds (TaskGraphGateGame.h).
void PassNow() { Pass(true); }

namespace {
void Pass(bool fromStamp) {
    const Mode mode = static_cast<Mode>(g_mode.load(std::memory_order_relaxed));
    if (mode == Mode::On || !g_gate.load(std::memory_order_relaxed)) return;
    const uint64_t now = GetTickCount64();
    if (!fromStamp && now < g_next) return;
    g_next = now + kPassEveryMs;
    if (!storyprobe::ReadsAllowed() || !storyprobe::GraphFound() || storyprobe::InTitleWorld()) return;
    // The stamp's own pass (PassNow, under its hold) writes as the stamp; any other pass waits
    // while another part holds the task graph's gate (TaskGraphGateGame.h).
    const taskgate::Writer writer = fromStamp ? taskgate::Writer::StoryStamp : taskgate::Writer::Tutorials;
    if (!taskgate::Allows(writer)) {
        if (!g_saidHeld) {
            g_saidHeld = true;
            Log("tutorials: waiting (the story stamp holds the world's requests: the spirit start)");
        }
        return;
    }
    g_saidHeld = false;
    std::vector<storyprobe::TaskState> tasks;
    if (!storyprobe::ReadGraph(&tasks) || tasks.empty()) return;
    if (tasks.size() != g_graphWords || tasks[0].id != g_graphFirst) {
        g_graphWords = tasks.size();
        g_graphFirst = tasks[0].id;
        g_asked.assign(tasks.size(), 0);
    }
    // HOTFIX 2026-12-09 (see Tutorials.h PrologueDone): never touch the graph while the prologue
    // is still running, or the game's rules jump the New game's intro forward.
    {
        std::vector<MissionState> ms;
        for (const storyprobe::TaskState& t : tasks) {
            if (!t.id || t.slot < 0) continue;
            ms.push_back({storyprobe::MissionOfSlot(t.slot), t.graph});
        }
        if (!PrologueDone(ms)) {
            static bool saidPrologue = false;
            if (!saidPrologue) {
                saidPrologue = true;
                Log("tutorials: waiting (the prologue is not complete yet: asking now would push the intro forward)");
            }
            return;
        }
    }
    std::vector<Row> rows;
    for (size_t w = 0; w < tasks.size(); ++w) {
        const storyprobe::TaskState& t = tasks[w];
        if (!t.id || !TrainerName(t.id)) continue;
        Row r;
        r.word = static_cast<uint32_t>(w);
        r.id = t.id;
        r.graph = t.graph;
        r.row = t.row;
        r.mission = t.slot >= 0 ? storyprobe::MissionOfSlot(t.slot) : 0;
        rows.push_back(r);
    }
    const std::vector<uint32_t> picks = Pick(rows, g_asked);
    if (picks.empty()) return;
    if (mode == Mode::Probe) {
        for (uint32_t w : picks) {
            g_asked[w] = 1;
            Log("tutorials: probe: would ask %s (word %u) complete", TrainerName(tasks[w].id), w);
        }
        return;
    }
    if (!occupation::CanRequest()) {
        static bool said = false;
        if (!said) {
            said = true;
            Log("tutorials: the graph's request code was not found: the game's tutorials stay");
        }
        return;
    }
    int asked = 0, refused = 0;
    for (uint32_t w : picks) {
        g_asked[w] = 1;
        const uintptr_t task = storyprobe::RuntimeTask(w, tasks[w].id);
        if (!task || !taskgate::RequestState(writer, task, kAskComplete)) {
            ++refused;
            continue;
        }
        ++asked;
    }
    if (asked > 0) taskgate::RunRequests(writer);
    g_askedTotal += asked;
    const uint32_t first = picks.front();
    Log("tutorials: %d of the game's tutorial pop-ups (trainers) asked complete so they never show "
        "(%d not queued; %d so far; first %s%s; tutorials.txt on keeps them)",
        asked, refused, g_askedTotal, TrainerName(tasks[first].id),
        picks.size() > 1 ? ", ..." : "");
    if (fromStamp) Log("tutorials: that pass was the spirit start's, under the black (before any card can show)");
}
}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"tutorials.txt", &present);
    Config config = Parse(text);
    if (switches::Override(dir, L"tutorials.txt") == runoverride::Say::Off) config.mode = Mode::Off;
    const bool safe = crash::SafeMode();
    const char* why = nullptr;
    if (config.mode == Mode::On) why = "";
    else if (safe) why = "safe mode";
    else if (modsave::ActiveWhere() != modsave::Where::Mod) why = "the game's own save folder is in use";
    const bool gate = !why;
    const int before = g_mode.exchange(static_cast<int>(config.mode), std::memory_order_relaxed);
    const bool gateBefore = g_gate.exchange(gate, std::memory_order_relaxed);
    static bool logged = false;
    if (!logged || before != static_cast<int>(config.mode) || gateBefore != gate) {
        logged = true;
        Log("tutorials: %s (tutorials.txt%s)%s%s%s", ModeName(config.mode),
            config.mode == Mode::On ? ": the game's own tutorial pop-ups"
            : config.mode == Mode::Probe ? ": the tutorial pop-ups to skip are logged, not asked"
                                         : ": the game's tutorial pop-ups (trainers) asked complete "
                                           "before they show",
            config.unknown ? "; words not understood in it" : "",
            why && *why ? "; waiting: " : "", why && *why ? why : "");
    }
}

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "tutorials"; }
    std::wstring_view Switch() const override { return L"tutorials.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        tutorials::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx&) override {
        tutorials::NoteImage();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::tutorials
