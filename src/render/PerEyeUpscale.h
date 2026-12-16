#pragma once

// XeSS and DLSS per eye under native stereo (upscale.txt `xess per_eye`, `dlss per_eye`;
// docs/XESS-DLSS-RESEARCH.md, docs/UPSCALE.md "XeSS and DLSS per eye"). The pure parts, with no
// game or Windows code, for tests/pereye_upscale_selftest.cpp. The game's calls are watched in
// render/PerEyeUpscaleGame.cpp.
//
// The same idea as FSR per eye (Upscale.h EyeRouter): each eye keeps its own temporal history.
//   XeSS: the right eye gets a second XeSS context (the twin), made on the game's device, given
//         the game's init (each re-init too) and velocity scale; the right eye's execute goes to
//         it, with the router's reset in a copy of the execute parameters.
//   DLSS: Streamline keeps one DLSS instance per viewport ("a unique integer number which the
//         application chooses", Streamline's programming guide). The game uses viewport 0 for
//         everything; the right render's constants, options and evaluate go to viewport 1.
//   DLSS frame generation (DLSS-G) makes desktop frames between the game's presents, which mixes
//         the eyes in VR: in VR its options are sent with the mode off (held off).
//
// Clean room: the layouts below are written again from the vendors' public SDK headers (Intel
// XeSS SDK xess_d3d12.h; NVIDIA Streamline sl_struct.h, sl_core_types.h, sl_consts.h,
// sl_dlss_g.h, MIT-style licence), checked with static_asserts against the offsets the game's own
// code uses (static RE, docs/XESS-DLSS-RESEARCH.md). No vendor file is shipped or changed.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace tsv::upscale::pereye {

// --- Intel XeSS 1.3 (libxess.dll 1.3.0.28 in the game folder) ---------------------------------

using XessResult = int32_t;  // xess_result_t: 0 success, below 0 errors, above 0 warnings
inline constexpr XessResult kXessOk = 0;

// xess_d3d12_init_params_t.
struct XessInitParams {
    uint32_t outputWidth = 0, outputHeight = 0;
    int32_t quality = 0;  // 100..105 the game's Upscale Quality; 106 XeAA (no upscaler)
    uint32_t initFlags = 0;
    uint32_t creationNodeMask = 0, visibleNodeMask = 0;
    void* tempBufferHeap = nullptr;   // the game's own heap, when it gives one
    uint64_t bufferHeapOffset = 0;
    void* tempTextureHeap = nullptr;
    uint64_t textureHeapOffset = 0;
    void* pipelineLibrary = nullptr;
};
static_assert(offsetof(XessInitParams, quality) == 0x08);
static_assert(offsetof(XessInitParams, initFlags) == 0x0C);
static_assert(offsetof(XessInitParams, tempBufferHeap) == 0x18);
static_assert(offsetof(XessInitParams, tempTextureHeap) == 0x28);
static_assert(sizeof(XessInitParams) == 0x40);

// xess_d3d12_execute_params_t, as the game fills it (0x140469668): colour, velocity, depth,
// exposure, responsive mask, output, jitter, exposure scale, resetHistory, input size, bases,
// descriptor heap.
struct XessExecuteParams {
    void* color = nullptr;
    void* velocity = nullptr;
    void* depth = nullptr;
    void* exposure = nullptr;
    void* responsive = nullptr;
    void* output = nullptr;
    float jitterX = 0.0f, jitterY = 0.0f;
    float exposureScale = 0.0f;
    uint32_t resetHistory = 0;
    uint32_t inputWidth = 0, inputHeight = 0;
    uint32_t bases[12] = {};  // the six xess_coord_t: colour, MV, depth, mask, reserved, output
    void* descriptorHeap = nullptr;
    uint32_t descriptorHeapOffset = 0;
};
static_assert(offsetof(XessExecuteParams, jitterX) == 0x30);
static_assert(offsetof(XessExecuteParams, resetHistory) == 0x3C);
static_assert(offsetof(XessExecuteParams, inputWidth) == 0x40);
static_assert(offsetof(XessExecuteParams, descriptorHeap) == 0x78);
static_assert(sizeof(XessExecuteParams) == 0x88);

