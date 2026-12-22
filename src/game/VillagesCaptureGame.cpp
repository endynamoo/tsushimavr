#include "game/VillagesCaptureGame.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <filesystem>
#include <map>
#include <mutex>
#include <system_error>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"
#include "game/Equipment.h"
#include "game/Fortress.h"
#include "game/KiLevel.h"
#include "game/Liberation.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/OverrunGame.h"
#include "game/QuestsGame.h"
#include "game/TerritoryGame.h"
#include "game/VillagesCapture.h"

namespace tsv::villagescapture {
namespace {

constexpr const wchar_t* kSwitch = L"villages_capture.txt";  // the switch, and the file's own name too
constexpr const wchar_t* kFolder = L"TsushimaVR Territory";
constexpr uint64_t kReadEveryMs = 15000;
constexpr uint64_t kRetryWriteMs = 10000;

std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_chords{0};  // the XR thread's count of stick chords

struct HereAsk {
    bool placed = false;  // false: the place did not read
    Spot at;
    bool hasYaw = false;
    float yawDeg = 0.0f;
};

std::mutex g_lock;             // the four below: from the game's thread to the control thread
bool g_haveReading = false;
Reading g_reading;             // the last pass (borders not set)
std::vector<HereAsk> g_heres;
int g_unreadable = 0;          // locations of the last pass that did not read as this build's

// --- The game's thread -------------------------------------------------------------------------------

uint64_t g_nextRead = 0;
uint32_t g_chordsSeen = 0;
std::map<uint64_t, std::string> g_names;  // label id -> the game's text

// A name found is kept; one not found is asked for again at the next pass (the texts may load later).
std::string NameFor(uint64_t label) {
    if (!label || label == ~0ull) return {};
    std::string& name = g_names[label];
    if (name.empty()) name = quests::GameText(label);
    return name;
}

// The map's villages and fortresses (with the ids and areas the territory book gives them) and the
// vendors among the same locations.
bool TakeReading(Reading* r, int* bad) {
    std::vector<occupation::Location> locations;
    if (!occupation::ReadLocations(&locations, bad) ||
        occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - *bad, *bad)) {
        return false;
    }
    std::vector<territory::Place> places;
    std::map<uint64_t, const occupation::Location*> from;
    for (const occupation::Location& l : locations) {
        if (l.classId != 0x116 || !l.dataRead || !l.posRead || !territory::Book::RealSpot(l.pos[0], l.pos[1])) continue;
        if (VendorKind(l.kind)) {
            r->vendors.push_back({l.kind, fortress::KindName(l.kind), {l.pos[0], l.pos[1], l.pos[2]}});
            continue;
        }
        territory::Kind kind;
        if (!liberation::KindOf(l.kind, &kind) || (kind != territory::Kind::Village && kind != territory::Kind::Fortress)) continue;
        const uint64_t id = territory::IdOf(l);
        if (!id || from.count(id)) continue;
        from[id] = &l;
        territory::Place p;
        p.id = id;
        p.kind = kind;
        p.x = l.pos[0];
        p.y = l.pos[1];
        p.z = l.pos[2];
        places.push_back(p);
    }
    if (places.empty()) return false;
    liberation::AssignRegions(&places, territory::Current().regionM);
    for (const territory::Place& t : places) {
        const occupation::Location& l = *from[t.id];
        Place p;
        p.id = t.id;
        p.fortress = t.kind == territory::Kind::Fortress;
        p.name = NameFor(l.label);
        p.area = t.region;
        p.at = {t.x, t.y, t.z};
        p.type = fortress::KindName(l.kind);
        r->places.push_back(p);
    }
    return true;
}

// --- The control thread -------------------------------------------------------------------------------

std::wstring g_folderSaid;   // the folder the file was last written in (a line when it changes)
Capture g_session;           // this folder's file as it should be: the file's own lines and this session's
bool g_loaded = false;       // ... read from it
bool g_dirty = false;
uint64_t g_nextWrite = 0;
bool g_saidWait = false, g_saidReadFail = false, g_saidWriteFail = false;

// Beside the player's saves, as the territory book (TerritoryGame.cpp Folder).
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

// The file as it is into g_session, once per folder. False: it is there but could not be read, so
// nothing may be written over it.
bool LoadOnce(const std::wstring& path) {
    if (g_loaded) return true;
    std::error_code ec;
    std::string text;
    if (std::filesystem::exists(std::filesystem::path(path), ec)) {
        if (!equipment::ReadText(std::filesystem::path(path), &text)) return false;
    } else if (ec) {
        return false;
    }
    g_session = Parse(text);
    g_loaded = true;
    if (!text.empty()) {
        Log("villages capture: the file holds %zu place(s), %zu vendor(s), %zu here spot(s), %zu other line(s): added to, never replaced",
            g_session.places.size(), g_session.vendors.size(), g_session.heres.size(), g_session.kept.size());
    }
    return true;
}

void TakeHeres(const std::vector<HereAsk>& asks) {
    for (const HereAsk& a : asks) {
        if (!a.placed) {
            Log("villages capture: here: not in play, or the player's place did not read: nothing logged");
            continue;
        }
        const int n = AddHere(&g_session, a.at, a.hasYaw, a.yawDeg);
        if (!n) {
            Log("villages capture: here: the file already holds %zu spots: nothing logged", kMostHeres);
            continue;
        }
        g_dirty = true;
        Log("villages capture: %s%s", HereText(g_session.heres.back()).c_str(),
            a.hasYaw ? "" : " (the view did not read: no facing)");
    }
}

}  // namespace

