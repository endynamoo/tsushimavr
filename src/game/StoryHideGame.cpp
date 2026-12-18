#include "game/StoryHideGame.h"

// The story stamped out after the beach, the game side (StoryHide.h; docs/STORY-STAMP.md "After
// the beach"). Three parts, all from what the game already has:
//   1. the story missions' nodes get the game's own display flags (journal, objective line,
//      banners hidden), the original byte kept and put back when the hide ends;
//   2. SetFollowedMission +0x6D68D0 (the only writer of the followed tale, graph +0x108) refuses a
//      story mission; one found followed is let go with the game's own unfollow (the same call,
//      no mission: as a mission's end does, +0x6C4DA9);
//   3. the exile answered "not held" through FastTravelUnlockGame.h AnswerIslandLocks;
//   4. the game's act texts (the map card's "Act 3") shown as ours: the text box layout's hook
//      (MainMenuGame.cpp OnLayout) asks ActCardText; its own register is changed, no game memory.
// Nothing asks the task graph for a state: no mission is completed, made unavailable or started.

#include <windows.h>

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

#include <safetyhook.hpp>

#include "common/Log.h"
#include "game/FastTravelUnlockGame.h"
#include "game/ModSaveGame.h"
#include "game/SaveBackup.h"
#include "game/StoryHide.h"
#include "game/StoryProbeGame.h"
#include "game/SystemicDump.h"
#include "game/Territory.h"

