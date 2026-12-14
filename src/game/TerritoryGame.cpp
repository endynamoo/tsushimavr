#include "game/TerritoryGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/Equipment.h"
#include "game/EquipmentGame.h"
#include "game/Fortress.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/SpawnSystem.h"

namespace tsv::territory {

Book& Global() {
    static Book book;
    return book;
}

namespace {

namespace lib = liberation;

constexpr const wchar_t* kSwitch = L"liberation.txt";
constexpr const wchar_t* kFolder = L"TsushimaVR Territory";
// The last book written: <folder>\current.txt (the stem only here: a literal file name ending
// in .txt reads as a switch to launcher_selftest).
constexpr const wchar_t* kCurrent = L"current";
constexpr uint64_t kReadEveryMs = 1500;     // the locations and the loop
constexpr uint64_t kQuietMs = 2000;         // the book written this long after its last change
constexpr uint64_t kSameLineMs = 2000;      // one transition line per place at most this often
constexpr int kMostHosts = 32;

// --- Shared between the threads -----------------------------------------------------------------

std::atomic<bool> g_on{false};
std::atomic<bool> g_inFreedTown{false};
std::atomic<uint32_t> g_loadSeq{0};   // the game thread: a new Jin (a load)
std::atomic<uint32_t> g_bookSeq{0};   // the control thread: the book is ready for that load

std::mutex g_mutex;                // everything below
lib::Settings g_settings;
std::vector<std::string> g_lines;  // the game thread's lines, written by the control thread
lib::Debounce g_debounce;
std::wstring g_dir;

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 2000) g_lines.push_back(line);
}

uint64_t Now() { return GetTickCount64(); }

// The book's transitions: a line each, and a write soon after.
void Listen() {
    static std::once_flag once;
    std::call_once(once, [] {
        Global().Listen([](const Change& c) {
            static std::mutex m;
            static lib::RateLimit limit;
            Place p;
            const bool known = Global().Get(c.id, &p);
            bool say = false;
            {
                std::lock_guard lock(m);
                say = limit.Allow(c.id * 8 + static_cast<uint64_t>(c.to), c.atMs, kSameLineMs);
            }
            if (say) {
                char b[96];
                std::snprintf(b, sizeof(b), " (%s -> %s)", StateName(c.from), StateName(c.to));
                Say("territory: " + (known ? p.name : "place " + occupation::Hex64(c.id)) + " " + StateName(c.to) +
                    " (" + c.why + ")" + b);
            }
            std::lock_guard lock(g_mutex);
            g_debounce.Mark(c.atMs);
        });
    });
}

// --- The book's files (the control thread) ---------------------------------------------------

std::string Narrow(const std::wstring& w) {
    if (w.empty()) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    std::string out(n > 0 ? static_cast<size_t>(n) : 0, '\0');
    if (n > 0) WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), out.data(), n, nullptr, nullptr);
    return out;
}

