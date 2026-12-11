#include "game/SeamlessBootGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/GamePiecesGame.h"
#include "game/MainMenuGame.h"
#include "game/ModSaveGame.h"
#include "game/SeamlessArrivalGame.h"
#include "game/SeamlessBoot.h"
#include "game/VrMainMenu.h"
#include "game/VrMainMenuGame.h"

namespace tsv::seamless {
namespace {

// The game's facts read for the gate and probe P1 (as TitleSceneGame.cpp's probe reads them,
// from captures/GOTVR-RESEARCH-2026-12-06.md's facts, each found here first): the world-mode
// byte (game +0x80F09: 0 no world, 1 loading, 2 a 3D world; its getter +0x5A05B0) and the
// full-screen fade (RGBA, its alpha at +0xC; the warp hands it to the fader at +0x91BC97, the
// pass-65 draw +0x728500 reads the alpha). Read only, no hook.
enum PieceId : int { kPieceMode, kPieceFade, kPieceAlpha, kPieceCount };
const pieces::Piece kPieces[kPieceCount] = {
    {"the world-mode byte (+0x80F09)", 0x5A05B0, "0F B6 81 09 0F 08 00 C3"},
    {"the full-screen fade", 0x91BC90,
     "83 A3 28 02 00 00 BF 48 8D 0D ?? ?? ?? ?? E8 ?? ?? ?? ?? 48 8D 0D", 7, 3, 7, 0x14AFF80},
    {"the fade's alpha (+0xC)", 0x728535, "80 7B 10 00 75 1B 0F 10 33 0F 28 C6 0F C6 C6 FF"},
};
constexpr uintptr_t kWorldModeAt = 0x80F09;
constexpr uintptr_t kFadeAlphaAt = 0xC;

// Probe P1: the game's fade and world mode, sampled every 50 ms from the load queued until 3 s
// after the first player image; a line when either changes.
constexpr uint64_t kProbeEveryMs = 50;
constexpr uint64_t kProbeAfterMs = 3000;
constexpr int kProbeLineBudget = 160;

std::atomic<bool> g_on{false};
std::atomic<float> g_fade{0.0f};
std::atomic<uint32_t> g_fadeRva{0};      // the fade's global (0: not found)
std::atomic<bool> g_modeKnown{false};    // the world-mode byte's getter matched

std::mutex g_mutex;  // all below
Machine g_machine;
Settings g_settings;
bool g_continueLogged = false;
bool g_playerLogged = false;
bool g_projectionLogged = false;
bool g_gateLogged = false;  // the game's fade under the gate, after the first player image
bool g_busyLogged = false;  // the load's running state last logged
int g_probeLines = 0;
uint64_t g_probeLast = 0;
float g_probeAlpha = -2.0f;
int g_probeMode = -2;
const char* g_menuLiftWhy = nullptr;  // the VR main menu's pick lifts the realm (XrTick does it)
bool g_menuResume = false;            // the VR main menu's pick goes on with the boot's own load

bool Copy(uintptr_t from, void* to, size_t bytes) {
    if (from < 0x10000) return false;
    __try {
        std::memcpy(to, reinterpret_cast<const void*>(from), bytes);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

uintptr_t Base() { return reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr)); }

// The launch's age in ms (the process's creation time), for the log.
unsigned long long SinceLaunchMs() {
    FILETIME created{}, exited{}, kernel{}, user{}, now{};
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) return 0;
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME& t) {
        return (static_cast<uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    const uint64_t a = ticks(now), b = ticks(created);
    return a > b ? static_cast<unsigned long long>((a - b) / 10000) : 0ull;
}

// The game's full-screen fade alpha now (below 0: not known).
float FadeAlpha() {
    const uint32_t rva = g_fadeRva.load(std::memory_order_relaxed);
    float alpha = -1.0f;
    if (!rva || !Copy(Base() + rva + kFadeAlphaAt, &alpha, sizeof(alpha))) return -1.0f;
    return std::isfinite(alpha) && alpha >= 0.0f && alpha <= 1.0f ? alpha : -1.0f;
}

// The world-mode byte now (-1: not known).
int WorldMode() {
    const uintptr_t game = mainmenu::GameObject();
    uint8_t mode = 0;
    if (!game || !g_modeKnown.load(std::memory_order_relaxed) || !Copy(game + kWorldModeAt, &mode, 1)) {
        return -1;
    }
    return mode;
}

// Escape pressed while the game's window is in front.
bool EscapeDown() {
    if (!(GetAsyncKeyState(VK_ESCAPE) & 0x8000)) return false;
    HWND window = GetForegroundWindow();
    DWORD process = 0;
    return window && GetWindowThreadProcessId(window, &process) && process == GetCurrentProcessId();
}

double Seconds(uint64_t from, uint64_t to) {
    return from && to >= from ? static_cast<double>(to - from) / 1000.0 : -1.0;
}

// Probe P1 (g_mutex held): the fade and the world mode while the load runs.
void Probe(uint64_t now, float alpha) {
    const uint64_t queued = g_machine.queuedAt();
    const uint64_t player = g_machine.playerAt();
    if (!queued || (player && now > player + kProbeAfterMs) || now - g_probeLast < kProbeEveryMs) return;
    g_probeLast = now;
    const int mode = WorldMode();
    const bool changed = mode != g_probeMode || std::fabs(alpha - g_probeAlpha) >= 0.02f ||
                         ((alpha == 0.0f) != (g_probeAlpha == 0.0f));
    if (player && !g_gateLogged && alpha >= 0.0f && alpha < kGameFadeGate) {
        g_gateLogged = true;
        Log("seamless: P1: the game's fade is under %.1f %llu ms after the first player image (alpha %.3f)",
            kGameFadeGate, static_cast<unsigned long long>(now - player), alpha);
    }
    if (!changed || g_probeLines >= kProbeLineBudget) return;
    ++g_probeLines;
    g_probeAlpha = alpha;
    g_probeMode = mode;
    Log("seamless: P1: +%llu ms after the load was queued%s: fade alpha %.3f, world mode %d",
        static_cast<unsigned long long>(now - queued), player ? " (after the player image)" : "", alpha,
        mode);
}

// The VR main menu's Start fresh (game/ModSaveGame.h): the save root is built once a launch,
// so `fresh` goes into save.txt for the NEXT start; the menu offers Quit to restart.
bool MenuStartFresh(std::string* message) {
    if (modsave::ActiveWhere() != modsave::Where::Mod) {
        *message = "Start fresh needs the mod's own save (save.txt): the game's own save is in use.";
        Log("vr main menu: Start fresh refused: the mod's save is not in use this launch");
        return false;
    }
    if (!modsave::ChooseSave(modsave::Choice::Fresh)) {
        *message = "Start fresh could not be set: save.txt could not be written.";
        return false;
    }
    // `fresh` only empties a folder with no saves yet (modsave::Decide): say so when it has some.
    const std::wstring player = modsave::PlayerFolder();
    if (!player.empty() && modsave::HasGameSaves(modsave::FilesIn(player))) {
        *message = "Start fresh applies at the next start, not now. TsushimaVR Save already has saves, so "
                   "the next start opens them: move them out of the folder for an empty save.";
        Log("vr main menu: Start fresh: save.txt set to fresh for the next start, but %ls already has saves "
            "(they are kept and load next start)",
            player.c_str());
        return true;
    }
    *message = "Start fresh applies at the next start, not now: an empty save then. Quit and restart for it.";
    Log("vr main menu: Start fresh: save.txt set to fresh: the next start opens an empty save (Quit to restart)");
    return true;
}

bool MenuStartFreshOffered() { return modsave::ActiveWhere() == modsave::Where::Mod; }

}  // namespace

void ReadSwitch(const std::wstring& dir) {
    static bool read = false;  // once a launch: the hold is decided at the start
    if (read) return;
    read = true;
    // The VR main menu first (main_menu.txt `vr`, menu_auto_load=, the saves): with it the
    // seamless boot is always on (the owner, 2026-12-09), and the early load only with Auto load.
    // The mod's own save (game/ModSaveGame.h): Load lists its saves; Start fresh sets the next start.
    vrmainmenu::SetSavesRoot(&modsave::SavesBase);
    vrmainmenu::SetStartFresh(&MenuStartFresh);
    vrmainmenu::SetStartFreshOffered(&MenuStartFreshOffered);
    vrmainmenu::Setup(dir);
    switches::Stream file(dir, L"seamless_boot.txt");
    const bool there = static_cast<bool>(file);
    const std::string text =
        there ? std::string(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()) : std::string();
    int bad = 0;
    Settings s = Parse(text, there, &bad);
    if (vrmainmenu::Wanted()) {
        if (!s.on) {
            Log("seamless: ON for the VR main menu (always on with it; %s is not used)",
                there ? "\"off\" in seamless_boot.txt" : "no seamless_boot.txt");
        }
        s.on = true;
        if (vrmainmenu::MenuUp() && s.early) {
            s.early = false;
            Log("seamless: early off this launch: the VR main menu first (the title loads behind the realm)");
        }
    }
    if (!s.on) {
        Log("seamless: off (%s): the boot shows the title and the loading screen as before",
            there ? "\"off\" in seamless_boot.txt" : "no seamless_boot.txt");
        return;
    }
    Log("seamless: ON (seamless_boot.txt): early %s (the load at the boot's end, no title; else %.1f s after "
        "Continue), the fade from %s, fade %.1f s, settle %.2f s, limit %.0f s after the load (not while it "
        "runs; cap 120 s); boot_menu.txt and auto_continue.txt are not used; %d lines not understood",
        s.early ? "on" : "off", s.delayMs / 1000.0,
        s.start == FadeStart::Image ? "the first player image (start image)" : "the game's fade done (start game)",
        s.fadeMs / 1000.0, s.settleMs / 1000.0, s.limitMs / 1000.0, bad);
    // The arrival (S2): the game's own get-up as the black lifts, or nothing.
    const bool arrivalReady = arrival::Setup(s.arrivalProbe, dir);
    if (s.arrival == Arrival::None) {
        Log("seamless: arrival none: no move on Jin, the fade as before%s",
            s.arrivalProbe ? " (the probe is on)" : "");
    } else {
        Log("seamless: arrival %s: %016llX is played on Jin in the black, the fade reveals it (%s)%s",
            ArrivalName(s.arrival), static_cast<unsigned long long>(s.arrivalKey),
            arrivalReady ? "the game's code found" : "NOT possible: the game's code is not as expected; the fade as before",
            s.arrivalProbe ? "; the probe is on" : "");
    }
    pieces::Found found[kPieceCount];
    pieces::FindAll("seamless", kPieces, kPieceCount, found);
    if (found[kPieceFade].ok(kPieces[kPieceFade]) && found[kPieceAlpha].ok(kPieces[kPieceAlpha])) {
        g_fadeRva.store(found[kPieceFade].data, std::memory_order_relaxed);
    } else {
        Log("seamless: the game's fade cannot be read: the gate waits 1.5 s after the first player image");
    }
    g_modeKnown.store(found[kPieceMode].ok(kPieces[kPieceMode]), std::memory_order_relaxed);

    // The save check, before the game draws anything.
    std::string name, folder;
    const char* why = "";
    int players = 0;
    const int slot = mainmenu::FindNewestSave(&name, &folder, &why, &players);
    // More than one player: the confirm is pressed on Continue instead, which works in the black.
    const bool save = slot >= 0 || players > 1;
    const uint64_t now = GetTickCount64();
    {
        std::lock_guard lock(g_mutex);
        g_settings = s;
        g_machine.Start(s, save, now);
        if (arrivalReady) g_machine.ArmArrival();
        g_machine.SetMenu(vrmainmenu::MenuUp());
    }
    g_fade.store(1.0f, std::memory_order_relaxed);
    g_on.store(true, std::memory_order_relaxed);
    if (slot >= 0) {
        Log("seamless: hold (a save: %s of player %s): black until Jin", name.c_str(), folder.c_str());
    } else if (save) {
        Log("seamless: hold (%s): black until Jin; the confirm is pressed on Continue", why);
    } else {
        Log("seamless: no save (%s): black until the title's labels, then a fade onto the title", why);
    }
    Log("seamless: stage %s at %llu ms (%s)", StageName(save ? Stage::Hold : Stage::NoSave), SinceLaunchMs(),
        save ? "a save" : "no save");
}

bool On() { return g_on.load(std::memory_order_relaxed); }

void NoteTitleRow(bool isContinue) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_machine.NoteTitleRow(now, isContinue);
    if (isContinue && !g_continueLogged) {
        g_continueLogged = true;
        Log("seamless: Continue is laid out at %llu ms: the load in %.1f s", SinceLaunchMs(),
            g_settings.delayMs / 1000.0);
    }
}

