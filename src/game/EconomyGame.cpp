#include "game/EconomyGame.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/EconomyPlay.h"
#include "game/GearGame.h"
#include "game/InGameMenuGame.h"
#include "game/ItemBannerGame.h"
#include "game/KiLevelGame.h"
#include "game/MainMenuGame.h"
#include "game/TerritoryGame.h"
#include "game/VillagesGame.h"
#include "game/WarTableGame.h"

namespace tsv::economy {
namespace {

namespace tt = tsv::territory;

constexpr const wchar_t* kSwitch = L"economy.txt";
constexpr const char* kRowCollect = "economy:collect";
constexpr uint64_t kAccrueMs = 1000;        // of play, one step of production
constexpr uint64_t kSummaryMs = 60000;      // of play, between two summaries in the log
// The fall's and the raid's own banners stand where the item banner does (TerritoryGame.cpp kBannerMs,
// RaidsGame.cpp): what they paid is told once theirs is gone.
constexpr uint64_t kAfterBannerMs = 6500;
constexpr size_t kMostLines = 400;

std::atomic<bool> g_on{false};

std::mutex g_mutex;               // everything down to the next line
std::vector<std::string> g_lines;  // the other threads' lines, written by the control thread
std::vector<Lot> g_lots;           // the onryō's villages as of the last step (the War page's)
bool g_atKnown = false;            // where the onryō was then (world cm)
float g_at[3] = {};
uint64_t g_collect = 0;            // the War page's Collect, not yet run: the village (0 none)
std::vector<uint64_t> g_raidsHeld;  // raids beaten, not yet paid
PaidMemory g_paid;
std::map<uint64_t, std::string> g_refused;  // each village's last refusal (0: none is yours): logged once

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < kMostLines) g_lines.push_back("economy: " + line);
}

void SayRefused(uint64_t id, const std::string& what, const char* why) {
    {
        std::lock_guard lock(g_mutex);
        std::string& last = g_refused[id];
        if (last == why) return;
        last = why;
    }
    Say(what + " REFUSED: " + why);
}

// --- The game's thread --------------------------------------------------------------------------------------

uint32_t g_load = 0;  // the load whose book this thread works on
PlayClock g_clock;
uint64_t g_summaryAt = 0;    // the played ms of the next summary
uint64_t g_sinceSummary = 0;  // produced time since the last

struct Later {
    uint64_t atMs = 0;
    std::string text, prefix;
};
std::vector<Later> g_banners;

void TellLater(const Cost& items, const char* prefix, uint64_t atMs) {
    if (g_banners.size() < 8) g_banners.push_back({atMs, forge::CostText(items), prefix});
}

VillagePlan PlanFor(const tt::Place& p) {
    return villages::PlanOf(*villages::Current(), p.id, kilevel::RegionOf(kilevel::ConfigNow(), p.y));
}

// The step, and what the War page shows from it.
void Step(uint64_t elapsedMs) {
    std::vector<Lot> lots = AccrueBook(tt::Global(), *villages::Current(), kilevel::ConfigNow(), elapsedMs);
    float at[3] = {};
    const bool known = tt::JinPlace(at);
    g_sinceSummary += elapsedMs;
    if (g_clock.playedMs >= g_summaryAt && !lots.empty()) {
        g_summaryAt = g_clock.playedMs + kSummaryMs;
        Say(SummaryLine(lots, gear::WornPlunder()) + " (+" + std::to_string(g_sinceSummary / 1000) + " s of play)");
        g_sinceSummary = 0;
    }
    std::lock_guard lock(g_mutex);
    g_lots.swap(lots);
    g_atKnown = known;
    for (int i = 0; i < 3; ++i) g_at[i] = at[i];
}

// A stock taken from village `p` and paid into the purse; what could not be paid goes back to it.
bool PayStock(const tt::Place& p, const Payout& out, const std::string& what) {
    const gear::Given given = gear::GiveMaterials(out.items);
    if (!given.ok) {
        bool back = false;
        tt::Global().TakeStock(p.id, [&](const tt::Place& now, uint64_t* stockMs) { back = GiveBack(now, stockMs, out.takenMs); });
        Say(what + ": " + forge::CostText(out.items) + " NOT paid (the gear is off, not read yet, or the bank refused): " +
            (back ? "back in the village's stock" : "the village was lost meanwhile, and its stock with it"));
        return false;
    }
    if (!given.inGameSave) {
        std::lock_guard lock(g_mutex);
        g_paid.Paid(p.id, gear::LedgerLoads());
    }
    char b[96];
    std::snprintf(b, sizeof(b), " for %.2f h of stock; ", static_cast<double>(out.takenMs) / static_cast<double>(kHourMs));
    Say(what + ": PAID " + forge::CostText(out.items) + b + given.bank + ": " + PaidText(out.items, given.before, given.after));
    return true;
}

