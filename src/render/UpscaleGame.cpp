#include "render/UpscaleGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <type_traits>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/SyncStereoGame.h"
#include "render/FfxApi.h"
#include "render/FrameGenPolicy.h"
#include "render/FsrFrameGen.h"
#include "render/FsrFrameGenGame.h"
#include "render/GameFrameGenGame.h"
#include "render/PerEyeUpscaleGame.h"

namespace tsv::upscale {
namespace {

std::wstring g_dir;
std::mutex g_lock;
Settings g_settings;
bool g_read = false;
FILETIME g_stamp{};
bool g_there = false;
std::atomic<uint64_t> g_lastPoll{0};
DWORD g_gameAa = 0, g_gameMethod = 0;  // the game's graphics at start (LogGame)
bool g_nativeAtStart = false;          // native stereo `on` ran at start
std::atomic<bool> g_fallbackWarned{false};
// For the debug panel (GameView): the game's graphics as read at start, and the watch's last.
std::mutex g_viewLock;
GameView g_view;

std::string ReadFile(const std::wstring& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

bool Exists(const wchar_t* name) {
    return switches::SwitchOn(g_dir, name);
}

void Read(bool force) {
    const std::wstring path = g_dir + L"upscale.txt";
    WIN32_FILE_ATTRIBUTE_DATA data{};
    const bool there = GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) != 0;
    const FILETIME stamp = there ? data.ftLastWriteTime : FILETIME{};
    std::lock_guard lock(g_lock);
    if (!force && g_read && there == g_there && CompareFileTime(&stamp, &g_stamp) == 0) {
        return;
    }
    g_read = true;
    g_there = there;
    g_stamp = stamp;
    const Settings s = there ? Parse(ReadFile(path)) : Settings{};
    g_settings = s;
    if (!s.understood) {
        Log("upscale: upscale.txt was not understood (off | sharpen <0..1> | fsr|xess|dlss [per_eye] [sharpen "
            "<0..1>]): off");
    } else {
        Log("upscale: %s%s, sharpening %.2f", ModeName(s.mode), there ? "" : " (no upscale.txt)",
            s.sharpen);
        if (s.mode == Mode::Fsr) {
            if (s.gameSharpen >= 0.0f) {
                Log("upscale: game_sharpen %.2f: FSR's own sharpening in each eye's dispatch under native stereo is "
                    "%s (the game asks its own; the mod's `sharpen` after it is apart)",
                    s.gameSharpen, s.gameSharpen > 0.0f ? "set to this" : "OFF");
            } else {
                Log("upscale: game_sharpen not set: FSR's own sharpening as the game asks");
            }
        }
    }
}

// --- The game's graphics, for the log ---------------------------------------------------------

bool GameValue(const wchar_t* name, DWORD* value) {
    DWORD size = sizeof(*value);
    return RegGetValueW(HKEY_CURRENT_USER,
                        L"Software\\Sucker Punch Productions\\Ghost of Tsushima DIRECTOR'S CUT\\Graphics",
                        name, RRF_RT_REG_DWORD, nullptr, value, &size) == ERROR_SUCCESS;
}

void LogGame(Mode mode) {
    DWORD aa = 0, method = 0, quality = 0, width = 0, height = 0;
    if (!GameValue(L"AA", &aa) || !GameValue(L"UpscaleMethod", &method)) {
        Log("upscale: the game's graphics settings were not read");
        return;
    }
    GameValue(L"UpscaleQuality", &quality);
    GameValue(L"FullscreenWidth", &width);
    GameValue(L"FullscreenHeight", &height);
    {
        DWORD frameGen = 0, dlssg = 0;
        GameValue(L"FrameGen", &frameGen);
        GameValue(L"DLSSG", &dlssg);
        std::lock_guard lock(g_viewLock);
        g_view.read = true;
        g_view.aa = aa;
        g_view.method = method;
        g_view.quality = quality;
        g_view.frameGen = frameGen != 0;
        g_view.dlssg = dlssg != 0;
    }
    const bool pairs = Exists(L"stereo_on.txt");
    // Native stereo's own state: syncstereo::Install ran first (CameraProbe.cpp).
    const bool native = syncstereo::CurrentMode() == syncstereo::Mode::On && !syncstereo::FallbackPairs();
    g_gameAa = aa;
    g_gameMethod = method;
    // Native stereo's warnings (SyncStereoGame.h): the game's one history and the eyes.
    {
        const char* temporalName = GameTemporalName(aa, method);
        syncstereo::SetGameAa(GameTemporal(aa, method), temporalName ? temporalName : GameAaName(aa));
    }
    g_nativeAtStart = native;
    Log("upscale: the game's graphics at start: %lux%lu, AA %s, upscaler %s (quality %lu); "
        "stereo_on.txt %s, native stereo %s%s",
        width, height, GameAaName(aa), GameUpscalerName(method), quality, pairs ? "there" : "not there",
        native ? "on" : "not on", Exists(L"vr_aa.txt") ? "; vr_aa.txt chose it" : "");
    Log("upscale: %s", ModeLine(aa, method, native, pairs, Current().perEye, mode).c_str());
    const char* advice = Advice(aa, method, pairs, native, mode, Current().perEye);
    if (advice[0]) Log("upscale: %s", advice);
}

// --- The watch on the game's FidelityFX calls ---------------------------------------------------

ffx::PfnCreateContext g_create = nullptr;
ffx::PfnDestroyContext g_destroy = nullptr;
ffx::PfnQuery g_query = nullptr;
ffx::PfnDispatch g_dispatch = nullptr;
ffx::PfnConfigure g_configure = nullptr;
bool g_perEye = false;  // upscale.txt `fsr per_eye` at start, with native stereo `on`

struct Watch {
    std::mutex lock;
    ffx::Context named = nullptr;  // the last context whose provider was logged
    uint64_t since = 0;
    int dispatches = 0;
    int implausible = 0;
    int resets = 0;
    ffx::DispatchDescUpscale last{};
    bool haveLast = false;
};
Watch g_watch;

// FSR per eye (Upscale.h EyeRouter, docs/UPSCALE.md "FSR 4 per eye"): the game's upscale
// context, the right eye's twin made with the same description, and the routing.
struct PerEye {
    std::mutex lock;
    ffx::Context game = nullptr;  // the game's upscale context (its handle)
    ffx::Context twin = nullptr;  // the right eye's, made by the mod
    EyeRouter router;
    bool firstSeen[2] = {false, false};
    bool configureWarned = false;
    bool createSeen = false;      // the game's upscale context was made through the watch
    bool noTwinWarned = false;    // a dispatch on a context without a twin was logged
    DWORD thread = 0;  // the first dispatch's thread
    ffx::FloatCoords2D jitter[2]{};
    float frameMs[2] = {0.0f, 0.0f};
    uint64_t since = 0;
    // The masks and inputs each eye's dispatch was given (Upscale.h MaskTally), every 10 s.
    MaskTally masks;
    uint64_t maskSince = 0;
    // For the 5 s line (cleared after each).
    struct Counts {
        int dispatches[2] = {0, 0};
        int resets[2] = {0, 0};
        int modResets[2] = {0, 0};
        int notOwnPrev[2] = {0, 0};
        int modFrames[2] = {0, 0};
        int cutKept = 0;  // ns-pairs-drop: right resets not sent (native stereo's own cut)
        int twice[2] = {0, 0};
        int unrouted = 0;
        int unroutedResets = 0;
        int failed[2] = {0, 0};
        int otherThread = 0;
    } n;
};
PerEye g_eye;

// The game's frame generation in VR (render/FrameGenPolicy.h, docs/UPSCALE.md "Frame generation
// in VR"): its configure calls, held in pass-through; the presents' thread; where the cap waits.
bool g_vr = false;          // Install ran: the mod is in VR (flat_mode.txt never gets here)
bool g_upscaleWatch = false;  // upscale.txt `fsr`: the upscale part of the watch
std::atomic<void (*)()> g_gamePacer{nullptr};
std::atomic<bool> g_paceOnGame{false};
std::atomic<DWORD> g_fgThread{0};  // the thread of the game's last frame-generation configure

struct FrameGenWatch {
    std::mutex lock;
    bool seen = false;           // a frame-generation configure call came
    bool gameOn = false;         // the game's last call asked for it on
    bool loggedHold = false;
    bool loggedFirst = false;
    bool loggedOddRect = false;
    const char* loggedWhy = nullptr;  // the last "not read, not sent on" reason logged
    uint64_t since = 0;
    // For the 5 s line (cleared after each).
    struct Counts {
        int configures = 0, held = 0, alreadyOff = 0, leftAlone = 0, oddRect = 0;
        int presents = 0, presentsGame = 0, presentsOther = 0;
    } n;
    // The cap's window (FrameGenPolicy.h ChoosePace).
    uint32_t windowPresents = 0, windowOther = 0, windowConfigures = 0;
    DWORD presentThread = 0;
    int threadChanges = 0;
};
FrameGenWatch g_fg;

const char* ThreadLabel(DWORD thread) {
    const DWORD fg = g_fgThread.load(std::memory_order_relaxed);
    if (!fg) return "no frame-generation calls seen";
    return thread == fg ? "the game's own (its frame-generation calls' thread)"
                        : "not the game's frame-generation thread: AMD's presenter";
}

// The game's frame-generation configure call: logged, and in VR held in pass-through.
// Returns the description to send on (the game's own, or `copy`), or null in VR for a call that
// does not read as AMD's layout: it is not sent on (FrameGenPolicy.h Decide), so the proxy keeps
// its last held-off configure and never makes frames.
const ffx::Header* FrameGenConfigure(const ffx::Header* desc, framegen::ConfigureDescFrameGen* copy) {
    const auto* d = reinterpret_cast<const framegen::ConfigureDescFrameGen*>(desc);
    const framegen::Decision decision = framegen::Decide(g_vr, desc, d);
    if (decision.verdict == framegen::Verdict::NotFrameGen) return desc;
    const DWORD thread = GetCurrentThreadId();
    g_fgThread.store(thread, std::memory_order_relaxed);
    const bool known = decision.verdict == framegen::Verdict::HoldOff ||
                       decision.verdict == framegen::Verdict::AlreadyOff ||
                       decision.verdict == framegen::Verdict::Flat;
    const bool on = known && d->frameGenerationEnabled != 0;
    bool first = false, changed = false, hold = false, oddRect = false;
    const char* why = nullptr;
    {
        std::lock_guard lock(g_fg.lock);
        first = !g_fg.loggedFirst;
        g_fg.loggedFirst = true;
        changed = !first && known && on != g_fg.gameOn;
        if (known) g_fg.gameOn = on;
        g_fg.seen = true;
        ++g_fg.n.configures;
        if (decision.oddRect) {
            ++g_fg.n.oddRect;
            oddRect = !g_fg.loggedOddRect;
            g_fg.loggedOddRect = true;
        }
        ++g_fg.windowConfigures;
        switch (decision.verdict) {
            case framegen::Verdict::HoldOff:
                ++g_fg.n.held;
                hold = !g_fg.loggedHold;
                g_fg.loggedHold = true;
                break;
            case framegen::Verdict::AlreadyOff: ++g_fg.n.alreadyOff; break;
            case framegen::Verdict::Unknown:
                ++g_fg.n.leftAlone;
                if (g_fg.loggedWhy != decision.why) {
                    g_fg.loggedWhy = decision.why;
                    why = decision.why;
                }
                break;
            default: break;
        }
    }
    {
        std::lock_guard lock(g_viewLock);
        g_view.frameGenSeen = true;
        g_view.frameGenHeld = decision.verdict == framegen::Verdict::HoldOff;
        g_view.frameGenLeftAlone = decision.verdict == framegen::Verdict::Unknown;
    }
    if (first) {
        if (known) {
            Log("framegen: the game's first frame-generation configure: frame generation %s (thread %lu, "
                "async %u, only generated %u, flags 0x%X, rect %dx%d, swapchain %p)",
                on ? "ON" : "off", thread, d->allowAsyncWorkloads, d->onlyPresentGenerated, d->flags,
                d->generationRect.width, d->generationRect.height, d->swapChain);
        } else {
            Log("framegen: the game's first frame-generation configure (thread %lu) does not read as "
                "AMD's layout", thread);
        }
    }
    if (changed) Log("framegen: the game turned its frame generation %s (thread %lu)", on ? "ON" : "off", thread);
    if (hold) {
        // game-fg: per eye (render/GameFrameGen.h) when game_fg.txt and its conditions hold.
        Log(gamefg::CurrentMode() == gamefg::Mode::Route
                ? "framegen: the game's frame generation is ON; in VR it runs per eye (game fg), the proxy in "
                  "passthrough"
                : "framegen: the game's frame generation is ON; the mod keeps it in passthrough in VR");
    }
    if (oddRect) {
        const framegen::Rect2D& r = d->generationRect;
        Log("framegen: the game's configure carries a generation rectangle that is not a picture's (left %d, "
            "top %d, %dx%d, frame %llu, async %u, flags 0x%X, swapchain %p): the rest is AMD's layout, so it is "
            "still %s; the copy sends the rectangle empty",
            r.left, r.top, r.width, r.height, static_cast<unsigned long long>(d->frameID), d->allowAsyncWorkloads,
            d->flags, d->swapChain,
            decision.verdict == framegen::Verdict::HoldOff ? "held off in VR" : "sent on (frame generation off)");
    }
    if (why) {
        Log("framegen: a frame-generation configure call was NOT READ and NOT SENT ON: %s. AMD's proxy keeps "
            "its last configure (held off, or none: passthrough), so frame generation stays off in VR", why);
    }
    if (decision.verdict == framegen::Verdict::HoldOff ||
        (decision.verdict == framegen::Verdict::AlreadyOff && decision.oddRect)) {
        *copy = framegen::HeldOff(*d);
        return &copy->header;
    }
    if (decision.verdict == framegen::Verdict::Unknown) return nullptr;
    return desc;
}

// The cap's wait on the game's own thread (FrameGenPolicy.h ChoosePace), at its configure call.
void PaceOnGameThread() {
    if (!g_paceOnGame.load(std::memory_order_relaxed)) return;
    void (*pace)() = g_gamePacer.load(std::memory_order_acquire);
    if (pace) pace();
}

void LogProvider(ffx::Context* context, const char* when, bool twin = false) {
    if (!g_query || !context) return;
    ffx::QueryGetProviderVersion query{};
    query.header.type = ffx::kQueryGetProviderVersion;
    const ffx::ReturnCode result = g_query(context, &query.header);
    if (result != ffx::kOk || !query.versionName) {
        Log("upscale: fsr: the game's upscaler (%s): the provider query failed (%u)", when,
            static_cast<unsigned>(result));
        return;
    }
    char name[64]{};
    strncpy_s(name, query.versionName, _TRUNCATE);
    {
        std::lock_guard lock(g_viewLock);
        strncpy_s(twin ? g_view.twinProvider : g_view.provider, name, _TRUNCATE);
    }
    Log("upscale: fsr: %s is %s (provider 0x%llX, %s)%s",
        twin ? "fsr per eye: the right eye's context" : "the game's upscaler", name,
        static_cast<unsigned long long>(query.versionId), when,
        name[0] == '4' ? ": FSR 4 from the driver" : ": not FSR 4 (the driver's switch is off, or "
                                                      "the card is not a Radeon RX 9000)");
}

// FSR per eye: the right eye's context, made through the same SDK DLL with the game's own
// create description (its chain too: the DX12 backend's device), right after the game's. Both
// are the driver's FSR 4 when the driver upgrades the game's.
void MakeTwin(ffx::Context game, ffx::Header* desc, const void* memCb) {
    ffx::Context old = nullptr;
    {
        std::lock_guard lock(g_eye.lock);
        old = g_eye.twin;
        g_eye.twin = nullptr;
        g_eye.game = nullptr;
    }
    if (old) {
        // The game made a new context without ending the last (it should not): end ours too.
        g_destroy(&old, nullptr);
        syncstereo::SetPerEyeUpscale(false);
        Log("upscale: fsr per eye: the game made a new context; the right eye's last one ended");
    }
    ffx::Context twin = nullptr;
    const ffx::ReturnCode made = g_create(&twin, desc, memCb);
    if (made != ffx::kOk || !twin) {
        Log("upscale: fsr per eye: the right eye's context was NOT made (%u): one context for both "
            "eyes, as the game made it (the picture doubles under native stereo)",
            static_cast<unsigned>(made));
        return;
    }
    {
        std::lock_guard lock(g_eye.lock);
        g_eye.game = game;
        g_eye.twin = twin;
        g_eye.router = EyeRouter{};
        g_eye.firstSeen[0] = g_eye.firstSeen[1] = false;
        g_eye.masks = MaskTally{};
        g_eye.maskSince = 0;
    }
    {
        std::lock_guard lock(g_viewLock);
        g_view.perEye = true;
    }
    Log("upscale: fsr per eye: the right eye's context made (the same description as the game's; "
        "the left eye keeps the game's context): each eye its own history");
    LogProvider(&twin, "at its creation", true);
    syncstereo::SetPerEyeUpscale(true);
}

ffx::ReturnCode HookCreate(ffx::Context* context, ffx::Header* desc, const void* memCb) {
    const ffx::ReturnCode result = g_create(context, desc, memCb);
    if (const char* fgName = desc ? framegen::CreateName(desc->type) : nullptr) {
        // Frame generation's contexts: logged (its thread, and the proxy swapchain it made).
        const DWORD thread = GetCurrentThreadId();
        if (desc->type == framegen::kCreateFrameGen) {
            const auto* fg = reinterpret_cast<const framegen::CreateDescFrameGen*>(desc);
            Log("framegen: the game made its %s context (%u) on thread %lu: display %ux%u, render up to "
                "%ux%u, format %u, flags 0x%X",
                fgName, static_cast<unsigned>(result), thread, fg->displaySize.width, fg->displaySize.height,
                fg->maxRenderSize.width, fg->maxRenderSize.height, fg->backBufferFormat, fg->flags);
            // Which frame generation the driver gave the game (FSR 3.1's, or the driver's FSR 4).
            if (result == ffx::kOk && g_query && context && *context) {
                ffx::QueryGetProviderVersion query{};
                query.header.type = ffx::kQueryGetProviderVersion;
                if (g_query(context, &query.header) == ffx::kOk && query.versionName) {
                    char name[64]{};
                    strncpy_s(name, query.versionName, _TRUNCATE);
                    Log("framegen: the game's frame generation is %s (provider 0x%llX)%s", name,
                        static_cast<unsigned long long>(query.versionId),
                        name[0] == '4' ? ": FSR 4 from the driver" : ": FSR 3.1's");
                }
            }
            // game-fg: the right eye's twin, from the game's own description (render/GameFrameGenGame.h).
            if (result == ffx::kOk && context && *context) gamefg::NoteGameCreate(*context, desc, memCb);
        } else if ((desc->type & ffx::kEffectMask) == framegen::kEffectSwapchain) {
            // Each of the three swapchain descriptions has the swapchain's out pointer first.
            struct SwapchainOut {
                ffx::Header header;
                void** swapchain;
            };
            const auto* sc = reinterpret_cast<const SwapchainOut*>(desc);
            Log("framegen: the game made its %s context (%u) on thread %lu: proxy swapchain %p%s",
                fgName, static_cast<unsigned>(result), thread,
                result == ffx::kOk && sc->swapchain ? *sc->swapchain : nullptr,
                g_vr ? "; in VR the mod keeps frame generation in passthrough" : "");
        } else {
            Log("framegen: the game made its %s context (%u) on thread %lu", fgName,
                static_cast<unsigned>(result), thread);
        }
    }
    if (g_upscaleWatch && desc && (desc->type & ffx::kEffectMask) == ffx::kEffectUpscale &&
        desc->type == ffx::kCreateContextUpscale) {
        const auto* up = reinterpret_cast<const ffx::CreateContextDescUpscale*>(desc);
        Log("upscale: fsr: the game made its upscale context (%u): up to %ux%u -> %ux%u, flags 0x%X",
            static_cast<unsigned>(result), up->maxRenderSize.width, up->maxRenderSize.height,
            up->maxUpscaleSize.width, up->maxUpscaleSize.height, up->flags);
        if (result == ffx::kOk) {
            fsrfg::NoteUpscaleCreate(up->flags, up->maxRenderSize);  // fsr_framegen.txt: flags, quality (fix/fsr-framegen-2)
            LogProvider(context, "at its creation");
            {
                std::lock_guard lock(g_watch.lock);
                g_watch.named = context ? *context : nullptr;
            }
            if (g_perEye && context) {
                {
                    std::lock_guard lock(g_eye.lock);
                    g_eye.createSeen = true;
                }
                MakeTwin(*context, desc, memCb);
            }
        }
    }
    return result;
}

ffx::ReturnCode HookDestroy(ffx::Context* context, const void* memCb) {
    gamefg::NoteGameDestroy(context ? *context : nullptr, memCb);  // game-fg: the twin ends with the game's FG context
    ffx::Context twin = nullptr;
    {
        std::lock_guard lock(g_eye.lock);
        if (context && *context && *context == g_eye.game) {
            twin = g_eye.twin;
            g_eye.twin = nullptr;
            g_eye.game = nullptr;
        }
    }
    if (twin) {
        // The game ends its context when its GPU work is done; the twin's ran in the same lists.
        const ffx::ReturnCode ended = g_destroy(&twin, memCb);
        syncstereo::SetPerEyeUpscale(false);
        {
            std::lock_guard lock(g_viewLock);
            g_view.perEye = false;
            g_view.twinProvider[0] = 0;
        }
        Log("upscale: fsr per eye: the game ended its context; the right eye's ended too (%u)",
            static_cast<unsigned>(ended));
    }
    {
        std::lock_guard lock(g_watch.lock);
        if (context && *context == g_watch.named) {
            g_watch.named = nullptr;
            Log("upscale: fsr: the game ended its upscale context");
        }
    }
    return g_destroy(context, memCb);
}

// The game's settings of its context (ffxConfigure) go to the twin too, so both eyes' FSR
// is configured alike.
ffx::ReturnCode HookConfigure(ffx::Context* context, const ffx::Header* desc) {
    if (desc && desc->type == framegen::kConfigureFrameGen) {
        // Frame generation's settings (once a frame in AMD's samples): held in pass-through in
        // VR, then the cap's wait when it waits on the game's thread.
        framegen::ConfigureDescFrameGen copy;
        const ffx::Header* send = FrameGenConfigure(desc, &copy);
        PaceOnGameThread();
        if (!send) return ffx::kOk;  // VR, not read: not sent on (FrameGenConfigure)
        // game-fg: per eye, the game's context and the twin (render/GameFrameGen.h GameCopy, TwinCopy).
        ffx::ReturnCode routed = ffx::kOk;
        if (g_vr && gamefg::Configure(context, *reinterpret_cast<const framegen::ConfigureDescFrameGen*>(desc), &routed)) {
            return routed;
        }
        return g_configure(context, send);
    }
    const ffx::ReturnCode result = g_configure(context, desc);
    ffx::Context twin = nullptr;
    {
        std::lock_guard lock(g_eye.lock);
        if (context && *context && *context == g_eye.game) twin = g_eye.twin;
    }
    if (twin && desc) {
        const ffx::ReturnCode mirrored = g_configure(&twin, desc);
        if (mirrored != result) {
            bool warn = false;
            {
                std::lock_guard lock(g_eye.lock);
                warn = !g_eye.configureWarned;
                g_eye.configureWarned = true;
            }
            if (warn) {
                Log("upscale: fsr per eye: a setting (type 0x%llX) gave %u on the game's context and %u "
                    "on the right eye's (logged once)",
                    static_cast<unsigned long long>(desc->type), static_cast<unsigned>(result),
                    static_cast<unsigned>(mirrored));
            }
        }
    }
    return result;
}

// FSR per eye: the game's upscale dispatch on its context, routed by EyeRouter. Returns true
// with *out set when it was handled (the routed call's result).
bool RouteDispatch(ffx::Context* context, const ffx::DispatchDescUpscale& up, ffx::ReturnCode* out) {
    const uint64_t now = GetTickCount64();
    // upscale.txt `game_sharpen` (Upscale.h ChooseFsrSharpen): FSR's own sharpening per eye.
    const FsrSharpen sharpen = ChooseFsrSharpen(up.enableSharpening, up.sharpness, Current().gameSharpen);
    const bool sharpenChanged = sharpen.on != up.enableSharpening || sharpen.amount != up.sharpness;
    const syncstereo::UpscaleMarks marks = syncstereo::Marks();
    RouteIn in;
    in.pairs = syncstereo::PairsPerTick();
    in.rightRenders = marks.rightRenders;
    in.ownPrev[0] = marks.ownPrev[0];
    in.ownPrev[1] = marks.ownPrev[1];
    in.gameReset = up.reset;
    in.rightOwnCut = marks.rightOwnCut;  // ns-pairs-drop
    in.gameFrameMs = up.frameTimeDelta;
    in.nowMs = now;
    ffx::Context twin = nullptr;
    Route route;
    bool first = false;
    char line[640] = "";
    std::string maskLine;
    {
        std::lock_guard lock(g_eye.lock);
        if (!context || !*context || *context != g_eye.game || !g_eye.twin) return false;
        twin = g_eye.twin;
        in.twin = true;
        route = g_eye.router.Next(in);
        PerEye& e = g_eye;
        const DWORD thread = GetCurrentThreadId();
        if (!e.thread) e.thread = thread;
        else if (thread != e.thread) ++e.n.otherThread;
        if (!e.since) e.since = now;
        if (route.routed) {
            const int i = route.eye;
            ++e.n.dispatches[i];
            if (route.reset) ++e.n.resets[i];
            if (route.resetByMod) ++e.n.modResets[i];
            if (route.cutKept) ++e.n.cutKept;  // ns-pairs-drop
            if (!in.ownPrev[i]) ++e.n.notOwnPrev[i];
            if (route.frameByMod) ++e.n.modFrames[i];
            if (route.sameEyeTwice) ++e.n.twice[i];
            e.jitter[i] = up.jitterOffset;
            e.frameMs[i] = route.frameMs;
            first = !e.firstSeen[i];
            e.firstSeen[i] = true;
            DispatchInputs inputs;
            inputs.color = up.color.resource;
            inputs.depth = up.depth.resource;
            inputs.motion = up.motionVectors.resource;
            inputs.exposure = up.exposure.resource;
            inputs.reactive = up.reactive.resource;
            inputs.composition = up.transparencyAndComposition.resource;
            inputs.flags = up.flags;
            inputs.preExposure = up.preExposure;
            inputs.mvScaleX = up.motionVectorScale.x;
            inputs.mvScaleY = up.motionVectorScale.y;
            inputs.sharpenOn = sharpen.on;
            inputs.sharpness = sharpen.amount;
            inputs.sharpenByMod = sharpenChanged;
            e.masks.Note(i, inputs, up.renderSize.width, up.renderSize.height);
            if (!e.maskSince) e.maskSince = now;
        } else {
            ++e.n.unrouted;
            if (route.resetByMod) ++e.n.unroutedResets;
        }
        if (now - e.since >= 5000) {
            snprintf(line, sizeof(line),
                     "upscale: fsr per eye: 5 s: left %d dispatches (game's context), right %d (its own); "
                     "resets left %d right %d (by the mod %d/%d; no own previous camera %d/%d; right "
                     "kept from native stereo's own cut %d); frame "
                     "time from the mod %d/%d (last %.1f/%.1f ms); jitter left (%.3f, %.3f) right "
                     "(%.3f, %.3f); out of step: left twice %d, right twice %d; not routed %d (not "
                     "native pairs; %d reset); failed %d/%d; %s",
                     e.n.dispatches[0], e.n.dispatches[1], e.n.resets[0], e.n.resets[1], e.n.modResets[0],
                     e.n.modResets[1], e.n.notOwnPrev[0], e.n.notOwnPrev[1], e.n.cutKept,
                     e.n.modFrames[0], e.n.modFrames[1],
                     e.frameMs[0], e.frameMs[1], e.jitter[0].x, e.jitter[0].y, e.jitter[1].x,
                     e.jitter[1].y, e.n.twice[0], e.n.twice[1], e.n.unrouted, e.n.unroutedResets, e.n.failed[0],
                     e.n.failed[1],
                     e.n.otherThread ? "dispatches on more than one thread" : "dispatches on one thread");
            e.n = PerEye::Counts{};
            e.since = now;
        }
        if (e.maskSince && now - e.maskSince >= kMaskLineMs) {
            maskLine = e.masks.Line();
            e.masks = MaskTally{};
            e.maskSince = now;
        }
    }
    // The game's description as it was, unless the mod changes the reset or the frame time
    // (a copy: the game's own is not written).
    const ffx::Header* send = &up.header;
    ffx::DispatchDescUpscale copy;
    if (route.reset != up.reset || route.frameMs != up.frameTimeDelta || (route.routed && sharpenChanged)) {
        copy = up;
        copy.reset = route.reset;
        copy.frameTimeDelta = route.frameMs;
        if (route.routed) {
            copy.enableSharpening = sharpen.on;
            copy.sharpness = sharpen.amount;
        }
        send = &copy.header;
    }
    *out = g_dispatch(route.eye == 1 ? &twin : context, send);
    // fsr_framegen.txt (render/FsrFrameGenGame.h): this eye's depth and motion vectors kept for
    // its frame generation, on the game's command list after the dispatch.
    if (route.routed) fsrfg::NoteUpscaleDispatch(route.eye, up);
    if (*out != ffx::kOk) {
        std::lock_guard lock(g_eye.lock);
        ++g_eye.n.failed[route.eye];
    }
    if (first) {
        Log("upscale: fsr per eye: the first %s dispatch went to %s (%u)%s",
            route.eye == 1 ? "right-eye" : "left-eye",
            route.eye == 1 ? "the right eye's own context" : "the game's context",
            static_cast<unsigned>(*out), route.reset ? ", a fresh history" : "");
    }
    if (line[0]) Log("%s", line);
    if (!maskLine.empty()) Log("%s", maskLine.c_str());
    return true;
}

ffx::ReturnCode HookDispatch(ffx::Context* context, const ffx::Header* desc) {
    // game-fg: the game's frame-generation prepare and present-time generation, per eye in VR
    // (render/GameFrameGenGame.h); otherwise the game's calls as they are.
    if (desc && (desc->type == framegen::kDispatchFrameGenPrepare || desc->type == framegen::kDispatchFrameGen)) {
        ffx::ReturnCode routed = ffx::kOk;
        const bool handled = desc->type == framegen::kDispatchFrameGenPrepare ? gamefg::Prepare(context, desc, &routed)
                                                                              : gamefg::Generate(context, desc, &routed);
        return handled ? routed : g_dispatch(context, desc);
    }
    if (desc && desc->type == ffx::kDispatchUpscale) {
        const auto* up = reinterpret_cast<const ffx::DispatchDescUpscale*>(desc);
        bool name = false;
        bool report = false;
        ffx::DispatchDescUpscale last{};
        int dispatches = 0, implausible = 0, resets = 0;
        {
            std::lock_guard lock(g_watch.lock);
            const uint64_t now = GetTickCount64();
            if (context && *context != g_watch.named) {
                g_watch.named = *context;
                name = true;
            }
            if (!g_watch.since) g_watch.since = now;
            ++g_watch.dispatches;
            if (ffx::Plausible(*up)) {
                g_watch.last = *up;
                g_watch.haveLast = true;
                std::lock_guard viewLock(g_viewLock);
                g_view.renderWidth = up->renderSize.width;
                g_view.renderHeight = up->renderSize.height;
                g_view.upscaleWidth = up->upscaleSize.width;
                g_view.upscaleHeight = up->upscaleSize.height;
                if (up->reset) ++g_watch.resets;
            } else {
                ++g_watch.implausible;
            }
            if (now - g_watch.since >= 5000) {
                report = true;
                last = g_watch.last;
                dispatches = g_watch.dispatches;
                implausible = g_watch.implausible;
                resets = g_watch.resets;
                if (!g_watch.haveLast) implausible = dispatches;
                g_watch.since = now;
                g_watch.dispatches = g_watch.implausible = g_watch.resets = 0;
            }
        }
        if (name) LogProvider(context, "at a dispatch");
        if (name && g_perEye) {
            // FSR per eye needs the game's create call (the twin is made from its description).
            // A context the watch never saw made (made before the watch, or its twin failed):
            // one history for both eyes, said once.
            bool warn = false, seen = false;
            {
                std::lock_guard lock(g_eye.lock);
                warn = !g_eye.noTwinWarned && (!context || *context != g_eye.game || !g_eye.twin);
                if (warn) g_eye.noTwinWarned = true;
                seen = g_eye.createSeen;
            }
            if (warn) {
                Log("upscale: fsr per eye: the game dispatches on an FSR context without a right eye's "
                    "context (%s): one history for both eyes, as without per_eye (logged once)",
                    seen ? "its twin was not made, see above" : "the mod did not see it made");
            }
        }
        if (report) {
            if (implausible == dispatches) {
                Log("upscale: fsr: %d dispatches in 5 s; their numbers do not read as expected "
                    "(another SDK layout?)", dispatches);
            } else {
                Log("upscale: fsr: %d dispatches in 5 s (%d resets): %ux%u -> %ux%u, jitter "
                    "(%.3f, %.3f), the game's sharpening %s %.2f, frame %.1f ms, mv scale (%.0f, %.0f)%s",
                    dispatches, resets, last.renderSize.width, last.renderSize.height,
                    last.upscaleSize.width, last.upscaleSize.height, last.jitterOffset.x,
                    last.jitterOffset.y, last.enableSharpening ? "on" : "off", last.sharpness,
                    last.frameTimeDelta, last.motionVectorScale.x, last.motionVectorScale.y,
                    implausible ? " (some did not read as expected)" : "");
            }
        }
    }
    if (g_perEye && desc && desc->type == ffx::kDispatchUpscale) {
        const auto* up = reinterpret_cast<const ffx::DispatchDescUpscale*>(desc);
        ffx::ReturnCode routed = ffx::kOk;
        if (ffx::Plausible(*up) && RouteDispatch(context, *up, &routed)) return routed;
    }
    return g_dispatch(context, desc);
}

// The game's import-table entry for `function` of `dll`, or null.
void** ImportSlot(uintptr_t base, const char* dll, const char* function) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto* d = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
         d->Name; ++d) {
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), dll) != 0) continue;
        if (!d->OriginalFirstThunk || !d->FirstThunk) return nullptr;
        auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            const auto* byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<const char*>(byName->Name), function) == 0) {
                return reinterpret_cast<void**>(&slots->u1.Function);
            }
        }
        return nullptr;
    }
    return nullptr;
}