bool TakeLoad() {
    if (!On()) return false;
    std::lock_guard lock(g_mutex);
    return g_machine.TakeLoad(GetTickCount64());
}

void NoteLoad(bool queued, const char* how) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_machine.NoteLoad(now, queued);
    if (queued) {
        Log("seamless: load queued %.1f s after Continue at %llu ms (%s); keyboard and mouse do not cancel it",
            g_machine.continueAt() ? Seconds(g_machine.continueAt(), now) : -1.0, SinceLaunchMs(), how);
    } else {
        Log("seamless: the load could NOT be queued (%s)", how);
    }
}

bool WantEarly() {
    if (!On()) return false;
    std::lock_guard lock(g_mutex);
    return g_machine.WantEarly();
}

void NoteEarly(bool queued, const char* how) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    if (queued) {
        g_machine.NoteEarly(now);
        Log("seamless: early: the load is queued at the boot's end at %llu ms, instead of the title's warp (%s); "
            "the title's warp runs after all if no warp is up in %.0f s",
            SinceLaunchMs(), how, kEarlyWaitMs / 1000.0);
    } else {
        Log("seamless: early: not used (%s): the title's warp, then its Continue", how);
    }
}

void NoteEarlyWarp(int warps) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_machine.NoteEarlyWarp(now);
    Log("seamless: early: the load's warp is up at %llu ms, %.2f s after the queue (%d warp%s): the boot ends "
        "with no title",
        SinceLaunchMs(), Seconds(g_machine.earlyAt(), now), warps, warps == 1 ? "" : "s");
}

