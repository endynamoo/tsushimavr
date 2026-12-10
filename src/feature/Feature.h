#pragma once

// The feature base (docs/FEATURE-BASE.md): one shape for every feature. A feature overrides
// only the hooks it uses; every hook has an empty default. The hub builds each context once
// per call and hands the same read-only snapshot to every feature (Registry.h runs them in
// the table's fixed order).
//
// Threads: ReadSwitch runs on the control thread (every 500 ms, at the row's SwitchPoints), OnImage and OnBlend on the
// game's thread (OnBody too), OnXr on the XR thread and nowhere else (HeadTracking.cpp's
// ThreadMain; a row with OnXr must not touch the XR session from any other hook). ReadSwitch
// writes atomics or a mutex-guarded config; the other hooks read them.
//
// No game or Windows code here, so selftests can build features of their own.

#include <cstdint>
#include <sstream>
#include <string>
#include <string_view>

#include "core/SwitchFiles.h"

namespace tsv::feature {

// The points in the hub's Start() where the table installs rows (P3): the hub's own hooks
// still sit between the features' installs, so each row is installed at the point its Install
// was called before, named for the hub's hook just before it. In this order.
enum class InstallStage : uint8_t {
    BeforeHooks,        // before the SetPose hook: rows whose other hooks run from the first image
    AfterArrowCounts,   // after the bow's arrow-count hooks
    AfterGadgetCounts,  // after Jin's gadget counts are found (CountPath)
    AfterBlendHook,     // after the grass and the volume-blend (OnSteadyBlend) hooks
    AfterSwordTimer,    // after the near-plane and the sword's put-away timer hooks
    XrThread,           // xr::Start, before the XR thread (HeadTracking.cpp; P6): also when the
                        // camera hooks above were never installed (an unsupported game build)
};

// What started the mod: the game module's base and the game folder (the switch files' home),
// and which of Start()'s points this is (Registry::InstallAll installs that stage's rows).
struct InstallCtx {
    uintptr_t base = 0;
    std::wstring dir;
    InstallStage stage = InstallStage::BeforeHooks;
};

// The main view's camera for this image (the hub's CameraKind, as the features need it).
enum class View : uint8_t {
    Player,    // Jin's own camera: play
    Scripted,  // a cutscene's camera
    Menu,      // the title menu's camera (the scripted camera at the menu's site)
};

// Once per image of the main view, on the game's thread (OnSetPose). `gameplay`, `menu` and
// `cutscene` are the three answers about 15 features each worked out for themselves.
struct ImageCtx {
    View view = View::Player;
    uint32_t site = 0;       // the SetPose caller's offset in the game's image
    bool gameplay = false;   // view == Player
    bool menu = false;       // view == Menu
    bool cutscene = false;   // view == Scripted
    uintptr_t jin = 0;       // 0 when not known to the hub
    uint64_t nowMs = 0;
};

// The volume blend (OnSteadyBlend), on the game's thread: the set the game just blended.
struct BlendCtx {
    uintptr_t owner = 0;
    uint8_t* set = nullptr;
    bool cutscene = false;
    bool xrActive = false;
    uint64_t nowMs = 0;
};

// The points in OnSetPose's body block where the table runs rows' OnBody (P5): the hub's own
// body code still sits between the combat and body steps, so each row runs at the point its
// call was made before, named for the hub's code just before it. In this order, each image.
enum class BodyPoint : uint8_t {
    AfterJin,      // after Jin is read (ReadJin)
    AfterDash,     // after the hub's DashGround
    AfterGadgets,  // after the hub's ThrowReleasedGadgets
    AfterGaze,     // after the hub's FollowSteps and the view's gaze heading
};

// The body block of an image of the main view (OnSetPose), on the game's thread: exactly the
// values the hub passed the steps before. The hub fills each field before the first point that
// uses it, read where it was read before (BodyPoint says which).
struct BodyCtx {
    uintptr_t jin = 0;        // Jin, 0 when the hub does not know him (jinKnown ? jin : 0)
    uintptr_t ignore = 0;     // ReadJin's ignore list, as is (realhit, ragdoll)
    bool onFoot = false;      // not riding and not airborne (AfterJin)
    bool twoHands = false;    // both hands on the hilt (AfterDash)
    uint64_t tickMs = 0;      // GetTickCount64() read at AfterGadgets
    bool bodyHero = false;    // the view is on Jin's own body (not the flashback rig)
    const float* eye = nullptr;  // the view's centre eye, xyz (AfterGaze)
    float gaze = 0.0f;           // the view's gaze heading (AfterGaze)
};

// The points in the XR thread's frame (HeadTracking.cpp ThreadMain) where the table runs rows'
// OnXr (P6): the hub's own frame code (the views, the render, the layers, xrEndFrame) sits
// between, so each row runs where its call was made before. In this order, each XR frame.
enum class XrPoint : uint8_t {
    AfterViews,     // the eyes' views chosen (native stereo, pairs), before the black cover and render
    AfterEndFrame,  // after xrEndFrame and the loop's timing (the next xrWaitFrame absorbs it)
};

// What rows at AfterViews give back to the hub for this frame's layers: the seamless boot's
// black and HUD (seamless::Frame's defaults when no row writes them), and whether the mod's
// fade (xr/Fade.h) is fully black.
struct XrFrameOut {
    bool cover = false;      // the seamless boot's black quad instead of the game's image
    bool hud = true;         // the HUD's quads may be sent
    bool fadeBlack = false;  // fade::FullBlack(), asked only when `cover` is not set
};

// One XR frame, on the XR thread only: exactly the values the hub passed the calls before. The
// hub fills each field before the first point that uses it (XrPoint says which).
struct XrCtx {
    // AfterViews: seamless::XrTick's arguments, and where the rows' answers go.
    bool projection = false;  // the eyes show the game's image (showVr && !diagnosticView)
    bool bDown = false;       // the right hand's B, as read (g_actionsReady && its BoolState)
    bool canFade = false;     // the vignette's pipeline is ready (vignette::Ready())
    XrFrameOut* out = nullptr;
    // AfterEndFrame: the debug panel's frame (debugpanellayer::Frame).
    bool rendered = false;    // a frame was given to the headset (and xrEndFrame took it)
    bool pair = false;        // a matched pair was shown
    bool reprojected = false; // both eyes made from one image and its depth
    uint64_t displayPeriodNs = 0;
    uint32_t eyeWidth = 0, eyeHeight = 0;
};

// The points in the control thread (CameraProbe.cpp ControlThread, every 500 ms) where the table
// runs rows' ReadSwitch (P7): the hub's own switch reads still sit between the features' reads,
// so each row reads at the point its reads were made before. A point is named for the hub's
// code just before it; where the hub has none between two points (the next feature's reads
// came first in the old order, but later in the table), for the reads just before it. In this
// order, each pass. AfterViewNear is P2's place, the point of every row that names none.
enum class SwitchPoint : uint8_t {
    AfterBlockEffects,        // no_block_effects.txt: blockhit's sparks.txt
    AfterHaptics,             // haptics.txt: blockhit's physical_blocks.txt
    AfterPhysicalBlocks,      // realhit's guards, finishers, feel and guard break
    AfterGuardBreak,          // roommove's combat_pace.txt
    AfterCombatPace,          // realhit's damage_by_hit.txt, the hits' files (damage ... gash), headwear
    AfterArrowAssist,         // no_arrow_assist.txt: realhit's swing files, the enemies' dodge, defence, reactions
    AfterReactions,           // realhit's react files, fakeattack's
    AfterFakeAttack,          // the arbiter's trace, standoff's probe
    AfterHandToHand,          // hand_to_hand.txt: realhit's parry_kick.txt
    AfterTanto,               // tanto.txt and the grabs: challenge.txt
    AfterChallenge,           // mushin.txt
    AfterMushin,              // sunshine, legends_world.txt, combat_fx.txt
    AfterFightBlur,           // mushin_wind.txt, mushin_layers.txt
    AfterMushinLayers,        // movement_probe.txt
    AfterKageKubi,            // kage_kubi.txt: realhit's ghost_host.txt
    AfterIai,                 // iai.txt: chi_homura, grass_touch, legends_enemies
    AfterMushinLock,          // the Mushin lock: no_guard_cut, real_hits, more attackers and enemies, the horde
    AfterHorde,               // blockhit's parry_timing.txt
    AfterFirstPersonCameras,  // first_person_cameras.txt: blockhit's parry_swing, pole_parry
    AfterPoleParry,           // realhit's dodge_counter, tanto_impale
    AfterTantoImpale,         // blockhit's recoil.txt
    AfterInfiniteArrows,      // infinite_arrows.txt: infinite_resolve, no_glints/attack_tell, arrow_deflect
    AfterArrowDeflect,        // blockhit's game_parry.txt, the hit log's files
    AfterNoKatana,            // no_katana.txt: equipment.txt (then the hub's ApplyKit)
    AfterViewNear,            // view_near.txt: the P2 rows' own files (cutscene skip ... combat_fx_probe)
};

// One feature's switch file, through the one reader (core/SwitchFiles.h): the launcher's run
// override first, then the file. An empty name is always off. `Point()`: which of the control
// thread's points is reading (a row that reads at more than one does each point's part).
class SwitchView {
public:
    SwitchView(std::wstring dir, std::wstring name, SwitchPoint point = SwitchPoint::AfterViewNear)
        : dir_(std::move(dir)), name_(std::move(name)), point_(point) {}