std::wstring Wide(const std::string& s) {
    if (s.empty()) return {};
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(n > 0 ? static_cast<size_t>(n) : 0, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

// Beside the player's saves (as equipment's records): the mod's save folder when in use, else
// <game>\TsushimaVR Save\<id>\ (never Documents: Steam Cloud). Empty before the game built it.
std::wstring Folder(const std::wstring& dir) {
    std::wstring player = modsave::PlayerFolder();
    if (player.empty() || dir.empty()) return {};
    if (modsave::ActiveWhere() == modsave::Where::Mod) return modsave::WithSlash(player) + kFolder + L"\\";
    while (!player.empty() && (player.back() == L'\\' || player.back() == L'/')) player.pop_back();
    const size_t cut = player.find_last_of(L"\\/");
    const std::wstring id = cut == std::wstring::npos ? player : player.substr(cut + 1);
    if (id.empty()) return {};
    return modsave::WithSlash(dir) + modsave::kFolderName + L"\\" + id + L"\\" + kFolder + L"\\";
}

bool WriteBook(const std::wstring& path, const char* why) {
    std::string err;
    const std::string text = Global().Save();
    if (!equipment::WriteAtomic(std::filesystem::path(path), text, &err)) {
        Log("territory: the book could NOT be written (%s, %s): %ls", why, err.c_str(), path.c_str());
        return false;
    }
    return true;
}

// The load's book, chosen and loaded; the game thread waits for it (g_bookSeq).
uint32_t g_handledLoad = 0;
uint64_t g_seenRevision = 0;  // the book's Revision() last written or loaded (fortress_react's levels)
uint32_t g_readsAtLastLoad = 0;
uint32_t g_handledWrites = 0;
bool g_firstLoad = true;

void OnLoad(const std::wstring& folder, uint32_t seq) {
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    const bool readSince = feed.reads != g_readsAtLastLoad;
    g_readsAtLastLoad = feed.reads;
    lib::Source src = lib::ChooseSource(feed.hooked, readSince, g_firstLoad);
    g_firstLoad = false;
    std::wstring file;
    if (src == lib::Source::SlotFile) {
        const std::string stem = lib::SlotStem(feed.lastRead);
        file = stem.empty() ? std::wstring() : folder + Wide(stem) + L".txt";
    } else if (src == lib::Source::Current) {
        file = folder + kCurrent + L".txt";
    }
    std::string text;
    bool loaded = false;
    if (!file.empty()) loaded = equipment::ReadText(std::filesystem::path(file), &text);
    if (src != lib::Source::Keep) {
        // Every place this book knew goes back to occupied first, then the file's states.
        Global().Load(lib::ResetText(Global().Snapshot()));
        int skipped = 0;
        if (loaded) skipped = Global().Load(text);
        const std::vector<Place> now = Global().Snapshot();
        Log("territory: load %u: %s%s%s: %zu place(s): %s%s", seq, lib::SourceText(src),
            src == lib::Source::SlotFile ? (" (" + feed.lastRead + ")").c_str() : "",
            file.empty() ? "" : (loaded ? ", read" : ", none yet: every place occupied"), now.size(),
            lib::Tally(now).c_str(), skipped ? (", " + std::to_string(skipped) + " line(s) not understood").c_str() : "");
    } else {
        Log("territory: load %u: the book %s (no save was read since the last load)", seq, lib::SourceText(src));
    }
    // Writes of the old book that waited are dropped: the new one is the game's now.
    {
        std::lock_guard lock(g_mutex);
        g_debounce.Done();
    }
    g_seenRevision = Global().Revision();
    g_handledWrites = feed.writes;
    g_bookSeq.store(seq, std::memory_order_release);
}

void Files(const std::wstring& dir) {
    const std::wstring folder = Folder(dir);
    const uint32_t load = g_loadSeq.load(std::memory_order_acquire);
    if (load != g_handledLoad) {
        g_handledLoad = load;
        if (load) {
            if (folder.empty()) {
                Log("territory: load %u: the game's save folder is not known yet: the book starts fresh, unsaved", load);
                g_bookSeq.store(load, std::memory_order_release);
            } else {
                OnLoad(folder, load);
            }
        }
    }
    if (folder.empty()) return;
    // The game wrote a slot: the book goes beside it, as it is now.
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (feed.writes != g_handledWrites) {
        g_handledWrites = feed.writes;
        const std::string stem = lib::SlotStem(feed.lastWritten);
        if (!stem.empty() && !Global().Snapshot().empty() &&
            WriteBook(folder + Wide(stem) + L".txt", feed.lastWritten.c_str())) {
            static uint64_t said = 0;
            const uint64_t now = Now();
            if (now - said > 60000) {
                said = now;
                Log("territory: the book saved with the game's %s (%s)", feed.lastWritten.c_str(),
                    lib::Tally(Global().Snapshot()).c_str());
            }
        }
    }
    // A change that is not a move (fortress_react.txt's levels and restore stages): written too.
    if (const uint64_t rev = Global().Revision(); rev != g_seenRevision) {
        g_seenRevision = rev;
        std::lock_guard lock(g_mutex);
        g_debounce.Mark(Now());
    }
    bool due = false;
    {
        std::lock_guard lock(g_mutex);
        due = g_debounce.Due(Now(), kQuietMs);
        if (due) g_debounce.Done();
    }
    if (due) WriteBook(folder + kCurrent + L".txt", "current");
}

// --- The game thread -------------------------------------------------------------------------------

uintptr_t g_jin = 0;
float g_jinAt[3] = {};
bool g_jinPlaced = false;
bool g_populated = false;
uint64_t g_nextRead = 0;
std::map<uint64_t, lib::Watch> g_watch;
bool g_saidNoRead = false;
lib::Settings g_now;  // this tick's settings

struct Seen {
    uint64_t id = 0;
    lib::Obs obs;
    const occupation::Location* loc = nullptr;
};

// The book's static facts from the game's locations: kind, name, place and region.
void Populate(const std::vector<occupation::Location>& locations) {
    std::vector<Place> places;
    std::map<uint64_t, bool> ids;
    for (const occupation::Location& l : locations) {
        Kind kind;
        if (l.classId != 0x116 || !l.dataRead || !l.posRead || !lib::KindOf(l.kind, &kind)) continue;
        const uint64_t id = IdOf(l);
        if (!id || ids.count(id)) continue;
        ids[id] = true;
        Place p;
        p.id = id;
        p.kind = kind;
        p.name = lib::NameOf(kind, l.kind, id, fortress::KindName(l.kind));
        p.x = l.pos[0];
        p.y = l.pos[1];
        p.z = l.pos[2];
        places.push_back(p);
    }
    lib::AssignRegions(&places, g_now.regionM);
    for (const Place& p : places) Global().Know(p);
    const std::vector<Place> all = Global().Snapshot();
    int n[4] = {};
    for (const Place& p : all) ++n[static_cast<int>(p.kind)];
    const std::map<int, int> regions = lib::RegionCamps(all);
    int lone = 0;
    for (const Place& p : all) lone += p.kind != Kind::Village && p.region < 0;
    Say("territory: " + std::to_string(places.size()) + " place(s) read from " + std::to_string(locations.size()) +
        " map locations: " + std::to_string(n[0]) + " camp(s), " + std::to_string(n[1]) + " village(s), " +
        std::to_string(n[2]) + " fortress(es); " + std::to_string(regions.size()) + " village region(s) hold camps, " +
        std::to_string(lone) + " camp(s)/fortress(es) in no region; the book: " + lib::Tally(all));
}

// Hostile fighters standing in a place: the game's own (enemies::HostileRostersNear) and the
// mod's (spawnsys). Within `camp` m of it, widened to reach Jin while he fights near it, so
// Mongols chasing him out of it still count.
int HostilesAt(const Place& p, float distM) {
    const float at[3] = {p.x, p.y, p.z};
    const float cm = (g_now.campM + std::min(distM, g_now.clearM)) * 100.0f;
    static enemies::HostileRoster found[kMostHosts];
    const int n = enemies::HostileRostersNear(at, cm, found, kMostHosts);
    int alive = 0;
    for (int i = 0; i < n; ++i) alive += found[i].hostile;
    return alive + spawnsys::HostileAliveNear(at, cm);
}

// A village just freed: its people (step 4).
void VillageFreed(const Place& p) {
    char b[200];
    if (g_now.repopulate) {
        std::snprintf(b, sizeof(b), "territory: %s: its villagers may come back (the game's own, let start while Jin is "
                      "within %.0f m of it)", p.name.c_str(), g_now.townM);
        Say(b);
    }
    if (g_now.villagers) {
        std::snprintf(b, sizeof(b), "territory: %s: would spawn 4 villager(s) at (%.0f, %.0f, %.0f) (our own villager "
                      "spawn is not built: logged only)", p.name.c_str(), p.x, p.y, p.z);
        Say(b);
    }
}

// Liberation.h's rules on every place of the book this tick, then the region's villages.
void Loop(const std::vector<occupation::Location>& locations, uint64_t now) {
    const uintptr_t jin = occupation::JinNow();
    float jinAt[3] = {};
    if (!jin || !occupation::PlaceOf(jin, jinAt)) return;
    std::memcpy(g_jinAt, jinAt, sizeof(g_jinAt));
    g_jinPlaced = true;
    std::map<uint64_t, const occupation::Location*> byId;
    for (const occupation::Location& l : locations) {
        Kind kind;
        if (l.classId != 0x116 || !l.dataRead || !lib::KindOf(l.kind, &kind)) continue;
        const uint64_t id = IdOf(l);
        if (id && !byId.count(id)) byId[id] = &l;
    }
    const std::vector<Place> book = Global().Snapshot();
    const std::map<int, int> regionCamps = lib::RegionCamps(book);
    bool inTown = false;
    for (const Place& p : book) {
        const auto it = byId.find(p.id);
        if (it == byId.end()) continue;
        const occupation::Location& l = *it->second;
        lib::Obs o;
        o.distM = lib::FlatMeters(jinAt[0], jinAt[1], p.x, p.y);
        const occupation::Task& t = l.task[occupation::kOccupied];
        o.mission = t.set && t.read ? t.state : -1;
        o.occupied = l.occupiedRead ? l.occupied : -9;
        if (o.distM <= g_now.leaveM && lib::MongolHeld(p.state)) o.alive = HostilesAt(p, o.distM);
        const auto rc = regionCamps.find(p.region);
        const bool regionRule = p.kind == Kind::Village && rc != regionCamps.end() && rc->second > 0;
        const lib::Step step = lib::Decide(p.state, regionRule, o, g_watch[p.id], g_now, now);
        State to = p.state;
        switch (step.act) {
            case lib::Act::Clear: to = State::Clearing; break;
            case lib::Act::Free: to = State::Freed; break;
            case lib::Act::Abandon: to = State::Occupied; break;
            default: break;
        }
        if (to != p.state) {
            if (Global().Move(p.id, to, step.why, now)) {
                if (to == State::Freed && p.kind == Kind::Village) VillageFreed(p);
            } else {
                Say(std::string("territory: ") + p.name + ": the move " + StateName(p.state) + " -> " + StateName(to) +
                    " was refused by the book");
            }
        }
        if (p.kind == Kind::Village && (to == State::Freed) && o.distM <= g_now.townM) inTown = true;
    }
    // Step 3: a region's village, once none of its camps is the Mongols' any more.
    std::map<uint64_t, int> counts;
    for (uint64_t id : lib::VillagesToFree(Global().Snapshot(), &counts)) {
        const std::string why = "its region's " + std::to_string(counts[id]) + " camp(s) and fortress(es) are free";
        Place p;
        if (Global().Move(id, State::Freed, why, now) && Global().Get(id, &p)) {
            VillageFreed(p);
            if (lib::FlatMeters(jinAt[0], jinAt[1], p.x, p.y) <= g_now.townM) inTown = true;
        }
    }
    const bool was = g_inFreedTown.exchange(inTown && g_now.repopulate, std::memory_order_relaxed);
    if (was != (inTown && g_now.repopulate)) {
        Say(inTown && g_now.repopulate ? "territory: Jin is in a freed village: its villagers may start again"
                                       : "territory: Jin left the freed village");
    }
}

void Tick(uint64_t now) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad)) {
        if (!g_saidNoRead) Say("territory: the map locations did not read (the game's code, or the world is not ready): waiting");
        g_saidNoRead = true;
        return;
    }
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) {
        if (!g_saidNoRead) {
            Say("territory: NOT run: " + std::to_string(bad) + " of " + std::to_string(locations.size()) +
                " map locations do not read as this build's");
        }
        g_saidNoRead = true;
        return;
    }
    g_saidNoRead = false;
    if (!g_populated) {
        g_populated = true;
        Populate(locations);
    }
    Loop(locations, now);
}

}  // namespace

