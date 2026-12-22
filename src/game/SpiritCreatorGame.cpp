#include "game/SpiritCreatorGame.h"

#include <windows.h>

#include <atomic>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/DeadSamuraiGame.h"
#include "game/InGameMenuGame.h"
#include "game/SamuraiCreatorGame.h"
#include "game/SpiritCreator.h"
#include "game/StoryStampGame.h"

namespace tsv::spiritcreator {
namespace {

constexpr const char* kName = "spirit creator";
constexpr wchar_t kSwitchFile[] = L"spirit_creator.txt";
constexpr const char* kWhy = "the spirit start: create your samurai";

std::mutex g_mu;          // the moment and the words (the control thread, and the Rise click on the XR thread)
Config g_config;          // g_mu
bool g_read = false;      // g_mu
std::string g_text;       // g_mu: the file's text as last read ("\x01": no file)
Moment g_moment;          // g_mu
std::atomic<bool> g_hold{false};          // Moment::HoldsWake, as of the last pass
std::atomic<bool> g_rise{false};          // the page shows Rise (Moment::WantsRise)
std::atomic<uint64_t> g_playAt{0};        // the game's thread: the last play image (GetTickCount64)
Stage g_lastStage = Stage::Idle;          // g_mu: the moment's stage at the last pass (stage B's edges)
int g_lastAsks = 0;                       // g_mu

// Stage B (DeadSamuraiGame.h): the moment's edges as this pass saw them. After the update, g_mu held:
// what to tell the dead samurai (outside the lock).
struct Edges {
    bool asked = false;  // the first ask of a moment
    bool ended = false;  // Done or given up
    bool reset = false;  // back to idle (the title, or the switch off)
    bool test = false;   // the moment is spirit_creator.txt `test`'s, not a new game's spirit start
    const char* how = "";
};
Edges EdgesLocked() {
    Edges e;
    const Stage now = g_moment.stage();
    if (now == Stage::Asked && g_moment.asks() == 1 && (g_lastStage != Stage::Asked || g_lastAsks != 1)) e.asked = true;
    e.test = g_moment.test();
    if ((now == Stage::Done || now == Stage::GaveUp) && now != g_lastStage) {
        e.ended = true;
        e.how = now == Stage::GaveUp ? "given up" : g_moment.rose() ? "Rise" : "the menu closed";
    }
    if (now == Stage::Idle && g_lastStage != Stage::Idle) e.reset = true;
    g_lastStage = now;
    g_lastAsks = g_moment.asks();
    return e;
}

void TellEdges(const Edges& e) {
    if (e.asked) deadsamurai::MomentAsked(e.test);
    if (e.ended) deadsamurai::MomentEnded(e.how);
    if (e.reset) deadsamurai::Reset("the moment reset: the title, or spirit_creator.txt off");
    deadsamurai::Tick();
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitchFile, &present);
    const std::string key = present ? text : std::string("\x01");
    const uint64_t now = GetTickCount64();
    Seen s;
    s.now = now;
    s.spiritDone = storystamp::SpiritStartDone();
    s.play = PlayUp();
    Config c;
    bool said = false;
    {
        std::lock_guard lock(g_mu);
        if (!g_read || key != g_text) {
            const Config next = Parse(text, present);
            said = !g_read || !SameConfig(next, g_config) || next.bad != g_config.bad;
            g_read = true;
            g_text = key;
            g_config = next;
        }
        c = g_config;
    }
    if (said) {
        Log("%s: spirit_creator.txt %s: %s%s", kName, present ? "read" : "not there", Describe(c).c_str(),
            c.bad ? " (some words not known or out of range: the defaults there)" : "");
    }
    // Stage B's words (DeadSamuraiGame.h): the body's mesh read once it is asked for.
    deadsamurai::Configure(dir, c.on && c.body, c.pose, c.on && c.weapons, c.distanceCm, c.ragdoll, c.on && c.test);
    if (!c.on) {
        // Nothing of the menu read while off; the moment is dropped if it ran.
        Act a;
        Edges e;
        {
            std::lock_guard lock(g_mu);
            a = g_moment.Update(c, s);
            g_hold.store(g_moment.HoldsWake(c), std::memory_order_relaxed);
            g_rise.store(g_moment.WantsRise(), std::memory_order_relaxed);
            e = EdgesLocked();
        }
        if (!a.line.empty()) Log("%s: %s", kName, a.line.c_str());
        TellEdges(e);
        return;
    }
    s.pageAdded = ingamemenu::HasPage(ingamemenu::kPageSamurai);
    s.panelShown = ingamemenu::Shown();
    s.pageShown = ingamemenu::PageShown(ingamemenu::kPageSamurai);
    s.pause = ingamemenu::Current().pause;
    s.bodySwap = creator::BodyChanging();
    Act a;
    Edges e;
    {
        std::lock_guard lock(g_mu);
        a = g_moment.Update(c, s);
        g_hold.store(g_moment.HoldsWake(c), std::memory_order_relaxed);
        g_rise.store(g_moment.WantsRise(), std::memory_order_relaxed);
        e = EdgesLocked();
    }
    if (a.ask) ingamemenu::OpenPage(ingamemenu::kPageSamurai, kWhy);
    if (!a.line.empty()) Log("%s: %s%s", kName, a.loud ? "FAILED: " : "", a.line.c_str());
    TellEdges(e);
}

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "spiritcreator"; }
    std::wstring_view Switch() const override { return kSwitchFile; }
    void ReadSwitch(const feature::SwitchView& v) override { spiritcreator::ReadSwitch(v.Dir()); }
    void OnImage(const feature::ImageCtx& c) override {
        if (c.gameplay && c.jin) g_playAt.store(GetTickCount64(), std::memory_order_relaxed);
    }
    // Stage B: Jin's feet and the gaze while the dead samurai's place is wanted (reads only).
    void OnBody(const feature::BodyCtx& c) override { deadsamurai::OnBody(c); }
};
TableRowFeature g_tableRow;

}  // namespace

bool HoldsWake() { return g_hold.load(std::memory_order_relaxed); }

bool PlayUp() {
    const uint64_t play = g_playAt.load(std::memory_order_relaxed), now = GetTickCount64();
    return play && (now < play || now - play < kPlayFreshMs);
}

void DecoratePage(ingamemenu::PageContent* page) {
    if (page && g_rise.load(std::memory_order_relaxed)) Decorate(page);
}

bool RiseClicked(const std::string& id, std::string* status) {
    if (id != kRiseRow) return false;
    bool open = false;
    {
        std::lock_guard lock(g_mu);
        open = g_moment.Rise();
    }
    Log("%s: Rise clicked%s: closing the menu", kName, open ? "" : " (no moment open: a page left from before)");
    if (status) *status = kRiseLabel;
    ingamemenu::Close("Rise: the samurai is made (the spirit start)");
    return true;
}

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::spiritcreator