// The raids beaten since the last image: each village's stock x1.5 at once. A camp or fortress keeps none.
void PayRaids(uint64_t now) {
    std::vector<uint64_t> held;
    {
        std::lock_guard lock(g_mutex);
        held.swap(g_raidsHeld);
    }
    for (const uint64_t id : held) {
        tt::Place p;
        if (!tt::Global().Get(id, &p)) continue;
        const std::string name = VillageName(p, *villages::Current());
        if (!Produces(p.kind)) {
            Say("raid held at " + name + ": not a village, no stock to pay");
            continue;
        }
        const VillagePlan plan = PlanFor(p);
        const float plunder = gear::WornPlunder();
        Payout out;
        tt::Global().TakeStock(id, [&](const tt::Place& here, uint64_t* stockMs) {
            if (tt::HolderOf(tt::PhaseOf(here)) != tt::Holder::You) {
                out.refused = "it was lost again before it was paid";
                return;
            }
            out = economy::RaidHeld(stockMs, plan, plunder);
        });
        const std::string what = "raid held at " + name + " (" + TradeName(plan.trade) + ", x1.5)";
        if (out.refused || out.items.Empty()) {
            Say(what + ": nothing paid: " + (out.refused ? out.refused : "its stock was not worth an item yet"));
            continue;
        }
        if (PayStock(p, out, what)) TellLater(out.items, "Raid held: ", now + kAfterBannerMs);
    }
}

// The War page's Collect: everything looked at again, for the menu's answer was from the last step.
void RunCollect() {
    uint64_t id = 0;
    {
        std::lock_guard lock(g_mutex);
        std::swap(id, g_collect);
    }
    if (!id) return;
    tt::Place p;
    if (!tt::Global().Get(id, &p)) return;
    float at[3] = {};
    float distM = std::numeric_limits<float>::infinity();
    if (tt::JinPlace(at)) distM = liberation::FlatMeters(at[0], at[1], p.x, p.y);
    const VillagePlan plan = PlanFor(p);
    const float plunder = gear::WornPlunder();
    Payout out;
    tt::Phase phase = tt::Phase::Held;
    tt::Global().TakeStock(id, [&](const tt::Place& here, uint64_t* stockMs) {
        phase = tt::PhaseOf(here);
        out = economy::Collect(stockMs, phase, plan, plunder, distM);
    });
    const std::string name = VillageName(p, *villages::Current());
    const std::string what = "collect at " + name + " (" + TradeName(plan.trade) + ", " + tt::PhaseName(phase) + ")";
    if (out.refused) {
        SayRefused(id, what, out.refused);
        return;
    }
    if (PayStock(p, out, what)) {
        {
            std::lock_guard lock(g_mutex);
            g_refused.erase(id);
        }
        itembanner::Show(forge::CostText(out.items), "Collected: ");
    }
    Step(0);  // the War page shows it empty at once
}

// A camp or fortress fell (TerritoryGame.h ListenFalls: the game's thread, its verdicts judged).
void OnFall(const liberation::Fall& f) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const Verdicts v = VerdictsOf(f.verdict);
    const Cost items = FallCache(f.kind, f.fortBefore, v, gear::WornPlunder());
    if (items.Empty()) return;  // a village: it pays by producing
    const gear::Given given = gear::GiveMaterials(items);
    const std::string verdicts = liberation::VerdictText(f.verdict);
    const std::string what = "cache at " + f.name + " (dug in " + std::to_string(f.fortBefore) + ", " +
                             (verdicts.empty() ? std::string("no verdict") : verdicts) + ")";
    if (!given.ok) {
        Say(what + ": " + forge::CostText(items) + " NOT paid (the gear is off, not read yet, or the bank refused)");
        return;
    }
    Say(what + ": PAID " + forge::CostText(items) + "; " + given.bank + ": " + PaidText(items, given.before, given.after));
    TellLater(items, "Cache: ", GetTickCount64() + kAfterBannerMs);
}

// --- The book's moves (whichever thread makes them; the book's lock is let go by then) ----------------------

void OnMove(const tt::Change& c) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    if (c.to == tt::State::Lost) {
        // At once: from the move on the phase refuses Collect, and from here there is nothing to take.
        uint64_t lost = 0;
        std::string name;
        tt::Global().TakeStock(c.id, [&](const tt::Place& p, uint64_t* stockMs) {
            name = p.name;
            if (tt::PhaseOf(p) == tt::Phase::Retaken) lost = Retake(stockMs);
        });
        if (lost) {
            char b[96];
            std::snprintf(b, sizeof(b), " RETAKEN: its stock (%.2f h) is the Mongols' now",
                          static_cast<double>(lost) / static_cast<double>(kHourMs));
            Say(name + b);
        }
        return;
    }
    if (!RaidPays(c)) return;
    std::lock_guard lock(g_mutex);
    if (g_raidsHeld.size() < 64) g_raidsHeld.push_back(c.id);
}

// --- The book's files (the control thread) --------------------------------------------------------------------

