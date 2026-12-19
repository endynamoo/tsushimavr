#include "game/StoryStampGame.h"
#include "feature/Feature.h"
#include "game/TutorialsGame.h"

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include "common/Log.h"
#include "core/SwitchFiles.h"
#include "game/CameraProbe.h"
#include "game/CutsceneSkipGame.h"
#include "game/GameFadeGame.h"
#include "game/GamePauseGame.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/PlaceJinGame.h"
#include "game/SpiritStart.h"
#include "game/StoryProbe.h"
#include "game/StoryHideGame.h"
#include "game/StoryProbeGame.h"
#include "game/TaskGraphGateGame.h"
#include "game/SaveBackup.h"
#include "game/StoryStamp.h"
#include "platform/CrashGuard.h"
#include "xr/Fade.h"
#include "xr/ViGEmGamepad.h"  // HoldY: the game's dismount button

namespace tsv::storystamp {
namespace {

constexpr const char* kTag = "story stamp";
constexpr uint64_t kPassMs = 500;           // the watch's pace
constexpr uint64_t kBusyPassMs = 150;       // the pace under the black (the backup to the check)
constexpr uint64_t kBackupWaitMs = 25000;   // the backup thread's copy, at most (5 attempts over ~10 s)
constexpr uint64_t kSettleAfterMs = 1000;   // after the last queue run, before the second look
constexpr uint64_t kCheckAfterMs = 1000;    // after the second look, before the read-back
constexpr uint64_t kHeroFreshMs = 1000;     // Jin's skeleton posed this recently counts
constexpr uint64_t kSkipAfterMs = 45000;    // cutscenes still fast-forwarded after the check
constexpr size_t kMostMissLines = 400;
constexpr size_t kMostUnaskedLines = 80;

// --- What the threads share -----------------------------------------------------------------------

std::atomic<bool> g_on{false};     // story.txt `stamp`
std::atomic<bool> g_gifts{true};
std::atomic<bool> g_dry{false};
std::atomic<bool> g_shore{true};   // story.txt `shore` (on unless `noshore`)
std::atomic<bool> g_atGrant{true}; // story.txt `at_grant` (the default) or `at_start`
std::atomic<bool> g_gate{false};   // the save, the folder, safe mode: all as needed
std::atomic<bool> g_backupAsked{false};
std::atomic<int> g_backupResult{0};  // 0 waiting, 1 done, -1 failed
std::atomic<bool> g_backedUpOnce{false};  // the stamp backed the save folder up this launch (StoryHideGame.h)
// The spirit start armed and not over, or a stamp under way: other parts' graph requests wait
// (HoldsWorldRequests).
std::atomic<bool> g_hold{false};
// The spirit start's summary logged in this world (SpiritStartDone); cleared at the title.
std::atomic<bool> g_spiritDone{false};
// The last image a held-A skip ran on (NoteImage; 0: none since the title): the spirit start's
// skip trigger (SpiritStart.h kRideMarkers). The stamp's own fast-forward is not counted.
std::atomic<uint64_t> g_lastSkipAt{0};

std::mutex g_mutex;
std::vector<std::string> g_lines;  // for the log (g_mutex), written by the control thread

void Say(std::string line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 4000) g_lines.push_back(std::move(line));
}

void Sayf(const char* format, ...) {
    char b[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(b, sizeof(b), format, args);
    va_end(args);
    Say(b);
}

// --- The game's thread ----------------------------------------------------------------------------

// Black: the spirit start (at_grant) saw the dismount and fades to black; the backup starts with
// the fade (BeginBackup), the requests once the view is black.
enum class Phase { Watch, Black, Backup, Stamp, Settle, Check, Done };

Phase g_phase = Phase::Watch;
Settle g_settle;
uint64_t g_lastPass = 0, g_waitUntil = 0, g_skipUntil = 0;
std::string g_lastWhy;
Plan g_plan;
std::vector<Request> g_asked;
std::vector<Request> g_againAsked;  // the second look's requests (not in the read-back's count)
bool g_again = false;               // the second look asked again (once a stamp)
std::vector<Row> g_before;
int g_group = 0;
int g_unresolved = 0, g_refused = 0;

// The spirit start (SpiritStart.h): its sequence, the latch that a new game's prologue was seen
// (since the title), and how the stamp (and the second one) ended.
constexpr const char* kSpiritTag = "spirit start";
constexpr const char* kFadeReason = "spirit start";
spiritstart::Sequence g_seq;
bool g_armed = false;
spiritstart::SaddleWatch g_saddle;  // a dismount of the player's own during the ride
bool g_saddleSaid = false;          // the ride's start in the saddle logged
bool g_stampEnded = false;
int g_stampTook = 0;
bool g_restampEnded = false;
uint32_t g_placeSerial = 0;  // placejin::LastOutcome's serial before the shore request
spiritstart::Step g_lastStep = spiritstart::Step::Watch;  // for each step's time in the log
// Iki stays out (IkiGate.h): watched for a while after a stamp (overrun's camps run after it).
constexpr uint64_t kIkiWatchMs = 120000;
constexpr uint64_t kIkiWatchEveryMs = 5000;
uint64_t g_ikiWatchUntil = 0, g_ikiNext = 0;
std::string g_ikiLast;

// The stamp ended (read back, or gave up before asking anything): for the spirit start.
void StampEnded(int took) {
    g_stampEnded = true;
    g_stampTook = took;
}

// Every word, with its mission (by slot, cached for this read).
bool ReadRows(std::vector<Row>* out) {
    std::vector<storyprobe::TaskState> tasks;
    if (!storyprobe::ReadGraph(&tasks)) return false;
    std::vector<uint64_t> missionBySlot;
    std::vector<uint8_t> known;
    out->assign(tasks.size(), Row{});
    for (size_t w = 0; w < tasks.size(); ++w) {
        const storyprobe::TaskState& t = tasks[w];
        Row& r = (*out)[w];
        r.word = static_cast<uint32_t>(w);
        r.id = t.id;
        r.slot = t.slot;
        r.graph = t.graph;
        r.row = t.row;
        if (!t.id || t.slot < 0) continue;
        const size_t s = static_cast<size_t>(t.slot);
        if (s >= known.size()) {
            known.resize(s + 1, 0);
            missionBySlot.resize(s + 1, 0);
        }
        if (!known[s]) {
            missionBySlot[s] = storyprobe::MissionOfSlot(t.slot);
            known[s] = 1;
        }
        r.mission = missionBySlot[s];
    }
    return true;
}

// The task the request takes: the runtime task at the word, or a mission's through its node
// (OccupationGame.h GraphTask, as crunch_occupy does). 0 when it does not check out.
uintptr_t Resolve(const Request& q) {
    if (q.kind == Kind::Mission || q.kind == Kind::Back) {
        const uintptr_t node = storyprobe::MissionNode(q.slot, q.id);
        if (!node) return 0;
        occupation::Task t;
        t.set = true;
        t.read = true;
        t.ptr = node;
        return occupation::GraphTask(t);
    }
    return storyprobe::RuntimeTask(q.word, q.id);
}

void Ask(const Request& q, std::vector<Request>* asked = &g_asked) {
    const uintptr_t task = Resolve(q);
    if (!task) {
        ++g_unresolved;
        Sayf("%s: NOT asked (its task did not check out): %s word %u %s %s", kTag, KindName(q.kind),
             q.word, Hex(q.id).c_str(), q.name);
        return;
    }
    if (!taskgate::RequestState(taskgate::Writer::StoryStamp, task, q.code)) {
        ++g_refused;
        Sayf("%s: the request was NOT queued: %s word %u %s %s", kTag, KindName(q.kind), q.word,
             Hex(q.id).c_str(), q.name);
        return;
    }
    asked->push_back(q);
}

// Every group of `p` at once, a queue run after each (the second look and the second stamp).
// The count asked.
size_t AskAll(const Plan& p, std::vector<Request>* asked) {
    const size_t before = asked->size();
    for (int group = 0; group < p.groups; ++group) {
        int n = 0;
        for (const Request& q : p.requests) {
            if (q.group != group) continue;
            Ask(q, asked);
            ++n;
        }
        if (n > 0) taskgate::RunRequests(taskgate::Writer::StoryStamp);
    }
    return asked->size() - before;
}

// The training flashback (m_gp_omi_training) not Complete after the stamp: young Jin comes
// (bout 253). Logged loudly; the spirit start's check then waits for the grown Jin.
void SayFlashback(const std::vector<Row>& rows, const char* when) {
    for (const MissionPlan& m : kMissions) {
        if (std::string(m.name) != "m_gp_omi_training") continue;
        int n = 0;
        const int32_t state = detail::MissionState(rows, m.id, &n);
        if (n > 0 && state != kComplete) {
            Sayf("%s: %s: m_gp_omi_training (young Jin's training flashback) is %d, NOT Complete: "
                 "the story was rolled back?",
                 kTag, when, static_cast<int>(state));
        }
    }
}

// Iki's gate (IkiGate.h) as the graph has it, logged when it changes: loud once anything of the
// expansion's start moved (bout 256: overrun's Iki roadblocks started it through their rules).
void SayIki(const std::vector<Row>& rows, const char* when) {
    const std::string moved = IkiMoved(rows);
    if (moved == g_ikiLast) return;
    g_ikiLast = moved;
    if (moved.empty()) {
        Sayf("%s: %s: Iki is shut (its start's missions Unavailable, its gate tasks none)", kTag, when);
    } else {
        Sayf("%s: %s: IKI MOVED (the Director's Cut expansion's start; never asked by the stamp, "
             "Iki's camps never asked by overrun): %s",
             kTag, when, moved.c_str());
    }
}

void LogPlan(const Plan& p, bool dry) {
    Sayf("%s: %s: %d rows, %d missions, %d loose, %d gifts (%zu requests in %d queue runs); %d "
         "already done; %zu listed tasks not in the graph",
         kTag, dry ? "DRY RUN, nothing is written; the plan" : "the plan", p.rows, p.missions,
         p.loose, p.gifts, p.requests.size(), p.groups, p.already, p.missing.size());
    for (const std::string& m : p.missing) Sayf("%s: not in the graph: %s", kTag, m.c_str());
    if (!dry) return;
    for (const Request& q : p.requests) {
        if (q.kind == Kind::Row) continue;
        Sayf("%s: dry: would ask %s %s %s (code %d)", kTag, KindName(q.kind), q.name,
             Hex(q.id).c_str(), q.code);
    }
}

void Finish(uint64_t now) {
    std::vector<Row> after;
    if (!ReadRows(&after)) {
        Sayf("%s: the graph did NOT read back: the check is skipped", kTag);
        // Asked but not read back: the spirit start counts them as taken (it moves Jin).
        StampEnded(static_cast<int>(g_asked.size()));
        g_phase = Phase::Done;
        return;
    }
    const Readback c = Verify(g_before, after, g_asked);
    StampEnded(c.took);
    // HOTFIX 2026-12-09 (bout 262): the tutorials now, under the black (TutorialsGame.cpp PassNow).
    tutorials::PassNow();
    Sayf("%s: read back: %d of %zu requests took, %zu did NOT; %d not asked (task did not check "
         "out), %d not queued",
         kTag, c.took, g_asked.size(), c.missed.size(), g_unresolved, g_refused);
    size_t n = 0;
    for (const Miss& m : c.missed) {
        if (n++ >= kMostMissLines) {
            Sayf("%s: ... %zu more not taken", kTag, c.missed.size() - kMostMissLines);
            break;
        }
        Say(std::string(kTag) + ": " + MissLine(m));
    }
    // Did the queued changes run the missions' rules (docs/STORY-STAMP.md, unknown 1)? Rows and
    // missions that changed with no request naming them are the rules' (or the game's) work.
    Sayf("%s: the rules: %zu rows and %zu missions changed that no request named (%s)", kTag,
         c.unasked.size(), c.unaskedMissions.size(),
         c.unasked.empty() && c.unaskedMissions.empty()
             ? "a queued change seems to set the state only"
             : "the missions' rules (or the game) ran on them");
    n = 0;
    for (uint32_t w : c.unasked) {
        if (n++ >= kMostUnaskedLines) break;
        Sayf("%s: unasked: word %u %s mission %s row %d -> %d", kTag, w, Hex(after[w].id).c_str(),
             after[w].mission ? Hex(after[w].mission).c_str() : "-", g_before[w].row, after[w].row);
    }
    for (const Readback::MissionChange& m : c.unaskedMissions) {
        Sayf("%s: unasked: mission %s %s -> %s", kTag, Hex(m.mission).c_str(),
             systemicdump::TaskStateName(m.before), systemicdump::TaskStateName(m.after));
    }
    SayFlashback(after, "at the read-back");
    SayIki(after, "at the read-back");
    g_ikiWatchUntil = now + kIkiWatchMs;
    g_ikiNext = now + kIkiWatchEveryMs;
    g_phase = Phase::Done;
    g_skipUntil = now + kSkipAfterMs;
    if (g_seq.step() == spiritstart::Step::Stamp) return;  // the spirit start moves him
    float jin[3] = {};
    const bool shore = g_shore.load(std::memory_order_relaxed);
    if (storyprobe::JinPlace(jin)) {
        Sayf("%s: Jin at (%.0f, %.0f, %.0f), %.0f m from the shore spawn (%.0f, %.0f, %.0f)%s", kTag,
             jin[0], jin[1], jin[2], ShoreDistance(jin) / 100.0f, kShore[0], kShore[1], kShore[2],
             shore ? ": moving him there (docs/PLACE-JIN.md)" : "; noshore: he stays");
    } else {
        Sayf("%s: Jin's place did not read%s", kTag, shore ? "; moving him to the shore spawn" : "");
    }
    // The shore after the bridge (docs/PLACE-JIN.md): the game's own placing calls, once he is in
    // play, held until the ground there is found. He keeps the way he faces (the facing is still
    // unread: docs/STORY-STAMP.md unknown 2).
    if (shore) placejin::Request(kShore[0], kShore[1], kShore[2], 0.0f, false, "the story stamp");
}

void Reset() {
    g_phase = Phase::Watch;
    g_settle = Settle{};
    g_plan = Plan{};
    g_asked.clear();
    g_againAsked.clear();
    g_again = false;
    g_before.clear();
    g_group = 0;
    g_unresolved = g_refused = 0;
    g_lastWhy.clear();
    g_seq.Reset();
    g_armed = false;
    g_saddle.Reset();
    g_saddleSaid = false;
    g_stampEnded = false;
    g_stampTook = 0;
    g_restampEnded = false;
    g_spiritDone.store(false, std::memory_order_relaxed);
    g_lastStep = spiritstart::Step::Watch;
    g_lastSkipAt.store(0, std::memory_order_relaxed);
    g_ikiWatchUntil = g_ikiNext = 0;
    g_ikiLast.clear();
}

// The backup asked for and the stamp under way (both triggers; the spirit start's with its fade,
// the requests waiting for the black in Phase::Backup).
void BeginBackup(uint64_t now) {
    // The fast-forward once black (Phase::Backup), not under the fade: the dismount shows.
    if (g_seq.step() != spiritstart::Step::FadeOut) cutsceneskip::ForceSkip(true);
    g_backupResult.store(0, std::memory_order_relaxed);
    g_backupAsked.store(true, std::memory_order_relaxed);
    g_waitUntil = now + kBackupWaitMs;
    g_phase = Phase::Backup;
}

// The stamp gave up before asking anything.
void GiveUp(const char* why) {
    Sayf("%s: %s", kTag, why);
    cutsceneskip::ForceSkip(false);
    g_phase = Phase::Done;
    StampEnded(0);
}

// One step of the spirit start's sequence with what it sees now, and what it asks for done.
// The second stamp (the spirit start's check found young Jin): what is not done now, asked at
// once, no backup (the first stamp's is the one to roll back to).
void Restamp() {
    std::vector<Row> rows;
    if (!ReadRows(&rows)) {
        Sayf("%s: the graph did not read: nothing stamped again", kSpiritTag);
    } else {
        SayFlashback(rows, "before the second stamp");
        const Plan p = MakePlan(rows, g_gifts.load(std::memory_order_relaxed));
        std::vector<Request> asked;
        const size_t n = occupation::CanRequest() ? AskAll(p, &asked) : 0;
        Sayf("%s: stamped again: %zu of %zu requests asked (%d rows, %d missions, %d loose, %d gifts)",
             kSpiritTag, n, p.requests.size(), p.rows, p.missions, p.loose, p.gifts);
    }
    g_restampEnded = true;
}

void SpiritStep(uint64_t now, bool armed, bool trigger) {
    spiritstart::Seen seen;
    seen.now = now;
    seen.armed = armed;
    seen.trigger = trigger;
    seen.title = storyprobe::InTitleWorld();
    seen.stampEnded = g_stampEnded;
    seen.stampTook = g_stampTook;
    seen.stampAsked = static_cast<int>(g_asked.size());
    seen.restampEnded = g_restampEnded;
    seen.shore = g_shore.load(std::memory_order_relaxed);
    const placejin::Outcome o = placejin::LastOutcome();
    seen.placeEnded = o.serial != g_placeSerial && !placejin::Busy();
    seen.placeDone = o.done;
    seen.placeGround = o.ground;
    // Jin's skeleton (CameraProbe.cpp, HeroRig.h): the grown Jin's 655 joints, or another rig's
    // (young Jin's 634 in the training flashback).
    uint64_t heroTick = 0;
    const uint32_t joints = camera::HeroJoints(&heroTick);
    seen.heroSeen = joints != 0 && heroTick != 0 && now >= heroTick && now - heroTick <= kHeroFreshMs;
    seen.heroJoints = joints;
    // Where Jin is (bout 256: the game moved him back after the place), only once he was placed.
    float jin[3] = {};
    seen.jinRead = storyprobe::JinPlace(jin);
    seen.jinFromShore = seen.jinRead ? ShoreDistance(jin) : 0.0f;
    // The game's own fade (GameFade.h; bout 256: the dismount's black fill held to the end).
    std::string fadeNow;
    seen.gameBlack = gamefade::HeldBlack(&fadeNow) == 1;
    // Whether he rides (bout 260: a skipped ride's cutscene left him in the saddle).
    uintptr_t horse = 0;
    seen.riding = storyprobe::JinRiding(&horse);
    // The game's pause count (GamePause.h; 2026-12-11: a warp's pause left by the stamp stopped
    // play's input on the shore).
    bool menuUp = false;
    const gamepause::Counts pauses = gamepause::Read(&menuUp);
    seen.strayPauses = gamepause::Stray(pauses, menuUp);
    const spiritstart::Act a = g_seq.Update(seen);
    const double in =
        g_seq.startedAt() && now >= g_seq.startedAt() ? (now - g_seq.startedAt()) / 1000.0 : 0.0;
    if (g_seq.step() != g_lastStep) {
        // Each step's time (the owner: keep the black short).
        if (g_lastStep != spiritstart::Step::Watch) {
            Sayf("%s: step \"%s\" took %.1f s (in all so far); now \"%s\" (%.1f s in)", kSpiritTag,
                 spiritstart::StepName(g_lastStep), g_seq.StepMs(g_lastStep) / 1000.0,
                 spiritstart::StepName(g_seq.step()), in);
        }
        g_lastStep = g_seq.step();
    }
    if (a.why) Sayf("%s: %s%s (%.1f s in)", kSpiritTag, a.loud ? "FAILED: " : "", a.why, in);
    if (a.letGoGameBlack) {
        std::string before, after;
        const bool done = gamefade::LetGo(&before, &after);
        Sayf("%s: the game's own fade held the view black (%s): %s (%s)", kSpiritTag, before.c_str(),
             done ? "its covering layers let go, as a warp's start does" : "NOT let go", after.c_str());
    }
    if (a.letGoPauses) {
        std::string before, after;
        const int n = gamepause::LetGoStray(4, &before, &after);
        Sayf("%s: the game's pause %s stood with no reason of its own (no menu, no cutscene: a warp "
             "the stamp set off paused at its LoadWorld and never reached its Release): play's input "
             "was stopped, Jin could not walk or draw; %s with the game's Unpause (reasons 0): %s",
             kSpiritTag, before.c_str(), n > 0 ? "let go" : "NOT let go", after.c_str());
    }
    if (a.fadeOut) {
        fade::ToBlack(spiritstart::kFadeOutSeconds, kFadeReason, fade::Owner::SpiritStart);
        // The backup copies files only: it starts with the fade (the requests wait for the black).
        if (occupation::CanRequest()) BeginBackup(now);
    }
    if (a.stamp) {
        if (!occupation::CanRequest()) {
            GiveUp("the graph's request code was NOT found (another game build?): no stamp");
        } else if (g_phase == Phase::Black) {
            BeginBackup(now);
        }
    }
    if (a.restamp) {
        g_restampEnded = false;
        Restamp();
    }
    if (a.dismount) {
        // The game's own dismount: its button (ReinMount.h's dismount, Y), held as a press.
        input::HoldY(spiritstart::kDismountPressMs, input::PressWho::StoryStamp);
        Sayf("%s: dismount: Y held %u ms (Jin rides horse %llX; press %d)", kSpiritTag,
             spiritstart::kDismountPressMs, static_cast<unsigned long long>(horse),
             g_seq.dismountPresses());
    }
    if (a.place) {
        g_placeSerial = placejin::LastOutcome().serial;
        Sayf("%s: placing Jin (%s; the horse %s)", kSpiritTag,
             seen.riding == 1 ? "he rides" : seen.riding == 0 ? "on foot" : "his ride unread",
             a.placeWithMount ? "goes with him" : "stays where it is");
        placejin::Request(kShore[0], kShore[1], kShore[2], 0.0f, false, "the spirit start",
                          a.placeWithMount);
    }
    if (a.fadeIn) {
        // The decisive state for play's input as the view comes back (GamePause.h).
        Sayf("%s: the game's pauses at the fade in: %s%s: %s", kSpiritTag, gamepause::Describe(pauses).c_str(),
             menuUp ? ", a menu screen up" : "",
             seen.strayPauses > 0  ? "STRAY (play's input stopped): letting it go"
             : seen.strayPauses == 0 ? (pauses.all > 0 ? "held for a reason of the game's" : "none: play's input free")
                                    : "not read");
        if (seen.gameBlack) {
            Sayf("%s: fading back in with the game's own fade still holding black: %s", kSpiritTag,
                 fadeNow.c_str());
        }
        fade::FromBlack(spiritstart::kFadeInSeconds, kFadeReason, fade::Owner::SpiritStart);
        // A stamp still under way when the black ended (a timeout): it stops here.
        if (g_phase != Phase::Done && g_phase != Phase::Watch) {
            Sayf("%s: the stamp was still %s: stopped after %zu requests", kSpiritTag,
                 g_phase == Phase::Backup ? "backing up" : "under way", g_asked.size());
            cutsceneskip::ForceSkip(false);
            g_phase = Phase::Done;
        }
    }
    if (a.summary) {
        Say(g_seq.Summary(now, seen.jinRead ? jin : nullptr));
        if (g_seq.took() > 0) {
            std::vector<Row> rows;
            if (ReadRows(&rows)) SayIki(rows, "the spirit start's end");
        }
        g_spiritDone.store(true, std::memory_order_relaxed);
    }
}

}  // namespace

void NoteImage() {
    const uint64_t now = GetTickCount64();
    // A held-A skip runs (the stamp's own fast-forward only after a trigger, when this is not read).
    if (cutsceneskip::Skipping()) {
        g_lastSkipAt.store(now, std::memory_order_relaxed);
    }
    if (g_skipUntil && now > g_skipUntil) {
        g_skipUntil = 0;
        cutsceneskip::ForceSkip(false);
    }
    if (g_ikiWatchUntil && now >= g_ikiNext) {
        // Iki's gate a while after the stamp (overrun's camps and fortress ask after it).
        g_ikiNext = now + kIkiWatchEveryMs;
        if (now > g_ikiWatchUntil) {
            g_ikiWatchUntil = 0;
        } else if (!storyprobe::InTitleWorld()) {
            std::vector<Row> rows;
            if (ReadRows(&rows)) SayIki(rows, "after the stamp");
        }
    }
    const bool on = g_on.load(std::memory_order_relaxed);
    // Other parts' graph requests wait while a stamp may come or runs (overrun's camps let the
    // missions' rules complete the whole prologue at once: bout 253's early trigger).
    const bool seqRuns =
        g_seq.step() != spiritstart::Step::Watch && g_seq.step() != spiritstart::Step::Done;
    const bool stamping = g_phase != Phase::Watch && g_phase != Phase::Done;
    const bool hold = on && !g_dry.load(std::memory_order_relaxed) &&
                      (seqRuns || stamping || (g_armed && g_phase == Phase::Watch));
    g_hold.store(hold, std::memory_order_relaxed);
    // The task graph's gate (TaskGraphGateGame.h): every other part's writes wait or are refused
    // while this holds; renewed each image.
    taskgate::Hold(hold);
    // After the beach (StoryHideGame.h): no story mission shown or followed, no exile; never while
    // the spirit start is armed or runs.
    storyhide::NoteImage(seqRuns || stamping || (g_armed && g_phase == Phase::Watch));
    const bool busy = seqRuns || stamping;
    if (now - g_lastPass < (busy ? kBusyPassMs : kPassMs)) return;
    g_lastPass = now;
    // The spirit start under way: its next step first (it fades back in on any failure, story.txt
    // turned off or the title included).
    const bool spirit =
        g_seq.step() != spiritstart::Step::Watch && g_seq.step() != spiritstart::Step::Done;
    if (spirit) {
        if (!on && !g_stampEnded) {
            Sayf("%s: story.txt no longer says stamp", kSpiritTag);
            StampEnded(0);
        }
        SpiritStep(now, true, true);
    } else if (g_seq.PauseWatch(now)) {
        SpiritStep(now, true, true);  // done: only the game's stray pause is still watched
    }
    if (g_phase == Phase::Watch || g_phase == Phase::Done) {
        if (!on || !storyprobe::GraphFound()) return;
        // The title's graph is the last save's: never stamped. A new game after it may be.
        if (storyprobe::InTitleWorld()) {
            Reset();  // also the spirit start's latch: armed again only in the next new game
            g_settle.Update(false, now);
            return;
        }
        if (g_phase == Phase::Done) return;
    } else if (!on) {
        Sayf("%s: story.txt no longer says stamp: stopped after %zu requests", kTag, g_asked.size());
        cutsceneskip::ForceSkip(false);
        g_phase = Phase::Done;
        StampEnded(0);
        return;
    }

    switch (g_phase) {
        case Phase::Watch: {
            std::vector<Row> rows;
            if (!g_gate.load(std::memory_order_relaxed) || !ReadRows(&rows)) {
                g_settle.Update(false, now);
                return;
            }
            const bool atGrant = g_atGrant.load(std::memory_order_relaxed);
            // The strict guard (just started, held kSettleMs) arms both triggers: a save loaded
            // mid-prologue never does.
            const GuardResult g = Guard(rows);
            if (g.why != g_lastWhy) {
                g_lastWhy = g.why;
                Sayf("%s: the graph: %s", kTag, g.why.c_str());
            }
            const bool settled = g_settle.Update(g.newGame, now);
            if (atGrant) {
                // The spirit start: armed once the new game just started (the strict guard held,
                // since the title); then the dismount at the ride (SpiritStart.h FindTrigger).
                if (settled && !g_armed) {
                    g_armed = true;
                    fade::Prepare();
                    Sayf("%s: armed: a new game just started in the mod's save folder; waiting for the "
                         "dismount at the ride (the archer's shot: t_player_dismounted_animation_event); "
                         "other parts' graph requests (overrun's camps) wait until it is over",
                         kSpiritTag);
                }
                if (!g_armed) return;
                const uint64_t skipAt = g_lastSkipAt.load(std::memory_order_relaxed);
                const bool skippedLately =
                    skipAt != 0 && now >= skipAt && now - skipAt <= spiritstart::kSkipLatchMs;
                // The player's own dismount during the ride (SpiritStart.h SaddleWatch).
                const bool rideBegun = spiritstart::RideMarker(rows) != nullptr;
                const bool ownDismount =
                    g_saddle.Update(storyprobe::JinRiding(nullptr), rideBegun, now);
                if (g_saddle.rode() != g_saddleSaid) {
                    g_saddleSaid = g_saddle.rode();
                    Sayf("%s: %s", kSpiritTag,
                         g_saddleSaid ? "the ride began with Jin in the saddle: getting off the horse "
                                        "now starts the black too"
                                      : "the ride's rows went back (a checkpoint?): watching for the ride "
                                        "again");
                }
                const spiritstart::Found t =
                    spiritstart::FindTrigger(rows, skippedLately, ownDismount);
                if (t.trigger == spiritstart::Trigger::None) return;
                Sayf("%s: the trigger: %s", kSpiritTag, t.why.c_str());
                if (g_dry.load(std::memory_order_relaxed)) {
                    LogPlan(MakePlan(rows, g_gifts.load(std::memory_order_relaxed)), true);
                    Sayf("%s: dry: no fade, nothing stamped, Jin not moved", kSpiritTag);
                    g_phase = Phase::Done;
                    return;
                }
                g_phase = Phase::Black;
                SpiritStep(now, true, true);
                return;
            }
            if (!settled) return;
            const Plan p = MakePlan(rows, g_gifts.load(std::memory_order_relaxed));
            if (g_dry.load(std::memory_order_relaxed)) {
                LogPlan(p, true);
                g_phase = Phase::Done;
                return;
            }
            if (!occupation::CanRequest()) {
                Sayf("%s: the graph's request code was NOT found (another game build?): no stamp", kTag);
                g_phase = Phase::Done;
                return;
            }
            Sayf("%s: a new game in the mod save, settled for %.0f s: backing up the save folder, "
                 "then stamping",
                 kTag, kSettleMs / 1000.0);
            BeginBackup(now);
            return;
        }
        case Phase::Black:
            return;  // the sequence starts the backup once the view is black (SpiritStep)
        case Phase::Backup: {
            // The spirit start's backup began with the fade: the requests wait for the black.
            if (g_seq.step() == spiritstart::Step::FadeOut) return;
            cutsceneskip::ForceSkip(true);
            const int b = g_backupResult.load(std::memory_order_relaxed);
            if (b == 0 && now < g_waitUntil) return;
            if (b != 1) {
                GiveUp(b < 0 ? "the backup FAILED: NO stamp" : "the backup did not finish in time: NO stamp");
                return;
            }
            // Read again: still the new game? At the grant (the spirit start) the graph may have
            // changed with the grant itself (bout 249), so only the world is checked: no title,
            // the graph read; the guard's reading is logged.
            std::vector<Row> rows;
            const bool spiritRun = g_seq.step() == spiritstart::Step::Stamp;
            const bool read = ReadRows(&rows);
            if (spiritRun && read && !storyprobe::InTitleWorld()) {
                const GuardResult g = Guard(rows, true);
                if (!g.newGame) {
                    Sayf("%s: after the backup the guard reads: %s (stamping anyway: armed on this "
                         "new game before the grant)",
                         kTag, g.why.c_str());
                }
            } else if (!read || spiritRun || !Guard(rows).newGame) {
                Sayf("%s: the graph changed while backing up (%s): NO stamp", kTag,
                     !read ? "not read" : spiritRun ? "the title's world" : Guard(rows).why.c_str());
                cutsceneskip::ForceSkip(false);
                g_phase = Phase::Done;
                StampEnded(0);
                return;
            }
            g_before = rows;
            g_plan = MakePlan(rows, g_gifts.load(std::memory_order_relaxed));
            LogPlan(g_plan, false);
            g_asked.clear();
            g_group = 0;
            g_phase = Phase::Stamp;
            return;
        }
        case Phase::Stamp: {
            // One queue run a pass: a mission's rows and then the mission, the loose tasks, the
            // gifts. Groups with nothing to ask are passed over in the same pass.
            const size_t before = g_asked.size();
            int n = 0;
            for (; g_group < g_plan.groups; ++g_group) {
                for (const Request& q : g_plan.requests) {
                    if (q.group != g_group) continue;
                    Ask(q);
                    ++n;
                }
                if (n > 0) break;
            }
            const bool ran = n > 0 && taskgate::RunRequests(taskgate::Writer::StoryStamp);
            if (n > 0) {
                Sayf("%s: queue run %d: %zu of %d asked, %s", kTag, g_group, g_asked.size() - before,
                     n, ran ? "the queue ran" : "the queue did NOT run");
            }
            if (++g_group >= g_plan.groups) {
                g_waitUntil = now + kSettleAfterMs;
                g_phase = Phase::Settle;
            }
            return;
        }
        case Phase::Settle: {
            // The second look: what the plan would still ask now (a rule may have undone some),
            // asked again once. m_am_ariake_temple is left as the rules make it: asking it back to
            // Unavailable (until bout 253) rolled the story back to the end of m_gp_occupation,
            // and the game then started young Jin's training flashback (docs/STORY-STAMP.md).
            if (now < g_waitUntil) return;
            std::vector<Row> rows;
            if (!g_again && ReadRows(&rows)) {
                const Plan p = MakePlan(rows, g_gifts.load(std::memory_order_relaxed));
                if (!p.requests.empty()) {
                    g_again = true;
                    const size_t n = AskAll(p, &g_againAsked);
                    Sayf("%s: the second look: %zu requests not done yet (%d rows, %d missions, %d "
                         "loose, %d gifts): %zu asked again",
                         kTag, p.requests.size(), p.rows, p.missions, p.loose, p.gifts, n);
                } else {
                    Sayf("%s: the second look: everything asked is done", kTag);
                }
            }
            g_waitUntil = now + kCheckAfterMs;
            g_phase = Phase::Check;
            return;
        }
        case Phase::Check:
            if (now < g_waitUntil) return;
            Finish(now);
            return;
        default:
            return;
    }
}

void ReadSwitch(const std::wstring& dir) {
    // The words.
    bool present = false;
    const std::string text = switches::SwitchText(dir, L"story.txt", &present);
    int bad = 0;
    const storyprobe::Settings s = storyprobe::Parse(text, present, &bad);
    const bool safe = crash::SafeMode();
    const bool on = s.stamp && !safe;
    static int lastOn = -1, lastGifts = -1, lastDry = -1, lastShore = -1, lastAtGrant = -1;
    if (on != (lastOn == 1) || s.gifts != (lastGifts == 1) || s.dry != (lastDry == 1) ||
        s.shore != (lastShore == 1) || s.atGrant != (lastAtGrant == 1)) {
        if (lastOn >= 0 || on) {
            Log("%s: story.txt stamp %s%s%s", kTag,
                on ? (s.dry ? "DRY (the plan is logged, nothing is written)"
                      : s.atGrant
                          ? "ON at_grant (the spirit start): a New game in the mod save folder plays "
                            "the beach ride; at the dismount (the archer shoots the horse) the "
                            "view fades to black, the prologue is stamped to the shore after the "
                            "bridge, Jin is moved there and the view fades back in"
                          : "ON at_start: a New game just started in the mod save folder is stamped "
                            "to the shore after the bridge")
                   : "off",
                on ? (s.gifts ? ", with the gifts" : ", no gifts (nogifts)")
                   : (s.stamp && safe ? " (safe mode)" : ""),
                on ? (s.shore ? ", then Jin moved to the shore spawn" : ", Jin left where he is (noshore)")
                   : "");
        }
        lastOn = on ? 1 : 0;
        lastShore = s.shore ? 1 : 0;
        lastGifts = s.gifts ? 1 : 0;
        lastDry = s.dry ? 1 : 0;
        lastAtGrant = s.atGrant ? 1 : 0;
    }
    g_gifts.store(s.gifts, std::memory_order_relaxed);
    g_dry.store(s.dry, std::memory_order_relaxed);
    g_shore.store(s.shore, std::memory_order_relaxed);
    g_atGrant.store(s.atGrant, std::memory_order_relaxed);
    g_on.store(on, std::memory_order_relaxed);

    // The gate: the mod's folder in use (any save.txt choice), the player's folder
    // known (the game built its root). Never the game's own folder.
    const char* why = nullptr;
    if (!on) why = "";
    else if (modsave::ActiveWhere() != modsave::Where::Mod) why = "the game's own save folder is in use";
    // save.txt's launch choice is not asked (the owner, 2026-12-09): any New game in the mod's
    // folder is stamped; the strict new-game guard and the backup stay.
    else if (modsave::PlayerFolder().empty()) why = "the game has not built its save folder yet";
    static std::string lastWhy = "?";
    const std::string whyText = why ? why : "open";
    if (on && whyText != lastWhy) {
        Log("%s: the gate: %s", kTag,
            why ? why : "open (the mod's save folder is in use): waiting for a New game");
    }
    lastWhy = on ? whyText : "?";
    g_gate.store(on && !why, std::memory_order_relaxed);

    // The backup the game's thread asked for: <saves>\backup-<time>\<id>\, every file and folder
    // of the player's save folder.
    // On its own thread (src/game/SaveBackup.h: every share flag, 5 attempts over about 10 s).
    static savebackup::Job job;
    static bool wanting = false;
    if (g_backupAsked.exchange(false, std::memory_order_relaxed)) {
        job.Reset();
        wanting = true;
    }
    if (wanting) {
        const int r = job.Step(true, modsave::SavesBase(), modsave::PlayerFolder(), GetTickCount64(), kTag,
                               [](const std::string& line) { Log("%s", line.c_str()); });
        if (r != 0) {
            wanting = false;
            const std::wstring folder = job.Folder();
            Log("%s: the save folder %ls %s %ls%s", kTag, modsave::PlayerFolder().c_str(),
                r > 0 ? "backed up to" : "could NOT be backed up to",
                folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str(),
                r > 0 ? " (to roll back: quit the game, delete the player's folder's files and copy these "
                        "back)"
                      : "");
            g_backupResult.store(r, std::memory_order_relaxed);
            if (r > 0) g_backedUpOnce.store(true, std::memory_order_relaxed);
        }
    }

    // After the beach (StoryHideGame.h, docs/STORY-STAMP.md "After the beach"): with the stamp,
    // unless keep_story (or dry: nothing written).
    storyhide::ReadSwitch(on && s.hideStory && !s.dry, s.exileOpen, g_gate.load(std::memory_order_relaxed),
                          g_backedUpOnce.load(std::memory_order_relaxed), s.hideAct);

    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

bool HoldsWorldRequests() { return g_hold.load(std::memory_order_relaxed); }

bool SpiritStartDone() { return g_spiritDone.load(std::memory_order_relaxed); }

// The feature table's row (docs/FEATURE-BASE.md P2): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "storystamp"; }
    std::wstring_view Switch() const override { return L"story.txt"; }
    void ReadSwitch(const feature::SwitchView& v) override {
        storystamp::ReadSwitch(v.Dir());
    }
    void OnImage(const feature::ImageCtx&) override {
        storystamp::NoteImage();
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::storystamp