    const std::wstring& Dir() const { return dir_; }
    const std::wstring& Name() const { return name_; }
    SwitchPoint Point() const { return point_; }
    bool On() const { return !name_.empty() && switches::SwitchOn(dir_, name_); }
    // The file's text (empty when off). `on`: On()'s answer, from the same read.
    std::string Text(bool* on = nullptr) const {
        if (name_.empty()) {
            if (on) *on = false;
            return std::string();
        }
        return switches::SwitchText(dir_, name_, on);
    }
    // The text holds `word` as a whole word (blank-separated, case as written).
    bool Has(std::string_view word) const { return HasWord(Text(), word); }

    static bool HasWord(const std::string& text, std::string_view word) {
        std::istringstream in(text);
        std::string w;
        while (in >> w) {
            if (w == word) return true;
        }
        return false;
    }

private:
    std::wstring dir_;
    std::wstring name_;
    SwitchPoint point_;
};

// Whether a feature ran, for the log and the debug panel.
struct FeatureHealth {
    bool installed = false;  // Install said yes (the Registry fills this in)
    bool active = false;     // the feature's own answer: doing something now
    std::string lastError;   // empty: none
};

class Feature {
public:
    virtual ~Feature() = default;

    // The name in the table, the log and the golden order test. Unique.
    virtual std::string_view Name() const = 0;
    // The switch file ReadSwitch gets a view of (empty: none).
    virtual std::wstring_view Switch() const { return {}; }

    // Hooks and byte checks, at the row's stage (Order::stage). False: not installed, and no
    // other hook of it runs (the hub logs it).
    virtual bool Install(const InstallCtx&) { return true; }
    // Called for every feature whose Install said yes, in the reverse of the install order.
    virtual void Remove() {}

    virtual void ReadSwitch(const SwitchView&) {}
    virtual void OnImage(const ImageCtx&) {}
    // The volume blend, twice: OnBlendFirst while the set is still the game's own (before the
    // hub's own diagnosis and foliage writes), then OnBlend after them (P4).
    virtual void OnBlendFirst(const BlendCtx&) {}
    virtual void OnBlend(const BlendCtx&) {}
    // The image's body block, at the row's point (Order::body), each image of the main view
    // that reaches it (P5).
    virtual void OnBody(const BodyCtx&) {}
    // One XR frame, at the row's point (Order::xr), on the XR thread only (P6).
    virtual void OnXr(const XrCtx&) {}

    // `active` and `lastError`; `installed` is the Registry's.
    virtual FeatureHealth Health() const { return {}; }
};

}  // namespace tsv::feature
