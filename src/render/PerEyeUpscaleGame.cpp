#include "render/PerEyeUpscaleGame.h"

#include <windows.h>

#include <cstring>
#include <mutex>
#include <string>

#include "common/Log.h"
#include "game/SyncStereoGame.h"
#include "render/PerEyeUpscale.h"
#include "render/UpscaleGame.h"

// XeSS and DLSS per eye (render/PerEyeUpscaleGame.h). Every decision is one log line; the calls
// that run every frame are counted into a line every 10 s, only while they come.

namespace tsv::upscale::pereye {
namespace {

constexpr uint64_t kLineMs = 10000;

bool g_vr = false;

// --- XeSS ---------------------------------------------------------------------------------------

using XessContext = void*;
using PfnXessCreate = XessResult (*)(void* device, XessContext* context);
using PfnXessInit = XessResult (*)(XessContext context, const XessInitParams* params);
using PfnXessExecute = XessResult (*)(XessContext context, void* commandList, const XessExecuteParams* params);
using PfnXessVelocity = XessResult (*)(XessContext context, float x, float y);
using PfnXessDestroy = XessResult (*)(XessContext context);

PfnXessCreate g_xessCreate = nullptr;
PfnXessInit g_xessInit = nullptr;
PfnXessExecute g_xessExecute = nullptr;
PfnXessVelocity g_xessVelocity = nullptr;
PfnXessDestroy g_xessDestroy = nullptr;
bool g_xessRoute = false;  // `xess per_eye` with native stereo `on` at start

struct Xess {
    std::mutex lock;
    XessContext game = nullptr;  // the game's context
    XessContext twin = nullptr;  // the right eye's, made by the mod
    bool twinInit = false;       // the twin took the game's last init
    EyeRouter router;
    FailRun fails;
    bool firstSeen[2] = {false, false};
    uint64_t since = 0;
    struct Counts {
        int executes = 0;       // all the game's executes (watched)
        int gameResets = 0;
        int eye[2] = {0, 0};    // routed
        int resets[2] = {0, 0};
        int modResets[2] = {0, 0};
        int notOwnPrev[2] = {0, 0};
        int twice[2] = {0, 0};
        int cutKept = 0;
        int unrouted = 0;
        int implausible = 0;
        int failed[2] = {0, 0};
    } n;
    uint32_t inW = 0, inH = 0;
    float jitter[2][2] = {};
};
Xess g_xess;

XessResult HookXessCreate(void* device, XessContext* context) {
    const XessResult result = g_xessCreate(device, context);
    const XessContext made = result == kXessOk && context ? *context : nullptr;
    Log("upscale: xess: the game made its XeSS context (%d, %p, device %p)", result, made, device);
    if (!g_xessRoute || !made) return result;
    XessContext old = nullptr;
    {
        std::lock_guard lock(g_xess.lock);
        old = g_xess.twin;
        g_xess.twin = nullptr;
        g_xess.game = nullptr;
    }
    if (old) {
        g_xessDestroy(old);
        Log("xess per eye: the game made a new context without ending the last; the right eye's last one ended");
    }
    XessContext twin = nullptr;
    const XessResult twinMade = g_xessCreate(device, &twin);
    if (twinMade != kXessOk || !twin) {
        Log("xess per eye: the right eye's context was NOT made (%d): one XeSS history for both eyes, as the game "
            "made it (the picture doubles under native stereo)",
            twinMade);
        Log("%s (the right eye's XeSS context was not made, %d): the launcher picks FSR per eye at the next start",
            kFailedMarkerXess, twinMade);
        return result;
    }
    {
        std::lock_guard lock(g_xess.lock);
        g_xess.game = made;
        g_xess.twin = twin;
        g_xess.twinInit = false;
        g_xess.router = EyeRouter{};
        g_xess.fails = FailRun{};
        g_xess.firstSeen[0] = g_xess.firstSeen[1] = false;
    }
    Log("xess per eye: the right eye's context made (%p, on the game's device; the left eye keeps the game's %p): "
        "each eye its own history once the game inits it",
        twin, made);
    syncstereo::SetPerEyeUpscale(true);
    return result;
}

XessResult HookXessInit(XessContext context, const XessInitParams* params) {
    const XessResult result = g_xessInit(context, params);
    if (params) {
        Log("upscale: xess: the game's init (%d): output %ux%u, quality %d%s, flags 0x%X, temp heaps %p/%p",
            result, params->outputWidth, params->outputHeight, params->quality,
            params->quality == 106 ? " (XeAA, no upscaler)" : "", params->initFlags, params->tempBufferHeap,
            params->tempTextureHeap);
    }
    XessContext twin = nullptr;
    {
        std::lock_guard lock(g_xess.lock);
        if (context && context == g_xess.game) twin = g_xess.twin;
    }
    if (!twin || !params) return result;
    const TwinInit t = XessTwinInit(*params);
    const XessResult twinResult = g_xessInit(twin, &t.params);
    {
        std::lock_guard lock(g_xess.lock);
        if (g_xess.twin == twin) {
            g_xess.twinInit = twinResult == kXessOk;
            g_xess.router = EyeRouter{};  // a new init: both histories start over
        }
    }
    Log("xess per eye: the right eye's context took the game's init (%d; the game's %d)%s", twinResult, result,
        t.heapsDropped ? "; the game gave its own temp heaps, so the right eye's are XeSS's own" : "");
    if (twinResult != kXessOk && result == kXessOk) {
        Log("%s (the right eye's XeSS init gave %d): one history for both eyes until the next init; the launcher "
            "picks FSR per eye at the next start",
            kFailedMarkerXess, twinResult);
    }
    return result;
}

XessResult HookXessVelocity(XessContext context, float x, float y) {
    const XessResult result = g_xessVelocity(context, x, y);
    XessContext twin = nullptr;
    {
        std::lock_guard lock(g_xess.lock);
        if (context && context == g_xess.game && g_xess.twinInit) twin = g_xess.twin;
    }
    if (twin) g_xessVelocity(twin, x, y);  // the same scale for both eyes
    return result;
}

XessResult HookXessExecute(XessContext context, void* commandList, const XessExecuteParams* params) {
    const uint64_t now = GetTickCount64();
    const bool plausible = params && XessPlausible(*params);
    XessContext twin = nullptr;
    Route route;
    bool ready = false;
    bool first = false;
    char line[700] = "";
    {
        std::lock_guard lock(g_xess.lock);
        Xess& x = g_xess;
        if (!x.since) x.since = now;
        ++x.n.executes;
        if (!plausible) ++x.n.implausible;
        else {
            if (params->resetHistory) ++x.n.gameResets;
            x.inW = params->inputWidth;
            x.inH = params->inputHeight;
        }
        ready = plausible && context && context == x.game && x.twin && x.twinInit && !x.fails.gaveUp;
        if (ready) {
            const syncstereo::UpscaleMarks marks = syncstereo::Marks();
            RouteIn in;
            in.twin = true;
            in.pairs = syncstereo::PairsPerTick();
            in.rightRenders = marks.rightRenders;
            in.ownPrev[0] = marks.ownPrev[0];
            in.ownPrev[1] = marks.ownPrev[1];
            in.gameReset = params->resetHistory != 0;
            in.rightOwnCut = marks.rightOwnCut;
            in.gameFrameMs = 11.1f;  // XeSS has no frame time
            in.nowMs = now;
            route = x.router.Next(in);
            twin = x.twin;
            if (route.routed) {
                const int e = route.eye;
                ++x.n.eye[e];
                if (route.reset) ++x.n.resets[e];
                if (route.resetByMod) ++x.n.modResets[e];
                if (!in.ownPrev[e]) ++x.n.notOwnPrev[e];
                if (route.sameEyeTwice) ++x.n.twice[e];
                if (route.cutKept) ++x.n.cutKept;
                x.jitter[e][0] = params->jitterX;
                x.jitter[e][1] = params->jitterY;
                first = !x.firstSeen[e];
                x.firstSeen[e] = true;
            } else {
                ++x.n.unrouted;
            }
        } else if (g_xessRoute) {
            ++x.n.unrouted;
        }
        if (now - x.since >= kLineMs) {
            if (g_xessRoute) {
                snprintf(line, sizeof(line),
                         "xess per eye: 10 s: %d executes (%ux%u in); left %d (the game's context), right %d (its "
                         "own); resets left %d right %d (by the mod %d/%d; no own previous camera %d/%d; right "
                         "kept from native stereo's own cut %d; the game's %d); jitter left (%.3f, %.3f) right "
                         "(%.3f, %.3f); out of step: left twice %d, right twice %d; not routed %d; failed %d/%d; "
                         "not read %d%s",
                         x.n.executes, x.inW, x.inH, x.n.eye[0], x.n.eye[1], x.n.resets[0], x.n.resets[1],
                         x.n.modResets[0], x.n.modResets[1], x.n.notOwnPrev[0], x.n.notOwnPrev[1], x.n.cutKept,
                         x.n.gameResets, x.jitter[0][0], x.jitter[0][1], x.jitter[1][0], x.jitter[1][1],
                         x.n.twice[0], x.n.twice[1], x.n.unrouted, x.n.failed[0], x.n.failed[1], x.n.implausible,
                         x.fails.gaveUp ? "; GAVE UP on the right eye's context" : "");
            } else {
                snprintf(line, sizeof(line),
                         "upscale: xess: 10 s: %d executes of the game's XeSS (%ux%u in, %d resets, %d not read); "
                         "one history for both eyes (upscale.txt has no `xess per_eye`)",
                         x.n.executes, x.inW, x.inH, x.n.gameResets, x.n.implausible);
            }
            x.n = Xess::Counts{};
            x.since = now;
        }
    }
    XessResult result;
    // The game's parameters as they are, unless the eye is the right or the router changed the reset
    // (a copy: the game's own are not written).
    if (ready && (route.eye == 1 || route.reset != (params->resetHistory != 0))) {
        const XessExecuteParams copy = XessExecuteFor(*params, route.reset);
        result = g_xessExecute(route.eye == 1 ? twin : context, commandList, &copy);
    } else {
        result = g_xessExecute(context, commandList, params);
    }
    bool gaveUp = false;
    if (route.routed) {
        std::lock_guard lock(g_xess.lock);
        if (result < kXessOk) ++g_xess.n.failed[route.eye];
        if (route.eye == 1) gaveUp = g_xess.fails.Note(result >= kXessOk);
    }
    if (first) {
        Log("xess per eye: the first %s execute went to %s (%d)%s", route.eye == 1 ? "right-eye" : "left-eye",
            route.eye == 1 ? "the right eye's own context" : "the game's context", result,
            route.reset ? ", a fresh history" : "");
    }
    if (gaveUp) {
        Log("%s (%d right-eye executes in a row failed, the last %d): the right eye goes back to the game's "
            "context (one history, the picture doubles); the launcher picks FSR per eye at the next start",
            kFailedMarkerXess, kFailLimit, result);
    }
    if (line[0]) Log("%s", line);
    return result;
}

XessResult HookXessDestroy(XessContext context) {
    XessContext twin = nullptr;
    {
        std::lock_guard lock(g_xess.lock);
        if (context && context == g_xess.game) {
            twin = g_xess.twin;
            g_xess.twin = nullptr;
            g_xess.game = nullptr;
            g_xess.twinInit = false;
        }
    }
    if (twin) {
        const XessResult ended = g_xessDestroy(twin);
        syncstereo::SetPerEyeUpscale(false);
        Log("xess per eye: the game ended its context; the right eye's ended too (%d)", ended);
    }
    const XessResult result = g_xessDestroy(context);
    Log("upscale: xess: the game ended its XeSS context (%d)", result);
    return result;
}

// --- Streamline (DLSS, DLSS-G) --------------------------------------------------------------------

using PfnSlGetFeatureFunction = SlResult (*)(uint32_t feature, const char* name, void** function);
using PfnSlSetConstants = SlResult (*)(const void* constants, const void* token, const SlViewport* viewport);
using PfnSlEvaluate = SlResult (*)(uint32_t feature, const void* token, const SlBase* const* inputs,
                                   uint32_t count, void* commandBuffer);
using PfnSlFree = SlResult (*)(uint32_t feature, const SlViewport* viewport);
using PfnSlOptions = SlResult (*)(const SlViewport* viewport, const void* options);

PfnSlGetFeatureFunction g_slGetFeatureFunction = nullptr;
PfnSlSetConstants g_slSetConstants = nullptr;
PfnSlEvaluate g_slEvaluate = nullptr;
PfnSlFree g_slFree = nullptr;
PfnSlOptions g_dlssSetOptions = nullptr;   // the real slDLSSSetOptions, as the game fetched it
PfnSlOptions g_dlssgSetOptions = nullptr;  // the real slDLSSGSetOptions
bool g_dlssRoute = false;  // `dlss per_eye` with native stereo `on` at start

struct Dlss {
    std::mutex lock;
    SlViewport right{};          // viewport 1, copied from the game's handle
    bool haveRight = false;
    bool optionsSet = false;     // viewport 1 took the game's last DLSS options
    EyeRouter constantsRouter;   // the eye and reset at slSetConstants
    EyeRouter evaluateRouter;    // the eye at slEvaluateFeature
    PairCheck pairs;
    FailRun fails;
    bool firstSeen[2] = {false, false};
    bool warnedNoOptions = false;
    bool warnedConstantsVersion = false;
    bool warnedNoViewport = false;
    int evaluatesWithoutOptions = 0;
    uint64_t since = 0;
    struct Counts {
        int constants = 0, constantsOther = 0, evaluates = 0, evaluatesOther = 0;
        int routedConstants[2] = {0, 0};
        int evaluate[2] = {0, 0};
        int resets[2] = {0, 0};
        int modResets[2] = {0, 0};
        int cutKept = 0;
        int secondRenderDisagrees = 0;  // the router's eye against native stereo's phase
        int unrouted = 0;
        int failed[2] = {0, 0};
        int options = 0;
    } n;
    const void* tokens[4] = {};
    int distinctTokens = 0;
};
Dlss g_dlss;

struct DlssG {
    std::mutex lock;
    bool seen = false;
    bool held = false;
    bool loggedHeld = false;
    const char* loggedWhy = nullptr;
    int calls = 0, holds = 0, alreadyOff = 0, unknown = 0;
};
DlssG g_dlssg;

void EnsureRight(const SlViewport* game) {
    if (g_dlss.haveRight || !game || !IsViewport(&game->base) || game->value != 0) return;
    g_dlss.right = RightViewport(*game);
    g_dlss.haveRight = true;
}

SlResult HookDlssSetOptions(const SlViewport* viewport, const void* options) {
    const SlResult result = g_dlssSetOptions(viewport, options);
    if (!g_dlssRoute || !viewport || viewport->value != 0) return result;
    const SlViewport* right = nullptr;
    {
        std::lock_guard lock(g_dlss.lock);
        EnsureRight(viewport);
        if (g_dlss.haveRight) right = &g_dlss.right;
        ++g_dlss.n.options;
    }
    if (!right) return result;
    const SlResult mirrored = g_dlssSetOptions(right, options);
    bool changed = false;
    {
        std::lock_guard lock(g_dlss.lock);
        changed = g_dlss.optionsSet != (mirrored == kSlOk);
        g_dlss.optionsSet = mirrored == kSlOk;
    }
    if (changed || mirrored != kSlOk) {
        Log("dlss per eye: viewport 1 options %s (%d; viewport 0 gave %d): %s", mirrored == kSlOk ? "set" : "NOT set",
            mirrored, result,
            mirrored == kSlOk ? "the right eye's DLSS has the game's mode, size and sharpness"
                              : "the right eye stays on viewport 0 (one history)");
    }
    return result;
}

SlResult HookDlssgSetOptions(const SlViewport* viewport, const void* options) {
    const DlssgDecision d = DecideDlssg(g_vr, options);
    bool logHeld = false;
    const char* why = nullptr;
    {
        std::lock_guard lock(g_dlssg.lock);
        g_dlssg.seen = true;
        ++g_dlssg.calls;
        switch (d.verdict) {
            case DlssgVerdict::HoldOff:
                ++g_dlssg.holds;
                g_dlssg.held = true;
                logHeld = !g_dlssg.loggedHeld;
                g_dlssg.loggedHeld = true;
                break;
            case DlssgVerdict::AlreadyOff:
                ++g_dlssg.alreadyOff;
                g_dlssg.held = false;
                break;
            case DlssgVerdict::Unknown:
                ++g_dlssg.unknown;
                if (g_dlssg.loggedWhy != d.why) {
                    g_dlssg.loggedWhy = d.why;
                    why = d.why;
                }
                break;
            default: break;
        }
    }
    if (logHeld) {
        Log("framegen: the game asked for DLSS frame generation (mode %u): in VR the mod sends it OFF (it would make "
            "desktop frames between the eyes' presents); logged once",
            d.mode);
    }
    if (why) {
        Log("framegen: a DLSS frame-generation options call was NOT READ and NOT SENT ON (%s): DLSS-G stays as it "
            "was (off unless the game turned it on before the mod)",
            why);
    }
    switch (d.verdict) {
        case DlssgVerdict::HoldOff: {
            const DlssgOffOptions off = MakeDlssgOff();
            return g_dlssgSetOptions(viewport, &off);
        }
        case DlssgVerdict::Unknown: return kSlOk;
        default: return g_dlssgSetOptions(viewport, options);
    }
}

SlResult HookSlGetFeatureFunction(uint32_t feature, const char* name, void** function) {
    const SlResult result = g_slGetFeatureFunction(feature, name, function);
    if (result != kSlOk || !name || !function || !*function) return result;
    if (std::strcmp(name, "slDLSSGSetOptions") == 0) {
        g_dlssgSetOptions = reinterpret_cast<PfnSlOptions>(*function);
        *function = reinterpret_cast<void*>(&HookDlssgSetOptions);
        Log("framegen: the game fetched slDLSSGSetOptions (feature %u): it goes through the mod, so DLSS frame "
            "generation is held off in VR",
            feature);
    } else if (std::strcmp(name, "slDLSSSetOptions") == 0) {
        g_dlssSetOptions = reinterpret_cast<PfnSlOptions>(*function);
        *function = reinterpret_cast<void*>(&HookDlssSetOptions);
        Log("upscale: dlss: the game fetched slDLSSSetOptions (feature %u)%s", feature,
            g_dlssRoute ? ": its options go to viewport 1 too (dlss per eye)" : "");
    }
    return result;
}

SlResult HookSlSetConstants(const void* constants, const void* token, const SlViewport* viewport) {
    const uint64_t now = GetTickCount64();
    bool route = false;
    Route r;
    const SlViewport* right = nullptr;
    bool warnVersion = false;
    {
        std::lock_guard lock(g_dlss.lock);
        Dlss& d = g_dlss;
        if (!d.since) d.since = now;
        const bool zero = viewport && IsViewport(&viewport->base) && viewport->value == 0;
        ++(zero ? d.n.constants : d.n.constantsOther);
        bool known = false;
        for (int i = 0; i < d.distinctTokens; ++i) known = known || d.tokens[i] == token;
        if (!known && d.distinctTokens < 4) d.tokens[d.distinctTokens++] = token;
        if (g_dlssRoute && zero) EnsureRight(viewport);
        route = g_dlssRoute && zero && d.haveRight && d.optionsSet && !d.fails.gaveUp;
        if (route && !ConstantsKnown(constants)) {
            route = false;
            warnVersion = !d.warnedConstantsVersion;
            d.warnedConstantsVersion = true;
        }
        if (route) {
            const syncstereo::UpscaleMarks marks = syncstereo::Marks();
            RouteIn in;
            in.twin = true;
            in.pairs = syncstereo::PairsPerTick();
            in.rightRenders = marks.rightRenders;
            in.ownPrev[0] = marks.ownPrev[0];
            in.ownPrev[1] = marks.ownPrev[1];
            in.gameReset = ConstantsReset(constants) == kSlTrue;
            in.rightOwnCut = marks.rightOwnCut;
            in.gameFrameMs = 11.1f;  // DLSS has no frame time here
            in.nowMs = now;
            r = d.constantsRouter.Next(in);
            if (r.routed) {
                ++d.n.routedConstants[r.eye];
                if (r.reset) ++d.n.resets[r.eye];
                if (r.resetByMod) ++d.n.modResets[r.eye];
                if (r.cutKept) ++d.n.cutKept;
                if ((r.eye == 1) != syncstereo::InSecondRender()) ++d.n.secondRenderDisagrees;
                d.pairs.NoteConstants(r.eye, token);
                right = &d.right;
            }
        }
    }
    if (warnVersion) {
        Log("dlss per eye: the game's constants do not read as sl::Constants of version 1 or 2 (%p): not routed (one "
            "history); logged once",
            constants);
    }
    if (!route) return g_slSetConstants(constants, token, viewport);
    const bool gameReset = ConstantsReset(constants) == kSlTrue;
    if (r.reset == gameReset && r.eye == 0) return g_slSetConstants(constants, token, viewport);
    ConstantsCopy copy;
    if (!ConstantsWithReset(constants, r.reset, &copy)) return g_slSetConstants(constants, token, viewport);
    return g_slSetConstants(copy.Data(), token, r.eye == 1 ? right : viewport);
}

SlResult HookSlEvaluate(uint32_t feature, const void* token, const SlBase* const* inputs, uint32_t count,
                        void* commandBuffer) {
    const uint64_t now = GetTickCount64();
    char line[800] = "";
    bool warnNoOptions = false, warnNoViewport = false, first = false;
    Route r;
    const SlBase* rewritten[kMaxInputs] = {};
    bool useRight = false;
    {
        std::lock_guard lock(g_dlss.lock);
        Dlss& d = g_dlss;
        if (!d.since) d.since = now;
        if (feature == kSlFeatureDlss) {
            ++d.n.evaluates;
            if (g_dlssRoute && !d.fails.gaveUp) {
                if (!d.optionsSet) {
                    if (++d.evaluatesWithoutOptions == 120 && !d.warnedNoOptions) {
                        d.warnedNoOptions = warnNoOptions = true;
                    }
                    ++d.n.unrouted;
                } else {
                    const syncstereo::UpscaleMarks marks = syncstereo::Marks();
                    RouteIn in;
                    in.twin = true;
                    in.pairs = syncstereo::PairsPerTick();
                    in.rightRenders = marks.rightRenders;
                    in.ownPrev[0] = in.ownPrev[1] = true;
                    in.gameFrameMs = 11.1f;
                    in.nowMs = now;
                    r = d.evaluateRouter.Next(in);
                    if (r.routed) {
                        d.pairs.NoteEvaluate(r.eye);
                        ++d.n.evaluate[r.eye];
                        first = !d.firstSeen[r.eye];
                        d.firstSeen[r.eye] = true;
                        if (r.eye == 1) {
                            useRight = InputsForRight(inputs, count, &d.right, rewritten);
                            if (!useRight && !d.warnedNoViewport) d.warnedNoViewport = warnNoViewport = true;
                        }
                    } else {
                        ++d.n.unrouted;
                    }
                }
            }
        } else {
            ++d.n.evaluatesOther;
        }
        if (now - d.since >= kLineMs && (d.n.constants || d.n.evaluates || d.n.constantsOther)) {
            if (g_dlssRoute) {
                snprintf(line, sizeof(line),
                         "dlss per eye: 10 s: constants %d on viewport 0 (%d elsewhere), routed left %d right %d; "
                         "evaluates %d (left %d, right %d on viewport 1; other features %d); resets left %d right "
                         "%d (by the mod %d/%d; right kept from native stereo's own cut %d); constants eye vs "
                         "evaluate eye: %d matched, %d MISMATCHED, %d without constants; right constants with the "
                         "left's frame token %d, with their own %d; router vs native stereo's phase disagreed %d; "
                         "frame tokens seen %d; options calls %d (viewport 1 %s); not routed %d; failed %d/%d%s",
                         d.n.constants, d.n.constantsOther, d.n.routedConstants[0], d.n.routedConstants[1],
                         d.n.evaluates, d.n.evaluate[0], d.n.evaluate[1], d.n.evaluatesOther, d.n.resets[0],
                         d.n.resets[1], d.n.modResets[0], d.n.modResets[1], d.n.cutKept, d.pairs.matched,
                         d.pairs.mismatched, d.pairs.noConstants, d.pairs.rightSameToken, d.pairs.rightOwnToken,
                         d.n.secondRenderDisagrees, d.distinctTokens, d.n.options,
                         d.optionsSet ? "set" : "NOT set", d.n.unrouted, d.n.failed[0], d.n.failed[1],
                         d.fails.gaveUp ? "; GAVE UP on viewport 1" : "");
            } else {
                snprintf(line, sizeof(line),
                         "upscale: dlss: 10 s: Streamline constants %d on viewport 0 (%d elsewhere), DLSS evaluates "
                         "%d (other features %d), frame tokens seen %d; one history for both eyes (upscale.txt has "
                         "no `dlss per_eye`)",
                         d.n.constants, d.n.constantsOther, d.n.evaluates, d.n.evaluatesOther, d.distinctTokens);
            }
            d.n = Dlss::Counts{};
            d.pairs.ClearCounts();
            d.distinctTokens = 0;
            d.since = now;
        }
    }
    if (warnNoOptions) {
        Log("dlss per eye: 120 DLSS evaluates and the game's DLSS options never came through the mod (it fetched "
            "slDLSSSetOptions before the watch?): NOT routed, one history for both eyes");
        Log("%s (viewport 1 never got the game's DLSS options): the launcher picks FSR per eye at the next start",
            kFailedMarkerDlss);
    }
    if (warnNoViewport) {
        Log("dlss per eye: a right-eye evaluate had no viewport 0 handle among its %u inputs (or more than %u): sent "
            "as the game's; logged once",
            count, kMaxInputs);
    }
    const SlResult result =
        g_slEvaluate(feature, token, useRight ? rewritten : inputs, count, commandBuffer);
    bool gaveUp = false;
    if (r.routed) {
        std::lock_guard lock(g_dlss.lock);
        if (result != kSlOk) ++g_dlss.n.failed[r.eye];
        if (useRight) gaveUp = g_dlss.fails.Note(result == kSlOk);
    }
    if (first) {
        Log("dlss per eye: the first %s evaluate went to viewport %d (%d)", r.eye == 1 ? "right-eye" : "left-eye",
            useRight ? 1 : 0, result);
    }
    if (gaveUp) {
        Log("%s (%d right-eye evaluates on viewport 1 in a row failed, the last %d): the right eye goes back to "
            "viewport 0 (one history, the picture doubles); the launcher picks FSR per eye at the next start",
            kFailedMarkerDlss, kFailLimit, result);
    }
    if (line[0]) Log("%s", line);
    return result;
}

SlResult HookSlFree(uint32_t feature, const SlViewport* viewport) {
    const SlResult result = g_slFree(feature, viewport);
    if (feature != kSlFeatureDlss || !viewport || viewport->value != 0) return result;
    const SlViewport* right = nullptr;
    {
        std::lock_guard lock(g_dlss.lock);
        if (g_dlss.haveRight && g_dlss.optionsSet) right = &g_dlss.right;
        g_dlss.optionsSet = false;
        g_dlss.constantsRouter = EyeRouter{};
        g_dlss.evaluateRouter = EyeRouter{};
    }
    if (right) {
        const SlResult freed = g_slFree(feature, right);
        Log("dlss per eye: the game freed DLSS on viewport 0 (%d); viewport 1 freed too (%d)", result, freed);
    }
    return result;
}

// --- Install ------------------------------------------------------------------------------------

template <typename Fn>
bool Hook(uintptr_t base, const char* dll, const char* name, void* hook, Fn* original) {
    void** slot = detail::ImportSlot(base, dll, name);
    if (!slot || !*slot) return false;
    *original = reinterpret_cast<Fn>(*slot);  // kept before the slot changes
    void* old = nullptr;
    return detail::Patch(slot, hook, &old);
}

void InstallXess(uintptr_t base) {
    constexpr const char kDll[] = "libxess.dll";
    // The originals first: a slot changed only once all five are found.
    if (!detail::ImportSlot(base, kDll, "xessD3D12CreateContext") || !detail::ImportSlot(base, kDll, "xessD3D12Init") ||
        !detail::ImportSlot(base, kDll, "xessD3D12Execute") || !detail::ImportSlot(base, kDll, "xessSetVelocityScale") ||
        !detail::ImportSlot(base, kDll, "xessDestroyContext")) {
        Log("upscale: xess: the game's imports of %s were not all found: XeSS not watched%s", kDll,
            g_xessRoute ? "; xess per eye NOT on" : "");
        g_xessRoute = false;
        return;
    }
    bool ok = Hook(base, kDll, "xessDestroyContext", reinterpret_cast<void*>(&HookXessDestroy), &g_xessDestroy);
    ok = ok && Hook(base, kDll, "xessSetVelocityScale", reinterpret_cast<void*>(&HookXessVelocity), &g_xessVelocity);
    ok = ok && Hook(base, kDll, "xessD3D12Execute", reinterpret_cast<void*>(&HookXessExecute), &g_xessExecute);
    ok = ok && Hook(base, kDll, "xessD3D12Init", reinterpret_cast<void*>(&HookXessInit), &g_xessInit);
    ok = ok && Hook(base, kDll, "xessD3D12CreateContext", reinterpret_cast<void*>(&HookXessCreate), &g_xessCreate);
    if (!ok) g_xessRoute = false;
    Log(ok ? "upscale: xess: watching the game's XeSS calls (import table; Intel's DLL untouched)%s"
           : "upscale: xess: the import table could not be changed%s",
        g_xessRoute ? ": xess per eye ON, the right eye gets its own XeSS context when the game makes its own (test)"
                    : "");
}

void InstallStreamline(uintptr_t base) {
    constexpr const char kDll[] = "sl.interposer.dll";
    if (!detail::ImportSlot(base, kDll, "slGetFeatureFunction") || !detail::ImportSlot(base, kDll, "slSetConstants") ||
        !detail::ImportSlot(base, kDll, "slEvaluateFeature") || !detail::ImportSlot(base, kDll, "slFreeResources")) {
        Log("upscale: dlss: the game's imports of %s were not all found: Streamline not watched; DLSS frame "
            "generation is NOT held off in VR (the launcher writes DLSSG 0)%s",
            kDll, g_dlssRoute ? "; dlss per eye NOT on" : "");
        g_dlssRoute = false;
        return;
    }
    bool ok = Hook(base, kDll, "slFreeResources", reinterpret_cast<void*>(&HookSlFree), &g_slFree);
    ok = ok && Hook(base, kDll, "slEvaluateFeature", reinterpret_cast<void*>(&HookSlEvaluate), &g_slEvaluate);
    ok = ok && Hook(base, kDll, "slSetConstants", reinterpret_cast<void*>(&HookSlSetConstants), &g_slSetConstants);
    ok = ok && Hook(base, kDll, "slGetFeatureFunction", reinterpret_cast<void*>(&HookSlGetFeatureFunction),
                    &g_slGetFeatureFunction);
    if (!ok) g_dlssRoute = false;
    Log(ok ? "upscale: dlss: watching the game's Streamline calls (import table; NVIDIA's DLLs untouched): DLSS frame "
             "generation held off in VR%s"
           : "upscale: dlss: the import table could not be changed%s",
        g_dlssRoute ? "; dlss per eye ON, the right eye on viewport 1 once the game sets its DLSS options (test)" : "");
}

// A third-party upscaler swapper in the process or the game folder (docs/XESS-DLSS-RESEARCH.md
// section 6): results under it are a routing check only, never proof of the vendor's own path.
void NoteSwapper() {
    wchar_t exe[MAX_PATH] = {};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    std::wstring dir = exe;
    dir = dir.substr(0, dir.find_last_of(L"\\/") + 1);
    const bool ini = GetFileAttributesW((dir + L"OptiScaler.ini").c_str()) != INVALID_FILE_ATTRIBUTES;
    const bool module = GetModuleHandleW(L"OptiScaler.dll") || GetModuleHandleW(L"OptiScaler.asi");
    if (ini || module) {
        Log("upscale: a third-party upscaler swapper is loaded (%s): per-eye results under it are a routing check "
            "only",
            module ? "its module is in the process" : "its settings file is in the game folder");
    }
}

}  // namespace

void Install(uintptr_t base, Mode mode, bool perEye, bool native) {
    g_vr = true;
    g_xessRoute = mode == Mode::Xess && perEye && native;
    g_dlssRoute = mode == Mode::Dlss && perEye && native;
    if ((mode == Mode::Xess || mode == Mode::Dlss) && perEye && !native) {
        Log("upscale: %s per eye: asked, but native stereo is not on: one history, as the game makes it",
            ModeName(mode));
    }
    if (!base) return;
    InstallXess(base);
    InstallStreamline(base);
    NoteSwapper();
}

View Get() {
    View v;
    {
        std::lock_guard lock(g_xess.lock);
        v.xessTwin = g_xess.twin && g_xess.twinInit && !g_xess.fails.gaveUp;
    }
    {
        std::lock_guard lock(g_dlss.lock);
        v.dlssRight = g_dlssRoute && g_dlss.optionsSet && !g_dlss.fails.gaveUp;
    }
    {
        std::lock_guard lock(g_dlssg.lock);
        v.dlssgSeen = g_dlssg.seen;
        v.dlssgHeld = g_dlssg.held;
    }
    return v;
}

}  // namespace tsv::upscale::pereye
