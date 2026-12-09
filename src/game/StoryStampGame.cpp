#include "game/StoryStampGame.h"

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
#include "game/CutsceneSkipGame.h"
#include "game/ModSaveGame.h"
#include "game/Occupation.h"
#include "game/OccupationGame.h"
#include "game/PlaceJinGame.h"
#include "game/StoryProbe.h"
#include "game/StoryProbeGame.h"
#include "game/StoryStamp.h"
#include "platform/CrashGuard.h"

namespace tsv::storystamp {
namespace {

constexpr const char* kTag = "story stamp";
constexpr uint64_t kPassMs = 500;           // the watch's pace
constexpr uint64_t kBackupWaitMs = 15000;   // the control thread's copy, at most
constexpr uint64_t kSettleAfterMs = 2000;   // after the last queue run, before the temple
constexpr uint64_t kCheckAfterMs = 3000;    // after the temple, before the read-back
constexpr uint64_t kSkipAfterMs = 45000;    // cutscenes still fast-forwarded after the check
constexpr size_t kMostMissLines = 400;
constexpr size_t kMostUnaskedLines = 80;

// --- What the threads share -----------------------------------------------------------------------

std::atomic<bool> g_on{false};     // story.txt `stamp`
std::atomic<bool> g_gifts{true};
std::atomic<bool> g_dry{false};
std::atomic<bool> g_shore{true};   // story.txt `shore` (on unless `noshore`)
std::atomic<bool> g_gate{false};   // the save, the folder, safe mode: all as needed
std::atomic<bool> g_backupAsked{false};
std::atomic<int> g_backupResult{0};  // 0 waiting, 1 done, -1 failed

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

enum class Phase { Watch, Backup, Stamp, Settle, Check, Done };

Phase g_phase = Phase::Watch;
Settle g_settle;
uint64_t g_lastPass = 0, g_waitUntil = 0, g_skipUntil = 0;
std::string g_lastWhy;
Plan g_plan;
std::vector<Request> g_asked;
std::vector<Row> g_before;
int g_group = 0;
int g_unresolved = 0, g_refused = 0;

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

void Ask(const Request& q) {
    const uintptr_t task = Resolve(q);
    if (!task) {
        ++g_unresolved;
        Sayf("%s: NOT asked (its task did not check out): %s word %u %s %s", kTag, KindName(q.kind),
             q.word, Hex(q.id).c_str(), q.name);
        return;
    }
    if (!occupation::RequestState(task, q.code)) {
        ++g_refused;
        Sayf("%s: the request was NOT queued: %s word %u %s %s", kTag, KindName(q.kind), q.word,
             Hex(q.id).c_str(), q.name);
        return;
    }
    g_asked.push_back(q);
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
        g_phase = Phase::Done;
        return;
    }
    const Readback c = Verify(g_before, after, g_asked);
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
    g_phase = Phase::Done;
    g_skipUntil = now + kSkipAfterMs;
}

void Reset() {
    g_phase = Phase::Watch;
    g_settle = Settle{};
    g_plan = Plan{};
    g_asked.clear();
    g_before.clear();
    g_group = 0;
    g_unresolved = g_refused = 0;
    g_lastWhy.clear();
}

}  // namespace

