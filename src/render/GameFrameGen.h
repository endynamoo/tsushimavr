#pragma once

// game-fg: the GAME'S OWN frame generation, routed per eye in VR (game_fg.txt, docs/UPSCALE.md
// "The game's frame generation per eye"). The owner, 2026-12-14: "I should be setting the game's
// frame gen on, and it should work."
//
// The game's wiring (static RE of GhostOfTsushima.exe, read-only copy; docs/UPSCALE.md has the
// addresses): one frame-generation object holds AMD's FG context (+0x30), the proxy swapchain's
// context (+0x60) and the proxy (+0x68), a frame ID (+0x78) and a lock (+0x80). Each render:
//   1. prepare (vtable +0x2A0): frame ID + 1, then ffxConfigure(FG, type 0x20002: the proxy, a
//      present callback for its UI composition, NO frame-generation callback, the HUD-less colour
//      when it has no UI callback, the frame ID), then ffxDispatch(FG, prepare 0x20004 with the
//      camera info 0x2000A chained: the render's depth, motion vectors, jitter, camera).
//   2. at the present (vtable +0x2A8): the UI resource to the proxy (0x30002), the proxy's
//      interpolation command list (ffxQuery 0x30003) and texture(s) (0x30004), then
//      ffxDispatch(FG, 0x20003) into them: presentColor the frame, outputs the proxy's texture.
//   3. the proxy runs that list on its own queue and presents the made frame, then the real one.
// That is AMD's documented "no callback" use (SDK v1.1.4 samples/fsrapi): the app dispatches the
// generation itself into the swapchain's interpolation list.
//
// Under native stereo each render is one eye, so one context sees L, R, L, R and AMD makes a frame
// between a left and a right image (the eyes mixed). Per eye, the mod:
//   - makes a twin FG context for the right eye with the game's own create description (as FSR
//     per eye twins the upscaler), through the game's own DLL (the driver's upgrade, if any, too);
//   - routes each prepare by the eye it was rendered for (upscale::EyeRouter: a right-eye render
//     started since the last call), the left to the game's context, the right to the twin;
//   - takes the game's present-time FG dispatch, pairs it with its prepare by frame ID
//     (PrepareFifo), and records it on the mod's own command list for that eye's context, with the
//     eye's captured image as presentColor and the mod's texture as the output. The recorded list
//     runs at that eye's capture (FrameCapture.cpp Submit), on the present queue after the copy;
//   - keeps the proxy in passthrough (no made frame on the desktop, one present per game frame),
//     and shows each eye's made frame through the XR loop between that eye's real images
//     (render/FsrFrameGen.h Pacer: the headset's rate is never lowered or capped).
// Each context only ever sees its own eye's frames, so it interpolates between them only.
//
// Why the made frame is not taken from the proxy: AMD's proxy keeps ONE sequence of presents for
// one swapchain (one FG context registered with it, one pacing thread), and in VR every image goes
// to the headset, not the desktop; the proxy would present L-made, L, R-made, R to the window and
// pace them as one stream. The generation itself (the game's context, its prepare, its dispatch
// call and frame ID) is the game's; only where it runs and where it goes is the mod's.
//
// AMD's provider (ffx_provider_framegeneration.cpp, SDK v1.1.4, MIT): the prepare's outputs are
// double-buffered by a toggle flipped at each prepare CALL, and the FG dispatch reads the newest.
// So per context, the dispatch must be RECORDED after its prepare and before the next one: the
// game's own present-time call gives exactly that order (it holds its lock around both), and
// recording there (not on the headset's thread later) keeps it.
//
// No Windows or D3D12 code here: tests/game_fg_selftest.cpp checks it.

#include <cstddef>
#include <cstdint>
#include <string>

#include "render/FgBodyHold.h"
#include "render/FgShadowHold.h"
#include "render/FrameGenPolicy.h"
#include "render/FsrFrameGen.h"