void NoteChord() {
    if (g_on.load(std::memory_order_relaxed)) g_chords.fetch_add(1, std::memory_order_relaxed);
}

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    const bool play = gameplay && !menu;
    const uint32_t chords = g_chords.load(std::memory_order_relaxed);
    if (chords != g_chordsSeen) {
        g_chordsSeen = chords;
        HereAsk a;
        float at[3] = {}, eye[3] = {}, yaw = 0.0f;
        const uintptr_t jin = play ? occupation::JinNow() : 0;
        if (jin && occupation::PlaceOf(jin, at)) {
            a.placed = true;
            a.at = {at[0], at[1], at[2]};
            a.hasYaw = overrun::LastView(eye, &yaw);
            a.yawDeg = yaw * 57.29578f;
        }
        std::lock_guard lock(g_lock);
        if (g_heres.size() < 16) g_heres.push_back(a);
    }
    if (!play) return;
    const uint64_t now = GetTickCount64();
    if (now < g_nextRead) return;
    g_nextRead = now + kReadEveryMs;
    Reading r;
    int bad = 0;
    if (!TakeReading(&r, &bad)) return;
    std::lock_guard lock(g_lock);
    g_reading = std::move(r);
    g_unreadable = bad;
    g_haveReading = true;
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, kSwitch, &present);
    const bool on = present && villages::Lower(text).find("off") == std::string::npos;
    if (on != g_on.load(std::memory_order_relaxed)) {
        g_on.store(on, std::memory_order_relaxed);
        Log("villages capture: %s", on ? "villages_capture.txt on: the villages, fortresses and vendors go to "
                                         "TsushimaVR Territory\\villages_capture.txt; both stick clicks together log where you stand"
                                       : "off");
    }
    if (!on) return;

    const std::wstring folder = Folder(dir);
    if (folder.empty()) {
        if (!g_saidWait) Log("villages capture: the player's save folder is not known yet: waiting");
        g_saidWait = true;
        return;
    }
    if (folder != g_folderSaid) {
        g_folderSaid = folder;
        g_loaded = g_dirty = g_saidReadFail = g_saidWriteFail = false;
        g_session = Capture{};
        Log("villages capture: the file: %ls%ls", folder.c_str(), kSwitch);
    }
    const std::wstring path = folder + kSwitch;
    if (!LoadOnce(path)) {
        if (!g_saidReadFail) Log("villages capture: the file is there but can't be read: nothing is written over it");
        g_saidReadFail = true;
        return;
    }

    Reading r;
    std::vector<HereAsk> heres;
    bool have = false;
    int bad = 0;
    {
        std::lock_guard lock(g_lock);
        have = g_haveReading;
        if (have) r = std::move(g_reading);
        g_reading = Reading{};
        g_haveReading = false;
        bad = g_unreadable;
        heres.swap(g_heres);
    }
    if (have) {
        // The regions' borders as ki_levels.txt has them, else the mod's own (Campaign.h's source too).
        bool ki = false;
        const std::string kiText = switches::SwitchText(dir, L"ki_levels.txt", &ki);
        const kilevel::Config borders = kilevel::Parse(kiText, ki);
        r.borderM[0] = borders.borderM[0];
        r.borderM[1] = borders.borderM[1];
        const std::string before = Write(g_session);
        const Added a = Merge(&g_session, r);
        if (Write(g_session) != before) g_dirty = true;
        if (a.Any()) {
            int villages = 0, named = 0;
            for (const Place& p : g_session.places) {
                villages += p.fortress ? 0 : 1;
                named += p.name.empty() ? 0 : 1;
            }
            Log("villages capture: +%d place(s), +%d name(s), +%d vendor(s): %d village(s) and %d fortress(es) now, %d named, "
                "%zu vendor line(s); %d drifted marker(s) kept in place, %d location(s) unread",
                a.places, a.names, a.vendors, villages, static_cast<int>(g_session.places.size()) - villages, named,
                g_session.vendors.size(), a.drifted, bad);
        }
    }
    TakeHeres(heres);

    const uint64_t now = GetTickCount64();
    if (!g_dirty || now < g_nextWrite) return;
    std::string why;
    if (equipment::WriteAtomic(std::filesystem::path(path), Write(g_session), &why)) {
        g_dirty = g_saidWriteFail = false;
        return;
    }
    g_nextWrite = now + kRetryWriteMs;
    if (!g_saidWriteFail) Log("villages capture: the file could NOT be written (%s): tried again every 10 s", why.c_str());
    g_saidWriteFail = true;
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "villages_capture"; }
    std::wstring_view Switch() const override { return kSwitch; }
    void ReadSwitch(const feature::SwitchView& v) override {
        villagescapture::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        villagescapture::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::villagescapture
