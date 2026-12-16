#include "game/TrainingYardGame.h"

#include <windows.h>

#include <atomic>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>
#include <vector>

#include "common/Log.h"
#include "debug/DebugPanel.h"
#include "game/InGameMenuGame.h"
#include "game/PracticeYard.h"
#include "game/PracticeYardGame.h"
#include "game/SneakNotice.h"
#include "game/StoryStampGame.h"
#include "game/VrMainMenuGame.h"
#include "game/VrMenu.h"
#include "xr/DebugPanelLayer.h"
#include "xr/HeadTracking.h"

// The training yard's lessons, coach, page and first-run hint (TrainingYardGame.h).
namespace tsv::training {
namespace {

constexpr const char* kName = "training yard";
constexpr int kSkills = static_cast<int>(Skill::Count);
// The strip: the banner's two-row size, in the middle and low in your view, just under the HUD's
// bottom row (hud.txt `bottom` -27: its parts reach down to about -31 degrees at the default
// size), so it covers neither the HUD nor the Ki meter (yaw 20, pitch -26: Ki.h). 0.44 m wide
// at 0.9 m: 27 degrees across, 2.4 high (-31.3 to -33.7).
constexpr float kStripYawDeg = 0.0f, kStripPitchDeg = -32.5f;
constexpr auto kStripSize = xr::debugpanellayer::BannerSize::TwoRows;
static_assert(kCols == debugpanel::BannerColumns(debugpanel::kTwoRowBanner), "the coach's rows fit the strip");
static_assert(kRows == debugpanel::kTwoRowBanner.rows, "the coach's cards fit the strip");
// The first-run hint (docs/TRAINING-YARD-RESEARCH.md task 6): after the spirit start's shore and
// this much play, or this much play in any save; once (yard_seen=1 in tsushimavr_state.txt).
constexpr uint64_t kHintAfterSpiritMs = 15000, kHintAfterPlayMs = 120000, kHintShownMs = 15000;
constexpr const char* kYardSeenKey = "yard_seen";

// The notes, from any thread: a count per skill, and of those on a dummy.
std::atomic<uint32_t> g_notes[kSkills] = {};
std::atomic<uint32_t> g_dummyNotes[kSkills] = {};
std::atomic<bool> g_running{false};
std::atomic<bool> g_wantsSpar{false}, g_wantsFar{false};

std::mutex g_mu;  // g_coach (the game's thread and the page's handlers on the XR thread)
Coach g_coach;

// The game's thread's own.
bool g_pageAdded = false;
int g_crouchWas = -1;
size_t g_card = 0;
uint64_t g_cardAt = 0, g_holdUntil = 0;
// The first-run hint.
bool g_hintRead = false, g_hintSeen = false;
uint64_t g_playMs = 0, g_lastTick = 0;
std::wstring g_stateFile;

std::wstring GameFolderFile(const wchar_t* name) {
    wchar_t path[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(nullptr, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return name;
    std::wstring dir(path, n);
    const size_t slash = dir.find_last_of(L"\\/");
    return (slash == std::wstring::npos ? std::wstring() : dir.substr(0, slash + 1)) + name;
}

std::string ReadAll(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    return file ? std::string(std::istreambuf_iterator<char>(file), {}) : std::string();
}

bool YardSeenFromText(const std::string& text) {
    const std::string seen = std::string(kYardSeenKey) + "=1";
    for (size_t at = 0; at < text.size();) {
        if (vrmenu::NextLine(text, &at) == seen) return true;
    }
    return false;
}

void SaveYardSeen(const char* why) {
    if (g_hintSeen) return;
    g_hintSeen = true;
    if (g_stateFile.empty()) g_stateFile = GameFolderFile(vrmenu::kStateFile);
    const std::string text = vrmenu::WithValue(ReadAll(g_stateFile), kYardSeenKey, "1");
    std::ofstream file(g_stateFile, std::ios::binary | std::ios::trunc);
    file << text;
    Log("%s: yard_seen=1 saved in tsushimavr_state.txt (%s)%s", kName, why, file ? "" : " (FAILED to write)");
}

// --- The page (the in-game VR menu; the XR thread asks, the handlers run outside its lock) ----

ingamemenu::PageContent Page() {
    ingamemenu::PageContent c;
    c.title = "Training yard";
    const bool running = practiceyard::Running(), active = practiceyard::Active();
    char line[160];
    if (running) {
        std::snprintf(line, sizeof(line), "Running: %d dumm%s up. You cannot die here, and ammo is not used up.",
                      practiceyard::DummiesUp(), practiceyard::DummiesUp() == 1 ? "y" : "ies");
    } else if (active) {
        std::snprintf(line, sizeof(line), "Starting where you stand...");
    } else {
        std::snprintf(line, sizeof(line), "Start makes the yard where you stand. Dummies need enemies near.");
    }
    c.lines.push_back(line);
    std::string next;
    bool nextDone = false;
    {
        std::lock_guard lock(g_mu);
        std::snprintf(line, sizeof(line), "Lesson %d of %d: %s (%d of %d)", g_coach.current() + 1, kLessonCount,
                      g_coach.lesson().name, g_coach.gotAll(), g_coach.needAll());
        c.lines.push_back(line);
        const std::vector<std::string> prompt = Wrap(Prompt(g_coach.current()), 70);
        c.lines.push_back(prompt.empty() ? std::string() : prompt[0] + (prompt.size() > 1 ? " ..." : ""));
        c.lines.push_back(g_coach.DoneLine());
        const int n = (g_coach.current() + 1) % kLessonCount;
        next = std::string(kRowNext) + ": " + std::to_string(n + 1) + " " + kLessons[n].name;  // the next lesson
        nextDone = g_coach.done(n);
    }
    c.rows.push_back({running || active ? "leave" : "start", running || active ? kRowLeave : kRowStart, true, false, false});
    c.rows.push_back({"reset", kRowReset, running, false, false});  // the dummies
    c.rows.push_back({"spar", kRowSparring, true, true, practiceyard::Sparring()});
    c.rows.push_back({"next", next, true, true, nextDone});
    return c;
}

bool Row(const std::string& id, std::string* status) {
    if (id == "start") {
        practiceyard::StartHere();
        *status = "The yard starts where you stand.";
        ingamemenu::Close("the training yard started");
        return true;
    }
    if (id == "leave") {
        practiceyard::Leave();
        *status = "You left the yard.";
        return true;
    }
    if (id == "reset") {
        if (!practiceyard::Running()) return false;
        practiceyard::ResetDummies();
        *status = "The dummies come again.";
        return true;
    }
    if (id == "spar") {
        const bool on = !practiceyard::Sparring();
        practiceyard::SetSparring(on);
        *status = on ? "The middle dummy fights you now." : "The middle dummy is held again.";
        return true;
    }
    if (id == "next") {
        std::lock_guard lock(g_mu);
        g_coach.Next();
        g_card = 0;
        g_cardAt = 0;
        *status = std::string("Lesson: ") + g_coach.lesson().name;
        Log("%s: lesson %d (%s) picked from the in-game menu", kName, g_coach.current() + 1, g_coach.lesson().name);
        return true;
    }
    return false;
}

// --- The strip --------------------------------------------------------------------------------

void ShowCard(uint64_t now) {
    std::vector<std::string> cards;
    {
        std::lock_guard lock(g_mu);
        cards = g_coach.Cards();
    }
    if (cards.empty()) return;
    if (g_card >= cards.size()) g_card = 0;
    xr::debugpanellayer::UpdateBanner(cards[g_card], kCardMs + 400, kStripYawDeg, kStripPitchDeg, kStripSize);
    g_card = (g_card + 1) % cards.size();
    g_cardAt = now;
}

void Strip(uint64_t now, bool playing) {
    if (!playing || ingamemenu::Shown() || now < g_holdUntil) return;
    if (g_cardAt && now - g_cardAt < kCardMs) return;
    ShowCard(now);
}

// --- The notes --------------------------------------------------------------------------------

void TakeNotes(uint64_t now) {
    for (int k = 1; k < kSkills; ++k) {
        uint32_t plain = g_notes[k].exchange(0, std::memory_order_relaxed);
        uint32_t onDummy = g_dummyNotes[k].exchange(0, std::memory_order_relaxed);
        if (onDummy > plain) onDummy = plain;
        for (uint32_t n = 0; n < plain; ++n) {
            const bool dummy = n < onDummy;
            const Skill skill = static_cast<Skill>(k);
            Event e;
            int lesson = 0, got = 0, need = 0, doneCount = 0;
            const char* name = "";
            {
                std::lock_guard lock(g_mu);
                lesson = g_coach.current();
                name = g_coach.lesson().name;
                e = g_coach.Note(skill, dummy);
                if (e == Event::Counted) {
                    got = g_coach.gotAll();
                    need = g_coach.needAll();
                }
                doneCount = g_coach.doneCount();
            }
            if (e == Event::None) continue;
            if (e == Event::Counted) {
                Log("%s: lesson %d (%s): %s counted, %d of %d", kName, lesson + 1, name, SkillName(skill), got, need);
                g_card = 0;  // the header with the new count next
                g_cardAt = 0;
                continue;
            }
            const bool all = e == Event::AllDone;
            Log("%s: lesson %d (%s) DONE by a %s (%d of %d done)%s", kName, lesson + 1, name, SkillName(skill),
                doneCount, kLessonCount, all ? ": every lesson done" : "");
            const std::string done = all ? std::string("All lessons done!") : std::string("Done: ") + name;
            xr::debugpanellayer::UpdateBanner(done.substr(0, static_cast<size_t>(kCols)), kDoneMs, kStripYawDeg,
                                              kStripPitchDeg, kStripSize);
            xr::CuePulse(0.6f, 150);
            g_holdUntil = now + kDoneMs;
            g_card = 0;
            g_cardAt = 0;
        }
    }
}

// The crouch: CrouchRead going from standing to crouched.
void WatchCrouch() {
    const int now = sneak::CrouchRead();
    if (now == 1 && g_crouchWas == 0) Note(Skill::Crouch);
    if (now >= 0) g_crouchWas = now;
}

// --- The first-run hint -----------------------------------------------------------------------

void Hint(uint64_t now, bool playing, bool running) {
    if (!g_hintRead) {
        g_hintRead = true;
        g_stateFile = GameFolderFile(vrmenu::kStateFile);
        g_hintSeen = YardSeenFromText(ReadAll(g_stateFile));
        Log("%s: the first-run hint %s", kName,
            g_hintSeen ? "already shown (yard_seen=1 in tsushimavr_state.txt)"
                       : "waits: 15 s of play after the spirit start's shore, or 2 minutes of play");
    }
    const uint64_t dt = g_lastTick && now > g_lastTick && now - g_lastTick < 1000 ? now - g_lastTick : 0;
    g_lastTick = now;
    if (g_hintSeen) return;
    if (running) {
        SaveYardSeen("the yard was started: no hint needed");
        return;
    }
    if (!playing || ingamemenu::Shown()) return;
    g_playMs += dt;
    const bool spirit = storystamp::SpiritStartDone();
    if (!(spirit ? g_playMs >= kHintAfterSpiritMs : g_playMs >= kHintAfterPlayMs)) return;
    xr::debugpanellayer::ShowAlert(
        "TRAINING YARD",
        "New to fighting with your hands? Press the left menu button and pick Training. It comes to you, "
        "with dummies and a lesson for every move.",
        kHintShownMs);
    Log("%s: the first-run hint SHOWN after %.0f s of play%s", kName, g_playMs / 1000.0,
        spirit ? " (after the spirit start)" : "");
    SaveYardSeen("the hint was shown");
}

}  // namespace

void Note(Skill skill, bool dummy) {
    if (!g_running.load(std::memory_order_relaxed)) return;
    const int k = static_cast<int>(skill);
    if (k <= 0 || k >= kSkills) return;
    g_notes[k].fetch_add(1, std::memory_order_relaxed);
    if (dummy) g_dummyNotes[k].fetch_add(1, std::memory_order_relaxed);
}

void YardStarted() {
    std::lock_guard lock(g_mu);
    Log("%s: the coach: lesson %d of %d (%s), %d done this session; the strip low in your view", kName,
        g_coach.current() + 1, kLessonCount, g_coach.lesson().name, g_coach.doneCount());
    g_card = 0;
    g_cardAt = 0;
    g_holdUntil = 0;
}

bool WantsSparring() { return g_wantsSpar.load(std::memory_order_relaxed); }

bool WantsFarPost() { return g_wantsFar.load(std::memory_order_relaxed); }

void GameTick(bool running, bool playing) {
    const uint64_t now = GetTickCount64();
    const bool on = vrmainmenu::YardSwitch();
    if (on && !g_pageAdded) {
        g_pageAdded = true;
        ingamemenu::AddPage(ingamemenu::kPageTraining, &Page, &Row);  // "Training" (one word a button)
    }
    if (on) Hint(now, playing, running);
    if (g_running.exchange(running, std::memory_order_relaxed) != running && !running) {
        for (auto& n : g_notes) n.store(0, std::memory_order_relaxed);
        for (auto& n : g_dummyNotes) n.store(0, std::memory_order_relaxed);
    }
    {
        std::lock_guard lock(g_mu);
        g_wantsSpar.store(running && g_coach.wantsSpar(), std::memory_order_relaxed);
        g_wantsFar.store(running && g_coach.wantsFar(), std::memory_order_relaxed);
    }
    if (!running) {
        g_crouchWas = -1;
        return;
    }
    WatchCrouch();
    TakeNotes(now);
    Strip(now, playing);
}

}  // namespace tsv::training