uint64_t IdOf(const occupation::Location& l) {
    const occupation::Task& occ = l.task[occupation::kOccupied];
    if (occ.set && occ.read && occ.id && occ.id != ~0ull) return occ.id;
    const occupation::Task& free = l.task[occupation::kNotOccupied];
    if (free.set && free.read && free.id && free.id != ~0ull) return free.id;
    if (l.label != ~0ull && l.label) return l.label;
    return 0;
}

bool KeepsFreed(uint64_t id) {
    if (!id || !g_on.load(std::memory_order_relaxed)) return false;
    Place p;
    return Global().Get(id, &p) && lib::HeldByJin(p.state);
}

liberation::Settings Current() {
    std::lock_guard lock(g_mutex);
    return g_settings;
}

bool On() { return g_on.load(std::memory_order_relaxed); }

bool JinPlace(float out[3]) {
    if (!g_jinPlaced) return false;
    std::memcpy(out, g_jinAt, sizeof(g_jinAt));
    return true;
}

bool AbandonAtDeath(uint64_t id, const char* why) {
    Place p;
    if (!g_on.load(std::memory_order_relaxed) || !Global().Get(id, &p) || p.state != State::Clearing) return false;
    if (!Global().Move(id, State::Occupied, why, Now())) return false;
    // The attempt is over: its watch starts again (no "rode off" for the same attempt).
    g_watch.erase(id);
    return true;
}