void NoteEarlyFallback(const char* why) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    Log("seamless: early: FALLBACK at %llu ms, %.1f s after the queue (%s): the title's warp after all, then "
        "its Continue",
        SinceLaunchMs(), Seconds(g_machine.earlyAt(), now), why);
    g_machine.NoteEarlyFallback();
}

bool EarlyFailed() {
    if (!On()) return false;
    std::lock_guard lock(g_mutex);
    return g_machine.earlyFailed();
}

void NoteImage(bool player, bool cutscene, bool menu) {
    (void)menu;
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    if (g_machine.stage() == Stage::Done) return;
    g_machine.NoteImage(now, player, cutscene);
    if (player && g_machine.playerAt() && !g_playerLogged) {
        g_playerLogged = true;
        Log("seamless: P1: the first player image at %llu ms, %.2f s after the load was queued (fade alpha "
            "%.3f, world mode %d)",
            SinceLaunchMs(), Seconds(g_machine.queuedAt(), now), FadeAlpha(), WorldMode());
    }
}

Frame XrTick(bool projection, bool bDown, bool canFade) {
    Frame f;
    if (!On()) {
        g_fade.store(0.0f, std::memory_order_relaxed);
        return f;
    }
    const uint64_t now = GetTickCount64();
    static uint64_t bSince = 0;  // the headset's thread only
    bSince = bDown ? (bSince ? bSince : now) : 0;
    const bool escape = EscapeDown();
    const float alpha = FadeAlpha();
    std::lock_guard lock(g_mutex);
    const Stage was = g_machine.stage();
    if (projection && g_machine.queuedAt() && !g_projectionLogged) {
        g_projectionLogged = true;
        Log("seamless: P1: the first projection from the head at %llu ms, %.2f s after the load was queued",
            SinceLaunchMs(), Seconds(g_machine.queuedAt(), now));
    }
    Probe(now, alpha);
    // The VR main menu: holding B (0.5 s) while the boot holds shows it (Auto load on); while
    // it is up the stages wait for a pick, and B is the menu's (it no longer lifts the black).
    const bool menuOn = vrmainmenu::Wanted();
    if (menuOn) {
        static vrmainmenu::HoldB holdB;
        const bool fired = holdB.Update(bDown, now);
        // With the auto load's panel up B is its (a tap cancels): the hold is only the fallback.
        if (fired && g_machine.Holding() && g_machine.stage() != Stage::Settle && !vrmainmenu::MenuUp() &&
            !vrmainmenu::AutoRunning()) {
            vrmainmenu::OpenMenu(g_machine.queuedAt() ? "B held 0.5 s while the newest save loads"
                                                      : "B held 0.5 s before the load");
        }
        if (g_menuResume) {
            g_menuResume = false;
            vrmainmenu::CloseMenu("Continue: the boot's own load goes on");
        }
        g_machine.SetMenu(vrmainmenu::MenuUp());
        if (g_menuLiftWhy) {
            g_machine.MenuLift(now, g_menuLiftWhy, canFade);
            g_menuLiftWhy = nullptr;
        }
    }
    // The world-mode byte: while the game's warp runs (no world, or loading) the black stays.
    if (g_machine.Holding()) {
        g_machine.NoteWorld(WorldMode());
        const bool busy = g_machine.LoadBusy();
        if (busy != g_busyLogged) {
            g_busyLogged = busy;
            Log("seamless: the game's load %s at %llu ms, %.1f s after it was queued (world mode %d)%s",
                busy ? "is running" : "is over", SinceLaunchMs(), Seconds(g_machine.queuedAt(), now), g_machine.worldMode(),
                busy ? ": black until the player image; the cap is 120 s after the queue"
                     : ": the file's limit counts from here");
        }
    }
    const Step step = g_machine.Tick(now, projection, alpha, menuOn ? 0 : bSince, escape, canFade);
    if (menuOn && !g_machine.Holding() && vrmainmenu::MenuUp()) {
        vrmainmenu::CloseMenu(g_machine.outcome());
    }
    if (step.changed) {
        // FadeIn and Done can come in one tick (a cut): both are logged.
        if (step.stage == Stage::Done && was != Stage::FadeIn) {
            Log("seamless: stage %s at %llu ms (%s)", StageName(Stage::FadeIn), SinceLaunchMs(),
                g_machine.outcome());
        }
        if (step.stage == Stage::Settle) {
            Log("seamless: ready (player image, projection, fade alpha %.2f) at %llu ms", g_machine.readyAlpha(),
                SinceLaunchMs());
        }
        Log("seamless: stage %s at %llu ms (%s)", StageName(step.stage), SinceLaunchMs(),
            step.stage == Stage::FadeIn || step.stage == Stage::Done ? g_machine.outcome() : step.why);
        if (g_machine.menuLoad() && (step.stage == Stage::FadeIn || step.stage == Stage::Done) &&
            was != Stage::FadeIn) {
            Log("vr main menu: the realm hands the view to the game at %llu ms, %.1f s after the pick's load "
                "(%s)",
                SinceLaunchMs(), Seconds(g_machine.queuedAt(), now), g_machine.outcome());
        }
        if (step.stage == Stage::Done) {
            Log("seamless: faded in at %llu ms since the launch: %s (black for %.1f s%s; the fade began %.2f s "
                "after the first player image)",
                SinceLaunchMs(), g_machine.outcome(), Seconds(g_machine.startAt(), g_machine.fadeAt()),
                g_machine.cut() ? ", a cut" : "", Seconds(g_machine.playerAt(), g_machine.fadeAt()));
        }
    }
    g_fade.store(g_machine.Black(now), std::memory_order_relaxed);
    f.cover = g_machine.Holding();
    f.hud = g_machine.Hud();
    return f;
}