namespace tsv::gamefg {

inline constexpr const wchar_t* kSwitchFile = L"game_fg.txt";

// --- The switch ------------------------------------------------------------------------------

struct Settings {
    bool there = false;
    bool debug = false;      // debug=1: AMD's tear lines and reset marks on the made frames
    bool debugView = false;  // debug_view=1: AMD's debug view in the made frames
    // real_only= (far flicker A/B, 2026-12-15; live): the made frames are still made (the same GPU
    // work) but not shown in these eyes, which show their real images only. Bit 0 the left eye,
    // bit 1 the right: real_only=1 (both, yes), left, right; 0 (none, no) as the game's.
    int realOnly = 0;
    // shadow_hold= (2026-12-15, live; render/FgShadowHold.h): in each made frame, the patch where his
    // shadow is comes from the newer real image (his shadow has no motion vectors, so AMD's made
    // frame moves it with the ground: it went back and forth). shadow_hold=0 makes them as AMD does.
    bool shadowHold = true;
    // shadow_hold=foot (fix/fg-pingpong-all, 2026-12-16): on foot only, as on 2026-12-15; with the
    // plain word the horse's and the rider's shadow get the patch too (FgShadowHold.h kRideRadius).
    bool shadowRide = true;
    // overlay_hold= (fix/fg-pingpong-all, 2026-12-16, live; render/FgOverlayHold.h): the mod's own
    // overlays (highlights, markers, gadget meshes, sparks, fire, the game's world prompts) over a
    // made frame are drawn halfway between where the eye's two real images have them, as AMD's made
    // frame has the world; overlay_hold=0 draws them where the newer real image has them (as before:
    // half a step ahead of the made frame's world, back and forth at the headset's rate).
    bool overlayHold = true;
    // body_hold= (fix/fg-riding, 2026-12-16, live; render/FgBodyHold.h): in each made frame, what is
    // near in either real image and not the ground under him (his body, the horse, what he holds,
    // the creator's look) comes from the newer real image, turned to the made frame's camera;
    // body_hold=0 leaves them as AMD makes them (they doubled and warped while riding).
    bool bodyHold = true;
    // far_hold= (fix/fg-distant-shadows, 2026-12-16, live; render/FgBodyHold.h Far): what is far in both
    // real images (50 m on) comes from the newer real image turned to the made frame's camera;
    // far_hold=0 leaves it as AMD makes it.
    bool farHold = true;
};

inline constexpr int kRealOnlyLeft = 1;
inline constexpr int kRealOnlyRight = 2;
inline constexpr int kRealOnlyBoth = kRealOnlyLeft | kRealOnlyRight;

// real_only=: the last line that says it wins ('#' comments, `real_only=x` or `real_only x`, any
// case); a value not known leaves it.
inline int ParseRealOnly(const std::string& text) {
    int mask = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line.compare(first, 9, "real_only") == 0) {
            size_t v = first + 9;
            if (v < line.size() && line[v] != ' ' && line[v] != '\t' && line[v] != '=') v = std::string::npos;
            if (v != std::string::npos) {
                v = line.find_first_not_of(" \t=", v);
                std::string value = v == std::string::npos ? "" : line.substr(v);
                value.resize(value.find_last_not_of(" \t") + 1);
                if (value == "1" || value == "both" || value == "yes" || value == "on") mask = kRealOnlyBoth;
                else if (value == "left") mask = kRealOnlyLeft;
                else if (value == "right") mask = kRealOnlyRight;
                else if (value == "0" || value == "none" || value == "no" || value == "off") mask = 0;
            }
        }
        if (end == text.size()) break;
    }
    return mask;
}

inline const char* RealOnlyName(int mask) {
    return mask == kRealOnlyBoth ? "both" : mask == kRealOnlyLeft ? "left" : mask == kRealOnlyRight ? "right" : "none";
}

// Whether `eye` (0 left, 1 right) shows its made frame, given that it was made.
inline bool ShowMade(int mask, int eye) { return (mask & (eye ? kRealOnlyRight : kRealOnlyLeft)) == 0; }