bool Patch(void** slot, void* hook, void** original) {
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    *original = *slot;
    *slot = hook;
    DWORD ignored = 0;
    VirtualProtect(slot, sizeof(void*), old, &ignored);
    return *original != nullptr;
}

// The watch: with `fsr`, the upscale calls (create, destroy, dispatch; configure with per eye);
// in VR always, frame generation's create and configure calls (FrameGenPolicy.h). Each
// original is kept before its slot is changed, so a call that comes at once finds it.
void InstallWatch(uintptr_t base, bool upscaleWatch) {
    constexpr const char kDll[] = "amd_fidelityfx_dx12.dll";
    void** create = ImportSlot(base, kDll, "ffxCreateContext");
    void** destroy = ImportSlot(base, kDll, "ffxDestroyContext");
    void** query = ImportSlot(base, kDll, "ffxQuery");
    void** dispatch = ImportSlot(base, kDll, "ffxDispatch");
    void** configure = ImportSlot(base, kDll, "ffxConfigure");
    if (upscaleWatch && (!create || !destroy || !query || !dispatch)) {
        Log("upscale: fsr: the game's imports of %s were not all found: no watch", kDll);
        upscaleWatch = false;
    }
    g_upscaleWatch = upscaleWatch;
    if (!upscaleWatch) g_perEye = false;
    void* original = nullptr;
    const auto keep = [&](void** slot, void* hook, auto* fn) {
        using Fn = std::remove_reference_t<decltype(*fn)>;
        *fn = reinterpret_cast<Fn>(*slot);
        return Patch(slot, hook, &original);
    };
    bool createOk = false;
    if (create && (upscaleWatch || configure)) {
        createOk = keep(create, reinterpret_cast<void*>(&HookCreate), &g_create);
    }
    bool configureOk = false;
    if (configure && createOk) {
        configureOk = keep(configure, reinterpret_cast<void*>(&HookConfigure), &g_configure);
    }
    if (configureOk) {
        Log("framegen: watching the game's frame-generation calls (import table; AMD's DLL untouched): "
            "in VR its frame generation is kept in passthrough");
    } else {
        Log("framegen: the game's ffxCreateContext/ffxConfigure imports of %s were not found or could not "
            "be changed: its frame generation is NOT held off in VR (keep it off in the game's menu)", kDll);
    }
    if (upscaleWatch) {
        g_query = reinterpret_cast<ffx::PfnQuery>(*query);  // called, not replaced
        bool ok = createOk && keep(destroy, reinterpret_cast<void*>(&HookDestroy), &g_destroy);
        ok = ok && keep(dispatch, reinterpret_cast<void*>(&HookDispatch), &g_dispatch);
        if (ok && g_perEye && !configureOk) {
            Log("upscale: fsr per eye: the game's ffxConfigure was not found: its settings are not "
                "copied to the right eye's context");
        }
        if (!ok) {
            g_perEye = false;
            g_upscaleWatch = false;
        }
        Log(ok ? "upscale: fsr: watching the game's FidelityFX calls (import table; AMD's DLL untouched)"
               : "upscale: fsr: the import table could not be changed: no watch");
        // fsr_framegen.txt: the DLL's own entry points for the mod's frame-generation contexts.
        if (ok) fsrfg::SetFfx(g_create, g_destroy, g_configure, g_query, g_dispatch);
        // game-fg: the same entry points for the game's frame generation per eye.
        if (ok && configureOk) gamefg::SetFfx(g_create, g_destroy, g_configure, g_query, g_dispatch);
    }
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    g_dir = dir;
    Read(true);
    const Settings s = Current();
    LogGame(s.mode);
    if (s.mode == Mode::Fsr && s.perEye) {
        // Native stereo's own state: syncstereo::Install ran first (CameraProbe.cpp).
        const bool native = syncstereo::CurrentMode() == syncstereo::Mode::On;
        g_perEye = native && base;
        Log("upscale: fsr per eye: %s", g_perEye
            ? "on: the game's FSR context gets a twin for the right eye when it is made (read at start)"
            : "asked, but native stereo is not on: one context, as the game makes it");
    }
    // fsr_framegen.txt (render/FsrFrameGenGame.h): read now; it needs FSR per eye.
    fsrfg::Install(dir);
    // game-fg (render/GameFrameGenGame.h): game_fg.txt; per eye needs native stereo `on` and FSR per eye.
    gamefg::Install(dir, g_nativeAtStart, g_perEye);
    if (switches::SwitchOn(dir, fsrfg::kSwitchFile) && !g_perEye) {
        Log("fsr framegen: fsr_framegen.txt is there but FSR per eye is not on (upscale.txt `fsr per_eye` "
            "with native stereo `on`, at start): no frames made");
    }
    // The mod is in VR here (flat_mode.txt and an unsupported build never start it).
    g_vr = true;
    if (base) InstallWatch(base, s.mode == Mode::Fsr);
    // XeSS and DLSS (render/PerEyeUpscaleGame.h): watched in VR, DLSS-G held off, and with
    // `xess per_eye` / `dlss per_eye` and native stereo `on`, the right eye's own history.
    if (base) pereye::Install(base, s.mode, s.perEye, syncstereo::CurrentMode() == syncstereo::Mode::On);
}

