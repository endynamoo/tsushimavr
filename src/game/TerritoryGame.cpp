#include "game/TerritoryGame.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/Equipment.h"
#include "game/EquipmentGame.h"
#include "game/Fortress.h"
#include "game/FortressGame.h"
#include "game/FortressReact.h"
#include "game/FortressReactGame.h"
#include "game/Liberation.h"
#include "game/LiberationPeople.h"
#include "game/ModSaveGame.h"
#include "game/MoreEnemies.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/QuestsGame.h"
#include "game/SpawnSystem.h"
#include "game/SpiritGame.h"
#include "game/StoryProbeGame.h"

namespace tsv::territory {

Book& Global() {
    static Book book;
    return book;
}

namespace {

namespace lib = liberation;
namespace ppl = liberation::people;

constexpr const wchar_t* kSwitch = L"liberation.txt";
constexpr const wchar_t* kFolder = L"TsushimaVR Territory";
// The last book written: <folder>\current.txt (the stem only here: a literal file name ending
// in .txt reads as a switch to launcher_selftest).
constexpr const wchar_t* kCurrent = L"current";
// Where the places are and which mission is each one's life (LiberationPeople.h KnownPlaces): one
// file for every save, the game's own data as read on this PC.
constexpr const wchar_t* kPlaces = L"places";
// The book in memory when a new game starts from the title (the last save's).
constexpr const wchar_t* kBefore = L"before_new_game";
constexpr uint64_t kReadEveryMs = 1500;     // the locations and the loop
constexpr uint64_t kQuietMs = 2000;         // the book written this long after its last change
constexpr uint64_t kSameLineMs = 2000;      // one transition line per place at most this often
constexpr int kMostHosts = 32;
constexpr float kUnbrokenM = 1500.0f;       // Unbroken softens the nearest dug-in place this near
constexpr float kBannerYawDeg = 20.0f;      // the ink banner's strip (as fortress_react's and raids')
constexpr float kBannerPitchDeg = -26.0f;
constexpr uint64_t kBannerMs = 6000;

// --- Shared between the threads -----------------------------------------------------------------

std::atomic<bool> g_on{false};
std::atomic<bool> g_inFreedTown{false};
std::atomic<uint32_t> g_loadSeq{0};   // the game thread: a new Jin (a load)
std::atomic<uint32_t> g_bookSeq{0};   // the control thread: the book is ready for that load
std::atomic<bool> g_loadTitle{false};    // that load is the title world's
std::atomic<uint32_t> g_loadReads{0};    // the slots the game had read by then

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

// A fall (to Freed, not a raid held), from the book's listener (any thread) to the game's thread.
struct FallNews {
    uint64_t id = 0;
    int fort = 0;  // its level when it fell (fortress_react sets it to 0 after)
    uint64_t atMs = 0;
    std::string why;
};
std::vector<FallNews> g_fallNews;  // g_mutex

// The other packages' verdict inputs (NoteSpotted ...), to the game's thread.
struct Hook {
    int kind = 0;  // 0 spotted, 1 relief arrived, 2 party, 3 a follower lost
    uint64_t id = 0;
    int n = 0;
};
std::vector<Hook> g_hooks;               // g_mutex
std::vector<FallListener> g_fallListeners;  // g_mutex

// Who may stand where (LiberationPeople.h): the places as known, and the ground made of them and
// the book. The control thread makes it (at a slot's read, a load, a change); the roster starts
// read it on any thread, so it is handed out whole and never changed.
ppl::KnownPlaces g_known;  // g_mutex
std::mutex g_groundMutex;  // only the pointer below: never held over anything else
std::shared_ptr<const ppl::Ground> g_ground = std::make_shared<const ppl::Ground>();

void Publish(ppl::Ground ground) {
    auto next = std::make_shared<const ppl::Ground>(std::move(ground));
    std::lock_guard lock(g_groundMutex);
    g_ground.swap(next);
}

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
            if (c.to == State::Freed && c.from != State::Raided && g_fallNews.size() < 64) {
                g_fallNews.push_back(FallNews{c.id, known ? p.fort : 0, c.atMs, c.why});
            }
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

// The parts beside the book (WatchBook): added at the start, then only read (the control thread).
constexpr size_t kMostWatchers = 8;
std::vector<BookWatcher> g_watchers;

// The book at <folder><stem>.txt, and its watchers' files beside it. `slot`: the game's slot it goes
// with (empty for the current book).
bool WriteBook(const std::wstring& folder, const std::wstring& stem, const std::string& slot, const char* why) {
    if (!slot.empty()) {
        for (const BookWatcher& w : g_watchers) {
            if (w.writing) w.writing(slot);
        }
    }
    const std::wstring path = folder + stem + L".txt";
    std::string err;
    const std::string text = Global().Save();
    if (!equipment::WriteAtomic(std::filesystem::path(path), text, &err)) {
        Log("territory: the book could NOT be written (%s, %s): %ls", why, err.c_str(), path.c_str());
        return false;
    }
    for (const BookWatcher& w : g_watchers) {
        if (!w.ext || !w.save) continue;
        const std::string beside = w.save();
        if (beside.empty()) continue;
        const std::wstring at = folder + stem + w.ext;
        if (!equipment::WriteAtomic(std::filesystem::path(at), beside, &err)) {
            Log("territory: a file beside the book could NOT be written (%s, %s): %ls", why, err.c_str(), at.c_str());
        }
    }
    return true;
}

// The load's book is in: its watchers, with their own files from beside it (`base`: the book's path
// without its extension, empty when no file was looked for).
void TellLoaded(const LoadedBook& book, const std::wstring& base) {
    for (const BookWatcher& w : g_watchers) {
        if (!w.loaded) continue;
        std::string text;
        const bool there = w.ext && !base.empty() && equipment::ReadText(std::filesystem::path(base + w.ext), &text);
        w.loaded(book, there ? &text : nullptr);
    }
}

// The load's book, chosen and loaded; the game thread waits for it (g_bookSeq).
uint32_t g_handledLoad = 0;
uint64_t g_seenRevision = 0;  // the book's Revision() last written or loaded (fortress_react's levels)
uint32_t g_readsAtLastLoad = 0;
uint32_t g_handledWrites = 0;
bool g_firstLoad = true;
bool g_titleBefore = false;    // the last load was the title world's
uint32_t g_peekedReads = 0;    // the slot reads whose book was already looked at for its people

std::atomic<bool> g_groundAsked{false};  // liberation.txt changed

// The ground of the book in memory. The control thread.
uint64_t g_groundBook = ~0ull, g_groundKnown = ~0ull;  // the revisions it was made of
bool g_groundTitle = false;                            // the title world: no save's people

void GroundNow(const char* from) {
    std::lock_guard lock(g_mutex);
    g_groundBook = Global().Revision();
    g_groundKnown = g_known.Revision();
    Publish(ppl::Build(Global().Snapshot(), g_known, g_settings, false, from));
}

// The game read a slot: the world it loads next starts its rosters seconds before the player is
// in it (bout 410: the slot read at 12:22:00.599, the load seen at 12:22:03.632, some 210 villagers
// asked for between), so its book is read now, for its people only. The book itself still loads
// with the load.
void PeekSlot(const std::wstring& folder, const equipment::SlotFeed& feed) {
    const std::string stem = lib::SlotStem(feed.lastRead);
    std::string text;
    const bool there = !stem.empty() && equipment::ReadText(std::filesystem::path(folder + Wide(stem) + L".txt"), &text);
    Book slot;
    if (there) slot.Load(text);
    ppl::Ground ground;
    size_t known = 0;
    {
        std::lock_guard lock(g_mutex);
        ground = ppl::Build(slot.Snapshot(), g_known, g_settings, true, "the slot being loaded");
        known = g_known.Count();
    }
    int yours = 0;
    for (const ppl::Spot& t : ground.spots) yours += ppl::Yours(t.phase);
    Log("territory: people: the game reads %s: its book looked at for the people of the load: %d place(s) yours of %zu, "
        "%zu life mission(s) known of %zu place(s)%s%s",
        feed.lastRead.c_str(), yours, ground.spots.size(), ground.life.size(), known,
        ground.ready ? "" : "; nobody comes: ", ground.ready ? "" : ground.why);
    g_groundTitle = false;
    Publish(std::move(ground));
}

// The places' file: read once the folder is known, written after a change.
void PlacesFile(const std::wstring& folder) {
    static bool read = false;
    static uint64_t written = 0;
    const std::filesystem::path path(folder + kPlaces + L".txt");
    if (!read) {
        read = true;
        std::string text;
        if (equipment::ReadText(path, &text)) {
            std::lock_guard lock(g_mutex);
            const uint64_t was = g_known.Revision();
            const int bad = g_known.Load(text);
            written = was ? was : g_known.Revision();  // only the file's own places: nothing to write
            Log("territory: people: %zu place(s) known from before (%d surely placed), %d line(s) not understood",
                g_known.Count(), g_known.Sure(), bad);
        } else {
            Log("territory: people: no places known yet: they are read at the first load, so the people of a freed "
                "place come when you ride to it, or from the next load on");
        }
    }
    std::string text;
    {
        std::lock_guard lock(g_mutex);
        if (g_known.Revision() == written) return;
        written = g_known.Revision();
        text = g_known.Text();
    }
    std::string err;
    if (!equipment::WriteAtomic(path, text, &err)) {
        Log("territory: people: the known places could NOT be written: %s", err.c_str());
    }
}

void OnLoad(const std::wstring& folder, uint32_t seq) {
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    // The reads as they stood when this load's pawn appeared (the game's thread), not as they stand
    // now: "Continue" may read its slot before this thread comes to the title's load (bout 410: 0.3 s
    // after it), and counted here it would leave the next load looking like a new game.
    const uint32_t reads = g_loadReads.load(std::memory_order_relaxed);
    const bool readSince = reads != g_readsAtLastLoad;
    g_readsAtLastLoad = reads;
    const bool title = g_loadTitle.load(std::memory_order_relaxed);
    const bool newGame = g_titleBefore && !title;  // out of the title into a world, if no slot was read
    lib::Source src = lib::ChooseSource(feed.hooked, readSince, g_firstLoad, newGame);
    if (src == lib::Source::Fresh && newGame) {
        const bool kept = Global().Snapshot().empty() || WriteBook(folder, kBefore, std::string(), "before a new game");
        Log("territory: load %u: a new game (no save read since the title): its book starts fresh; the last save's is "
            "%s", seq, kept ? "kept beside the others (before_new_game)" : "NOT kept (the file could not be written)");
    }
    g_firstLoad = false;
    g_titleBefore = title;
    LoadedBook book;
    book.load = seq;
    book.source = src;
    std::wstring base;  // the book's file without its extension
    if (src == lib::Source::SlotFile) {
        book.slot = lib::SlotStem(feed.lastRead);
        base = book.slot.empty() ? std::wstring() : folder + Wide(book.slot);
    } else if (src == lib::Source::Current) {
        base = folder + kCurrent;
    }
    const std::wstring file = base.empty() ? std::wstring() : base + L".txt";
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
        TellLoaded(book, base);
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
    // Its people. The title world shows the last save's, and a new game from it reads no slot: nobody
    // comes until one is read (unless "Continue" read one already).
    if (title && g_peekedReads <= reads) {
        g_groundTitle = true;
        Publish(ppl::NotReady("the title: no save read yet"));
    } else if (!title) {
        g_groundTitle = false;
        GroundNow("the book in play");
    }
    g_bookSeq.store(seq, std::memory_order_release);
}

// The phases (Territory.h PhaseOf): a line for each place whose phase changed (a move, a level, a
// restore stage), a summary after each load's book and every 10 min. The control thread.
std::map<uint64_t, Phase> g_phases;
uint32_t g_phaseLoad = 0;
uint64_t g_phaseSummaryAt = 0;

void Phases() {
    const uint32_t load = g_bookSeq.load(std::memory_order_acquire);
    if (!load) return;
    const std::vector<Place> places = Global().Snapshot();
    const uint64_t now = Now();
    if (load != g_phaseLoad) {
        g_phaseLoad = load;
        g_phases.clear();
        for (const Place& p : places) g_phases[p.id] = PhaseOf(p);
        g_phaseSummaryAt = now + 600000;
        Log("territory: phases (load %u): %s", load, PhaseLine(CountPhases(places)).c_str());
        return;
    }
    for (const Place& p : places) {
        const Phase ph = PhaseOf(p);
        const auto it = g_phases.find(p.id);
        if (it == g_phases.end()) {
            g_phases[p.id] = ph;
            continue;
        }
        if (it->second == ph) continue;
        Log("territory: phase: %s: %s -> %s (held by %s)", p.name.c_str(), PhaseName(it->second), PhaseName(ph),
            HolderName(HolderOf(ph)));
        it->second = ph;
    }
    if (now >= g_phaseSummaryAt) {
        g_phaseSummaryAt = now + 600000;
        Log("territory: phases: %s", PhaseLine(CountPhases(places)).c_str());
    }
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
    PlacesFile(folder);
    // The game wrote a slot: the book goes beside it, as it is now.
    const equipment::SlotFeed feed = equipment::SlotFeedNow();
    if (feed.hooked && feed.reads != g_peekedReads) {
        g_peekedReads = feed.reads;
        PeekSlot(folder, feed);
    }
    if (feed.writes != g_handledWrites) {
        g_handledWrites = feed.writes;
        const std::string stem = lib::SlotStem(feed.lastWritten);
        if (!stem.empty() && !Global().Snapshot().empty() &&
            WriteBook(folder, Wide(stem), stem, feed.lastWritten.c_str())) {
            static uint64_t said = 0;
            const uint64_t now = Now();
            if (now - said > 60000) {
                said = now;
                Log("territory: the book saved with the game's %s (%s)", feed.lastWritten.c_str(),
                    lib::Tally(Global().Snapshot()).c_str());
            }
        }
    }
    // The ground follows the book and what is known of the places. Not between a slot's read and its
    // load: the book in memory is still the world's before it.
    const bool settled = load && !g_groundTitle && feed.reads == g_readsAtLastLoad;
    if (settled) {
        bool moved = false;
        {
            std::lock_guard lock(g_mutex);
            moved = g_groundBook != Global().Revision() || g_groundKnown != g_known.Revision();
        }
        if (moved || g_groundAsked.exchange(false, std::memory_order_relaxed)) GroundNow("the book in play");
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
    if (due) WriteBook(folder, kCurrent, std::string(), "current");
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
// The garrison's count per place this load (lib::CountBy): seen by its mission, and the last said.
struct GarrisonSeen {
    bool byMission = false;
    int rosters = 0;
    int said = -1;  // the lib::Count last logged
};
std::map<uint64_t, GarrisonSeen> g_garrisonSeen;
// The attempts (lib::Attempt): kept over loads (a death reloads), dropped when the place falls.
std::map<uint64_t, lib::Attempt> g_attempts;

struct Seen {
    uint64_t id = 0;
    lib::Obs obs;
    const occupation::Location* loc = nullptr;
};

// The book's static facts from the game's locations: kind, name, place and region.
void Populate(const std::vector<occupation::Location>& locations) {
    std::vector<Place> places;
    std::map<uint64_t, bool> ids;
    float jinAt[3] = {};
    const uintptr_t jin = occupation::JinNow();
    const bool haveJin = jin && occupation::PlaceOf(jin, jinAt);
    int lives = 0, followed = 0;
    std::map<uint64_t, bool> sureOf;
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
        // Where it is and whose life it has, kept for the people (LiberationPeople.h).
        ppl::Known k;
        k.id = id;
        k.kind = kind;
        k.x = p.x, k.y = p.y, k.z = p.z;
        const occupation::Task& occ = l.task[occupation::kOccupied];
        const occupation::Task& life = l.task[occupation::kNotOccupied];
        if (occ.set && occ.read) k.slot = occ.slot;
        if (life.set && life.read && life.headRead && life.id != id &&
            occupation::NodeMissionKind(life) == fortress::kMsnkAmbient) {
            k.life = life.id;
        }
        if (const int town = fortressreact::TownOf(id); town >= 0) {
            k.life = fortressreact::kTowns[town].cleared;
            k.shops = fortressreact::kTowns[town].shops;
        }
        lives += k.life != 0;
        const bool away = haveJin && lib::FlatMeters(p.x, p.y, jinAt[0], jinAt[1]) > ppl::kFollowM;
        {
            std::lock_guard lock(g_mutex);
            g_known.Note(k, away);
            // A marker read beside the player may be following them: its sure place, if there is one
            // (bout 409: a freed farmstead read 99 m off, at the player's side).
            const ppl::Known* sure = g_known.Find(id);
            sureOf[id] = sure && sure->sure;
            if (sure && sure->sure && lib::FlatMeters(p.x, p.y, sure->x, sure->y) > ppl::kSameM) {
                ++followed;
                p.x = sure->x, p.y = sure->y, p.z = sure->z;
            }
        }
        places.push_back(p);
    }
    lib::AssignRegions(&places, g_now.regionM);
    int moved = 0;
    std::string movedNames;
    for (const Place& p : places) {
        const float drift = Global().Know(p);
        // Its first place this launch was read beside the player, and it is surely known now.
        if (drift > ppl::kSameM && sureOf[p.id]) {
            Global().SetPlace(p.id, p.x, p.y, p.z);
            continue;
        }
        if (drift > 30.0f) {
            ++moved;
            if (moved <= 3) movedNames += (movedNames.empty() ? "" : ", ") + p.name + " " + std::to_string(static_cast<int>(drift)) + " m";
        }
    }
    if (moved) {
        Say("territory: " + std::to_string(moved) + " marker(s) read away from their first place this load (" + movedNames +
            (moved > 3 ? ", ..." : "") + "): each keeps its first place (a marker can follow the onryō after a reload)");
    }
    if (followed) {
        Say("territory: " + std::to_string(followed) + " marker(s) read away from where they were surely read before: "
            "the sure place is used");
    }
    {
        std::lock_guard lock(g_mutex);
        g_lines.push_back("territory: people: " + std::to_string(lives) + " place(s) with a life mission of their own; " +
                          std::to_string(g_known.Sure()) + " of " + std::to_string(g_known.Count()) + " surely placed");
    }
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
        std::snprintf(b, sizeof(b), "territory: %s: its people may come back (the game's own, as its life mission starts "
                      "them: %d%% now, more as it is restored)", p.name.c_str(), g_now.peopleFreed);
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
    // The garrison by mission (FortressGame.h), read once this tick and only if a place needs it.
    fortress::GarrisonReading garrisons;
    bool garrisonsRead = false;
    for (const Place& p : book) {
        const auto it = byId.find(p.id);
        if (it == byId.end()) continue;
        const occupation::Location& l = *it->second;
        lib::Obs o;
        o.distM = lib::FlatMeters(jinAt[0], jinAt[1], p.x, p.y);
        const occupation::Task& t = l.task[occupation::kOccupied];
        o.mission = t.set && t.read ? t.state : -1;
        o.occupied = l.occupiedRead ? l.occupied : -9;
        if (o.distM <= g_now.clearM) Global().SetLastVisit(p.id, now);  // the threat's heat clock (book v3)
        std::string countWhy;
        if (o.distM <= g_now.leaveM && lib::MongolHeld(p.state)) {
            if (!garrisonsRead && !g_now.byDistance) garrisons = fortress::GarrisonsByMission(jinAt);
            garrisonsRead = true;
            GarrisonSeen& gs = g_garrisonSeen[p.id];
            const auto g = garrisons.byMission.find(p.id);
            const int rosters = g == garrisons.byMission.end() ? 0 : g->second.rosters;
            const lib::Count how = lib::CountBy(g_now.byDistance, garrisons.ready, garrisons.complete, rosters, gs.byMission);
            const float at[3] = {p.x, p.y, p.z};
            const int ours = how == lib::Count::ByMission || how == lib::Count::MissionDead
                                 ? spawnsys::HostileAliveNear(at, g_now.campM * 100.0f)
                                 : 0;
            switch (how) {
                case lib::Count::ByMission:
                    o.alive = g->second.standing + ours;
                    gs.byMission = true;
                    gs.rosters = std::max(gs.rosters, rosters);
                    break;
                case lib::Count::MissionDead: o.alive = ours; break;
                case lib::Count::ByDistance: o.alive = HostilesAt(p, o.distM); break;
                case lib::Count::Unknown: o.alive = -1; break;
            }
            countWhy = how == lib::Count::ByDistance ? std::string("by distance")
                                                     : "by mission: " + std::to_string(gs.rosters) + " roster(s)";
            const bool sayIt = how != lib::Count::ByDistance || o.distM <= g_now.clearM;
            if (sayIt && gs.said != static_cast<int>(how)) {
                gs.said = static_cast<int>(how);
                char b[320];
                std::snprintf(b, sizeof(b),
                              "territory: %s: its garrison counted %s: %d roster(s) of its mission, %d standing "
                              "(the mod's own near: %d), %.0f m away%s%s",
                              p.name.c_str(), lib::CountName(how), rosters, o.alive, ours, o.distM,
                              garrisons.ready ? "" : "; the mission reading: ", garrisons.ready ? "" : garrisons.why);
                Say(b);
            }
        }
        // The attempt: the alarm of its encounters while it is being cleared (Unseen, Swift).
        if (p.state == State::Clearing && o.distM <= g_now.clearM && g_now.rewards) {
            lib::Attempt& a = g_attempts[p.id];
            if (!a.open) lib::BeginStint(a, now);  // a place the book loaded mid-fight
            const float at[3] = {p.x, p.y, p.z};
            const int was = a.maxAlarm;
            // The held alarm (AlarmHold.h): a level the game puts back at once costs nobody Unseen.
            lib::NoteAlarm(a, fortress::HeldAlarm(p.id, at, g_now.campM * 100.0f).held, now);
            if (was < 2 && a.maxAlarm >= 2) {
                char b[240];
                std::snprintf(b, sizeof(b),
                              "territory: %s: its alarm is up (%s): Unseen lost; Swift if it falls within %.0f s",
                              p.name.c_str(), fortress::AlarmName(a.maxAlarm), g_now.swiftS);
                Say(b);
            }
        }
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
        std::string why = step.why;
        if (step.act == lib::Act::Free && !countWhy.empty() && why == "its garrison is dead") why += ", " + countWhy;
        if (to != p.state) {
            if (Global().Move(p.id, to, why, now)) {
                if (to == State::Clearing) lib::BeginStint(g_attempts[p.id], now);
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
        Say(inTown && g_now.repopulate ? "territory: Jin is in a freed village: people nobody can place may start too"
                                       : "territory: Jin left the freed village");
    }
}

// The onryō died (spirit::OnDeath, the game's thread): every place being cleared within `leave`
// m, and every Mongol place within `clear` m, is no longer Unbroken this session (the attempts are
// kept over the reload that follows).
void OnJinDeath(spirit::DeathEvent e, uintptr_t /*jin*/) {
    if (e != spirit::DeathEvent::Died || !g_on.load(std::memory_order_relaxed) || !g_jinPlaced) return;
    int n = 0;
    std::string names;
    for (const Place& p : Global().Snapshot()) {
        const float d = lib::FlatMeters(g_jinAt[0], g_jinAt[1], p.x, p.y);
        const bool at = (p.state == State::Clearing && d <= g_now.leaveM) || (lib::MongolHeld(p.state) && d <= g_now.clearM);
        if (!at) continue;
        lib::Attempt& a = g_attempts[p.id];
        ++a.deaths;
        ++n;
        if (n <= 3) names += (names.empty() ? "" : ", ") + p.name + " (" + std::to_string(a.deaths) + " this session)";
    }
    if (n) Say("territory: a death at " + names + (n > 3 ? ", ..." : "") + ": not Unbroken there this session");
}

// The verdict inputs from the other packages (WP3, WP6), to their attempt. `id` 0: the place
// being cleared nearest the onryō.
void TakeHooks() {
    std::vector<Hook> hooks;
    {
        std::lock_guard lock(g_mutex);
        hooks.swap(g_hooks);
    }
    if (hooks.empty()) return;
    const std::vector<Place> book = Global().Snapshot();
    for (const Hook& h : hooks) {
        uint64_t id = h.id;
        if (!id && g_jinPlaced) {
            float best = g_now.leaveM;
            for (const Place& p : book) {
                const float d = lib::FlatMeters(g_jinAt[0], g_jinAt[1], p.x, p.y);
                if (p.state == State::Clearing && d <= best) {
                    best = d;
                    id = p.id;
                }
            }
        }
        Place p;
        if (!id || !Global().Get(id, &p)) continue;
        lib::Attempt& a = g_attempts[id];
        const char* what = "";
        switch (h.kind) {
            case 0: what = a.spotted ? "" : "SPOTTED: Unseen lost"; a.spotted = true; break;
            case 1: what = a.reliefArrived ? "" : "relief arrived: Swift lost"; a.reliefArrived = true; break;
            case 2: a.party = std::max(0, h.n); break;
            case 3: ++a.followersLost; what = "a follower lost: Warband lost"; break;
            default: break;
        }
        if (*what) Say("territory: " + p.name + ": " + what);
    }
}

// The falls the book's listener queued: judged, bannered, Unbroken's neighbour softened, then
// handed to the fall listeners. The game's thread.
void TakeFalls(uint64_t now) {
    std::vector<FallNews> news;
    std::vector<FallListener> listeners;
    {
        std::lock_guard lock(g_mutex);
        news.swap(g_fallNews);
        if (!news.empty()) listeners = g_fallListeners;
    }
    for (const FallNews& n : news) {
        Place p;
        if (!Global().Get(n.id, &p)) continue;
        lib::Fall f;
        f.id = n.id;
        f.name = p.name;
        f.kind = p.kind;
        f.fortBefore = n.fort;
        f.atMs = n.atMs ? n.atMs : now;
        const auto at = g_attempts.find(n.id);
        if (g_now.rewards && at != g_attempts.end()) f.verdict = lib::Judge(at->second, f.atMs, g_now.swiftS);
        const std::string shortName = fortressreact::ShortName(p.name);
        std::string effect;
        if (g_now.rewards && f.verdict.unbroken && fortressreact::LevelsReal()) {
            float d = 0.0f;
            const std::vector<Place> book = Global().Snapshot();
            const uint64_t target = fortressreact::UnbrokenTarget(book, n.id, kUnbrokenM, &d);
            Place q;
            if (target && Global().Get(target, &q) && q.fort > 0 && Global().SetFort(target, q.fort - 1)) {
                char b[200];
                std::snprintf(b, sizeof(b), "; Unbroken: %s %.0f m away dug in %d -> %d", q.name.c_str(), d, q.fort,
                              q.fort - 1);
                effect = b;
            } else {
                effect = "; Unbroken: no dug-in place within 1.5 km to soften";
            }
        }
        // A loud fall leaves heat for the raids' threat (book v3; the relief director's own heat, WP3,
        // replaces this coarse reading): Critical 60, Alarmed 30, else 0 [guess].
        int heat = 0;
        if (at != g_attempts.end()) heat = at->second.maxAlarm >= 3 ? 60 : (at->second.maxAlarm >= 2 ? 30 : 0);
        Global().SetHeat(n.id, heat * 1000);
        Global().SetLastVisit(n.id, now);
        const std::string verdicts = lib::VerdictText(f.verdict);
        char b[512];
        std::snprintf(b, sizeof(b), "territory: FALL: %s (%s, was dug in %d): %s; heat left %d%s", p.name.c_str(),
                      n.why.c_str(), n.fort,
                      !g_now.rewards ? "no verdicts (no_rewards)"
                      : !f.verdict.judged ? "no fight seen to judge"
                      : verdicts.empty() ? "no verdict earned" : verdicts.c_str(),
                      heat, effect.c_str());
        Say(b);
        const std::string banner = lib::FallBanner(shortName, f.verdict);
        quests::ShowBanner("territory", banner, kBannerMs, kBannerYawDeg, kBannerPitchDeg);
        Say("territory: banner: \"" + banner + "\"");
        if (at != g_attempts.end()) g_attempts.erase(at);
        g_garrisonSeen.erase(n.id);
        for (const FallListener& l : listeners) l(f);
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

std::shared_ptr<const liberation::people::Ground> PeopleGround() {
    std::lock_guard lock(g_groundMutex);
    return g_ground;
}

uint32_t SlotReads() { return equipment::SlotFeedNow().reads; }

bool JinInFreedTown() { return g_on.load(std::memory_order_relaxed) && g_inFreedTown.load(std::memory_order_relaxed); }

namespace {
void PushHook(int kind, uint64_t id, int n) {
    std::lock_guard lock(g_mutex);
    if (g_hooks.size() < 256) g_hooks.push_back(Hook{kind, id, n});
}
}  // namespace

void NoteSpotted(uint64_t id) { PushHook(0, id, 0); }
void NoteReliefArrived(uint64_t id) { PushHook(1, id, 0); }
void NoteParty(uint64_t id, int followers) { PushHook(2, id, followers); }
void NoteFollowerLost(uint64_t id) { PushHook(3, id, 0); }

void ListenFalls(FallListener listener) {
    std::lock_guard lock(g_mutex);
    g_fallListeners.push_back(std::move(listener));
}

void WatchBook(const BookWatcher& watcher) {
    if (g_watchers.size() < kMostWatchers) {
        g_watchers.push_back(watcher);
    } else {
        Log("territory: a part beside the book was NOT added: %zu already", g_watchers.size());
    }
}

bool BookReady(uint32_t* number) {
    const uint32_t load = g_loadSeq.load(std::memory_order_acquire);
    if (number) *number = load;
    return load != 0 && g_jin != 0 && g_on.load(std::memory_order_relaxed) &&
           g_bookSeq.load(std::memory_order_acquire) == load;
}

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
        g_groundAsked.store(true, std::memory_order_relaxed);
        if (!s.on) Publish(ppl::NotReady("liberation.txt is off"));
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
    Phases();
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) {
        g_inFreedTown.store(false, std::memory_order_relaxed);
        return;
    }
    Listen();
    static bool deathHeard = false;
    if (!deathHeard) {
        deathHeard = true;
        spirit::OnDeath(&OnJinDeath);
    }
    const uintptr_t jin = occupation::JinNow();
    if (jin != g_jin) {
        g_jin = jin;
        g_populated = false;
        g_watch.clear();
        g_garrisonSeen.clear();
        g_nextRead = 0;
        g_jinPlaced = false;
        g_inFreedTown.store(false, std::memory_order_relaxed);
        if (jin) {
            g_loadTitle.store(storyprobe::InTitleWorld(), std::memory_order_relaxed);
            g_loadReads.store(equipment::SlotFeedNow().reads, std::memory_order_relaxed);
            g_loadSeq.fetch_add(1, std::memory_order_acq_rel);
        }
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
    TakeHooks();
    Tick(now);
    TakeFalls(now);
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
