#include "game/RaidsGame.h"
#include "core/SwitchFiles.h"
#include "feature/Feature.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "game/Fortress.h"
#include "game/FortressGame.h"
#include "game/ModSaveGame.h"
#include "game/OccupationGame.h"
#include "game/Raids.h"
#include "game/RoomMove.h"
#include "game/SmokeAtPoint.h"
#include "game/SmokeAtPointGame.h"
#include "game/Territory.h"
#include "game/QuestsGame.h"
#include "xr/DebugPanelLayer.h"

// The territory book's one instance is 0.2b's (TerritoryGame.cpp, `territory::Global()`). Until
// that is linked, the linker takes this file's own book instead (MSVC /alternatename: used only
// when no other definition exists), and this file fills it with the camps the map reads free
// (LearnCamps below), so raids work on their own.
extern "C" tsv::territory::Book& tsv_raids_fallback_book() {
    static tsv::territory::Book book;
    return book;
}
#pragma comment(linker, "/alternatename:?Global@territory@tsv@@YAAEAVBook@12@XZ=tsv_raids_fallback_book")

namespace tsv::raids {
namespace {

std::mutex g_mutex;
Settings g_settings;               // under g_mutex
std::atomic<bool> g_on{false};
std::atomic<uint32_t> g_generation{0};
std::vector<std::string> g_lines;  // from the game thread (under g_mutex)

void Say(const std::string& line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 400) g_lines.push_back(line);
}

// --- The game thread's ---------------------------------------------------------------------------

Director g_director;
uintptr_t g_jin = 0;
uint64_t g_play = 0;       // play ms since the game started
uint64_t g_lastTick = 0;
uint32_t g_seenGeneration = 0;
uint64_t g_nextLearn = 0;
uint64_t g_nextQuiet = 0;  // the "nothing to raid" line, at most every 10 min
bool g_signalSaid = false;
uint32_t g_random = 0x9E3779B9u;

uint32_t Random() {
    g_random ^= g_random << 13;
    g_random ^= g_random >> 17;
    g_random ^= g_random << 5;
    return g_random;
}

bool UsingFallback() { return &territory::Global() == &tsv_raids_fallback_book(); }

// Without 0.2b's book: the camps (Farmstead, Roadblock, Warcamp) the map reads free are Freed,
// keyed by their Occupied-kind task id (fortress.txt's key), at their place (cm). A camp the
// book has Lost and the map reads free again was freed again.
void LearnCamps(territory::Book& book, uint64_t playMs) {
    std::vector<occupation::Location> locations;
    int bad = 0;
    if (!occupation::ReadLocations(&locations, &bad)) return;
    if (occupation::LayoutLooksWrong(static_cast<int>(locations.size()) - bad, bad)) return;
    for (const occupation::Location& l : locations) {
        const occupation::Task& t = l.task[occupation::kOccupied];
        if (l.classId != 0x116 || !l.dataRead || !t.set || !t.read || !l.posRead || !l.occupiedRead) continue;
        if (fortress::CampMissionKind(l.kind) < 0) continue;
        territory::Place p;
        p.id = t.id;
        p.name = std::string(fortress::KindName(l.kind)) + " " + occupation::Hex64(t.id);
        p.kind = territory::Kind::Camp;
        p.x = l.pos[0];
        p.y = l.pos[1];
        p.z = l.pos[2];
        territory::Place known;
        if (!book.Get(p.id, &known)) {
            p.state = l.occupied == 0 ? territory::State::Freed : territory::State::Occupied;
            book.Know(p);
        } else {
            book.Know(p);
            if (l.occupied == 0 && (known.state == territory::State::Occupied || known.state == territory::State::Lost)) {
                book.Move(p.id, territory::State::Freed, "camp cleared (the map)", playMs);
            }
        }
    }
}

std::string Meters(float m) {
    char b[32];
    if (m >= 1000.0f) {
        std::snprintf(b, sizeof(b), "%.1f km", m / 1000.0f);
    } else {
        std::snprintf(b, sizeof(b), "%.0f m", m);
    }
    return b;
}

// May a lost camp be written back to the map? The game saves the task graph, so only into the
// mod's own save, or the game's own with allow_original_save (as overrun.txt's camps).
bool RetakeAllowed(const Settings& s, const char** why) {
    if (!s.Real()) {
        *why = "probe";
        return false;
    }
    if (!s.retake) {
        *why = "no_retake";
        return false;
    }
    if (modsave::ActiveWhere() == modsave::Where::Mod) {
        *why = "the mod's own save is in use";
        return true;
    }
    if (s.allowOriginalSave) {
        *why = "the game's own save, allowed (allow_original_save)";
        return true;
    }
    *why = "the game's own save is in use: add allow_original_save to raids.txt to write it";
    return false;
}

// The mod's ink banner (the strip fortress_react's levels use, commit 196f2a483; the owner 12-18: raids
// are warned on it, never a debug-panel pop-up). `native`: the game's own banner's short line when
// quests.txt asks for it (QuestBook.h NativeRaid*).
constexpr float kBannerYawDeg = 20.0f;  // the item banner's strip (ResolveHud.h), as fortress_react's
constexpr float kBannerPitchDeg = -26.0f;

void Alert(const Settings& s, const std::string& text, uint64_t ms, const std::string& native = std::string()) {
    if (!s.alert || !s.Real()) return;
    quests::ShowBanner("raids", text, ms, kBannerYawDeg, kBannerPitchDeg, native);  // the one voice (QuestsGame.h)
    Say("raids: banner: \"" + text + "\"");
}

std::string Short(const std::string& name) { return fortressreact::ShortName(name); }

void Handle(const Settings& s, const Action& a, const Input& in) {
    const bool probe = !s.Real();
    switch (a.act) {
        case Act::Signal: {
            if (probe || !s.smoke) break;
            bool fused = false;
            if (!smokeatpoint::Ready(&fused)) {
                if (!g_signalSaid) Say("raids: " + a.name + " signal: NOT made (the smoke spawn was not found)");
                g_signalSaid = true;
                break;
            }
            // A far signal: a column of silent smoke bombs (SmokeAtPointGame.h SignalColumn), or the
            // one ammo `smoke_ammo` names when it is not the smoke bomb.
            const int made = s.smokeAmmo == smokeatpoint::kAmmoSmoke
                                 ? smokeatpoint::SignalColumn(a.pos, 1, "a raid's far signal")
                                 : (smokeatpoint::Spawn(s.smokeAmmo, a.pos, 250.0f, 0.5f, "a raid's signal") ? 1 : 0);
            if (!g_signalSaid) {
                Say("raids: " + a.name + " signal: smoke column " + (made ? "made" : "NOT made") + " (" +
                    std::to_string(made) + " bomb(s), silent; again every 20 s while Jin is " +
                    Meters(s.smokeNearM) + " to " + Meters(s.smokeRangeM) + " away, never nearer)");
            }
            g_signalSaid = true;
            break;
        }
        case Act::Warned: {
            g_signalSaid = false;
            Say(Line(a, probe));
            const char* bearing = in.jinKnown ? Bearing(in.jin, a.pos) : "away";
            Alert(s, WarnText(Short(a.name), a.distM, bearing, (s.warnMs + s.answerMs) / 60000), 9000,
                  quests::NativeRaidWarned(Short(a.name)));
            break;
        }
        case Act::Arrived: {
            Say(Line(a, probe));
            fortress::RaidOrder o;
            o.id = a.id;
            o.pos[0] = a.pos[0];
            o.pos[1] = a.pos[1];
            o.pos[2] = a.pos[2];
            o.real = !probe;
            o.waves = s.waves;
            o.size = s.size;
            o.gapMs = s.gapMs;
            o.holdM = s.nearM + 50.0f;
            if (fortress::StartRaid(o)) {
                Alert(s, "Raiders at " + Short(a.name) + ": beat every wave to hold it", 5000,
                      quests::NativeRaidArrived(Short(a.name)));
            } else {
                for (const Action& b : g_director.Hear(territory::Global(), News::NoPlace, 0, in, s)) Handle(s, b, in);
            }
            break;
        }
        case Act::Held:
            Say(Line(a, probe));
            fortress::EndRaid(a.id);
            Alert(s, Short(a.name) + " held: the raid is beaten", 5000, quests::NativeRaidHeld(Short(a.name)));
            break;
        case Act::Fizzled:
            Say(Line(a, probe));
            fortress::EndRaid(a.id);
            break;
        case Act::Lost: {
            fortress::EndRaid(a.id);
            const char* why = "";
            const bool real = RetakeAllowed(s, &why);
            Say(Line(a, probe) + "; the map: " + (real ? "retaking the camp" : "NOT retaken") + " (" + why + ")");
            if (s.retake) fortress::RetakeForRaid(a.id, a.pos, real);
            Alert(s, Short(a.name) + " retaken by the Mongols", 6000, quests::NativeRaidLost(Short(a.name)));
            break;
        }
        case Act::Reset:
            Say(Line(a, probe));
            fortress::EndRaid(a.id);
            break;
    }
}

}  // namespace