void GameTick(uintptr_t jin, bool onFoot) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    if (jin) arrival::ProbeTable(jin);
    arrival::Update(now);
    uint64_t key = 0;
    {
        std::lock_guard lock(g_mutex);
        if (!g_machine.ArrivalDue()) return;
        key = g_settings.arrivalKey;
        if (!jin) return;  // the next image (the settle waits kArrivalWaitMs at most)
        if (!onFoot) {
            g_machine.NoteArrival(now, false);
            Log("seamless: arrival: not played (Jin is not on foot: on his horse or in the air); the fade as before");
            return;
        }
    }
    const char* why = nullptr;
    const bool launched = arrival::Start(jin, key, &why);
    std::lock_guard lock(g_mutex);
    g_machine.NoteArrival(GetTickCount64(), launched);
    if (launched) {
        Log("seamless: arrival: started %.2f s after the first player image; the black holds %.1f s more, then the fade",
            Seconds(g_machine.playerAt(), now), kArrivalSettleMs / 1000.0);
    } else {
        Log("seamless: arrival: %016llX not played (%s): the fade as before", static_cast<unsigned long long>(key),
            why ? why : "?");
    }
}

bool ArrivalPlaying() { return arrival::Playing(); }

void MenuLoad(const char* how) {
    if (!On()) return;
    const uint64_t now = GetTickCount64();
    std::lock_guard lock(g_mutex);
    g_machine.NoteMenuLoad(now);
    Log("seamless: the VR main menu's pick queued the game's load at %llu ms (%s): the realm holds through the load, until Jin, the game's own camera after it, or 60 s",
        SinceLaunchMs(), how);
}