// A word's value: the last line that says `key=value` or `key value` wins ('#' comments, any case);
// "" when no line says it.
inline std::string WordValue(const std::string& text, const char* key) {
    std::string found;
    size_t at = 0;
    const std::string k(key);
    while (at <= text.size()) {
        size_t end = text.find_first_of("\r\n", at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        for (char& c : line) c = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
        const size_t first = line.find_first_not_of(" \t");
        if (first != std::string::npos && line.compare(first, k.size(), k) == 0) {
            size_t v = first + k.size();
            if (v < line.size() && line[v] != ' ' && line[v] != '\t' && line[v] != '=') v = std::string::npos;
            if (v != std::string::npos) {
                v = line.find_first_not_of(" \t=", v);
                std::string value = v == std::string::npos ? "" : line.substr(v);
                value.resize(value.find_last_not_of(" \t") + 1);
                if (!value.empty()) found = value;
            }
        }
        if (end == text.size()) break;
    }
    return found;
}

// A yes/no word over its default: 1, yes, on keep it; 0, no, off, none turn it away; a value not
// known (or no line) leaves `fallback`.
inline bool YesNo(const std::string& value, bool fallback) {
    if (value == "1" || value == "yes" || value == "on") return true;
    if (value == "0" || value == "no" || value == "off" || value == "none") return false;
    return fallback;
}

// shadow_hold=: 1 (on foot and in the saddle), foot (on foot only, as on 2026-12-15), 0 (none).
inline bool ParseShadowHold(const std::string& text) {
    const std::string v = WordValue(text, "shadow_hold");
    return v == "foot" || YesNo(v, true);
}
inline bool ParseShadowRide(const std::string& text) {
    const std::string v = WordValue(text, "shadow_hold");
    return v != "foot" && YesNo(v, true);
}

inline Settings Parse(bool there, const std::string& text) {
    const fsrfg::Settings words = fsrfg::Parse(there, text);
    Settings s;
    s.there = there;
    s.debug = words.debug;
    s.debugView = words.debugView;
    s.realOnly = there ? ParseRealOnly(text) : 0;
    s.shadowHold = there ? ParseShadowHold(text) : true;
    s.shadowRide = there ? ParseShadowRide(text) : true;
    s.overlayHold = there ? YesNo(WordValue(text, "overlay_hold"), true) : true;
    s.bodyHold = there ? YesNo(WordValue(text, "body_hold"), true) : true;
    s.farHold = there ? YesNo(WordValue(text, "far_hold"), true) : true;
    return s;
}

// --- What the mod does with the game's frame generation in VR ---------------------------------

enum class Mode {
    Flat,     // not in VR: the game's frame generation as it is
    HoldOff,  // in VR, kept in passthrough (no made frames), the reason in HoldWhy
    Route,    // in VR, per eye: the twin made, prepares and dispatches routed
};

enum class HoldWhy {
    None,
    NoSwitch,      // game_fg.txt is not there
    NotNative,     // native stereo `on` did not run at start (alternating eyes: see below)
    NoPerEye,      // FSR per eye is not on (upscale.txt `fsr per_eye`): no eye routing
    NoTwin,        // the right eye's FG context was not made
    NoGameContext, // the game's FG context was not seen made through the watch
};

struct ModeIn {
    bool vr = false;
    bool switchOn = false;
    bool native = false;   // native stereo `on` at start
    bool perEye = false;   // FSR per eye at start (the eye routing of the game's renders)
    bool gameContext = false;
    bool twin = false;
};

// Alternating eyes (AER, stereo_on.txt without native stereo): each game frame is ONE eye, the
// next the other, and the game's one FSR history already blends them; a per-eye made frame would
// fall between an eye's images two game frames apart, while the other eye shows a stale image:
// it is held off there (the reason logged), and native stereo is the way to the game's FG in VR.
inline Mode Choose(const ModeIn& in, HoldWhy* why) {
    HoldWhy w = HoldWhy::None;
    Mode m = Mode::Route;
    if (!in.vr) {
        m = Mode::Flat;
    } else if (!in.switchOn) {
        w = HoldWhy::NoSwitch;
    } else if (!in.native) {
        w = HoldWhy::NotNative;
    } else if (!in.perEye) {
        w = HoldWhy::NoPerEye;
    } else if (!in.gameContext) {
        w = HoldWhy::NoGameContext;
    } else if (!in.twin) {
        w = HoldWhy::NoTwin;
    }
    if (w != HoldWhy::None) m = Mode::HoldOff;
    if (why) *why = w;
    return m;
}

inline const char* HoldText(HoldWhy w) {
    switch (w) {
        case HoldWhy::None: return "";
        case HoldWhy::NoSwitch: return "game_fg.txt is not there";
        case HoldWhy::NotNative:
            return "native stereo `on` is not running (alternating eyes: each game frame is one eye, so the game's "
                   "frame generation would make frames between the eyes)";
        case HoldWhy::NoPerEye: return "FSR per eye is not on (upscale.txt `fsr per_eye`): the renders' eyes are not routed";
        case HoldWhy::NoTwin: return "the right eye's frame-generation context was not made";
        case HoldWhy::NoGameContext: return "the game's frame-generation context was not seen made";
    }
    return "";
}

// --- The configure calls in Route ----------------------------------------------------------------

// The game's flags with the switch's debug words (the game's context gets them through its own
// configure copy too, so both eyes show the same marks).
inline uint32_t DebugFlags(uint32_t flags, const Settings& s) {
    uint32_t f = flags & ~fsrfg::kFlagNoSwapchainNotify;
    if (s.debug) f |= fsrfg::kFlagDebugTearLines | fsrfg::kFlagDebugResetIndicators;
    if (s.debugView) f |= fsrfg::kFlagDebugView;
    return f;
}

// The game's context: as the hold-off sends it (frame generation false: the proxy in passthrough,
// one present per game frame), with no HUD-less colour: the mod's generation reads the eye's own
// captured image (presentColor), not a game texture that the next render overwrites.
inline framegen::ConfigureDescFrameGen GameCopy(const framegen::ConfigureDescFrameGen& d, const Settings& s) {
    framegen::ConfigureDescFrameGen copy = framegen::HeldOff(d);
    copy.hudLessColor = ffx::Resource{};
    copy.flags = DebugFlags(d.flags, s);
    return copy;
}

// The twin's: no swapchain, no callbacks (AMD: FFX_FRAMEGENERATION_FLAG_NO_SWAPCHAIN_CONTEXT_NOTIFY,
// "only run frame interpolation and not modify the swapchain"), generation on, the game's flags
// (AMD's debug ones) and frame ID; the debug words add AMD's tear lines / debug view.
inline framegen::ConfigureDescFrameGen TwinCopy(const framegen::ConfigureDescFrameGen& d, const Settings& s) {
    framegen::ConfigureDescFrameGen c{};
    c.header.type = framegen::kConfigureFrameGen;
    c.header.next = nullptr;
    c.frameGenerationEnabled = 1;
    c.flags = DebugFlags(d.flags, s) | fsrfg::kFlagNoSwapchainNotify;
    c.frameID = d.frameID;
    return c;
}

// --- Pairing the present-time dispatch with its prepare ----------------------------------------

struct Prepared {
    int eye = 0;
    uint64_t frameId = 0;  // the game's frame ID (its dispatch carries the same)
    bool reset = false;  // the eye's history starts over (upscale::EyeRouter: fresh, stale, a cut)
    uint64_t eyeId = 0;  // the eye's own frame ID, sent to its context (EyeFrameId)
};

// --- Each eye's own frame IDs (fix/vr-fg-refresh, the "ping pong") ------------------------------
//
// The game numbers its prepares one by one: under native stereo L gets N, R N+1, L N+2. Sent as
// they are, each eye's context sees its frame ID jump by 2 at every dispatch, and AMD's frame
// interpolation takes a jump as a cut (ffx_frameinterpolation.cpp, SDK v1.1.4:
// `bFrameID_Skipped = (frameID - previousFrameID) > 1` makes `constants.Reset`), and after a reset
// the made frame is a plain copy of the current image (ffx_frameinterpolation.h: "if we just reset
// ... copy the current back buffer and don't interpolate"). So every "made" frame was the eye's
// NEW image, shown first with the pose halfway back to the old one, then again with its own pose:
// the picture stepped back and forth each pair. Each eye's context gets its own count, one up a
// prepare; the prepare and its dispatch carry the same ID (the provider keeps the prepare by
// frameID % its queue). After a pause in the routing (`fresh`) the count jumps to the game's ID,
// so it never goes down (a jump there is a real cut, and AMD resets for it as it should).
inline uint64_t EyeFrameId(uint64_t last, uint64_t gameId, bool fresh) {
    if (last == 0 || fresh) return gameId > last ? gameId : last + 1;
    return last + 1;
}

// The routed prepares waiting for their dispatch, oldest first. The game's dispatch carries the
// frame ID of the prepare before it; a prepare whose dispatch never came is dropped when a newer
// one is taken (counted), and the queue is bounded.
class PrepareFifo {
public:
    static constexpr size_t kMax = 8;

    void Push(const Prepared& p) {
        if (n_ == kMax) {
            Erase(1);
            ++dropped_;
        }
        q_[n_++] = p;
    }

    // The oldest with this frame ID; those before it are dropped. False: none has it.
    bool Pop(uint64_t frameId, Prepared* out) {
        for (size_t i = 0; i < n_; ++i) {
            if (q_[i].frameId == frameId) {
                if (out) *out = q_[i];
                dropped_ += static_cast<uint32_t>(i);
                Erase(i + 1);
                return true;
            }
        }
        return false;
    }

    void Clear() { n_ = 0; }
    size_t Size() const { return n_; }
    uint32_t TakeDropped() {
        const uint32_t d = dropped_;
        dropped_ = 0;
        return d;
    }

private:
    void Erase(size_t count) {
        for (size_t i = count; i < n_; ++i) q_[i - count] = q_[i];
        n_ -= count;
    }
    Prepared q_[kMax]{};
    size_t n_ = 0;
    uint32_t dropped_ = 0;
};

// --- Each eye's made frames: a ring of entries ----------------------------------------------------
//
// An entry is recorded at the game's dispatch (its FG list, waiting for the eye's image), then
// taken by that eye's capture (the image copied in, the list run), then shown. The capture takes
// the newest recorded entry; older recorded ones were never run (their capture never came), so
// the eye's next generation starts over (reset).

inline constexpr uint32_t kRing = 4;

// One eye image as the capture knows it (capture::RenderedView's part the shadow hold needs).
struct Image {
    bool cameraKnown = false;
    float camera[16] = {};  // rows forward, left, up, position (cm)
    float tanH = 0.0f, tanV = 0.0f;
    fgshadow::Caster caster;
    // fix/fg-riding: the game's depth of this same image (the mod's R32 copy, render/GameDepthCopy.h,
    // in PIXEL_SHADER_RESOURCE once the capture's list ran; an ID3D12Resource*), or null; and how
    // its values turn into cm (render/GameDepth.h Params).
    void* depth = nullptr;
    fgshadow::DepthGate depthGate;
};

// fix/fg-riding: whether the shadow's patch may go over a made frame. In the saddle only with the
// newer image's depth (the horse and the rider are in the patch: FgShadowHold.h DepthGate).
inline bool MayHold(bool riding, bool depth) { return !riding || depth; }

enum class EntryState : uint8_t { Free, Recorded, Submitted };

struct RingState {
    EntryState state[kRing] = {};
    uint64_t ticket[kRing] = {};
    uint32_t epoch[kRing] = {};  // the Lifecycle epoch the entry was recorded in (its contexts')
    uint64_t next = 0;  // the last ticket given
};

// --- The contexts' lifetime (fix/fg-aa-switch-crash) -------------------------------------------
//
// The owner, 2026-12-15: the game's FSR setting changed to Native AA with FG on, and the game
// crashed. The game ends its FG and upscale contexts and makes new ones on such a change (and on
// a resize). A recorded entry is a command list with AMD's generation in it, recorded on ONE
// context: AMD's dispatch writes the context's own internal textures and descriptors into the list.
// Entries recorded before the end and never captured (a menu: no eye image to take, so they stay
// Recorded) were taken by the first capture after the new contexts were made and run on the GPU,
// reading the ENDED context's freed memory: the GPU hung, and the game stopped itself on
// DXGI_ERROR_DEVICE_HUNG (GhostOfTsushima.exe+0x43A5E0 writes 0x887A0006 to address 0).
//
// So every entry carries the epoch it was recorded in, and the epoch moves on whenever what a
// recording was made against changes: the game's context ends (before AMD's destroy), new contexts
// are made, or the game's FG goes on or off. An entry of another epoch is never captured or run; it
// is freed (its GPU work, if any ran, is waited for by the fence before its list is used again).
// While the game's context ends (`closing`), nothing is recorded, captured or run, and the twin is
// ended only once the in-flight recordings and the GPU work of the lists already run are done.
struct Lifecycle {
    uint32_t epoch = 1;
    bool closing = false;  // the game's FG context is ending: nothing recorded, captured or run
    bool fgOn = false;     // the game's last configure asked for frame generation

    // The game's FG context ends (called before AMD's destroy runs).
    void Ending() {
        closing = true;
        fgOn = false;
        Bump();
    }
    // The game's context made again (its twin or not): a new epoch, open again.
    void Made() {
        closing = false;
        Bump();
    }
    // The game's configure. True when frame generation went on or off (a new epoch).
    bool Configure(bool on) {
        if (on == fgOn) return false;
        fgOn = on;
        Bump();
        return true;
    }
    bool Open() const { return !closing; }

private:
    void Bump() {
        if (++epoch == 0) epoch = 1;
    }
};

// Frees the entries recorded in another epoch that never ran (Recorded); returns how many. A
// Submitted entry of an older epoch already ran (or AfterCapture skipped it: see MayRun) and only
// holds the mod's own made texture, so the headset may still show it.
inline uint32_t DropOtherEpochs(RingState& r, uint32_t epoch) {
    uint32_t n = 0;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (r.state[i] == EntryState::Recorded && r.epoch[i] != epoch) {
            r.state[i] = EntryState::Free;
            ++n;
        }
    }
    return n;
}