// The twin's init: the game's, except its temporary heaps. A heap the game gives is the game's
// context's memory; the twin sharing it would write into the game's context's buffers, so the
// twin's are its own (XeSS allocates them itself when they are null).
struct TwinInit {
    XessInitParams params;
    bool heapsDropped = false;  // the game gave a heap: the twin's are its own
};
inline TwinInit XessTwinInit(const XessInitParams& game) {
    TwinInit t;
    t.params = game;
    t.heapsDropped = game.tempBufferHeap != nullptr || game.tempTextureHeap != nullptr;
    t.params.tempBufferHeap = nullptr;
    t.params.bufferHeapOffset = 0;
    t.params.tempTextureHeap = nullptr;
    t.params.textureHeapOffset = 0;
    return t;
}

// An eye's execute parameters: the game's, with the router's reset.
inline XessExecuteParams XessExecuteFor(const XessExecuteParams& game, bool reset) {
    XessExecuteParams p = game;
    p.resetHistory = reset ? 1u : 0u;
    return p;
}

// The execute parameters read as the game's: an output, a colour, sizes that are a picture's.
inline bool XessPlausible(const XessExecuteParams& p) {
    return p.color && p.output && p.inputWidth >= 16 && p.inputHeight >= 16 && p.inputWidth <= 16384 &&
           p.inputHeight <= 16384 && p.resetHistory <= 1;
}

// After this many failed right-eye calls in a row the right eye goes back to the game's history
// (context or viewport 0), said loudly: a right eye that is never drawn is worse than a doubled one.
inline constexpr int kFailLimit = 10;

// --- NVIDIA Streamline 2.4 (sl.interposer.dll in the game folder) -------------------------------

using SlResult = int32_t;  // sl::Result: 0 eOk
inline constexpr SlResult kSlOk = 0;
inline constexpr uint32_t kSlFeatureDlss = 0;      // sl::kFeatureDLSS
inline constexpr uint32_t kSlFeatureDlssG = 1000;  // sl::kFeatureDLSS_G

struct SlGuid {  // sl::StructType
    uint32_t d1;
    uint16_t d2, d3;
    uint8_t d4[8];
};
inline bool SameGuid(const SlGuid& a, const SlGuid& b) {
    return a.d1 == b.d1 && a.d2 == b.d2 && a.d3 == b.d3 && std::memcmp(a.d4, b.d4, 8) == 0;
}

struct SlBase {  // sl::BaseStructure
    SlBase* next;
    SlGuid type;
    size_t version;
};
static_assert(sizeof(SlBase) == 0x20);

struct SlViewport {  // sl::ViewportHandle: the base, then the id
    SlBase base;
    uint32_t value;
};
static_assert(offsetof(SlViewport, value) == 0x20);

inline constexpr SlGuid kViewportGuid{0x171B6435, 0x9B3C, 0x4FC8, {0x99, 0x94, 0xFB, 0xE5, 0x25, 0x69, 0xAA, 0xA4}};
inline constexpr SlGuid kConstantsGuid{0xDCD35AD7, 0x4E4A, 0x4BAD, {0xA9, 0x0C, 0xE0, 0xC4, 0x9E, 0xB2, 0x3A, 0xFE}};
inline constexpr SlGuid kDlssgOptionsGuid{0xFAC5F1CB, 0x2DFD, 0x4F36, {0xA1, 0xE6, 0x3A, 0x9E, 0x86, 0x52, 0x56, 0xC5}};

inline bool IsViewport(const SlBase* b) { return b && SameGuid(b->type, kViewportGuid); }

// The right eye's viewport: the game's handle (viewport 0) copied, id 1, alone (no chain).
inline SlViewport RightViewport(const SlViewport& game) {
    SlViewport v = game;
    v.base.next = nullptr;
    v.value = 1;
    return v;
}

