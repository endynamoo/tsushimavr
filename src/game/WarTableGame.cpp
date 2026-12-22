#include "game/WarTableGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <atomic>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/FortressReactGame.h"
#include "game/SpawnZonesGame.h"
#include "game/InGameMenuGame.h"
#include "game/JinBuffsGame.h"
#include "game/ModSaveGame.h"
#include "game/OverrunGame.h"
#include "game/QuestsGame.h"
#include "game/Territory.h"
#include "game/WarTable.h"
#include "game/WarUpgrades.h"

// The book: territory::Global() is defined by the liberation part (0.2b, TerritoryGame.cpp).
// Until that part is in the build, the linker takes the war table's own empty book in its place
// (MSVC's /alternatename: used only when Global is defined nowhere else).
namespace tsv::territory {
Book& WarTableOwnBook() {
    static Book book;
    return book;
}
}  // namespace tsv::territory
#pragma comment(linker, "/alternatename:?Global@territory@tsv@@YAAEAVBook@12@XZ=?WarTableOwnBook@territory@tsv@@YAAEAVBook@12@XZ")

namespace tsv::wartable {
namespace {

namespace tt = tsv::territory;
using war::Class;

std::mutex g_mu;
war::Switch g_sw;            // g_mu
war::View g_view = war::View::Map;  // g_mu
bool g_rowClicked = false;   // g_mu: the next page ask follows a row (not an opening)
war::Saved g_saved;          // g_mu
std::wstring g_savePath;     // g_mu: empty until the mod's save folder is known
bool g_pageAdded = false;    // control thread
bool g_listening = false;    // control thread
std::atomic<int> g_raidsPending{0};  // raids held since the last save (the book's listener)
std::string g_lastBuffs = "?";       // g_mu
std::string g_lastUpgrades;          // g_mu
bool g_lookSaid = false;             // g_mu
war::You g_you;                      // g_mu: the player's last place seen (the map's ring)
uint64_t g_youMs = 0;                // g_mu: when
struct MapRows {
    std::string prefix;
    MapRowsFn rows;
    MapPickFn pick;
};
std::vector<MapRows> g_mapRows;      // g_mu: the other packages' rows (AddMapRows)
std::vector<MapLinesFn> g_mapLines;  // g_mu: and their lines (AddMapLines)

std::string ReadAll(const std::wstring& path, bool* there) {
    std::ifstream f(path, std::ios::binary);
    *there = static_cast<bool>(f);
    if (!f) return {};
    return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

// Written whole to `<path>.tmp`, then renamed over `path`.
bool WriteAtomic(const std::wstring& path, const std::string& text) {
    const std::wstring tmp = path + L".tmp";
    {
        std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f << text;
        f.flush();
        if (!f) return false;
    }
    return MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

void SaveLocked() {
    if (g_savePath.empty()) return;
    if (!WriteAtomic(g_savePath, war::SaveText(g_saved))) {
        Log("wartable: could not write its save (error %lu)", GetLastError());
    }
}

// The class worn now: the switch's `loadout`, else the save's while it is unlocked.
Class WornLocked(const war::Tally& t) {
    if (g_sw.forcedSet) return g_sw.forced;
    return war::Unlocked(g_saved.loadout, t.everFreed, g_sw.unlockAll) ? g_saved.loadout : Class::None;
}

// The upgrades and the class, to Jin's buffs when they change.
void ApplyLocked(const war::Tally& t) {
    const war::Upgrades u = war::UpgradesFor(t, g_saved.raidsHeld);
    const std::string text = war::UpgradesText(u);
    if (g_sw.on && g_sw.upgrades && text != g_lastUpgrades) {
        g_lastUpgrades = text;
        Log("upgrades: %s", text.c_str());
    }
    jinbuffs::Settings s;
    if (g_sw.on && g_sw.buffs) s = war::BuffsFor(u, WornLocked(t), g_sw.upgrades);
    const std::string key = s.on ? jinbuffs::Describe(s) : std::string("off");
    if (key == g_lastBuffs) return;
    const bool first = g_lastBuffs == "?";
    g_lastBuffs = key;
    if (first && !s.on) return;  // nothing to hand over, and nothing handed before
    jinbuffs::SetExtra(s, "the war table");
}

tt::Book& TheBook() { return tt::Global(); }

// The other packages' rows, asked outside the war table's lock (their own may be taken inside).
std::vector<ingamemenu::PageRow> ExtraRows() {
    std::vector<MapRowsFn> fns;
    {
        std::lock_guard lock(g_mu);
        for (const MapRows& m : g_mapRows) {
            if (m.rows) fns.push_back(m.rows);
        }
    }
    std::vector<ingamemenu::PageRow> out;
    for (const MapRowsFn& f : fns) {
        for (const ingamemenu::PageRow& r : f()) out.push_back(r);
    }
    return out;
}

std::vector<war::MapLine> ExtraLines() {
    std::vector<MapLinesFn> fns;
    {
        std::lock_guard lock(g_mu);
        fns = g_mapLines;
    }
    std::vector<war::MapLine> out;
    for (const MapLinesFn& f : fns) {
        for (const war::MapLine& l : f()) out.push_back(l);
    }
    return out;
}

war::TableIn InLocked(const std::vector<tt::Place>& places, std::vector<ingamemenu::PageRow> extra = {},
                      std::vector<war::MapLine> lines = {}) {
    war::TableIn in;
    in.places = places;
    in.raidsHeld = g_saved.raidsHeld;
    in.sw = g_sw;
    in.worn = WornLocked(war::Count(places));
    in.nowMs = GetTickCount64();
    in.you = g_you;
    in.fortDev = fortressreact::DevOn();
    in.journal = quests::JournalNow(g_you.known, g_you.x, g_you.y);
    in.extraRows = std::move(extra);
    in.extraLines = std::move(lines);
    return in;
}

ingamemenu::PageContent Content() {
    const std::vector<tt::Place> places = TheBook().Snapshot();
    std::vector<ingamemenu::PageRow> extra = ExtraRows();
    std::vector<war::MapLine> lines = ExtraLines();
    std::lock_guard lock(g_mu);
    if (!g_sw.on) {
        ingamemenu::PageContent off;
        off.title = "War table";
        off.lines.push_back("The war table is off (wartable.txt off).");
        return off;
    }
    if (!g_rowClicked) {
        g_view = war::View::Map;
        const war::Tally t = war::Count(places);
        if (g_you.known) {
            Log("wartable: opened (%d freed, %d occupied, %d raided); you at (%.0f, %.0f) m, seen %llu s ago, "
                "facing %.0f deg (0 east, 90 north)",
                t.freed, t.occupied + t.clearing, t.raided, g_you.x / 100.0f, g_you.y / 100.0f,
                static_cast<unsigned long long>((GetTickCount64() - g_youMs) / 1000), g_you.yaw * 57.29578f);
        } else {
            Log("wartable: opened (%d freed, %d occupied, %d raided); where you are is not known yet: no ring",
                t.freed, t.occupied + t.clearing, t.raided);
        }
        const std::string risk = war::RiskLine(places, GetTickCount64());
        Log("wartable: the phases: %s; %s", tt::PhaseLine(tt::CountPhases(places)).c_str(),
            risk.empty() ? "nothing freed to raid" : risk.c_str());
    }
    g_rowClicked = false;
    const war::TableIn in = InLocked(places, std::move(extra), std::move(lines));
    if (g_view == war::View::Tales) {
        if (in.journal.on) return war::TalesPage(in);
        g_view = war::View::Map;  // the journal was turned off while it was open
    }
    return g_view == war::View::Map ? war::MapPage(in) : war::LoadoutPage(in);
}

bool Row(const std::string& id, std::string* status) {
    // Another package's row: handed to it outside the lock.
    MapPickFn other;
    {
        std::lock_guard lock(g_mu);
        for (const MapRows& m : g_mapRows) {
            if (!m.prefix.empty() && id.rfind(m.prefix, 0) == 0 && m.pick) {
                other = m.pick;
                g_view = war::View::Map;
                g_rowClicked = true;
                break;
            }
        }
    }
    if (other) return other(id, status);
    const std::vector<tt::Place> places = TheBook().Snapshot();
    std::lock_guard lock(g_mu);
    g_rowClicked = true;
    const war::RowAsk ask = war::AskOf(id);
    switch (ask.what) {
        case war::RowAsk::What::ShowMap: g_view = war::View::Map; return true;
        case war::RowAsk::What::ShowLoadouts: g_view = war::View::Loadouts; return true;
        case war::RowAsk::What::ShowTales:
            g_view = war::View::Tales;
            Log("wartable: the tales opened (quests.txt journal)");
            return true;
        case war::RowAsk::What::Track: {
            // quests' own lock is taken inside (the war table's held first: the one order).
            const bool ok = quests::Track(ask.tale, status);
            g_view = war::View::Tales;
            // The pick confirmed on the panel in the banners' look, with a light tick (the row
            // itself is drawn chosen with its "Tracked" tag when the page comes back).
            if (ok && status && !status->empty()) ingamemenu::Confirm(*status);
            return ok;
        }
        case war::RowAsk::What::MarkZone:
            spawnzones::AskMark();
            Log("wartable: \"Mark\" (a zone here, zones.txt)");
            if (status) *status = "A zone is marked here (zones.txt).";
            return true;
        case war::RowAsk::What::FortLevel:
        case war::RowAsk::What::FortWon: {
            const bool won = ask.what == war::RowAsk::What::FortWon;
            if (!fortressreact::DevOn()) {
                if (status) *status = "Testing is off (fortress_react.txt has no dev).";
                return false;
            }
            fortressreact::AskTest(won);
            Log("wartable: \"%s\" asked (fortress_react.txt dev): it runs when the menu closes; look for "
                "\"fortress_react: TEST\"",
                won ? "Win (the nearest place won)" : "Fortify (the nearest place's level +1)");
            if (status) {
                *status = won ? "Asked: the nearest place is won when the menu closes."
                              : "Asked: the nearest place's level goes up one when the menu closes.";
            }
            return true;
        }
        case war::RowAsk::What::Wear: break;
        default: return false;
    }
    const war::Tally t = war::Count(places);
    Class now = Class::None;
    if (!war::Pick(ask.cls, WornLocked(t), t.everFreed, g_sw.unlockAll, &now)) {
        if (status) *status = std::string(war::ClassTitle(ask.cls)) + " is locked.";
        return false;
    }
    g_saved.loadout = now;
    SaveLocked();
    if (now == Class::None) {
        Log("loadout: %s taken off", war::ClassName(ask.cls));
        if (status) *status = "No class worn.";
    } else {
        Log("loadout: %s chosen (%s)%s", war::ClassName(now), war::ProfileOf(now).text,
            g_sw.forcedSet ? "; wartable.txt's loadout line still wins" : "");
        if (!g_lookSaid) {
            g_lookSaid = true;
            Log("loadout: no Legends look for Jin yet (only enemies' looks are reachable): the look is skipped");
        }
        if (status) *status = std::string(war::ClassTitle(now)) + " worn: " + war::ProfileOf(now).text;
    }
    ApplyLocked(t);
    return true;
}

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"wartable.txt", &present);
    const war::Switch sw = war::ParseSwitch(text, present);
    {
        std::lock_guard lock(g_mu);
        const bool changed = sw.on != g_sw.on || sw.buffs != g_sw.buffs || sw.upgrades != g_sw.upgrades ||
                             sw.unlockAll != g_sw.unlockAll || sw.forcedSet != g_sw.forcedSet ||
                             sw.forced != g_sw.forced;
        g_sw = sw;
        if (changed && (sw.on || present)) {
            Log("wartable: wartable.txt %s (buffs %s, upgrades %s%s%s%s)", sw.on ? "on" : "off",
                sw.buffs ? "on" : "off", sw.upgrades ? "on" : "off", sw.unlockAll ? ", every class unlocked" : "",
                sw.forcedSet ? ", loadout " : "", sw.forcedSet ? war::ClassName(sw.forced) : "");
        }
    }
    if (!sw.on && !g_pageAdded) return;
    if (!g_pageAdded) {
        g_pageAdded = true;
        ingamemenu::AddPage(ingamemenu::kPageWar, Content, Row);  // "War" (one word a button)
    }
    if (!g_listening) {
        g_listening = true;
        tt::Book& book = TheBook();
        if (&book == &tt::WarTableOwnBook()) {
            Log("wartable: no liberation part in this build: the war's book stays empty");
        }
        book.Listen([](const tt::Change& c) {
            if (war::RaidHeld(c)) g_raidsPending.fetch_add(1, std::memory_order_relaxed);
        });
    }
    const std::vector<tt::Place> places = TheBook().Snapshot();
    const std::wstring folder = modsave::PlayerFolder();
    // The player's place for the map's ring: the camera's eye (overrun's, fresh within 3 s),
    // kept when it goes stale (the menu pauses the game), so the ring stays where you stood.
    float eye[3] = {}, yaw = 0.0f;
    const bool seen = overrun::LastView(eye, &yaw);
    std::lock_guard lock(g_mu);
    if (seen) {
        g_you.known = true;
        g_you.x = eye[0];
        g_you.y = eye[1];
        g_you.facing = true;
        g_you.yaw = yaw;
        g_youMs = GetTickCount64();
    }
    // The war table's save, once the mod's save folder is known (and again if it changes).
    if (!folder.empty() && folder + war::kSaveFile != g_savePath) {
        g_savePath = folder + war::kSaveFile;
        bool there = false;
        const std::string saved = ReadAll(g_savePath, &there);
        int bad = 0;
        g_saved = there ? war::LoadText(saved, &bad) : war::Saved{};
        Log("wartable: its save %s: loadout %s, %d raids held (%d lines not understood)",
            there ? "read" : "not there yet", war::ClassName(g_saved.loadout), g_saved.raidsHeld, bad);
    }
    const int raids = g_raidsPending.exchange(0, std::memory_order_relaxed);
    if (raids > 0) {
        g_saved.raidsHeld += raids;
        Log("wartable: %d raid(s) held (%d in all)", raids, g_saved.raidsHeld);
        SaveLocked();
    }
    ApplyLocked(war::Count(places));
}

// The feature table's row (docs/FEATURE-BASE.md): the switch's read from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "wartable"; }
    std::wstring_view Switch() const override { return L"wartable.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        wartable::ReadSwitch(v.Dir());
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

void AddMapLines(MapLinesFn lines) {
    std::lock_guard lock(g_mu);
    g_mapLines.push_back(std::move(lines));
}

void AddMapRows(const std::string& prefix, MapRowsFn rows, MapPickFn pick) {
    std::lock_guard lock(g_mu);
    g_mapRows.push_back(MapRows{prefix, std::move(rows), std::move(pick)});
    Log("wartable: the map view gains rows from another part (ids %s...)", prefix.c_str());
}

}  // namespace tsv::wartable