void Poll() {
    if (g_dir.empty()) return;
    const uint64_t now = GetTickCount64();
    uint64_t last = g_lastPoll.load(std::memory_order_relaxed);
    if (now - last < 1000 || !g_lastPoll.compare_exchange_strong(last, now)) return;
    Read(false);
    // Native stereo fell back to alternating eyes with the game's temporal AA on: warn once.
    if (g_nativeAtStart && !g_fallbackWarned.load(std::memory_order_relaxed) && syncstereo::FallbackPairs()) {
        g_fallbackWarned.store(true, std::memory_order_relaxed);
        const char* warning = FallbackWarning(g_gameAa, g_gameMethod);
        if (warning[0]) Log("upscale: %s", warning);
    }
}

Settings Current() {
    std::lock_guard lock(g_lock);
    return g_settings;
}

GameView Game() {
    GameView view;
    {
        std::lock_guard lock(g_viewLock);
        view = g_view;
    }
    view.frameGenPerEye = gamefg::Active();  // game-fg
    const pereye::View pe = pereye::Get();
    view.xessPerEye = pe.xessTwin;
    view.dlssPerEye = pe.dlssRight;
    view.dlssgHeld = pe.dlssgHeld;
    return view;
}

namespace detail {
void** ImportSlot(uintptr_t base, const char* dll, const char* function) {
    return upscale::ImportSlot(base, dll, function);
}
bool Patch(void** slot, void* hook, void** original) { return upscale::Patch(slot, hook, original); }
}  // namespace detail