bool JinInFreedTown() { return g_on.load(std::memory_order_relaxed) && g_inFreedTown.load(std::memory_order_relaxed); }

void ReadSwitch(const std::wstring& dir) {
    Listen();
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        const lib::Settings s = lib::Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("territory: liberation.txt %s; %d word(s) not understood", lib::Describe(s).c_str(), bad);
        }
        lastText = text;
        lastPresent = present;
        {
            std::lock_guard lock(g_mutex);
            g_settings = s;
            g_dir = dir;
        }
        g_on.store(s.on, std::memory_order_release);
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
    if (!g_on.load(std::memory_order_relaxed)) return;
    Files(dir);
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) {
        g_inFreedTown.store(false, std::memory_order_relaxed);
        return;
    }
    Listen();
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_jin) {
        g_jin = jin;
        g_populated = false;
        g_watch.clear();
        g_nextRead = 0;
        g_jinPlaced = false;
        g_inFreedTown.store(false, std::memory_order_relaxed);
        if (jin) g_loadSeq.fetch_add(1, std::memory_order_acq_rel);
    }
    if (!gameplay || menu || !jin) return;
    // The book for this load first (the control thread reads its file).
    const uint32_t load = g_loadSeq.load(std::memory_order_acquire);
    if (g_bookSeq.load(std::memory_order_acquire) != load) return;
    const uint64_t now = Now();
    if (now < g_nextRead) return;
    g_nextRead = now + kReadEveryMs;
    {
        std::lock_guard lock(g_mutex);
        g_now = g_settings;
    }
    Tick(now);
}

// The feature table's row (docs/FEATURE-BASE.md): liberation.txt's read, and every image.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "liberation"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        territory::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        territory::NoteImage(c.gameplay, c.menu);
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

}  // namespace tsv::territory