void MenuResume(const char* why) {
    if (!On()) return;
    std::lock_guard lock(g_mutex);
    g_menuResume = true;
    Log("seamless: the VR main menu goes (%s)", why);
}

void MenuLift(const char* why) {
    if (!On()) return;
    std::lock_guard lock(g_mutex);
    g_menuLiftWhy = why;
}

bool BootLoadQueued() {
    if (!On()) return false;
    std::lock_guard lock(g_mutex);
    return g_machine.queuedAt() != 0;
}

AutoInfo Info() {
    AutoInfo i;
    if (!On()) return i;
    std::lock_guard lock(g_mutex);
    i.holding = g_machine.Holding();
    i.loadTaken = g_machine.loadTaken();
    i.menuLoad = g_machine.menuLoad();
    i.arriving = g_machine.stage() == Stage::Settle;
    return i;
}

bool CancelAutoLoad() {
    if (!On()) return false;
    std::lock_guard lock(g_mutex);
    const bool ok = g_machine.CancelForMenu();
    Log("seamless: the auto load's cancel at %llu ms: %s", SinceLaunchMs(),
        ok ? "in time (no load taken): the menu holds the boot" : "too late (the game's load was taken)");
    return ok;
}

float FadeNow() { return On() ? g_fade.load(std::memory_order_relaxed) : 0.0f; }

bool FadeWanted() { return On(); }

// The feature table's row (docs/FEATURE-BASE.md P6): the XR frame's boot stages, unchanged, from
// the table; the black and the HUD go back to the hub for the frame's layers. A row of its own,
// apart from seamless+mainmenu (MainMenuGame.cpp): it runs on the XR thread, installed from
// xr::Start (InstallStage::XrThread) as XrTick ran whether the camera hooks were in or not.
namespace {

class XrRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "seamlessxr"; }
    void OnXr(const feature::XrCtx& c) override {
        const seamless::Frame boot = seamless::XrTick(c.projection, c.bDown, c.canFade);
        c.out->cover = boot.cover;
        c.out->hud = boot.hud;
    }
};
XrRowFeature g_xrRow;

}  // namespace

feature::Feature& XrRow() { return g_xrRow; }

}  // namespace tsv::seamless
