#include "render/UpscaleGame.h"

#include <windows.h>

#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>

#include "common/Log.h"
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
    return GetFileAttributesW((g_dir + name).c_str()) != INVALID_FILE_ATTRIBUTES;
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
    const char* advice = Advice(aa, method, pairs, native, mode);
    if (advice[0]) Log("upscale: %s", advice);
}

// --- The watch on the game's FidelityFX calls ---------------------------------------------------

ffx::PfnCreateContext g_create = nullptr;
ffx::PfnDestroyContext g_destroy = nullptr;
ffx::PfnQuery g_query = nullptr;
ffx::PfnDispatch g_dispatch = nullptr;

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

void LogProvider(ffx::Context* context, const char* when) {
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
        strncpy_s(g_view.provider, name, _TRUNCATE);
    }
    Log("upscale: fsr: the game's upscaler is %s (provider 0x%llX, %s)%s", name,
        static_cast<unsigned long long>(query.versionId), when,
        name[0] == '4' ? ": FSR 4 from the driver" : ": not FSR 4 (the driver's switch is off, or "
                                                      "the card is not a Radeon RX 9000)");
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
            std::lock_guard lock(g_watch.lock);
            g_watch.named = context ? *context : nullptr;
        }
    }
    return result;
}

ffx::ReturnCode HookDestroy(ffx::Context* context, const void* memCb) {
    {
        std::lock_guard lock(g_watch.lock);
        if (context && *context == g_watch.named) {
            g_watch.named = nullptr;
            Log("upscale: fsr: the game ended its upscale context");
        }
    }
    return g_destroy(context, memCb);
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
    Log(ok ? "upscale: fsr: watching the game's FidelityFX calls (import table; AMD's DLL untouched)"
           : "upscale: fsr: the import table could not be changed: no watch");
}

}  // namespace

void Install(uintptr_t base, const std::wstring& dir) {
    g_dir = dir;
    Read(true);
    const Settings s = Current();
    LogGame(s.mode);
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

}  // namespace tsv::upscale