namespace tsv::storyhide {
namespace {

constexpr const char* kTag = "story hide";
constexpr uint64_t kPassMs = 500;
constexpr uint64_t kStatusMs = 60000;  // the "still hidden" line

// The task graph (OccupationGame.cpp kGraph; SystemicDump.h's layout) and the followed tale.
constexpr uintptr_t kGraph = 0x33C9CF0;
constexpr uintptr_t kFollowed = 0x108;  // graph + this: the followed mission's node (+0x33C9DF8)
constexpr uintptr_t kNodeFlags = 0x60;  // a mission node's display flags (byte)
namespace sd = systemicdump;

// SetFollowedMission(graph, node, bool, bool) +0x6D68D0: push rbx (rex); push rsi; push r12;
// push r13; sub rsp, 0xD8; and its first test, cmp [rcx+0x108], rdx (+0x6D68EC).
constexpr uintptr_t kSetFollowed = 0x6D68D0;
constexpr uint8_t kSetFollowedCode[] = {0x40, 0x53, 0x56, 0x41, 0x54, 0x41, 0x55, 0x48, 0x81, 0xEC, 0xD8, 0x00, 0x00, 0x00};
constexpr uintptr_t kSetFollowedCmp = 0x6D68EC;
constexpr uint8_t kSetFollowedCmpCode[] = {0x48, 0x39, 0x91, 0x08, 0x01, 0x00, 0x00};

// --- What the threads share ------------------------------------------------------------------------

std::atomic<bool> g_on{false};      // story.txt stamp, not keep_story
std::atomic<bool> g_exile{true};    // not keep_exile
std::atomic<bool> g_gate{false};    // the mod's save folder
std::atomic<int> g_backup{0};       // 1 backed up this launch, -1 failed, 0 not yet
std::atomic<bool> g_wantBackup{false};
std::atomic<bool> g_active{false};  // the hide is on for this save (the detour reads it)
std::atomic<bool> g_hookIn{false};
std::atomic<uint32_t> g_refused{0}, g_unfollowed{0};

std::atomic<bool> g_act{false};     // the act texts shown as ours (on, gate, not keep_act)
std::atomic<int> g_held{0};         // the territory book's places held (freed or raided)
std::atomic<int> g_places{0};       // and all it knows (0: not filled yet)
std::atomic<uint32_t> g_actChanged{0};

std::mutex g_mutex;
std::vector<std::string> g_lines;  // g_mutex
std::vector<std::string> g_actLogged;  // g_mutex: "<id>|<our text>" logged once

void Say(std::string line) {
    std::lock_guard lock(g_mutex);
    if (g_lines.size() < 4000) g_lines.push_back(std::move(line));
}

void Sayf(const char* format, ...) {
    char b[600];
    va_list args;
    va_start(args, format);
    std::vsnprintf(b, sizeof(b), format, args);
    va_end(args);
    Say(b);
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// --- Guarded memory ---------------------------------------------------------------------------------

bool Copy(uintptr_t at, void* out, size_t n) {
    if (at < 0x10000) return false;
    __try {
        std::memcpy(out, reinterpret_cast<const void*>(at), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

template <class T>
bool Read(uintptr_t at, T* out) {
    return Copy(at, out, sizeof(T));
}

bool WriteU8(uintptr_t at, uint8_t v) {
    if (at < 0x10000) return false;
    __try {
        *reinterpret_cast<volatile uint8_t*>(at) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool HeapLike(uintptr_t v) { return v >= 0x10000 && v < 0x00007FFFFFFFFFFFull && (v & 7) == 0; }

// A node's mission id, or 0 (a guarded read; the detour's too).
uint64_t NodeId(uintptr_t node) {
    uint64_t id = 0;
    return HeapLike(node) && Read(node, &id) ? id : 0;
}

// --- The followed tale's hook (any thread the game calls it on) ----------------------------------------

SafetyHookInline g_followHook;

void __fastcall SetFollowedDetour(uintptr_t graph, uintptr_t node, uint8_t a, uint8_t b) {
    const bool active = g_active.load(std::memory_order_relaxed);
    const uint64_t asked = active && node ? NodeId(node) : 0;
    uintptr_t followed = 0;
    if (active && asked) Read(graph + kFollowed, &followed);
    const Follow f = DecideFollow(active, asked != 0 && IsStory(asked), followed != 0 && IsStory(NodeId(followed)));
    if (f == Follow::Pass) {
        g_followHook.call<void>(graph, node, a, b);
        return;
    }
    const int i = StoryIndex(asked);
    if (f == Follow::Unfollow) {
        g_followHook.call<void>(graph, uintptr_t{0}, a, b);  // the game's own unfollow
        g_unfollowed.fetch_add(1, std::memory_order_relaxed);
    } else {
        g_refused.fetch_add(1, std::memory_order_relaxed);
    }
    // One line per mission and launch (the game asks again on loads and steps).
    static std::atomic<uint64_t> said[kStoryCount];
    if (i >= 0 && said[i].fetch_add(1, std::memory_order_relaxed) == 0) {
        Sayf("%s: the game asked to follow %s (the tracked tale: its objective line, its marks and the guiding "
             "wind): %s",
             kTag, kStory[i].name,
             f == Follow::Unfollow ? "refused, and the story mission followed before it let go"
                                   : "refused (the followed tale stays as it was)");
    }
}

void InstallHook() {
    static bool tried = false;
    if (tried) return;
    tried = true;
    const uintptr_t base = Base();
    if (std::memcmp(reinterpret_cast<const void*>(base + kSetFollowed), kSetFollowedCode, sizeof(kSetFollowedCode)) != 0 ||
        std::memcmp(reinterpret_cast<const void*>(base + kSetFollowedCmp), kSetFollowedCmpCode,
                    sizeof(kSetFollowedCmpCode)) != 0) {
        Log("%s: the code at +0x%X is not SetFollowedMission (another game build?): story missions may still be "
            "followed (the journal and the banners are still hidden)",
            kTag, static_cast<unsigned>(kSetFollowed));
        return;
    }
    g_followHook = safetyhook::create_inline(reinterpret_cast<void*>(base + kSetFollowed),
                                             reinterpret_cast<void*>(&SetFollowedDetour));
    const bool ok = static_cast<bool>(g_followHook);
    g_hookIn.store(ok, std::memory_order_release);
    Log("%s: SetFollowedMission (+0x6D68D0) hook %s", kTag,
        ok ? "in: a story mission is never followed after the beach" : "FAILED: story missions may still be followed");
}

// --- The game's thread -------------------------------------------------------------------------------

struct Found {
    uintptr_t node = 0;
    int16_t slot = -1;
    bool kept = false;   // `real` and `wrote` hold the byte we changed
    uint8_t real = 0, wrote = 0;
};

Found g_found[kStoryCount];
uintptr_t g_nodes = 0;
uint16_t g_slots = 0;
int g_foundCount = 0;
uint64_t g_lastPass = 0, g_nextStatus = 0;
bool g_wasActive = false;
std::string g_lastWhy = "?";
std::string g_lastOpen = "?";
std::vector<Mission> g_lastMissions;
std::string g_lastLocks;
uint32_t g_lastRefused = 0, g_lastUnfollowed = 0;

// The story missions' nodes by their slot (a walk of the graph's nodes when the array moved or a
// node no longer reads as ours: a load).
bool FindNodes(uintptr_t graph) {
    uintptr_t nodes = 0;
    uint16_t slots = 0;
    if (!Read(graph + sd::kGraphNodes, &nodes) || !Read(graph + sd::kGraphSlotCount, &slots) || !HeapLike(nodes) ||
        slots == 0) {
        return false;
    }
    bool same = nodes == g_nodes && slots == g_slots && g_foundCount > 0;
    for (size_t i = 0; same && i < kStoryCount; ++i) {
        const Found& f = g_found[i];
        if (f.slot < 0) continue;
        uintptr_t node = 0;
        same = Read(nodes + static_cast<uintptr_t>(f.slot) * 8, &node) && node == f.node && NodeId(node) == kStory[i].id;
    }
    if (same) return true;
    // A new graph (a load): what we wrote is in the old nodes, gone with them; nothing is put back.
    int kept = 0;
    for (Found& f : g_found) {
        if (f.kept) ++kept;
        f = Found{};
    }
    g_foundCount = 0;
    for (uint16_t s = 0; s < slots; ++s) {
        uintptr_t node = 0;
        uint8_t type = 1;
        if (!Read(nodes + static_cast<uintptr_t>(s) * 8, &node) || !HeapLike(node) || !Read(node + sd::kNodeType, &type) ||
            type != 0) {
            continue;
        }
        const int i = StoryIndex(NodeId(node));
        if (i < 0 || g_found[i].node) continue;
        g_found[i].node = node;
        g_found[i].slot = static_cast<int16_t>(s);
        ++g_foundCount;
    }
    g_nodes = nodes;
    g_slots = slots;
    Sayf("%s: the task graph's story missions: %d of %zu found (%u slots)%s", kTag, g_foundCount, kStoryCount, slots,
         kept ? "; the last graph's hidden flags went with it (a load)" : "");
    return g_foundCount > 0;
}

// Every found story mission with its graph state.
std::vector<Mission> States(uintptr_t graph) {
    std::vector<Mission> out;
    uintptr_t states = 0;
    if (!Read(graph + sd::kGraphStates, &states) || !HeapLike(states)) return out;
    for (size_t i = 0; i < kStoryCount; ++i) {
        const Found& f = g_found[i];
        if (f.slot < 0) continue;
        Mission m;
        m.id = kStory[i].id;
        int32_t s = -9;
        if (Read(states + static_cast<uintptr_t>(f.slot) * sd::kStateStride + sd::kStateField, &s)) m.state = s;
        out.push_back(m);
    }
    return out;
}

// The display flags in; returns how many nodes were written now.
int HideFlags() {
    int wrote = 0;
    for (size_t i = 0; i < kStoryCount; ++i) {
        Found& f = g_found[i];
        if (!f.node) continue;
        uint8_t now = 0;
        if (!Read(f.node + kNodeFlags, &now) || IsHidden(now)) continue;
        if (!f.kept || now != f.wrote) {
            f.real = now;  // the game's own byte (first time, or the game wrote it since)
            f.kept = true;
        }
        f.wrote = Hidden(f.real);
        if (WriteU8(f.node + kNodeFlags, f.wrote)) ++wrote;
    }
    return wrote;
}

// The game's own bytes back (the hide ended); returns how many. Only on a node still at its slot
// in the graph's nodes now with its id (a load or the title freed the old ones: forgotten).
int PutBackFlags(uintptr_t graph) {
    int back = 0;
    uintptr_t nodes = 0;
    int32_t ready = 0;
    const bool graphOk = Read(graph + sd::kGraphReady, &ready) && ready >= 2 && Read(graph + sd::kGraphNodes, &nodes) &&
                         HeapLike(nodes) && nodes == g_nodes;
    for (size_t i = 0; i < kStoryCount; ++i) {
        Found& f = g_found[i];
        if (!f.kept) continue;
        f.kept = false;
        uintptr_t node = 0;
        if (!graphOk || !Read(nodes + static_cast<uintptr_t>(f.slot) * 8, &node) || node != f.node ||
            NodeId(node) != kStory[i].id) {
            continue;
        }
        uint8_t now = 0;
        if (Read(f.node + kNodeFlags, &now) && MayPutBack(now, f.wrote) && WriteU8(f.node + kNodeFlags, f.real)) ++back;
    }
    return back;
}

// A story mission followed now: let go with the game's own unfollow. Its name, or "".
std::string LetGoFollowed(uintptr_t graph) {
    uintptr_t followed = 0;
    if (!Read(graph + kFollowed, &followed) || !followed) return {};
    const int i = StoryIndex(NodeId(followed));
    if (i < 0 || !g_hookIn.load(std::memory_order_acquire)) return {};
    g_followHook.call<void>(graph, uintptr_t{0}, uint8_t{1}, uint8_t{1});  // as a mission's end (+0x6C4DA9)
    uintptr_t after = 0;
    Read(graph + kFollowed, &after);
    return std::string(kStory[i].name) + (after ? " (STILL followed after the unfollow)" : "");
}

void Pass(bool title, bool stampHolds, uint64_t now) {
    const uintptr_t graph = Base() + kGraph;
    int32_t ready = 0;
    Inputs in;
    in.on = g_on.load(std::memory_order_relaxed);
    in.gate = g_gate.load(std::memory_order_relaxed);
    in.title = title;
    in.stampHolds = stampHolds;
    in.backup = g_backup.load(std::memory_order_relaxed);
    std::vector<Mission> missions;
    if (in.on && in.gate && !title && Read(graph + sd::kGraphReady, &ready) && ready >= 2 && FindNodes(graph)) {
        missions = States(graph);
        in.graph = !missions.empty();
        in.past = PastPrologue(missions);
    }
    g_wantBackup.store(WantsBackup(in), std::memory_order_relaxed);
    const std::string why = WhyNot(in);
    const bool active = why.empty();
    g_active.store(active, std::memory_order_relaxed);
    if (why != g_lastWhy) {
        g_lastWhy = why;
        if (active) {
            Sayf("%s: ON for this save (the mod's save folder, past the prologue): the story missions are kept off "
                 "the journal, the objective line, the banners and the followed tale%s",
                 kTag, g_exile.load(std::memory_order_relaxed) ? "; the exile answered not held" : " (keep_exile)");
        } else if (in.on) {
            Sayf("%s: not on now: %s", kTag, why.c_str());
        }
    }
    if (!active) {
        if (g_wasActive) {
            const int back = PutBackFlags(graph);
            Sayf("%s: ended (%s): the game's own display flags put back on %d story missions", kTag, why.c_str(), back);
        }
        g_wasActive = false;
        g_lastOpen = "?";
        g_lastMissions.clear();
        return;
    }
    // What the save shows: the story missions open now, and the ones the game opened since.
    const std::string open = OpenText(missions);
    if (!g_wasActive || open != g_lastOpen) {
        if (!g_wasActive) {
            Sayf("%s: on this save the story missions open (Available or Active) are: %s", kTag,
                 open.empty() ? "none" : open.c_str());
        } else {
            const std::string fresh = NewlyOpen(g_lastMissions, missions);
            if (!fresh.empty()) {
                Sayf("%s: the game opened %s (its rules or a script): kept hidden (not completed, not asked back)",
                     kTag, fresh.c_str());
            }
            Sayf("%s: the story missions open now: %s", kTag, open.empty() ? "none" : open.c_str());
        }
        g_lastOpen = open;
    }
    g_lastMissions = missions;
    const int wrote = HideFlags();
    if (wrote > 0) {
        Sayf("%s: %d story missions' display flags set (journal entry, objectives, start/available/complete banners "
             "hidden; 0x%02X)%s",
             kTag, wrote, kHideBits, g_wasActive ? ": the game had put them back (re-applied)" : "");
    }
    const std::string letGo = LetGoFollowed(graph);
    if (!letGo.empty()) {
        Sayf("%s: the followed tale was %s: let go with the game's own unfollow (no objective line, no guiding "
             "wind to it)",
             kTag, letGo.c_str());
    }
    g_wasActive = true;
    // The exile as the game holds it (the answer itself is the control thread's).
    const std::string locks = fasttravel::StoryLocksNow();
    if (!locks.empty() && locks != g_lastLocks) {
        g_lastLocks = locks;
        Sayf("%s: the hero's story locks as the game holds them: %s (the exile and the Iki intro %s)", kTag,
             locks.c_str(), g_exile.load(std::memory_order_relaxed) ? "answered not held" : "kept: keep_exile");
    }
    if (now >= g_nextStatus) {
        g_nextStatus = now + kStatusMs;
        const uint32_t refused = g_refused.load(std::memory_order_relaxed);
        const uint32_t unfollowed = g_unfollowed.load(std::memory_order_relaxed);
        if (refused != g_lastRefused || unfollowed != g_lastUnfollowed) {
            Sayf("%s: so far the game asked to follow a story mission %u times (refused), %u of them while one was "
                 "followed (let go)",
                 kTag, refused + unfollowed, unfollowed);
            g_lastRefused = refused;
            g_lastUnfollowed = unfollowed;
        }
    }
}

}  // namespace

void NoteImage(bool stampHolds) {
    if (!g_on.load(std::memory_order_relaxed) && !g_wasActive) return;
    const uint64_t now = GetTickCount64();
    if (now - g_lastPass < kPassMs) return;
    g_lastPass = now;
    // The title's world (StoryProbeGame.h; its graph is the last save's): never hidden there.
    const bool title = !storyprobe::GraphFound() || storyprobe::InTitleWorld();
    Pass(title, stampHolds, now);
}

void ReadSwitch(bool on, bool exile, bool gate, bool stampBackedUp, bool act) {
    static int lastOn = -1, lastExile = -1;
    if ((on ? 1 : 0) != lastOn || (exile ? 1 : 0) != lastExile) {
        if (lastOn >= 0 || on) {
            Log("%s: %s%s", kTag,
                on ? "ON (story.txt stamp): after the beach, in the mod's save folder, no story mission is shown or "
                     "followed (journal, objective line, banners, guiding wind)"
                   : "off (story.txt keep_story, or no stamp)",
                on ? (exile ? "; the exile and the Iki intro answered not held" : "; the exile kept (keep_exile)") : "");
        }
        lastOn = on ? 1 : 0;
        lastExile = exile ? 1 : 0;
    }
    if (on) InstallHook();

    // The act on the map card: on with the hide in the mod's save folder, unless keep_act. The
    // war's count from the territory book (its own lock), here twice a second, not in the hook.
    const bool actOn = on && gate && act;
    static int lastAct = -1;
    if ((actOn ? 1 : 0) != lastAct) {
        if (lastAct >= 0 || actOn) {
            if (actOn) {
                Log("%s: the act on the map card: ON: the game's act texts (%zu text ids, any language; an "
                    "English \"Act N\" by its words) are laid out as ours, the war's count (display only: no "
                    "save, no story state, no game memory written)",
                    kTag, kActTextCount);
            } else {
                Log("%s: the act on the map card: %s", kTag,
                    on && gate ? "off (story.txt keep_act): the game's act texts as the game has them"
                               : "off (no hide, or not the mod's save folder)");
            }
        }
        lastAct = actOn ? 1 : 0;
    }
    if (actOn) {
        int held = 0, places = 0;
        for (const territory::Place& p : territory::Global().Snapshot()) {
            if (p.kind == territory::Kind::Other) continue;
            ++places;
            held += p.state == territory::State::Freed || p.state == territory::State::Raided;
        }
        g_held.store(held, std::memory_order_relaxed);
        g_places.store(places, std::memory_order_relaxed);
    }
    g_act.store(actOn, std::memory_order_relaxed);
    g_on.store(on, std::memory_order_relaxed);
    g_exile.store(exile, std::memory_order_relaxed);
    g_gate.store(gate, std::memory_order_relaxed);

    // The backup before the first change: the stamp's of this launch counts; else our own once.
    static savebackup::Job job;
    if (stampBackedUp && g_backup.load(std::memory_order_relaxed) == 0) {
        g_backup.store(1, std::memory_order_relaxed);
        Log("%s: the save folder was backed up by the story stamp this launch: that backup is the hide's", kTag);
    }
    if (g_wantBackup.load(std::memory_order_relaxed) && g_backup.load(std::memory_order_relaxed) == 0) {
        const int r = job.Step(true, modsave::SavesBase(), modsave::PlayerFolder(), GetTickCount64(), kTag,
                               [](const std::string& line) { Log("%s", line.c_str()); });
        if (r != 0) {
            const std::wstring folder = job.Folder();
            Log("%s: the save folder %ls %s %ls%s", kTag, modsave::PlayerFolder().c_str(),
                r > 0 ? "backed up to" : "could NOT be backed up to",
                folder.empty() ? L"(no folder: the player's folder is not under the saves)" : folder.c_str(),
                r > 0 ? " (before the first story mission is hidden or unfollowed)" : ": nothing is hidden");
            g_backup.store(r, std::memory_order_relaxed);
        }
    }

    // The exile: answered while the hide is on for this save (nothing written; FastTravelUnlockGame.h).
    const bool want = g_active.load(std::memory_order_relaxed) && exile;
    static int lastWant = -1;
    if ((want ? 1 : 0) != lastWant) {
        const bool ok = fasttravel::AnswerIslandLocks(want);
        if (lastWant >= 0 || want) {
            Log("%s: the exile (ExileKamiagata) and the Iki intro (IkiIntro): %s", kTag,
                want ? (ok ? "answered not held for the hero from now (a runtime answer: no task asked, nothing written)"
                           : "NOT answered: the ability getter's hook is not in (another game build?)")
                     : "the game's own again");
        }
        lastWant = want ? 1 : 0;
    }

    std::vector<std::string> lines;
    {
        std::lock_guard lock(g_mutex);
        lines.swap(g_lines);
    }
    for (const std::string& l : lines) Log("%s", l.c_str());
}

bool FollowHookIn() { return g_hookIn.load(std::memory_order_acquire); }

bool ActCardOn() { return g_act.load(std::memory_order_relaxed); }

bool ActCardText(uint64_t tbid, const std::string& label, std::string* out) {
    if (!g_act.load(std::memory_order_relaxed)) return false;
    WarCount w;
    w.held = g_held.load(std::memory_order_relaxed);
    w.total = g_places.load(std::memory_order_relaxed);
    const ActText* byId = nullptr;
    if (!ActTextFor(tbid, label, w, out, &byId) || *out == label) return false;
    g_actChanged.fetch_add(1, std::memory_order_relaxed);
    // Logged once for each text id and text shown (a new count is a new line).
    char key[40];
    std::snprintf(key, sizeof(key), "%016llX|", static_cast<unsigned long long>(tbid));
    const std::string mark = key + *out;
    {
        std::lock_guard lock(g_mutex);
        for (const std::string& m : g_actLogged) {
            if (m == mark) return true;
        }
        if (g_actLogged.size() >= 64) return true;
        g_actLogged.push_back(mark);
    }
    std::string shown = *out, game = label;
    for (std::string* t : {&shown, &game}) {
        for (char& c : *t) {
            if (c == '\n' || c == '\r') c = '/';
        }
    }
    Sayf("%s: the act on the map card: \"%s\" (text id 0x%016llX, %s) laid out as \"%s\" (display only; %u act "
         "texts changed this launch)",
         kTag, game.c_str(), static_cast<unsigned long long>(tbid),
         byId ? "matched by its id" : "matched by its words", shown.c_str(),
         g_actChanged.load(std::memory_order_relaxed));
    return true;
}

}  // namespace tsv::storyhide
