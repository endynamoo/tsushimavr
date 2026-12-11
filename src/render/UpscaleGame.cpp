#include "render/UpscaleGame.h"
#include "core/SwitchFiles.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>

#include "common/Log.h"
#include "feature/Feature.h"
#include "game/SyncStereoGame.h"
#include "render/FfxApi.h"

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
        Log("upscale: upscale.txt was not understood (off | sharpen <0..1> | fsr [sharpen <0..1>]): off");
    } else {
        Log("upscale: %s%s, sharpening %.2f", ModeName(s.mode), there ? "" : " (no upscale.txt)",
            s.sharpen);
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
    Log("upscale: %s", ModeLine(aa, method, native, pairs).c_str());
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
    DWORD thread = 0;  // the first dispatch's thread
    ffx::FloatCoords2D jitter[2]{};
    float frameMs[2] = {0.0f, 0.0f};
    uint64_t since = 0;
    // For the 5 s line (cleared after each).
    struct Counts {
        int dispatches[2] = {0, 0};
        int resets[2] = {0, 0};
        int modResets[2] = {0, 0};
        int notOwnPrev[2] = {0, 0};
        int modFrames[2] = {0, 0};
        int twice[2] = {0, 0};
        int unrouted = 0;
        int unroutedResets = 0;
        int failed[2] = {0, 0};
        int otherThread = 0;
    } n;
};
PerEye g_eye;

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
    if (desc && (desc->type & ffx::kEffectMask) == ffx::kEffectUpscale &&
        desc->type == ffx::kCreateContextUpscale) {
        const auto* up = reinterpret_cast<const ffx::CreateContextDescUpscale*>(desc);
        Log("upscale: fsr: the game made its upscale context (%u): up to %ux%u -> %ux%u, flags 0x%X",
            static_cast<unsigned>(result), up->maxRenderSize.width, up->maxRenderSize.height,
            up->maxUpscaleSize.width, up->maxUpscaleSize.height, up->flags);
        if (result == ffx::kOk) {
            LogProvider(context, "at its creation");
            {
                std::lock_guard lock(g_watch.lock);
                g_watch.named = context ? *context : nullptr;
            }
            if (g_perEye && context) MakeTwin(*context, desc, memCb);
        }
    }
    return result;
}

ffx::ReturnCode HookDestroy(ffx::Context* context, const void* memCb) {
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
    const syncstereo::UpscaleMarks marks = syncstereo::Marks();
    RouteIn in;
    in.pairs = syncstereo::PairsPerTick();
    in.rightRenders = marks.rightRenders;
    in.ownPrev[0] = marks.ownPrev[0];
    in.ownPrev[1] = marks.ownPrev[1];
    in.gameReset = up.reset;
    in.gameFrameMs = up.frameTimeDelta;
    in.nowMs = now;
    ffx::Context twin = nullptr;
    Route route;
    bool first = false;
    char line[640] = "";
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
            if (!in.ownPrev[i]) ++e.n.notOwnPrev[i];
            if (route.frameByMod) ++e.n.modFrames[i];
            if (route.sameEyeTwice) ++e.n.twice[i];
            e.jitter[i] = up.jitterOffset;
            e.frameMs[i] = route.frameMs;
            first = !e.firstSeen[i];
            e.firstSeen[i] = true;
        } else {
            ++e.n.unrouted;
            if (route.resetByMod) ++e.n.unroutedResets;
        }
        if (now - e.since >= 5000) {
            snprintf(line, sizeof(line),
                     "upscale: fsr per eye: 5 s: left %d dispatches (game's context), right %d (its own); "
                     "resets left %d right %d (by the mod %d/%d; no own previous camera %d/%d); frame "
                     "time from the mod %d/%d (last %.1f/%.1f ms); jitter left (%.3f, %.3f) right "
                     "(%.3f, %.3f); out of step: left twice %d, right twice %d; not routed %d (not "
                     "native pairs; %d reset); failed %d/%d; %s",
                     e.n.dispatches[0], e.n.dispatches[1], e.n.resets[0], e.n.resets[1], e.n.modResets[0],
                     e.n.modResets[1], e.n.notOwnPrev[0], e.n.notOwnPrev[1], e.n.modFrames[0], e.n.modFrames[1],
                     e.frameMs[0], e.frameMs[1], e.jitter[0].x, e.jitter[0].y, e.jitter[1].x,
                     e.jitter[1].y, e.n.twice[0], e.n.twice[1], e.n.unrouted, e.n.unroutedResets, e.n.failed[0],
                     e.n.failed[1],
                     e.n.otherThread ? "dispatches on more than one thread" : "dispatches on one thread");
            e.n = PerEye::Counts{};
            e.since = now;
        }
    }
    // The game's description as it was, unless the mod changes the reset or the frame time
    // (a copy: the game's own is not written).
    const ffx::Header* send = &up.header;
    ffx::DispatchDescUpscale copy;
    if (route.reset != up.reset || route.frameMs != up.frameTimeDelta) {
        copy = up;
        copy.reset = route.reset;
        copy.frameTimeDelta = route.frameMs;
        send = &copy.header;
    }
    *out = g_dispatch(route.eye == 1 ? &twin : context, send);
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
    return true;
}