// Whether a captured entry's list may run now: still the entry the capture took (its ticket,
// Submitted), recorded in this epoch, and the contexts not ending.
inline bool MayRun(const RingState& r, int k, uint64_t ticket, uint32_t epoch, const Lifecycle& life) {
    if (k < 0 || k >= static_cast<int>(kRing) || !ticket) return false;
    return life.Open() && life.epoch == epoch && r.state[k] == EntryState::Submitted && r.ticket[k] == ticket &&
           r.epoch[k] == epoch;
}

// A free entry for a new recording: not waiting for its capture, not one of the two newest
// submitted (the headset may still show them), and `usable` (its GPU work done, not being
// recorded now); the oldest such. -1 when none.
inline int PickFree(const RingState& r, const bool usable[kRing]) {
    uint64_t newest = 0, second = 0;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (r.state[i] != EntryState::Submitted) continue;
        if (r.ticket[i] > newest) {
            second = newest;
            newest = r.ticket[i];
        } else if (r.ticket[i] > second) {
            second = r.ticket[i];
        }
    }
    int best = -1;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (!usable[i] || r.state[i] == EntryState::Recorded) continue;
        if (r.state[i] == EntryState::Submitted && (r.ticket[i] == newest || r.ticket[i] == second)) continue;
        if (best < 0 || r.ticket[i] < r.ticket[best]) best = static_cast<int>(i);
    }
    return best;
}