// sl::Constants: five 4x4 matrices from 0x20, then jitter 0x160, mv scale 0x168, pinhole 0x170,
// the camera's four float3 from 0x178, near/far/fov/aspect/invalid-mv from 0x1A8, then the
// Booleans (one byte each: 0 false, 1 true, 2 invalid) depthInverted 0x1BC, cameraMotionIncluded
// 0x1BD, motionVectors3D 0x1BE, reset 0x1BF, orthographic 0x1C0, dilated 0x1C1, jittered 0x1C2;
// version 2 adds a float at 0x1C4.
inline constexpr size_t kConstantsResetOffset = 0x1BF;
inline constexpr uint8_t kSlFalse = 0, kSlTrue = 1;
inline size_t ConstantsSize(size_t version) {
    switch (version) {
        case 1: return 0x1C3;
        case 2: return 0x1C8;
        default: return 0;  // a version this build does not know: not copied
    }
}

// The game's constants read as sl::Constants of a version this build knows.
inline bool ConstantsKnown(const void* constants) {
    const auto* base = static_cast<const SlBase*>(constants);
    return base && SameGuid(base->type, kConstantsGuid) && ConstantsSize(base->version) != 0;
}

struct ConstantsCopy {
    alignas(16) uint8_t bytes[0x200] = {};
    const void* Data() const { return bytes; }
};

// An eye's constants: the game's, with the router's reset (a game reset the router took back,
// ns-pairs-drop, goes false). False when the game's do not read as Constants of a known version:
// then nothing is copied and the game's own go on.
inline bool ConstantsWithReset(const void* game, bool reset, ConstantsCopy* out) {
    const auto* base = static_cast<const SlBase*>(game);
    if (!base || !SameGuid(base->type, kConstantsGuid)) return false;
    const size_t size = ConstantsSize(base->version);
    if (!size) return false;
    std::memcpy(out->bytes, game, size);
    uint8_t& r = out->bytes[kConstantsResetOffset];
    if (reset) r = kSlTrue;
    else if (r == kSlTrue) r = kSlFalse;
    return true;
}

inline uint8_t ConstantsReset(const void* constants) {
    return static_cast<const uint8_t*>(constants)[kConstantsResetOffset];
}

// slEvaluateFeature's inputs: the index of the viewport handle (by its GUID, never by place), or -1.
inline int FindViewport(const SlBase* const* inputs, uint32_t count) {
    if (!inputs) return -1;
    for (uint32_t i = 0; i < count; ++i) {
        if (IsViewport(inputs[i])) return static_cast<int>(i);
    }
    return -1;
}

inline constexpr uint32_t kMaxInputs = 16;

// The right eye's inputs: the game's array with its viewport handle (id 0) pointing at viewport 1.
// The local tags stay as they are (local to this call). False: no viewport 0 handle, or too many.
inline bool InputsForRight(const SlBase* const* inputs, uint32_t count, const SlViewport* right,
                           const SlBase** out) {
    if (!inputs || count > kMaxInputs || !right) return false;
    const int at = FindViewport(inputs, count);
    if (at < 0 || reinterpret_cast<const SlViewport*>(inputs[at])->value != 0) return false;
    for (uint32_t i = 0; i < count; ++i) out[i] = inputs[i];
    out[at] = &right->base;
    return true;
}

// --- DLSS frame generation in VR: held off -----------------------------------------------------

enum class DlssgVerdict {
    Flat,        // not in VR: the game's call as it is
    AlreadyOff,  // mode off: sent on as it is
    HoldOff,     // mode on/auto/dynamic in VR: sent as our options, mode off
    Unknown,     // not DLSS-G options of a known kind: not sent on in VR
};

struct DlssgDecision {
    DlssgVerdict verdict = DlssgVerdict::Flat;
    uint32_t mode = 0;  // the game's (0 off, 1 on, 2 auto, 3 dynamic)
    const char* why = "";
};

inline constexpr size_t kDlssgModeOffset = 0x20;  // DLSSGOptions: the base, then `mode` (uint32)