ffx::ReturnCode HookDispatch(ffx::Context* context, const ffx::Header* desc) {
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

void InstallWatch(uintptr_t base) {
    constexpr const char kDll[] = "amd_fidelityfx_dx12.dll";
    void** create = ImportSlot(base, kDll, "ffxCreateContext");
    void** destroy = ImportSlot(base, kDll, "ffxDestroyContext");
    void** query = ImportSlot(base, kDll, "ffxQuery");
    void** dispatch = ImportSlot(base, kDll, "ffxDispatch");
    void** configure = ImportSlot(base, kDll, "ffxConfigure");
    if (!create || !destroy || !query || !dispatch) {
        Log("upscale: fsr: the game's imports of %s were not all found: no watch", kDll);
        return;
    }
    g_query = reinterpret_cast<ffx::PfnQuery>(*query);  // called, not replaced
    void* original = nullptr;
    bool ok = Patch(create, reinterpret_cast<void*>(&HookCreate), &original);
    g_create = reinterpret_cast<ffx::PfnCreateContext>(original);
    ok = ok && Patch(destroy, reinterpret_cast<void*>(&HookDestroy), &original);
    g_destroy = reinterpret_cast<ffx::PfnDestroyContext>(original);
    ok = ok && Patch(dispatch, reinterpret_cast<void*>(&HookDispatch), &original);
    g_dispatch = reinterpret_cast<ffx::PfnDispatch>(original);
    if (ok && g_perEye) {
        if (configure && Patch(configure, reinterpret_cast<void*>(&HookConfigure), &original)) {
            g_configure = reinterpret_cast<ffx::PfnConfigure>(original);
        } else {
            Log("upscale: fsr per eye: the game's ffxConfigure was not found: its settings are not "
                "copied to the right eye's context");
        }
    }
    if (!ok) g_perEye = false;
    Log(ok ? "upscale: fsr: watching the game's FidelityFX calls (import table; AMD's DLL untouched)"
           : "upscale: fsr: the import table could not be changed: no watch");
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
    if (s.mode == Mode::Fsr && base) {
        InstallWatch(base);
    }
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
    std::lock_guard lock(g_viewLock);
    return g_view;
}

// The feature table's row (docs/FEATURE-BASE.md P3): the hub's calls, unchanged, from the table.
namespace {

class TableRowFeature final : public feature::Feature {
public:
    std::string_view Name() const override { return "upscale"; }
    // upscale.txt (docs/UPSCALE.md): with `fsr`, a watch on the game's FidelityFX calls through
    // its import table (logs only; nothing is changed in them).
    bool Install(const feature::InstallCtx& c) override {
        upscale::Install(c.base, c.dir);
        return true;
    }
};
TableRowFeature g_tableRow;

}  // namespace

feature::Feature& TableRow() { return g_tableRow; }

}  // namespace tsv::upscale