void OnBookLoaded(const tt::LoadedBook& book, const std::string* /*text*/) {
    std::vector<uint64_t> paid;
    {
        std::lock_guard lock(g_mutex);
        // What the last book still owed belongs to a game that was left.
        g_raidsHeld.clear();
        g_collect = 0;
        if (!book.slot.empty()) paid = g_paid.AlreadyPaid(book.slot, gear::LedgerLoads());
        g_paid.Loaded(book.slot);
    }
    for (const uint64_t id : paid) {
        uint64_t had = 0;
        std::string name;
        tt::Global().TakeStock(id, [&](const tt::Place& p, uint64_t* stockMs) {
            name = p.name.empty() ? "place " + villages::IdText(p.id) : p.name;
            had = *stockMs;
            *stockMs = 0;
        });
        if (had) {
            Log("economy: load %u: %s had %.2f h of stock in %s's book, paid already after that save (the ledger kept the "
                "items): it starts empty",
                book.load, name.c_str(), static_cast<double>(had) / static_cast<double>(kHourMs), book.slot.c_str());
        }
    }
}

void OnBookWriting(const std::string& slot) {
    std::lock_guard lock(g_mutex);
    g_paid.Writing(slot);
}

// --- The War page (the menu's thread) ---------------------------------------------------------------------------

CollectView ViewNow() {
    if (!g_on.load(std::memory_order_relaxed)) return {};
    const float plunder = gear::WornPlunder();  // the gear's own lock: not inside ours
    std::lock_guard lock(g_mutex);
    return ViewOf(g_lots, g_atKnown, g_at[0], g_at[1], plunder);
}

std::vector<ingamemenu::PageRow> Rows() {
    std::vector<ingamemenu::PageRow> rows;
    if (ViewNow().shown) {
        ingamemenu::PageRow r;
        r.id = kRowCollect;
        r.label = "Collect";
        r.icon = "supplies";
        rows.push_back(r);  // always to be pressed: a press says why not
    }
    return rows;
}

std::vector<war::MapLine> Lines() {
    const CollectView v = ViewNow();
    std::vector<war::MapLine> lines;
    if (v.shown) lines.push_back({v.line, "supplies"});
    return lines;
}

bool Pick(const std::string& id, std::string* status) {
    if (id != kRowCollect) return false;
    const CollectView v = ViewNow();
    const char* why = !v.shown ? "no village is yours" : v.refused;
    if (!why && !gear::On()) why = "the mod's gear is off (gear.txt)";
    if (why) {
        if (status) *status = RefusalText(why);
        SayRefused(v.id, "collect at " + (v.shown ? v.name : std::string("no village")), why);
        return false;
    }
    {
        std::lock_guard lock(g_mutex);
        g_collect = v.id;
    }
    // The menu stops the game: the game's thread pays at the first image of play.
    if (status) *status = forge::CostText(v.waiting) + ": yours when you close this menu.";
    return true;
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static bool joined = false;
    if (!joined) {
        joined = true;
        tt::BookWatcher w;
        w.loaded = OnBookLoaded;
        w.writing = OnBookWriting;
        tt::WatchBook(w);
        tt::Global().Listen(OnMove);
        tt::ListenFalls(OnFall);
        wartable::AddMapLines(Lines);
        wartable::AddMapRows("economy:", Rows, Pick);
    }
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        lastText = text;
        lastPresent = present;
        const Switch s = ParseSwitch(text, present);
        g_on.store(s.on, std::memory_order_release);
        const Tuning t;
        Log("economy: economy.txt %s: %s", present ? "read" : "not there",
            s.on ? ("ON: freed villages produce while you play (a stock of at most " + std::to_string(t.capHours) +
                    " h, or villages.txt's), Collect on the War page within " +
                    std::to_string(static_cast<int>(t.collectM)) + " m, a raid held and a camp's fall pay at once")
                       .c_str()
                 : "off (no production, no Collect, no payments; the stocks stay as they are)");
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

void NoteImage(bool gameplay, bool menu) {
    uint32_t load = 0;
    if (!g_on.load(std::memory_order_relaxed) || !tt::BookReady(&load)) {
        g_clock.Pause();
        return;
    }
    if (load != g_load) {
        g_load = load;
        g_clock.Load();
        g_summaryAt = g_clock.playedMs;  // a line soon after each load
        g_sinceSummary = 0;
        g_banners.clear();
        std::lock_guard lock(g_mutex);
        g_lots.clear();
        g_atKnown = false;
        g_collect = 0;
        g_refused.clear();
    }
    if (!gameplay || menu || ingamemenu::Shown() || mainmenu::GameMenuUp()) {
        g_clock.Pause();
        return;
    }
    const uint64_t now = GetTickCount64();
    g_clock.Image(now);
    PayRaids(now);
    RunCollect();
    if (const uint64_t elapsed = g_clock.Take(kAccrueMs)) Step(elapsed);
    for (size_t i = 0; i < g_banners.size();) {
        if (now < g_banners[i].atMs) {
            ++i;
            continue;
        }
        itembanner::Show(g_banners[i].text, g_banners[i].prefix.c_str());
        g_banners.erase(g_banners.begin() + static_cast<std::ptrdiff_t>(i));
    }
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "economy"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        economy::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        economy::NoteImage(c.gameplay, c.menu);
    }
    feature::FeatureHealth Health() const override {
        feature::FeatureHealth h;
        h.active = g_on.load(std::memory_order_relaxed);
        return h;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::economy