inline DlssgDecision DecideDlssg(bool vr, const void* options) {
    DlssgDecision d;
    if (!vr) return d;
    const auto* base = static_cast<const SlBase*>(options);
    if (!base) {
        d.verdict = DlssgVerdict::Unknown;
        d.why = "no options";
        return d;
    }
    if (!SameGuid(base->type, kDlssgOptionsGuid)) {
        d.verdict = DlssgVerdict::Unknown;
        d.why = "not DLSSGOptions (another struct GUID)";
        return d;
    }
    if (base->version < 1 || base->version > 64) {
        d.verdict = DlssgVerdict::Unknown;
        d.why = "a version that does not read right";
        return d;
    }
    std::memcpy(&d.mode, static_cast<const uint8_t*>(options) + kDlssgModeOffset, sizeof(d.mode));
    if (d.mode > 3) {
        d.verdict = DlssgVerdict::Unknown;
        d.why = "a mode that does not read right";
        return d;
    }
    d.verdict = d.mode == 0 ? DlssgVerdict::AlreadyOff : DlssgVerdict::HoldOff;
    return d;
}

// The options sent instead in VR: version 1 (Streamline reads each struct by its version), mode
// off, one frame to generate (the SDK's default), everything else zero.
struct DlssgOffOptions {
    SlBase base;
    uint32_t mode;
    uint32_t numFramesToGenerate;
    uint8_t rest[0x100];
};
inline DlssgOffOptions MakeDlssgOff() {
    DlssgOffOptions o{};
    o.base.next = nullptr;
    o.base.type = kDlssgOptionsGuid;
    o.base.version = 1;
    o.mode = 0;
    o.numFramesToGenerate = 1;
    return o;
}
static_assert(offsetof(DlssgOffOptions, mode) == kDlssgModeOffset);

// --- DLSS per eye: the constants' eye against the evaluate's ------------------------------------
//
// Each render sets its constants (slSetConstants, in the render's setup) before its evaluate. The
// eye of an evaluate must be the eye whose constants came last; a mismatch means a viewport would
// evaluate with the other eye's matrices, so it is counted and logged. The frame token is checked
// too: both renders of a tick should use one token (Streamline's model for several viewports in
// one frame); a right render with a token of its own is counted, which settles the research's
// open question in one log.
struct PairCheck {
    int constantsEye = -1;          // the eye of the last constants routed
    const void* lastToken = nullptr;
    int sameTokenRun = 0;           // constants calls with this token so far (0: the first)
    int lastTokenIndex = 0;
    // Counts for the log (cleared by the caller's line).
    int matched = 0, mismatched = 0, noConstants = 0;
    int rightSameToken = 0, rightOwnToken = 0;

    void NoteConstants(int eye, const void* token) {
        if (token == lastToken) ++sameTokenRun;
        else sameTokenRun = 0;
        lastToken = token;
        lastTokenIndex = sameTokenRun;
        if (eye == 1) ++(sameTokenRun > 0 ? rightSameToken : rightOwnToken);
        constantsEye = eye;
    }

    // True when the evaluate's eye has its constants.
    bool NoteEvaluate(int eye) {
        if (constantsEye < 0) {
            ++noConstants;
            return false;
        }
        if (constantsEye == eye) {
            ++matched;
            return true;
        }
        ++mismatched;
        return false;
    }

    void ClearCounts() { matched = mismatched = noConstants = rightSameToken = rightOwnToken = 0; }
};

// A run of failed right-eye calls (XeSS execute on the twin, DLSS evaluate on viewport 1).
struct FailRun {
    int inRow = 0;
    bool gaveUp = false;
    // True the call that makes it give up.
    bool Note(bool ok) {
        if (gaveUp) return false;
        inRow = ok ? 0 : inRow + 1;
        if (inRow >= kFailLimit) {
            gaveUp = true;
            return true;
        }
        return false;
    }
};

// The marker the launcher reads from the last log (LauncherCore.h PerEyeFailedInLog) to pick
// the next upscaler at the next start.
inline constexpr const char kFailedMarkerXess[] = "upscale: PER-EYE FAILED: xess";
inline constexpr const char kFailedMarkerDlss[] = "upscale: PER-EYE FAILED: dlss";

}  // namespace tsv::upscale::pereye