void NoteImage(bool gameplay, bool menu) {
    if (!g_on.load(std::memory_order_relaxed)) return;
    Settings s;
    {
        std::lock_guard lock(g_mutex);
        s = g_settings;
    }
    const uint64_t tick = GetTickCount64();
    const uintptr_t jin = occupation::JinNow();
    const bool play = gameplay && !menu && jin;
    // Play time: only while playing (no menus, loads or cutscenes), at most 0.25 s an image.
    if (play && g_lastTick) g_play += std::min<uint64_t>(tick - g_lastTick, 250);
    g_lastTick = tick;
    territory::Book& book = territory::Global();
    const uint32_t generation = g_generation.load(std::memory_order_relaxed);
    if (jin != g_jin || generation != g_seenGeneration) {
        // A load (or raids.txt changed): no raid in progress survives it.
        const bool load = jin != g_jin;
        g_jin = jin;
        g_seenGeneration = generation;
        if (load || !g_director.started) {
            for (const Action& a : g_director.Reset(book, g_play, s)) Say(Line(a, !s.Real()));
            g_nextLearn = 0;
            if (jin) {
                char b[160];
                std::snprintf(b, sizeof(b), "raids: a load: the first raid no sooner than %.0f min of play from now%s",
                              s.startMs / 60000.0, UsingFallback() ? " (the book: the camps the map reads free)" : "");
                Say(b);
            }
        }
    }
    if (!play) return;
    if (UsingFallback() && g_play >= g_nextLearn) {
        g_nextLearn = g_play + 30000;
        LearnCamps(book, g_play);
    }
    Input in;
    in.playMs = g_play;
    in.jinKnown = occupation::PlaceOf(jin, in.jin);
    in.inFight = roommove::InFight();
    in.random = Random();
    in.tickMs = tick;  // the book's lastVisitMs clock (TerritoryGame.cpp): the heat's age
    const Phase before = g_director.phase;
    for (const Action& a : g_director.Tick(book, in, s)) Handle(s, a, in);
    for (const fortress::RaidNews& n : fortress::TakeRaidNews()) {
        if (n.id != g_director.id) continue;
        const News news = n.step == 1 ? News::Wave : (n.step == 2 ? News::Held : News::Lost);
        for (const Action& a : g_director.Hear(book, news, n.made, in, s)) Handle(s, a, in);
    }
    if (before == Phase::Idle && g_director.phase == Phase::Idle && g_play >= g_nextQuiet &&
        g_play >= s.startMs) {
        // Nothing raided for a while: say why, rarely.
        g_nextQuiet = g_play + 10u * 60000u;
        char b[260];
        std::snprintf(b, sizeof(b), "raids: idle: %d freed place(s) in the book, %d raided, %d lost; %d raid(s), %d held, "
                      "%d lost this session; %d left alone at the last look (no Mongol place within %.0f m); the next "
                      "look in %.0f s",
                      book.Count(territory::State::Freed), book.Count(territory::State::Raided),
                      book.Count(territory::State::Lost), g_director.raids, g_director.held, g_director.lost,
                      g_director.leftAlone, s.threatM,
                      g_director.nextAt > g_play ? (g_director.nextAt - g_play) / 1000.0 : 0.0);
        Say(b);
    }
}

float ThreatM() {
    if (!g_on.load(std::memory_order_relaxed)) return -1.0f;
    std::lock_guard lock(g_mutex);
    return g_settings.threatM;
}

void ReadSwitch(const std::wstring& dir) {
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"raids.txt", &present);
    static std::string lastText = "?";
    static bool lastPresent = false;
    if (text != lastText || present != lastPresent) {
        int bad = 0;
        Settings s = Parse(text, present, &bad);
        if (present || lastPresent) {
            Log("raids: raids.txt %s; %d word(s) not understood", Describe(s).c_str(), bad);
        }
        g_on.store(s.on, std::memory_order_relaxed);
        fortress::WantRaids(s.on);
        g_generation.fetch_add(1, std::memory_order_relaxed);
        std::lock_guard lock(g_mutex);
        g_settings = std::move(s);
        lastText = text;
        lastPresent = present;
    }
    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "raids"; }
    std::wstring_view Switch() const override { return L"raids.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        raids::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx& c) override {
        raids::NoteImage(c.gameplay, c.menu);
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::raids