// The capture of the eye's image: the newest recorded entry (-1: none). `stale` counts the older
// recorded ones, which are freed (never run: their eye's next generation resets).
inline int TakeForCapture(RingState& r, uint32_t* stale) {
    int best = -1;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (r.state[i] != EntryState::Recorded) continue;
        if (best < 0 || r.ticket[i] > r.ticket[best]) best = static_cast<int>(i);
    }
    uint32_t n = 0;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (static_cast<int>(i) != best && r.state[i] == EntryState::Recorded) {
            r.state[i] = EntryState::Free;
            ++n;
        }
    }
    if (best >= 0) r.state[best] = EntryState::Submitted;
    if (stale) *stale = n;
    return best;
}

// The capture in an epoch: entries of other epochs are freed first (never run on new contexts),
// counted in `stale` with the older recorded ones.
inline int TakeForCapture(RingState& r, uint32_t epoch, uint32_t* stale) {
    const uint32_t old = DropOtherEpochs(r, epoch);
    const int k = TakeForCapture(r, stale);
    if (stale) *stale += old;
    return k;
}

// The entry holding a ticket that was submitted (-1: gone or never run).
inline int FindSubmitted(const RingState& r, uint64_t ticket) {
    if (!ticket) return -1;
    for (uint32_t i = 0; i < kRing; ++i) {
        if (r.state[i] == EntryState::Submitted && r.ticket[i] == ticket) return static_cast<int>(i);
    }
    return -1;
}

}  // namespace tsv::gamefg
