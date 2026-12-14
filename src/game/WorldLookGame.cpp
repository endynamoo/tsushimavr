#include "game/WorldLookGame.h"

#include <windows.h>

#include <atomic>
#include <vector>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStampGame.h"
#include "game/WorldLook.h"

// The world look's gate (WorldLook.h has the rules and the bouts behind it).
namespace tsv::worldlook {
namespace {

constexpr const char* kName = "world look";
constexpr uint64_t kGraphReadMs = 1000;

std::atomic<bool> g_users[2] = {false, false};

// The game's thread only.
uint64_t g_playAt = 0, g_cutsceneAt = 0, g_menuAt = 0;
uint64_t g_nextGraphRead = 0;
int g_prologue = -1;      // the Active prologue mission's index (-1: none, or not read)
bool g_title = false;
bool g_graphSaid = false;  // "the graph could not be read" logged once
Gate g_gate;
bool g_allowed = false;
int g_lastPrologue = -2;
Why g_lastWhy = Why::Starting;  // the closed reason last logged

bool Wanted() {
    return g_users[0].load(std::memory_order_relaxed) || g_users[1].load(std::memory_order_relaxed);
}

// Once a second: the title's world, and the first prologue mission Active.
void ReadGraph(uint64_t now) {
    if (now < g_nextGraphRead) return;
    g_nextGraphRead = now + kGraphReadMs;
    if (!storyprobe::ReadsAllowed() || !storyprobe::GraphFound()) {
        g_prologue = -1;
        g_title = false;
        if (!g_graphSaid) {
            g_graphSaid = true;
            Log("%s: the task graph is not readable (safe mode, or its code was not found): the "
                "prologue is not known; cutscenes, loads and the spirit start still close the gate",
                kName);
        }
        return;
    }
    g_title = storyprobe::InTitleWorld();
    static std::vector<storyprobe::TaskState> tasks;
    int found = -1;
    if (!g_title && storyprobe::ReadGraph(&tasks)) {
        std::vector<int16_t> seen;
        for (const storyprobe::TaskState& t : tasks) {
            if (!t.id || t.slot < 0 || t.graph != kActive) continue;
            bool known = false;
            for (int16_t s : seen) known = known || s == t.slot;
            if (known) continue;
            seen.push_back(t.slot);
            const int i = ActivePrologue(storyprobe::MissionOfSlot(t.slot), t.graph);
            if (i >= 0 && (found < 0 || i < found)) found = i;
        }
    }
    g_prologue = found;
    if (found != g_lastPrologue) {
        if (found >= 0)
            Log("%s: the prologue: %s is Active", kName, kPrologueNames[found]);
        else if (g_lastPrologue >= 0)
            Log("%s: the prologue: no prologue mission Active now", kName);
        g_lastPrologue = found;
    }
}

}  // namespace

void NoteUser(int which, bool on) {
    if (which >= 0 && which < 2) g_users[which].store(on, std::memory_order_relaxed);
}

void NoteImage(bool play, bool cutscene, bool menu) {
    const uint64_t now = GetTickCount64();
    if (play) g_playAt = now;
    if (cutscene) g_cutsceneAt = now;
    if (menu) g_menuAt = now;
    if (Wanted()) ReadGraph(now);
}

void Update(bool cutscene) {
    if (!Wanted()) {
        // Nobody asks: closed (each user acts as off anyway), and read afresh when one is on.
        g_gate = Gate{};
        g_allowed = false;
        g_nextGraphRead = 0;
        g_lastPrologue = -2;
        g_lastWhy = Why::Starting;
        return;
    }
    const uint64_t now = GetTickCount64();
    const auto fresh = [now](uint64_t at) { return at && now - at < kImageFreshMs; };
    Inputs in;
    in.prologue = g_prologue >= 0;
    in.spiritRuns = storystamp::HoldsWorldRequests();
    in.spiritDone = storystamp::SpiritStartDone();
    in.title = g_title;
    in.cutscene = cutscene || fresh(g_cutsceneAt);
    in.play = fresh(g_playAt);
    in.menu = fresh(g_menuAt);
    Why from = Why::None;
    const bool changed = g_gate.Update(in, now, &from);
    if (changed && g_gate.open()) {
        Log("%s: OPEN after %s (%s): sunshine.txt and legends_world.txt may write again", kName,
            WhyName(from),
            from == Why::Prologue || from == Why::SpiritStart
                ? (in.spiritDone ? "the spirit start is done" : "the prologue is over")
                : "play resumed");
        g_lastWhy = Why::None;
    } else if (!g_gate.open() && g_gate.why() != g_lastWhy && g_gate.why() != Why::Starting) {
        // Closed, or closed for another reason now.
        g_lastWhy = g_gate.why();
        if (g_lastWhy == Why::Prologue && g_prologue >= 0)
            Log("%s: CLOSED (the prologue: %s Active): the game's own clock, weather and look",
                kName, kPrologueNames[g_prologue]);
        else
            Log("%s: CLOSED (%s): the game's own clock, weather and look", kName,
                WhyName(g_lastWhy));
    }
    g_allowed = g_gate.open();
}

bool Allowed() { return g_allowed; }

const char* WhyNow() { return WhyName(g_gate.why()); }

bool ClosedForLoad() { return !g_allowed && g_gate.why() == Why::Load; }

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "worldlook"; }
    void OnImage(const feature::ImageCtx& c) override {
        worldlook::NoteImage(c.gameplay, c.cutscene, c.menu);
    }
    // The gate: closed in the prologue (until the spirit start is done), the title, any
    // cutscene and a load; sunshine and legends_world act only while open.
    void OnBlend(const feature::BlendCtx& c) override {
        worldlook::Update(c.cutscene);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::worldlook