void NoteImage() {
    const uint64_t now = GetTickCount64();
    if (g_skipUntil && now > g_skipUntil) {
        g_skipUntil = 0;
        cutsceneskip::ForceSkip(false);
    }
    if (now - g_lastPass < kPassMs) return;
    g_lastPass = now;
    const bool on = g_on.load(std::memory_order_relaxed);
    if (g_phase == Phase::Watch || g_phase == Phase::Done) {
        if (!on || !storyprobe::GraphFound()) return;
        // The title's graph is the last save's: never stamped. A new game after it may be.
        if (storyprobe::InTitleWorld()) {
            if (g_phase == Phase::Done) Reset();
            g_settle.Update(false, now);
            return;
        }
        if (g_phase == Phase::Done) return;
    } else if (!on) {
        Sayf("%s: story.txt no longer says stamp: stopped after %zu requests", kTag, g_asked.size());
        cutsceneskip::ForceSkip(false);
        g_phase = Phase::Done;
        return;
    }

    switch (g_phase) {
        case Phase::Watch: {
            std::vector<Row> rows;
            if (!g_gate.load(std::memory_order_relaxed) || !ReadRows(&rows)) {
                g_settle.Update(false, now);
                return;
            }
            const GuardResult g = Guard(rows);
            if (g.why != g_lastWhy) {
                g_lastWhy = g.why;
                Sayf("%s: the graph: %s", kTag, g.why.c_str());
            }
            if (!g_settle.Update(g.newGame, now)) return;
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
            Sayf("%s: a new game in the fresh save, settled for %.0f s: backing up the save folder, "
                 "then stamping",
                 kTag, kSettleMs / 1000.0);
            cutsceneskip::ForceSkip(true);
            g_backupResult.store(0, std::memory_order_relaxed);
            g_backupAsked.store(true, std::memory_order_relaxed);
            g_waitUntil = now + kBackupWaitMs;
            g_phase = Phase::Backup;
            return;
        }
        case Phase::Backup: {
            const int b = g_backupResult.load(std::memory_order_relaxed);
            if (b == 0 && now < g_waitUntil) return;
            if (b != 1) {
                Sayf("%s: the backup %s: NO stamp", kTag, b < 0 ? "FAILED" : "did not finish in time");
                cutsceneskip::ForceSkip(false);
                g_phase = Phase::Done;
                return;
            }
            // Read again: still the new game?
            std::vector<Row> rows;
            if (!ReadRows(&rows) || !Guard(rows).newGame) {
                Sayf("%s: the graph changed while backing up (%s): NO stamp", kTag,
                     rows.empty() ? "not read" : Guard(rows).why.c_str());
                cutsceneskip::ForceSkip(false);
                g_phase = Phase::Done;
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
            // gifts.
            const size_t before = g_asked.size();
            int n = 0;
            for (const Request& q : g_plan.requests) {
                if (q.group != g_group) continue;
                Ask(q);
                ++n;
            }
            const bool ran = n > 0 && occupation::RunRequests();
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
            if (now < g_waitUntil) return;
            std::vector<Row> rows;
            Request back;
            if (ReadRows(&rows) && TempleBack(rows, &back)) {
                Sayf("%s: %s is open (a rule ran): asking it back to Unavailable", kTag, back.name);
                Ask(back);
                occupation::RunRequests();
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
    static int lastOn = -1, lastGifts = -1, lastDry = -1, lastShore = -1;
    if (on != (lastOn == 1) || s.gifts != (lastGifts == 1) || s.dry != (lastDry == 1) ||
        s.shore != (lastShore == 1)) {
        if (lastOn >= 0 || on) {
            Log("%s: story.txt stamp %s%s%s", kTag,
                on ? (s.dry ? "DRY (the plan is logged, nothing is written)"
                            : "ON: a new game just started in the fresh mod save is stamped to "
                              "the shore after the bridge")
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
    }
    g_gifts.store(s.gifts, std::memory_order_relaxed);
    g_dry.store(s.dry, std::memory_order_relaxed);
    g_shore.store(s.shore, std::memory_order_relaxed);
    g_on.store(on, std::memory_order_relaxed);

    // The gate: the mod's folder in use, save.txt `fresh` at this launch, the player's folder
    // known (the game built its root). Never the original or a carried save.
    const char* why = nullptr;
    if (!on) why = "";
    else if (modsave::ActiveWhere() != modsave::Where::Mod) why = "the game's own save folder is in use";
    else if (modsave::LaunchChoice() != modsave::Choice::Fresh)
        why = "save.txt did not say fresh at this launch (a carried save is never stamped)";
    else if (modsave::PlayerFolder().empty()) why = "the game has not built its save folder yet";
    static std::string lastWhy = "?";
    const std::string whyText = why ? why : "open";
    if (on && whyText != lastWhy) {
        Log("%s: the gate: %s", kTag,
            why ? why : "open (the fresh mod save is in use): waiting for a new game");
    }
    lastWhy = on ? whyText : "?";
    g_gate.store(on && !why, std::memory_order_relaxed);

    // The backup the game's thread asked for: <saves>\backup-<time>\<id>\, every file and folder
    // of the player's save folder.
    if (g_backupAsked.exchange(false, std::memory_order_relaxed)) {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        const std::wstring folder = BackupFolder(
            modsave::SavesBase(), modsave::PlayerFolder(),
            BackupName(t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond));
        std::error_code ec;
        bool ok = !folder.empty();
        if (ok) {
            std::filesystem::create_directories(folder, ec);
            if (!ec) {
                std::filesystem::copy(modsave::PlayerFolder(), folder,
                                      std::filesystem::copy_options::recursive |
                                          std::filesystem::copy_options::skip_existing,
                                      ec);
            }
            ok = !ec;
        }
        Log("%s: the save folder %ls %s %ls%s", kTag, modsave::PlayerFolder().c_str(),
            ok ? "backed up to" : "could NOT be backed up to",
            folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str(),
            ok ? " (to roll back: quit the game, delete the player's folder's files and copy these "
                 "back)"
               : "");
        g_backupResult.store(ok ? 1 : -1, std::memory_order_relaxed);
    }

    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

}  // namespace tsv::storystamp
