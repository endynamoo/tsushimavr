#include "game/CampaignGame.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/Campaign.h"
#include "game/GearGame.h"
#include "game/KiLevelGame.h"
#include "game/TerritoryGame.h"
#include "game/WarTableGame.h"

namespace tsv::campaign {
namespace {

namespace tt = tsv::territory;

constexpr uint64_t kLookMs = 1000;
// A saved place the map has not shown yet this session may be a village still the Mongols': the chapter
// waits for it this long, then goes on without it (a place this version of the game no longer has).
constexpr uint64_t kUnreadMs = 60000;

std::atomic<int> g_cap{kGearMost};

std::mutex g_mutex;  // everything here
Progress g_progress;
std::string g_line;                // the War page's (empty: no book yet)
std::vector<std::string> g_lines;  // the game thread's, for the log

int CapNow() { return g_cap.load(std::memory_order_relaxed); }

// Beside the book's file (the control thread).
std::string SaveText() {
    std::lock_guard lock(g_mutex);
    return SaveProgress(g_progress);
}

void OnBookLoaded(const tt::LoadedBook& book, const std::string* text) {
    Progress p;
    const bool read = text && LoadProgress(*text, &p);
    {
        std::lock_guard lock(g_mutex);
        g_progress = p;
        g_line.clear();
    }
    Log("campaign: load %u: %s: chapter %d (%d region(s) taken back)", book.load,
        read ? "its progress read" : text ? "its progress file made no sense: worked out from the book"
                                          : "no progress beside this book: worked out from it",
        Chapter(p), p.regionsTaken);
}

std::vector<war::MapLine> Lines() {
    std::lock_guard lock(g_mutex);
    std::vector<war::MapLine> lines;
    if (!g_line.empty()) lines.push_back({g_line, ""});  // no picture: the line needs its room
    return lines;
}

}  // namespace

void ReadSwitch(const std::wstring& /*dir*/) {
    static bool joined = false;
    if (!joined) {
        joined = true;
        tt::BookWatcher w;
        w.ext = L".campaign";
        w.save = SaveText;
        w.loaded = OnBookLoaded;
        tt::WatchBook(w);
        wartable::AddMapLines(Lines);
        gear::SetGearCapSource(CapNow);
        Log("campaign: the gear caps by chapter are %s", kCapsApproved ? "on" : "a proposal: the cap stays 120 in every chapter");
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

Progress Reached() {
    std::lock_guard lock(g_mutex);
    return g_progress;
}

void NoteImage(bool gameplay, bool menu) {
    static uint64_t next = 0, unreadSince = 0;
    static uint32_t seenLoad = 0;
    uint32_t load = 0;
    if (!gameplay || menu || !tt::BookReady(&load)) return;
    const uint64_t now = GetTickCount64();
    if (load != seenLoad) {
        seenLoad = load;
        next = 0;
        unreadSince = 0;
    }
    if (now < next) return;
    next = now + kLookMs;
    // The whole step each second, not on the book's revision alone: the places' first readings (their
    // positions, so their regions) and ki_levels.txt's borders change it too, and it is 72 places.
    const std::vector<tt::Place> places = tt::Global().Snapshot();
    const int unread = Unread(places);
    if (unread && !unreadSince) unreadSince = now;
    if (places.empty() || (unread && now - unreadSince < kUnreadMs)) return;
    const kilevel::Config cfg = kilevel::ConfigNow();
    std::lock_guard lock(g_mutex);
    // The Khan's fall has no part that tells it yet (the new story's ending): never beaten here.
    const View v = Update(&g_progress, places, cfg, false);
    g_cap.store(v.cap, std::memory_order_relaxed);
    if (v.moved) {
        g_lines.push_back("campaign: CHAPTER " + std::to_string(v.chapter) + " reached (" +
                          std::to_string(g_progress.regionsTaken) + " region(s) taken back)");
    }
    if (v.line != g_line) {
        g_line = v.line;
        std::string s = "campaign: " + v.line + " Izuhara, Toyotama, Kamiagata:";
        for (const Tally& t : v.tally) s += " " + std::to_string(t.free) + "/" + std::to_string(t.places);
        if (unread) s += "; " + std::to_string(unread) + " saved place(s) not on this map, left out";
        g_lines.push_back(s);
    }
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "campaign"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        campaign::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        campaign::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::campaign