void SetGamePacer(void (*pace)()) { g_gamePacer.store(pace, std::memory_order_release); }

bool NotePresent() {
    const DWORD thread = GetCurrentThreadId();
    const DWORD fgThread = g_fgThread.load(std::memory_order_relaxed);
    const uint64_t now = GetTickCount64();
    bool firstThread = false, threadChanged = false, paceChanged = false, report = false;
    framegen::PaceAt pace = g_paceOnGame.load(std::memory_order_relaxed) ? framegen::PaceAt::GameThread
                                                                          : framegen::PaceAt::Present;
    FrameGenWatch::Counts n;
    DWORD oldThread = 0;
    {
        std::lock_guard lock(g_fg.lock);
        if (!g_fg.presentThread) {
            firstThread = true;
        } else if (thread != g_fg.presentThread) {
            oldThread = g_fg.presentThread;
            threadChanged = ++g_fg.threadChanges <= 20;  // logged for the first 20; the 5 s line counts
        }
        g_fg.presentThread = thread;
        const bool other = fgThread && thread != fgThread;
        ++g_fg.n.presents;
        ++(other ? g_fg.n.presentsOther : g_fg.n.presentsGame);
        ++g_fg.windowPresents;
        if (other) ++g_fg.windowOther;
        if (g_fg.windowPresents >= framegen::kPaceWindow) {
            framegen::PaceIn in;
            in.frameGenSeen = g_fg.seen;
            in.presentOnGameThread = g_fg.windowOther == 0;
            in.presents = g_fg.windowPresents;
            in.configures = g_fg.windowConfigures;
            const framegen::PaceAt next = framegen::ChoosePace(in);
            paceChanged = next != pace;
            pace = next;
            g_fg.windowPresents = g_fg.windowOther = g_fg.windowConfigures = 0;
        }
        if (g_fg.seen) {
            if (!g_fg.since) g_fg.since = now;
            if (now - g_fg.since >= 5000) {
                report = true;
                n = g_fg.n;
                g_fg.n = FrameGenWatch::Counts{};
                g_fg.since = now;
            }
        }
    }
    if (firstThread) Log("present: the first present is on thread %lu (%s)", thread, ThreadLabel(thread));
    if (threadChanged) {
        Log("present: now on thread %lu (%s; was %lu)", thread, ThreadLabel(thread), oldThread);
    }
    if (paceChanged) {
        g_paceOnGame.store(pace == framegen::PaceAt::GameThread, std::memory_order_relaxed);
        Log(pace == framegen::PaceAt::GameThread
                ? "fps cap: the presents come from AMD's presenter thread: the cap waits on the game's own "
                  "thread (its frame-generation call, once a frame), at the same rate"
                : "fps cap: the cap waits at the present again");
    }
    if (report) {
        const double perFrame = n.configures ? static_cast<double>(n.presents) / n.configures : 0.0;
        Log("framegen: 5 s: %d configure calls (%d held off, %d already off, %d not read and not sent on, %d "
            "with an odd rectangle); %d presents (%d on the game's thread, %d on another); %.2f presents a game "
            "frame%s; the cap waits %s",
            n.configures, n.held, n.alreadyOff, n.leftAlone, n.oddRect, n.presents, n.presentsGame, n.presentsOther,
            perFrame,
            perFrame > 1.5 ? " (MADE-UP FRAMES ARE COUNTED: frame generation is making frames)" : "",
            pace == framegen::PaceAt::GameThread ? "on the game's thread" : "at the present");
    }
    return pace == framegen::PaceAt::Present;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "upscale"; }
    // upscale.txt (docs/UPSCALE.md): with `fsr`, a watch on the game's FidelityFX calls through
    // its import table (logs only); in VR always, frame generation kept in passthrough.
    bool Install(const feature::InstallCtx& c) override {
        upscale::Install(c.base, c.dir);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::upscale
